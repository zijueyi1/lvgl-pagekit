/*
 * pagekit/navigator.h - the only entry point a product needs
 *
 * Responsibility: own the page pool, the navigation history, the phase machine,
 * the transition currently in flight and the drag gesture that drives it.
 * Does not: draw, create widgets (pages do), or decide when the application
 * should route - it only executes routes.
 * Called by: product UI code, once per navigation request.
 * Context: LVGL thread only. Every entry point asserts single-threaded use by
 * construction: the gesture parser and the animation callbacks both run inside
 * lv_timer_handler().
 *
 * Route calls are synchronous and cheap: they validate, mutate the history, stage
 * the payload and start the phase machine. The animation itself is asynchronous,
 * so the return value means "the route was accepted", not "the screen has
 * changed".
 */
#ifndef PAGEKIT_NAVIGATOR_H
#define PAGEKIT_NAVIGATOR_H

#include <cstddef>
#include <cstdint>

#include "lvgl.h"

#include "pagekit/nav_conf.h"
#include "pagekit/page_builder.h"
#include "pagekit/page_node.h"
#include "pagekit/snapshot.h"
#include "pagekit/transition.h"

namespace pagekit {

class Navigator {
public:
    explicit Navigator(PageBuilder* builder = nullptr);
    ~Navigator();

    Navigator(const Navigator&) = delete;
    Navigator& operator=(const Navigator&) = delete;

    /* --- registry ------------------------------------------------------- */
    /* Create a page of `type_name` and keep it in the pool under `page_name`
     * (defaults to the type name). Installs are cheap and happen once, at
     * startup. */
    bool install(const char* type_name, const char* page_name = nullptr);

    /* Release a parked page. Refused while the page is on the history: tearing
     * down a page that the user can still navigate back to is not recoverable. */
    bool uninstall(const char* page_name);

    /* Adopt an already-constructed page. Used by tests and by products that build
     * their pages at compile time. */
    bool attach(PageNode* page, const char* page_name);

    /* Drop a page from the pool without destroying it. */
    bool detach(const char* page_name);

    /* --- routes --------------------------------------------------------- */
    bool push(const char* page_name, const Snapshot* payload = nullptr);
    bool pop();
    bool replace(const char* page_name, const Snapshot* payload = nullptr);
    bool back_home();

    /* --- configuration -------------------------------------------------- */
    void set_default_transition(Transition kind = Transition::SlideOverLeft,
                                uint16_t duration_ms = kDefaultTransitionMs,
                                lv_anim_path_cb_t curve = lv_anim_path_ease_out);

    /* Style applied to every root object before a page builds into it. */
    void set_root_style(lv_style_t* style) { root_style_ = style; }

    /* --- introspection -------------------------------------------------- */
    const char* active_name() const;
    const char* previous_name() const;
    uint8_t depth() const { return depth_; }
    PageNode* active() const { return active_; }
    bool switching() const;

    /* Counters behind the demo overlay; also the cheapest way to prove a change
     * did not add a phase bounce. */
    struct Stats {
        uint32_t switches = 0;      /* accepted routes                    */
        uint32_t refused = 0;       /* routes refused by the re-entry gate */
        uint32_t snapshot_drops = 0;/* payloads refused by the arena        */
        uint32_t phase_steps = 0;   /* phase transitions executed           */
        uint32_t budget_hits = 0;   /* settle() ran out of steps            */
    };
    const Stats& stats() const { return stats_; }

private:
    friend class PageNode;

    /* --- registry ------------------------------------------------------- */
    PageNode* find_in_pool(const char* page_name) const;
    PageNode* find_in_history(const char* page_name) const;
    bool record(PageNode* page);
    PageNode* history_top() const;
    PageNode* history_below_top() const;
    void clear_history(bool keep_bottom);

    /* --- router --------------------------------------------------------- */
    bool route_ready();
    bool begin_switch(PageNode* page, bool forward);
    void stage_snapshot(PageNode* page, const Snapshot* payload);
    void release_snapshot(Snapshot* snapshot);
    void finish_switch_if_idle();
    bool switch_timed_out() const;
    void raise_pages();
    void release_page(PageNode* page);

    /* --- lifecycle ------------------------------------------------------ */
    void settle(PageNode* page);
    PagePhase step(PageNode* page);
    PagePhase begin_hide(PageNode* page);
    void build_root(PageNode* page);
    void start_transition(PageNode* page, bool entering_side);
    static void on_transition_done(lv_anim_t* animation);

    /* --- transition ----------------------------------------------------- */
    TransitionTrack track_for(const PageNode* page) const;
    uint16_t duration_for(const PageNode* page) const;
    lv_anim_path_cb_t curve_for(const PageNode* page) const;

    /* --- drag gesture --------------------------------------------------- */
    void attach_drag(PageNode* page);
    static void on_drag(lv_event_t* event);
    static void on_drag_settled(void* page);
    static void on_drag_snap_done(lv_anim_t* animation);
    static void predict_release(int32_t* dx, int32_t* dy);
    void reveal_below(bool visible);

    PageBuilder* builder_ = nullptr;

    PageNode* pool_[kPoolCapacity] = {};
    uint8_t pool_count_ = 0;

    /* Oldest page first; history_[0] is the root. Overflow drops history_[1]
     * (the oldest intermediate page), releases it, and shifts down; the depth
     * is a hard ceiling, never a growth trigger. */
    PageNode* history_[kHistoryDepth] = {};
    uint8_t depth_ = 0;
    PageNode* root_page_ = nullptr;

    PageNode* active_ = nullptr;
    PageNode* previous_ = nullptr;

    bool switching_ = false;
    bool forward_ = true;
    uint32_t switch_started_ms_ = 0;
    uint32_t switch_timeout_ms_ = 0;

    TransitionSpec default_spec_{};
    lv_style_t* root_style_ = nullptr;

    SnapshotStore snapshots_{};
    Stats stats_{};
};

}  // namespace pagekit

#endif /* PAGEKIT_NAVIGATOR_H */
