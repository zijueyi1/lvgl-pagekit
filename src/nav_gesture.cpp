/*
 * nav_gesture.cpp - the back-swipe
 *
 * Responsibility: let a finger drag the active page sideways, predict where the
 * release would land, and either commit to going back or snap the page home.
 * Does not: own the page position (the transition track does), or decide what
 * "going back" means (it asks the router).
 * Called by: LVGL, through the event callback attached to an active root.
 * Context: LVGL thread, during lv_timer_handler() input processing.
 *
 * The gesture is attached per root object at build time, never globally, so a page
 * that appears inside a modal or a child window cannot steal its parent's drag.
 * Whether it attaches at all comes from the transition axis: a fade has no
 * horizontal travel to drag, so it gets no handler.
 */
#include <algorithm>
#include <cstdlib>

#include "pagekit/trace.h"
#include "pagekit/navigator.h"

namespace pagekit {
namespace {

int32_t clamp_i32(int32_t value, int32_t low, int32_t high)
{
    if (value < low) {
        return low;
    }
    if (value > high) {
        return high;
    }
    return value;
}

}  // namespace

void Navigator::attach_drag(PageNode* page)
{
    if (page == nullptr || page->root_ == nullptr) {
        return;
    }

    if (track_for(page).axis != TransitionAxis::Horizontal) {
        return;
    }

    /* Nothing underneath means nothing to reveal: the root page is not draggable. */
    if (depth_ < 2) {
        return;
    }

    lv_obj_add_event_cb(page->root_, on_drag, LV_EVENT_ALL, page);
    NAV_LOGI(TraceModule::Gesture, "enable", "name=%s axis=horizontal", page->name_);
}

void Navigator::on_drag(lv_event_t* event)
{
    const lv_event_code_t code = lv_event_get_code(event);
    if (code != LV_EVENT_PRESSED && code != LV_EVENT_PRESSING && code != LV_EVENT_RELEASED) {
        return;
    }

    lv_obj_t* root = lv_event_get_current_target(event);
    PageNode* page = static_cast<PageNode*>(lv_event_get_user_data(event));
    if (page == nullptr || page->owner_ == nullptr || root == nullptr) {
        NAV_LOGE(TraceModule::Gesture, "event", "cause=no_page");
        return;
    }

    Navigator* navigator = page->owner_;
    const TransitionTrack track = navigator->track_for(page);
    if (track.axis != TransitionAxis::Horizontal) {
        return;
    }

    if (code == LV_EVENT_PRESSED) {
        if (navigator->switching_) {
            return;
        }

        if (page->animating_) {
            /* Touching a page mid-transition takes the transition over instead of
             * letting it finish under the finger. */
            NAV_LOGI(TraceModule::Gesture, "interrupt", "name=%s cause=pressed_mid_transition",
                     page->name_);
            lv_anim_del(root, track.setter);
            page->animating_ = false;
        }

        /* Whatever the previous state was, the drag is about to expose the page
         * underneath - a parked page is hidden, and a hidden page cannot be
         * revealed by moving the top one. */
        navigator->reveal_below(true);
        return;
    }

    if (code == LV_EVENT_PRESSING) {
        lv_point_t vect{0, 0};
        lv_indev_t* indev = lv_indev_get_act();
        if (indev != nullptr) {
            lv_indev_get_vect(indev, &vect);
        }

        int32_t position = transition_read(track, root) + static_cast<int32_t>(vect.x);
        const int32_t low = std::min(track.backward_out.start, track.backward_out.end);
        const int32_t high = std::max(track.backward_out.start, track.backward_out.end);
        transition_write(track, root, clamp_i32(position, low, high));
        return;
    }

    /* LV_EVENT_RELEASED */
    if (navigator->switching_) {
        return;
    }

    int32_t dx = 0;
    int32_t dy = 0;
    predict_release(&dx, &dy);

    const int32_t start = transition_read(track, root);
    const int32_t end = start + dx;
    const int32_t span = track.backward_out.end - track.backward_out.start;
    const int32_t commit = std::abs(span) / 2;

    NAV_LOGI(TraceModule::Gesture, "predict", "name=%s x=%d commit=%d", page->name_, end,
             commit);

    if (std::abs(end) > commit) {
        lv_async_call(on_drag_settled, page);
        return;
    }

    if (end == track.forward_in.end) {
        return;
    }

    lv_anim_t animation;
    lv_anim_init(&animation);
    lv_anim_set_var(&animation, root);
    lv_anim_set_user_data(&animation, page);
    lv_anim_set_exec_cb(&animation, track.setter);
    lv_anim_set_values(&animation, start, track.forward_in.end);
    lv_anim_set_time(&animation, navigator->duration_for(page));
    lv_anim_set_path_cb(&animation, navigator->curve_for(page));
    lv_anim_set_ready_cb(&animation, on_drag_snap_done);

    page->animating_ = true;
    if (lv_anim_start(&animation) == nullptr) {
        page->animating_ = false;
        transition_write(track, root, track.forward_in.end);
        navigator->reveal_below(false);
        NAV_LOGW(TraceModule::Gesture, "snap_failed", "name=%s", page->name_);
    }
    NAV_LOGI(TraceModule::Gesture, "snap", "name=%s from=%d to=%d", page->name_, start,
             track.forward_in.end);
}

void Navigator::reveal_below(bool visible)
{
    PageNode* below = history_below_top();
    if (below == nullptr || below->root_ == nullptr) {
        return;
    }
    if (visible) {
        lv_obj_clear_flag(below->root_, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(below->root_, LV_OBJ_FLAG_HIDDEN);
    }
}

void Navigator::on_drag_settled(void* data)
{
    PageNode* page = static_cast<PageNode*>(data);
    if (page == nullptr || page->owner_ == nullptr) {
        return;
    }

    Navigator* navigator = page->owner_;
    NAV_LOGI(TraceModule::Gesture, "commit", "name=%s depth=%u",
             page->name_ != nullptr ? page->name_ : "?", static_cast<unsigned>(navigator->depth()));

    if (navigator->pop()) {
        return;
    }

    /* The route was refused - usually because a switch started under the finger.
     * Put the page back where it belongs instead of leaving it half off-screen. */
    if (page->root_ != nullptr) {
        const TransitionTrack track = navigator->track_for(page);
        transition_write(track, page->root_, track.forward_in.end);
    }
    navigator->reveal_below(false);
}

void Navigator::on_drag_snap_done(lv_anim_t* animation)
{
    if (animation == nullptr) {
        return;
    }
    PageNode* page = static_cast<PageNode*>(lv_anim_get_user_data(animation));
    if (page != nullptr) {
        page->animating_ = false;
        if (page->owner() != nullptr) {
            /* Snapped back home: the page underneath goes back into hiding. */
            page->owner()->reveal_below(false);
        }
    }
    if (page != nullptr) {
        NAV_LOGI(TraceModule::Gesture, "snap_done", "name=%s",
                 page->name_ != nullptr ? page->name_ : "?");
    }
}

void Navigator::predict_release(int32_t* dx, int32_t* dy)
{
    int32_t predict_x = 0;
    int32_t predict_y = 0;

    lv_point_t vect{0, 0};
    lv_indev_t* indev = lv_indev_get_act();
    if (indev != nullptr) {
        lv_indev_get_vect(indev, &vect);
    }

    /* Project the last sampled pointer vector forward, losing kDragThrowPercent of
     * its magnitude per step, until it decays to zero. This is the same integrator
     * a scroll view uses; it makes a fast flick travel further than a slow drag of
     * the same distance, which is what the hand expects. */
    while (vect.y != 0) {
        predict_y += vect.y;
        vect.y = static_cast<lv_coord_t>(vect.y * (kDragPercentBase - kDragThrowPercent) /
                                         kDragPercentBase);
    }
    while (vect.x != 0) {
        predict_x += vect.x;
        vect.x = static_cast<lv_coord_t>(vect.x * (kDragPercentBase - kDragThrowPercent) /
                                         kDragPercentBase);
    }

    if (dx != nullptr) {
        *dx = predict_x;
    }
    if (dy != nullptr) {
        *dy = predict_y;
    }
}

}  // namespace pagekit
