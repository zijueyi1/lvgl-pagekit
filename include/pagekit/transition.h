/*
 * pagekit/transition.h - what a page change looks like
 *
 * Responsibility: name the transitions, own their geometry and their default
 * durations, and resolve a name into the two animatable tracks a switch needs.
 * Does not: run animations or know which page is moving - Navigator does that.
 * Called by: Navigator, the gesture layer, and pages that override their own
 * transition.
 * Context: read-only tables plus one resolver; safe from any context that is
 * already on the LVGL thread.
 *
 * Geometry is expressed in units of the panel, not in pixels: `+1` means "one
 * panel width to the right" (or one height down, or opaque, depending on the
 * axis). That is what lets one table serve a 480x320 simulator and a 320x240
 * panel without a second copy of the numbers.
 */
#ifndef PAGEKIT_TRANSITION_H
#define PAGEKIT_TRANSITION_H

#include <cstdint>

#include "lvgl.h"

namespace pagekit {

/* Axis a transition animates along. The first three move the root object; the
 * fourth drives background opacity, which is why a fade needs no drag gesture. */
enum class TransitionAxis : uint8_t {
    None = 0,
    Horizontal,
    Vertical,
    Opacity,
};

/* Transition names. `Global` and `None` are sentinels: the first means "whatever
 * the navigator was configured with", the second means "no animation at all". */
enum class Transition : uint8_t {
    Global = 0,
    SlideOverLeft,
    SlideOverRight,
    SlideOverTop,
    SlideOverBottom,
    PushLeft,
    PushRight,
    PushTop,
    PushBottom,
    Fade,
    None,
};

inline constexpr uint8_t kTransitionCount = 11;

/* How a page asks for a transition. A zero duration means "use the default for
 * this transition kind", so a page that only cares about direction writes one
 * line. */
struct TransitionSpec {
    Transition kind = Transition::Global;
    uint16_t duration_ms = 0;
    lv_anim_path_cb_t curve = nullptr;
};

/* LVGL's setter/exec signatures, named so the kernel does not repeat the
 * function-pointer spelling in three headers. */
using AnimSetter = void (*)(void* target, int32_t value);
using AnimGetter = int32_t (*)(void* target);

/* One animated property span: from `start` to `end`, in panel units. */
struct Span {
    int32_t start = 0;
    int32_t end = 0;
};

/* Everything needed to animate one switch. `forward_in`/`forward_out` are the
 * entering and leaving page under a push; `backward_*` are the same pair under a
 * pop. A slide-over reuses the leaving page's position, which is why its
 * forward_out span is zero-length. */
struct TransitionTrack {
    AnimSetter setter = nullptr;
    AnimGetter getter = nullptr;
    TransitionAxis axis = TransitionAxis::None;
    Span forward_in{};
    Span forward_out{};
    Span backward_in{};
    Span backward_out{};
};

/* Row of the geometry table. Values are panel units, as above. */
struct TransitionRow {
    Transition kind;
    TransitionAxis axis;
    int32_t forward_in_from, forward_in_to;
    int32_t forward_out_from, forward_out_to;
    int32_t backward_in_from, backward_in_to;
    int32_t backward_out_from, backward_out_to;
};

/* Row of the duration table. Kept separate from the geometry so retuning the feel
 * of the UI is a one-number edit per transition. */
struct TransitionStyle {
    Transition kind;
    uint16_t duration_ms;
};

/* Resolve `kind` into a ready-to-drive track for a panel of the given size.
 * `Global` and out-of-range values fall back to `fallback`. Returns false only
 * for a truly unknown value, which cannot happen through the public API. */
bool resolve_transition(Transition kind, int32_t panel_w, int32_t panel_h,
                        TransitionTrack* out);

/* Default duration for a transition kind. */
uint16_t transition_default_ms(Transition kind);

/* Human-readable name, for logs and for the demo overlay. */
const char* transition_name(Transition kind);

/* Screen-space position of a root object along the track's axis, or its
 * background opacity for a fade. Used to seed the animation from wherever the
 * user's finger left the page. */
int32_t transition_read(const TransitionTrack& track, lv_obj_t* root);

/* Write a value back through the track. Exposed because the gesture layer drives
 * the page directly while a drag is in progress. */
void transition_write(const TransitionTrack& track, lv_obj_t* root, int32_t value);

}  // namespace pagekit

#endif /* PAGEKIT_TRANSITION_H */
