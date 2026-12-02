/*
 * nav_transition.cpp - transition geometry as data
 *
 * Responsibility: turn a transition name into an animatable track and a
 * duration, and read/write a root object's position along that track.
 * Does not: start or cancel animations, and does not know which page is moving.
 * Called by: Navigator (per switch) and the gesture layer (per drag frame).
 * Context: LVGL thread; the tables are constexpr, the resolver is pure.
 *
 * Geometry is in panel units: one unit is a panel width on the horizontal axis,
 * a panel height on the vertical axis, and full opacity on the opacity axis. That
 * is why adding a transition is a table row and not a new switch arm - the old
 * shape (one case per transition, ~15 lines each, 10 cases) is exactly the kind
 * of code that gets copied between projects verbatim.
 */
#include "pagekit/transition.h"

#include <cstring>

#include "pagekit/nav_conf.h"
#include "pagekit/navigator.h"

namespace pagekit {
namespace {

/* kind, axis, forward_in{from,to}, forward_out{from,to}, backward_in{from,to},
 * backward_out{from,to} - all in panel units. */
constexpr TransitionRow kGeometry[] = {
    /* A slide-over leaves the page underneath where it is: its forward_out span is
     * zero-length, which is what makes the parallax read as depth. */
    {Transition::SlideOverLeft, TransitionAxis::Horizontal, 1, 0, 0, 0, 0, 0, 0, 1},
    {Transition::SlideOverRight, TransitionAxis::Horizontal, -1, 0, 0, 0, 0, 0, 0, -1},
    {Transition::SlideOverTop, TransitionAxis::Vertical, 1, 0, 0, 0, 0, 0, 0, 1},
    {Transition::SlideOverBottom, TransitionAxis::Vertical, -1, 0, 0, 0, 0, 0, 0, -1},
    /* A push moves both pages: the outgoing one travels one panel in the opposite
     * direction, so the pair reads as a single strip. */
    {Transition::PushLeft, TransitionAxis::Horizontal, 1, 0, 0, -1, -1, 0, 0, 1},
    {Transition::PushRight, TransitionAxis::Horizontal, -1, 0, 0, 1, 1, 0, 0, -1},
    {Transition::PushTop, TransitionAxis::Vertical, 1, 0, 0, -1, -1, 0, 0, 1},
    {Transition::PushBottom, TransitionAxis::Vertical, -1, 0, 0, 1, 1, 0, 0, -1},
    /* Fade: from transparent to opaque on enter, the reverse on exit. */
    {Transition::Fade, TransitionAxis::Opacity, 0, 1, 1, 1, 1, 1, 1, 0},
    {Transition::None, TransitionAxis::None, 0, 0, 0, 0, 0, 0, 0, 0},
};

constexpr TransitionStyle kStyles[] = {
    {Transition::Global, kDefaultTransitionMs},
    {Transition::SlideOverLeft, 180},
    {Transition::SlideOverRight, 180},
    {Transition::SlideOverTop, 180},
    {Transition::SlideOverBottom, 180},
    {Transition::PushLeft, 220},
    {Transition::PushRight, 220},
    {Transition::PushTop, 220},
    {Transition::PushBottom, 220},
    {Transition::Fade, 160},
    {Transition::None, 0},
};

int32_t extent_for(TransitionAxis axis, int32_t panel_w, int32_t panel_h)
{
    switch (axis) {
    case TransitionAxis::Horizontal:
        return panel_w;
    case TransitionAxis::Vertical:
        return panel_h;
    case TransitionAxis::Opacity:
        return LV_OPA_COVER;
    case TransitionAxis::None:
    default:
        return 0;
    }
}

void set_x(void* target, int32_t value)
{
    lv_obj_set_x(static_cast<lv_obj_t*>(target), static_cast<lv_coord_t>(value));
}

int32_t get_x(void* target)
{
    return static_cast<int32_t>(lv_obj_get_x(static_cast<lv_obj_t*>(target)));
}

void set_y(void* target, int32_t value)
{
    lv_obj_set_y(static_cast<lv_obj_t*>(target), static_cast<lv_coord_t>(value));
}

int32_t get_y(void* target)
{
    return static_cast<int32_t>(lv_obj_get_y(static_cast<lv_obj_t*>(target)));
}

void set_opa(void* target, int32_t value)
{
    lv_obj_set_style_bg_opa(static_cast<lv_obj_t*>(target),
                            static_cast<lv_opa_t>(value), LV_PART_MAIN);
}

int32_t get_opa(void* target)
{
    return static_cast<int32_t>(
        lv_obj_get_style_bg_opa(static_cast<lv_obj_t*>(target), LV_PART_MAIN));
}

const TransitionRow* find_row(Transition kind)
{
    for (const TransitionRow& row : kGeometry) {
        if (row.kind == kind) {
            return &row;
        }
    }
    return nullptr;
}

AnimSetter setter_for(TransitionAxis axis)
{
    switch (axis) {
    case TransitionAxis::Horizontal:
        return set_x;
    case TransitionAxis::Vertical:
        return set_y;
    case TransitionAxis::Opacity:
        return set_opa;
    case TransitionAxis::None:
    default:
        return nullptr;
    }
}

AnimGetter getter_for(TransitionAxis axis)
{
    switch (axis) {
    case TransitionAxis::Horizontal:
        return get_x;
    case TransitionAxis::Vertical:
        return get_y;
    case TransitionAxis::Opacity:
        return get_opa;
    case TransitionAxis::None:
    default:
        return nullptr;
    }
}

Span scale(int32_t from, int32_t to, int32_t extent)
{
    Span span;
    span.start = from * extent;
    span.end = to * extent;
    return span;
}

}  // namespace

bool resolve_transition(Transition kind, int32_t panel_w, int32_t panel_h,
                        TransitionTrack* out)
{
    if (out == nullptr) {
        return false;
    }

    /* Global is not geometry: it means "whatever the navigator was configured
     * with", and that has already been substituted before we get here. Treat an
     * unknown value as a hard cut rather than a half-initialised track. */
    const TransitionRow* row = find_row(kind);
    if (row == nullptr) {
        row = find_row(Transition::None);
    }
    if (row == nullptr) {
        std::memset(out, 0, sizeof(*out));
        return false;
    }

    const int32_t extent = extent_for(row->axis, panel_w, panel_h);
    out->axis = row->axis;
    out->setter = setter_for(row->axis);
    out->getter = getter_for(row->axis);
    out->forward_in = scale(row->forward_in_from, row->forward_in_to, extent);
    out->forward_out = scale(row->forward_out_from, row->forward_out_to, extent);
    out->backward_in = scale(row->backward_in_from, row->backward_in_to, extent);
    out->backward_out = scale(row->backward_out_from, row->backward_out_to, extent);
    return true;
}

uint16_t transition_default_ms(Transition kind)
{
    for (const TransitionStyle& style : kStyles) {
        if (style.kind == kind) {
            return style.duration_ms;
        }
    }
    return kDefaultTransitionMs;
}

const char* transition_name(Transition kind)
{
    switch (kind) {
    case Transition::Global:
        return "global";
    case Transition::SlideOverLeft:
        return "slide_over_left";
    case Transition::SlideOverRight:
        return "slide_over_right";
    case Transition::SlideOverTop:
        return "slide_over_top";
    case Transition::SlideOverBottom:
        return "slide_over_bottom";
    case Transition::PushLeft:
        return "push_left";
    case Transition::PushRight:
        return "push_right";
    case Transition::PushTop:
        return "push_top";
    case Transition::PushBottom:
        return "push_bottom";
    case Transition::Fade:
        return "fade";
    case Transition::None:
        return "none";
    }
    return "unknown";
}

int32_t transition_read(const TransitionTrack& track, lv_obj_t* root)
{
    if (track.getter == nullptr || root == nullptr) {
        return 0;
    }
    return track.getter(root);
}

void transition_write(const TransitionTrack& track, lv_obj_t* root, int32_t value)
{
    if (track.setter == nullptr || root == nullptr) {
        return;
    }
    track.setter(root, value);
}

TransitionTrack Navigator::track_for(const PageNode* page) const
{
    Transition kind = default_spec_.kind;
    if (page != nullptr && page->transition().kind != Transition::Global) {
        kind = page->transition().kind;
    }
    if (kind == Transition::Global) {
        kind = Transition::SlideOverLeft;
    }

    TransitionTrack track;
    resolve_transition(kind,
                       static_cast<int32_t>(lv_disp_get_hor_res(nullptr)),
                       static_cast<int32_t>(lv_disp_get_ver_res(nullptr)),
                       &track);
    return track;
}

uint16_t Navigator::duration_for(const PageNode* page) const
{
    TransitionSpec spec = default_spec_;
    if (page != nullptr) {
        if (page->transition().kind != Transition::Global) {
            spec.kind = page->transition().kind;
            spec.duration_ms = page->transition().duration_ms;
        } else if (page->transition().duration_ms != 0) {
            spec.duration_ms = page->transition().duration_ms;
        }
    }

    uint32_t span = spec.duration_ms != 0 ? spec.duration_ms : transition_default_ms(spec.kind);
    if (span > kMaxTransitionMs) {
        span = kMaxTransitionMs;
    }
    return static_cast<uint16_t>(span);
}

lv_anim_path_cb_t Navigator::curve_for(const PageNode* page) const
{
    if (page != nullptr && page->transition().curve != nullptr) {
        return page->transition().curve;
    }
    return default_spec_.curve != nullptr ? default_spec_.curve : lv_anim_path_ease_out;
}

}  // namespace pagekit
