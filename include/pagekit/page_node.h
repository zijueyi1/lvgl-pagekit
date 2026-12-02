/*
 * pagekit/page_node.h - one screen, and the six-phase life it moves through
 *
 * Responsibility: carry a page's identity, its root object, its cache policy and
 * its phase; expose the hooks a product overrides.
 * Does not: decide when a phase changes (Navigator::advance owns that), create
 * root objects, or animate anything.
 * Called by: product page classes (subclass), Navigator and its lifecycle,
 * registry and gesture units.
 * Context: LVGL thread only. Hooks may touch widget APIs; nothing here allocates
 * except what a hook does.
 *
 * The phase model is deliberately not the seven-to-eight state walk common to
 * iOS-style ports (idle / load / will-appear / did-appear / active /
 * will-disappear / did-disappear / unload). "About to appear" and "appeared" are
 * not separate states here: they are two instants inside one `Visible` phase,
 * distinguished by `entering()`. The reason is that the only thing that ever
 * differs between the two is whether the transition animation is still running,
 * and that is already a fact the kernel tracks - a state machine that duplicates
 * it needs a rule to keep both copies in sync, and that rule is the source of
 * every "page appeared twice" bug I have seen in this kind of code.
 *
 *    Dormant --enter--> Loading --built--> Visible --settled--> Idle
 *       ^                                  |   ^                 |
 *       |                                  |   +---- hide -------+
 *       |                                  +--> Hiding --cache--> Dormant
 *       |                                            |
 *       +-------- Released <-----(no cache)----------+
 */
#ifndef PAGEKIT_PAGE_NODE_H
#define PAGEKIT_PAGE_NODE_H

#include <cstddef>
#include <cstdint>

#include "lvgl.h"

#include "pagekit/nav_conf.h"
#include "pagekit/snapshot.h"
#include "pagekit/transition.h"

namespace pagekit {

class Navigator;

/* The six phases. Numeric values are stable because they appear in trace
 * output; do not renumber without bumping the trace format version. */
enum class PagePhase : uint8_t {
    Dormant = 0,  /* not on screen; widget tree may be kept warm by the cache */
    Loading = 1,  /* root object being built or re-shown                    */
    Visible = 2,  /* on screen, enter animation may still be running        */
    Idle = 3,     /* on screen, settled, taking input                       */
    Hiding = 4,   /* on screen for the last frames of the exit animation    */
    Released = 5, /* widget tree being destroyed                             */
};

inline constexpr uint8_t kPagePhaseCount = 6;

/* Phase name for logs. Never null. */
const char* phase_name(PagePhase phase);

class PageNode {
public:
    virtual ~PageNode();

    PageNode(const PageNode&) = delete;
    PageNode& operator=(const PageNode&) = delete;

    /* --- identity ------------------------------------------------------- */
    lv_obj_t* root() const { return root_; }
    const char* name() const { return name_; }
    uint16_t id() const { return id_; }
    PagePhase phase() const { return phase_; }
    /* The navigator this page belongs to. Null only between detach and delete. */
    Navigator* owner() const { return owner_; }
    bool entering() const { return entering_; }
    bool leaving() const { return leaving_; }
    bool keep_alive() const { return keep_alive_; }
    /* Whether the kernel or the page owns the cache decision. A page that never
     * calls set_keep_alive() is on automatic caching and will be kept alive; this
     * accessor is what lets a demo or a diagnostic panel say which it is. */
    bool auto_cache() const { return auto_cache_; }
    void* user() const { return user_; }
    void set_user(void* value) { user_ = value; }

    /* --- policy, call these from on_configure() ------------------------- */
    /* Keep the widget tree alive after the page leaves the screen. Costs RAM;
     * buys back a full rebuild per revisit (measured 11 ms for the demo shell). */
    void set_keep_alive(bool on);

    /* Turn automatic cache management off. A page that does this owns its
     * keep_alive() value; otherwise the kernel decides, and a page that is
     * popped with automatic caching gets released instead of parked. */
    void set_auto_cache(bool on);

    /* Ask for a specific transition into this page. Duration 0 means "use the
     * default for this kind". */
    void set_transition(Transition kind,
                        uint16_t duration_ms = 0,
                        lv_anim_path_cb_t curve = lv_anim_path_ease_out);

    const TransitionSpec& transition() const { return spec_; }

    /* Take the payload the caller passed to push()/replace(). Copies `bytes`
     * into `dst`, releases the arena slot and returns true. Returns false - and
     * logs - when there is no payload or the size does not match exactly, so a
     * page cannot silently read half a struct. */
    bool take_snapshot(void* dst, std::size_t bytes);

    /* --- lifecycle hooks ------------------------------------------------ */
    /* Configure policy and transition. Called once, at install time. */
    virtual void on_configure() {}

    /* Build the widget tree under root(). Called every time the page is shown
     * after being released, and not at all when it was parked in the cache. */
    virtual void on_build() {}

    /* Build finished, root() is populated and attached to the active screen. */
    virtual void on_built() {}

    /* First frame of the enter transition. */
    virtual void on_show_begin() {}

    /* Enter transition finished; the page takes input from here. */
    virtual void on_show_end() {}

    /* First frame of the exit transition. */
    virtual void on_hide_begin() {}

    /* Exit transition finished; the page is flagged hidden. */
    virtual void on_hide_end() {}

    /* About to destroy the widget tree. */
    virtual void on_teardown() {}

    /* Tree destroyed, root() is null again. */
    virtual void on_teardown_end() {}

protected:
    PageNode() = default;

private:
    friend class Navigator;

    lv_obj_t* root_ = nullptr;
    Navigator* owner_ = nullptr;
    const char* name_ = nullptr;
    uint8_t id_ = 0;
    void* user_ = nullptr;

    PagePhase phase_ = PagePhase::Dormant;
    bool keep_alive_ = false;
    bool auto_cache_ = true;
    bool entering_ = false;
    bool leaving_ = false;
    bool animating_ = false; /* a transition animation is in flight on root_ */

    Snapshot incoming_{};   /* staged by the router, consumed by take_snapshot */
    TransitionSpec spec_{};
};

}  // namespace pagekit

#endif /* PAGEKIT_PAGE_NODE_H */
