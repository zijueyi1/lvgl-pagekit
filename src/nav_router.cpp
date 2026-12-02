/*
 * nav_router.cpp - the four routes, the switch they start, and the re-entry gate
 *
 * Responsibility: validate a route, mutate the history, stage the payload, start
 * the switch and decide when it finished.
 * Does not: know what a phase or an animation is beyond asking the lifecycle to
 * settle a page.
 * Called by: product UI code, and the gesture layer when a back-swipe commits.
 * Context: LVGL thread only; a route may be called from an event callback.
 *
 * Every route is refused while a switch is in flight. The alternative - queue the
 * request - is worse on a 480x320 panel: the user's second tap lands during the
 * 180 ms transition and, a quarter second later, they are two pages further than
 * they meant to go. Refusing is observable (the trace line says so) and always
 * recoverable by tapping again.
 */
#include <cstdlib>
#include <cstring>

#include "pagekit/trace.h"
#include "pagekit/navigator.h"

namespace pagekit {

bool Navigator::switching() const
{
    return switching_ && !switch_timed_out();
}

bool Navigator::switch_timed_out() const
{
    return switching_ && switch_timeout_ms_ != 0 &&
           lv_tick_elaps(switch_started_ms_) >= switch_timeout_ms_;
}

bool Navigator::route_ready()
{
    if (switch_timed_out()) {
        finish_switch_if_idle();
    }
    if (switching_) {
        ++stats_.refused;
        NAV_LOGW(TraceModule::Router, "busy", "request=ignored active=%s", active_name());
        return false;
    }
    return true;
}

bool Navigator::push(const char* page_name, const Snapshot* payload)
{
    if (!route_ready()) {
        return false;
    }

    if (find_in_history(page_name) != nullptr) {
        NAV_LOGE(TraceModule::Router, "push", "name=%s cause=already_on_history", page_name);
        return false;
    }

    PageNode* page = find_in_pool(page_name);
    if (page == nullptr) {
        NAV_LOGE(TraceModule::Router, "push", "name=%s cause=not_installed",
             page_name != nullptr ? page_name : "?");
        return false;
    }

    if (!record(page)) {
        NAV_LOGE(TraceModule::Router, "push", "name=%s cause=history_refused", page_name);
        return false;
    }

    stage_snapshot(page, payload);
    NAV_LOGI(TraceModule::Router, "push", "name=%s depth=%u snapshot=%p bytes=%u", page_name,
             static_cast<unsigned>(depth_), payload != nullptr ? payload->data : nullptr,
             payload != nullptr ? static_cast<unsigned>(payload->bytes) : 0u);
    return begin_switch(page, true);
}

bool Navigator::pop()
{
    if (!route_ready()) {
        return false;
    }

    if (depth_ <= 1) {
        NAV_LOGW(TraceModule::Router, "pop", "cause=root_page depth=%u",
             static_cast<unsigned>(depth_));
        return false;
    }

    PageNode* leaving = history_top();
    if (leaving == nullptr) {
        NAV_LOGW(TraceModule::Router, "pop", "cause=empty_history");
        return false;
    }

    /* A page with automatic caching is released when it is popped: parking it
     * would keep the heap of a page the user is explicitly walking away from.
     * A page that manages its own cache keeps whatever it asked for. */
    if (leaving->auto_cache_) {
        if (leaving->keep_alive_) {
            NAV_LOGI(TraceModule::Router, "pop", "name=%s cache=auto_disabled", leaving->name_);
        }
        leaving->keep_alive_ = false;
    }

    NAV_LOGI(TraceModule::Router, "pop", "name=%s depth=%u", leaving->name_,
             static_cast<unsigned>(depth_ - 1));

    history_[depth_ - 1] = nullptr;
    --depth_;

    PageNode* below = history_top();
    if (below == nullptr) {
        NAV_LOGE(TraceModule::Router, "pop", "name=%s cause=empty_history", leaving->name_);
        return false;
    }

    return begin_switch(below, false);
}

bool Navigator::replace(const char* page_name, const Snapshot* payload)
{
    if (!route_ready()) {
        return false;
    }

    if (find_in_history(page_name) != nullptr) {
        NAV_LOGE(TraceModule::Router, "replace", "name=%s cause=already_on_history",
             page_name != nullptr ? page_name : "?");
        return false;
    }

    PageNode* page = find_in_pool(page_name);
    if (page == nullptr) {
        NAV_LOGE(TraceModule::Router, "replace", "name=%s cause=not_installed",
             page_name != nullptr ? page_name : "?");
        return false;
    }

    PageNode* top = history_top();
    if (top == nullptr) {
        NAV_LOGE(TraceModule::Router, "replace", "cause=empty_history");
        return false;
    }

    /* The replaced page is on its way out of the history entirely, so it must not
     * stay parked on top of the page that takes its place. */
    top->keep_alive_ = false;

    history_[depth_ - 1] = page;
    if (depth_ == 1) {
        root_page_ = page;
    }
    stage_snapshot(page, payload);

    NAV_LOGI(TraceModule::Router, "replace", "name=%s previous=%s snapshot=%p bytes=%u",
             page_name, top->name_, payload != nullptr ? payload->data : nullptr,
             payload != nullptr ? static_cast<unsigned>(payload->bytes) : 0u);
    return begin_switch(page, true);
}

bool Navigator::back_home()
{
    if (!route_ready()) {
        return false;
    }

    clear_history(true);
    previous_ = nullptr;

    PageNode* home = root_page_ != nullptr ? root_page_ : history_top();
    if (home == nullptr) {
        NAV_LOGE(TraceModule::Router, "home", "cause=no_root_page");
        return false;
    }
    history_[0] = home;
    if (depth_ == 0) {
        depth_ = 1;
    }

    return begin_switch(home, false);
}

bool Navigator::begin_switch(PageNode* page, bool forward)
{
    if (page == nullptr) {
        NAV_LOGE(TraceModule::Router, "switch", "cause=null_page");
        return false;
    }

    previous_ = active_;
    active_ = page;
    forward_ = forward;

    if (previous_ != nullptr) {
        previous_->entering_ = false;
        if (previous_ != page) {
            previous_->leaving_ = true;
        }
    }
    page->entering_ = true;
    page->leaving_ = false;

    uint16_t max_duration = duration_for(page);
    if (previous_ != nullptr && previous_ != page) {
        const uint16_t prev_duration = duration_for(previous_);
        if (prev_duration > max_duration) {
            max_duration = prev_duration;
        }
    }
    switch_started_ms_ = lv_tick_get();
    switch_timeout_ms_ = static_cast<uint32_t>(max_duration) + kMaxTransitionMs;

    switching_ = true;
    ++stats_.switches;

    /* The outgoing page leaves before the incoming page builds: its cache decision
     * is visible to the page that loads next, which is what makes the back-swipe
     * able to see the page underneath. */
    settle(previous_);
    settle(page);

    raise_pages();
    finish_switch_if_idle();
    return true;
}

void Navigator::raise_pages()
{
    if (forward_) {
        if (previous_ != nullptr && previous_->root_ != nullptr) {
            lv_obj_move_foreground(previous_->root_);
        }
        if (active_ != nullptr && active_->root_ != nullptr) {
            lv_obj_move_foreground(active_->root_);
        }
        return;
    }

    /* Walking back, the page that is leaving stays on top and slides away. */
    if (active_ != nullptr && active_->root_ != nullptr) {
        lv_obj_move_foreground(active_->root_);
    }
    if (previous_ != nullptr && previous_->root_ != nullptr) {
        lv_obj_move_foreground(previous_->root_);
    }
}

void Navigator::finish_switch_if_idle()
{
    if (!switching_) {
        return;
    }

    const bool active_busy = (active_ != nullptr && active_->animating_);
    const bool prev_busy =
        (previous_ != nullptr && previous_ != active_ && previous_->animating_);

    if (active_busy || prev_busy) {
        const uint32_t elapsed = lv_tick_elaps(switch_started_ms_);
        if (switch_timeout_ms_ == 0 || elapsed < switch_timeout_ms_) {
            return;
        }

        /* Bounded safety fallback: if an animation callback never arrives,
         * cancel any lingering animation, snap both pages to their end state
         * and settle them so route_ready() cannot stay locked forever. */
        switch_timeout_ms_ = 0;
        NAV_LOGW(TraceModule::Router, "timeout", "active=%s elapsed_ms=%u", active_name(),
                 static_cast<unsigned>(elapsed));

        PageNode* stuck_prev = prev_busy ? previous_ : nullptr;
        PageNode* stuck_active = active_busy ? active_ : nullptr;
        if (stuck_prev != nullptr) {
            if (stuck_prev->root_ != nullptr) {
                lv_anim_del(stuck_prev->root_, nullptr);
                const TransitionTrack prev_track = track_for(stuck_prev);
                const Span prev_span =
                    forward_ ? prev_track.forward_out : prev_track.backward_out;
                transition_write(prev_track, stuck_prev->root_, prev_span.end);
            }
            stuck_prev->animating_ = false;
        }
        if (stuck_active != nullptr) {
            if (stuck_active->root_ != nullptr) {
                lv_anim_del(stuck_active->root_, nullptr);
                const TransitionTrack active_track = track_for(stuck_active);
                const Span active_span =
                    forward_ ? active_track.forward_in : active_track.backward_in;
                transition_write(active_track, stuck_active->root_, active_span.end);
            }
            stuck_active->animating_ = false;
        }
        if (stuck_prev != nullptr) {
            settle(stuck_prev);
        }
        if (stuck_active != nullptr) {
            settle(stuck_active);
        }
    }

    switching_ = false;
    switch_timeout_ms_ = 0;
    /* From here on "previous" means the page sitting underneath the active one,
     * which is what the next back-swipe will reveal. */
    previous_ = history_below_top();
    NAV_LOGI(TraceModule::Router, "idle", "active=%s depth=%u", active_name(),
             static_cast<unsigned>(depth_));
}

void Navigator::stage_snapshot(PageNode* page, const Snapshot* payload)
{
    if (page == nullptr || payload == nullptr) {
        return;
    }

    if (payload->data == nullptr || payload->bytes == 0) {
        NAV_LOGW(TraceModule::Snapshot, "stage", "name=%s cause=empty_payload", page->name_);
        return;
    }

    if (page->incoming_.data != nullptr && page->incoming_.bytes == payload->bytes) {
        /* The page is parking the same shape of payload it already holds: reuse
         * the slot instead of bouncing it through the arena. */
        std::memcpy(page->incoming_.data, payload->data, payload->bytes);
        NAV_LOGI(TraceModule::Snapshot, "stage", "name=%s mode=reuse ptr=%p bytes=%u",
             page->name_, page->incoming_.data,
             static_cast<unsigned>(page->incoming_.bytes));
        return;
    }

    release_snapshot(&page->incoming_);

    void* slot = snapshots_.reserve(payload->bytes);
    if (slot == nullptr) {
        ++stats_.snapshot_drops;
        NAV_LOGE(TraceModule::Snapshot, "stage", "name=%s bytes=%u cause=arena_full used=%u/%u",
             page->name_, static_cast<unsigned>(payload->bytes),
             static_cast<unsigned>(snapshots_.used()),
             static_cast<unsigned>(snapshots_.capacity()));
        return;
    }

    std::memcpy(slot, payload->data, payload->bytes);
    page->incoming_.data = slot;
    page->incoming_.bytes = payload->bytes;
    NAV_LOGI(TraceModule::Snapshot, "stage", "name=%s bytes=%u src=%p dst=%p", page->name_,
             static_cast<unsigned>(payload->bytes), payload->data, slot);
}

void Navigator::release_page(PageNode* page)
{
    if (page == nullptr) {
        return;
    }

    /* Forced teardown, no animation: used by back_home(), history overflow
     * and the destructor, where waiting for a transition would mean waiting
     * for a UI that is gone. */
    if (page->animating_ && page->root_ != nullptr) {
        lv_anim_del(page->root_, nullptr);
    }
    page->animating_ = false;

    if (page->phase_ == PagePhase::Idle || page->phase_ == PagePhase::Visible) {
        page->on_hide_begin();
        page->on_hide_end();
    } else if (page->phase_ == PagePhase::Hiding) {
        page->on_hide_end();
    }

    page->keep_alive_ = false;
    page->leaving_ = false;
    page->entering_ = false;

    if (page->root_ != nullptr && page->phase_ != PagePhase::Released) {
        page->phase_ = PagePhase::Released;
        settle(page);
    } else {
        release_snapshot(&page->incoming_);
    }
}

}  // namespace pagekit
