/*
 * nav_lifecycle.cpp - the six-phase machine and everything it drives
 *
 * Responsibility: move one page from phase to phase, build its root object,
 * start the animation for the direction of travel, and finish the teardown.
 * Does not: decide which page comes next (nav_router), or what a transition looks
 * like (nav_transition).
 * Called by: Navigator::settle(), the animation ready callback, and release paths.
 * Context: LVGL thread. Animation callbacks arrive from lv_timer_handler().
 *
 * settle() runs step() until the phase stops changing. A step that returns the
 * phase it was given means "this page is waiting for something outside" - in
 * practice an animation - so the loop exits and the ready callback re-enters.
 * The budget in nav_conf.h turns a hypothetical ping-pong between two phases into
 * one error line instead of a frozen UI.
 */
#include "pagekit/trace.h"
#include "pagekit/navigator.h"

namespace pagekit {
namespace {

/* LVGL sends a pointer event to the widget under the finger and only walks up
 * while each object carries LV_OBJ_FLAG_EVENT_BUBBLE. A page root therefore never
 * sees a press that landed on a card filling it - the navigation gesture would
 * work on bare pages and silently stop working as soon as a page draws anything.
 * Rather than trusting every page to set the flag, the kernel enables it across
 * the page's own tree once, right after the page builds it. A page that wants a
 * subtree to keep its presses sets the flag back on that object. */
void enable_event_bubble(lv_obj_t* object, uint8_t depth)
{
    if (object == nullptr || depth > kMaxBubbleDepth) {
        return;
    }
    lv_obj_add_flag(object, LV_OBJ_FLAG_EVENT_BUBBLE);
    const uint32_t children = lv_obj_get_child_cnt(object);
    for (uint32_t i = 0; i < children; ++i) {
        enable_event_bubble(lv_obj_get_child(object, static_cast<int32_t>(i)),
                            static_cast<uint8_t>(depth + 1));
    }
}

}  // namespace

const char* phase_name(PagePhase phase)
{
    switch (phase) {
    case PagePhase::Dormant:
        return "dormant";
    case PagePhase::Loading:
        return "loading";
    case PagePhase::Visible:
        return "visible";
    case PagePhase::Idle:
        return "idle";
    case PagePhase::Hiding:
        return "hiding";
    case PagePhase::Released:
        return "released";
    }
    return "unknown";
}

void Navigator::settle(PageNode* page)
{
    if (page == nullptr) {
        return;
    }

    for (uint16_t guard = 0; guard < kAdvanceBudget; ++guard) {
        const PagePhase before = page->phase_;
        const PagePhase after = step(page);
        if (after == before) {
            return;
        }
        page->phase_ = after;
        ++stats_.phase_steps;
    }

    ++stats_.budget_hits;
    NAV_LOGE(TraceModule::Lifecycle, "budget", "name=%s phase=%s budget=%u",
             page->name_, phase_name(page->phase_), static_cast<unsigned>(kAdvanceBudget));
}

PagePhase Navigator::step(PageNode* page)
{
    switch (page->phase_) {
    case PagePhase::Dormant:
        if (!page->entering_) {
            return PagePhase::Dormant;
        }
        NAV_LOGI(TraceModule::Lifecycle, "enter", "name=%s to=%s", page->name_,
                 phase_name(PagePhase::Loading));
        return PagePhase::Loading;

    case PagePhase::Loading:
        /* Build is synchronous: by the time it returns, the root exists and the
         * page is on screen. The enter animation is the only asynchronous part, so
         * the phase that follows is Visible, not Idle. */
        build_root(page);
        page->on_show_begin();
        NAV_LOGI(TraceModule::Lifecycle, "show", "name=%s phase=%s cached=%d", page->name_,
                 phase_name(PagePhase::Visible), page->root_ != nullptr ? 1 : 0);
        start_transition(page, true);
        return PagePhase::Visible;

    case PagePhase::Visible:
        if (page->animating_) {
            return PagePhase::Visible;
        }
        if (page->entering_) {
            page->entering_ = false;
            page->on_show_end();
            NAV_LOGI(TraceModule::Lifecycle, "settle", "name=%s phase=%s", page->name_,
                 phase_name(PagePhase::Idle));
            return PagePhase::Idle;
        }
        if (page->leaving_) {
            return begin_hide(page);
        }
        return PagePhase::Visible;

    case PagePhase::Idle:
        if (page->leaving_) {
            return begin_hide(page);
        }
        return PagePhase::Idle;

    case PagePhase::Hiding:
        if (page->animating_) {
            return PagePhase::Hiding;
        }
        /* The hidden flag is set here, after the exit animation, so the page keeps
         * painting for the whole 180 ms instead of vanishing on the first frame. */
        if (page->root_ != nullptr) {
            lv_obj_add_flag(page->root_, LV_OBJ_FLAG_HIDDEN);
        }
        page->on_hide_end();
        NAV_LOGI(TraceModule::Lifecycle, "hide", "name=%s keep_alive=%d", page->name_,
                 page->keep_alive_ ? 1 : 0);
        return page->keep_alive_ ? PagePhase::Dormant : PagePhase::Released;

    case PagePhase::Released:
        page->on_teardown();
        NAV_LOGI(TraceModule::Lifecycle, "release", "name=%s", page->name_);
        release_snapshot(&page->incoming_);
        if (page->root_ != nullptr) {
            /* Async deletion: the page may be inside its own event callback right
             * now, and LVGL forbids deleting an object from inside its handler. */
            lv_obj_del_async(page->root_);
            page->root_ = nullptr;
        }
        page->keep_alive_ = false;
        page->on_teardown_end();
        return PagePhase::Dormant;
    }

    return page->phase_;
}

PagePhase Navigator::begin_hide(PageNode* page)
{
    /* `leaving` is a request, and the request is consumed here: from now on the
     * only thing that keeps the page in Hiding is the animation itself. */
    page->leaving_ = false;
    page->on_hide_begin();
    NAV_LOGI(TraceModule::Lifecycle, "hide_begin", "name=%s", page->name_);
    start_transition(page, false);
    return PagePhase::Hiding;
}

void Navigator::build_root(PageNode* page)
{
    if (page->root_ != nullptr) {
        /* Parked page coming back: the widget tree is warm, so the only work left
         * is making it visible again. */
        lv_obj_clear_flag(page->root_, LV_OBJ_FLAG_HIDDEN);
        NAV_LOGI(TraceModule::Lifecycle, "reuse", "name=%s cause=cached", page->name_);
        return;
    }

    lv_obj_t* root = lv_obj_create(lv_scr_act());
    if (root == nullptr) {
        NAV_LOGE(TraceModule::Lifecycle, "build", "name=%s cause=root_alloc_failed",
                 page->name_);
        return;
    }

    /* Full-screen and unscrollable: a page that wants to scroll puts a scrollable
     * container inside itself, where the scroll position belongs to the page and
     * not to the navigation layer. */
    lv_obj_set_size(root, lv_pct(100), lv_pct(100));
    lv_obj_clear_flag(root, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_user_data(root, page);

    if (root_style_ != nullptr) {
        lv_obj_add_style(root, root_style_, LV_PART_MAIN);
    }

    page->root_ = root;
    page->on_build();
    page->on_built();
    enable_event_bubble(root, 0);

    if (!page->auto_cache_) {
        NAV_LOGI(TraceModule::Lifecycle, "cache", "name=%s mode=manual keep_alive=%d",
                 page->name_, page->keep_alive_ ? 1 : 0);
    } else {
        NAV_LOGI(TraceModule::Lifecycle, "cache", "name=%s mode=auto keep_alive=1",
                 page->name_);
        page->keep_alive_ = true;
    }

    attach_drag(page);
}

void Navigator::start_transition(PageNode* page, bool entering_side)
{
    if (page == nullptr || page->root_ == nullptr) {
        return;
    }

    /* Resolve track, duration and curve from the page actually being animated
     * so an exiting page keeps its own transition instead of inheriting the
     * incoming page's parameters. */
    const TransitionTrack track = track_for(page);
    const Span span = entering_side
                          ? (forward_ ? track.forward_in : track.backward_in)
                          : (forward_ ? track.forward_out : track.backward_out);

    const uint16_t duration = duration_for(page);
    const lv_anim_path_cb_t curve = curve_for(page);

    if (track.axis == TransitionAxis::None || duration == 0) {
        transition_write(track, page->root_, span.end);
        page->animating_ = false;
        return;
    }

    int32_t start = span.start;
    if (entering_side) {
        /* Seed the start position before the first animation tick, otherwise the
         * page paints one frame at 0 and then jumps to the panel edge. */
        transition_write(track, page->root_, start);
    } else {
        /* The exit may have been started by a finger: begin from wherever the page
         * actually is, not from the nominal span. */
        start = transition_read(track, page->root_);
    }

    lv_anim_t animation;
    lv_anim_init(&animation);
    lv_anim_set_var(&animation, page->root_);
    lv_anim_set_user_data(&animation, page);
    lv_anim_set_exec_cb(&animation, track.setter);
    lv_anim_set_values(&animation, start, span.end);
    lv_anim_set_time(&animation, duration);
    lv_anim_set_path_cb(&animation, curve);
    lv_anim_set_ready_cb(&animation, on_transition_done);

    page->animating_ = true;
    if (lv_anim_start(&animation) == nullptr) {
        page->animating_ = false;
        transition_write(track, page->root_, span.end);
        NAV_LOGW(TraceModule::Lifecycle, "anim_failed", "name=%s", page->name_);
    }
}

void Navigator::on_transition_done(lv_anim_t* animation)
{
    if (animation == nullptr) {
        return;
    }

    PageNode* page = static_cast<PageNode*>(lv_anim_get_user_data(animation));
    if (page == nullptr || page->owner_ == nullptr) {
        return;
    }

    page->animating_ = false;
    NAV_LOGI(TraceModule::Lifecycle, "anim_done", "name=%s", page->name_);

    Navigator* navigator = page->owner_;
    navigator->settle(page);
    navigator->finish_switch_if_idle();
}

}  // namespace pagekit
