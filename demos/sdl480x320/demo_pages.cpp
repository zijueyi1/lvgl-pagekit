/*
 * demo_pages.cpp - six pages, one class
 *
 * Responsibility: build the widget tree of each gallery page, wire its buttons to
 * the navigator, and report what the kernel did to it (build count, cache policy,
 * phase).
 * Does not: own navigation state or the window.
 * Called by: Navigator through the builder, then by LVGL events.
 * Context: LVGL thread.
 *
 * All six pages share one class on purpose. The point of the demo is the kernel's
 * behaviour, not six hand-written layouts, and one class makes the differences
 * between pages - transition, cache policy, payload - visible as table columns
 * instead of buried in six copies of the same code.
 */
#include "demo_pages.h"

#include <cstring>

#include "board_sim.h"
#include "lvgl.h"
#include "pagekit/page_node.h"
#include "pagekit/trace.h"

namespace demo {
namespace {

using pagekit::Navigator;
using pagekit::PageNode;
using pagekit::Snapshot;
using pagekit::Transition;

struct PageSpec {
    const char* type;
    const char* title;
    const char* caption;
    uint32_t accent;
    Transition transition;
    bool keep_alive;
    bool takes_payload;
    const char* next;
};

/* The gallery ring: home -> stats -> route -> sensor -> settings -> detail -> home. */
constexpr PageSpec kSpecs[] = {
    {"home", "Aurora", "page kernel demo shell", 0x4FB3FF, Transition::Fade, true, false, "stats"},
    {"stats", "Numbers", "values a page inherits on rebuild", 0x7BE495, Transition::SlideOverLeft, true,
     false, "route"},
    {"route", "Route", "the page that costs the most to build", 0xFFB454,
     Transition::SlideOverLeft, false, false, "sensor"},
    {"sensor", "Sensors", "parked while off screen", 0xC58BFF, Transition::SlideOverLeft, true, false,
     "settings"},
    {"settings", "Settings", "manual cache policy", 0x4FD8C8, Transition::SlideOverTop, true, false,
     "detail"},
    {"detail", "Detail", "arrived with a payload", 0xFF7B7B, Transition::SlideOverLeft, false, true,
     "home"},
};

constexpr int kSpecCount = static_cast<int>(sizeof(kSpecs) / sizeof(kSpecs[0]));

/* Every page lays out inside the panel partition from board_sim.h; no page carries
 * its own copy of a boundary, and the #error guards there make an overlap a build
 * failure rather than a screenshot. */

/* Payload shape the home page hands to detail. Deliberately small: the arena slot
 * is 4096 bytes and the demo should never come near it. */
struct DetailPayload {
    uint32_t sequence;
    uint32_t opened_at_ms;
};

const PageSpec* find_spec(const char* type)
{
    if (type == nullptr) {
        return nullptr;
    }
    for (const PageSpec& spec : kSpecs) {
        if (std::strcmp(spec.type, type) == 0) {
            return &spec;
        }
    }
    return nullptr;
}

class GalleryPage : public PageNode {
public:
    explicit GalleryPage(const PageSpec& spec) : spec_(spec) {}

    void on_configure() override
    {
        set_transition(spec_.transition, 0, lv_anim_path_ease_out);
        if (spec_.keep_alive) {
            set_keep_alive(true);
        } else {
            set_auto_cache(true);
        }
    }

    void on_build() override
    {
        ++builds_;
        built_at_ms_ = lv_tick_get();

        lv_obj_t* root = this->root();
        lv_obj_set_style_bg_color(root, lv_color_hex(PAGEKIT_CANVAS_COLOR), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(root, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_pad_all(root, 0, LV_PART_MAIN);
        lv_obj_set_style_border_width(root, 0, LV_PART_MAIN);
        lv_obj_set_style_radius(root, 0, LV_PART_MAIN);

        build_header(root);
        build_card(root);
        build_buttons(root);

        if (spec_.takes_payload) {
            show_payload(root);
        }
    }

    void on_show_end() override
    {
        /* The card was painted during on_build(), when the page was still loading.
         * Repainting it here is what makes 'phase=idle' visible in a screenshot
         * instead of the transient 'phase=loading'. */
        refresh_status();
        NAV_LOGD(pagekit::TraceModule::Lifecycle, "demo.show_end", "name=%s builds=%u", spec_.type,
                 static_cast<unsigned>(builds_));
    }

    void on_hide_end() override
    {
        NAV_LOGD(pagekit::TraceModule::Lifecycle, "demo.hide_end", "name=%s builds=%u", spec_.type,
                 static_cast<unsigned>(builds_));
    }

private:
    void build_header(lv_obj_t* root)
    {
        lv_obj_t* header = lv_obj_create(root);
        lv_obj_set_size(header, lv_pct(100), PAGEKIT_HEADER_HEIGHT);
        lv_obj_set_pos(header, 0, PAGEKIT_HEADER_TOP);
        lv_obj_set_style_bg_color(header, lv_color_hex(PAGEKIT_SURFACE_COLOR), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(header, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_border_width(header, 0, LV_PART_MAIN);
        lv_obj_set_style_radius(header, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_all(header, 0, LV_PART_MAIN);
        lv_obj_clear_flag(header, LV_OBJ_FLAG_SCROLLABLE);

        lv_obj_t* accent = lv_obj_create(header);
        lv_obj_set_size(accent, 6, lv_pct(100));
        lv_obj_set_pos(accent, 0, 0);
        lv_obj_set_style_bg_color(accent, lv_color_hex(spec_.accent), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(accent, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_border_width(accent, 0, LV_PART_MAIN);
        lv_obj_set_style_radius(accent, 0, LV_PART_MAIN);

        lv_obj_t* title = lv_label_create(header);
        lv_label_set_text(title, spec_.title);
        lv_obj_set_style_text_color(title, lv_color_hex(PAGEKIT_TEXT_COLOR), LV_PART_MAIN);
        lv_obj_set_style_text_font(title, &lv_font_montserrat_28, LV_PART_MAIN);
        lv_obj_set_pos(title, 24, 6);

        lv_obj_t* caption = lv_label_create(header);
        lv_label_set_text(caption, spec_.caption);
        lv_obj_set_style_text_color(caption, lv_color_hex(PAGEKIT_MUTED_COLOR), LV_PART_MAIN);
        lv_obj_set_pos(caption, 24, 38);

        lv_obj_t* badge = lv_label_create(header);
        lv_label_set_text_fmt(badge, "%s", spec_.type);
        lv_obj_set_style_text_color(badge, lv_color_hex(spec_.accent), LV_PART_MAIN);
        lv_obj_align(badge, LV_ALIGN_TOP_RIGHT, -20, 10);
    }

    void build_card(lv_obj_t* root)
    {
        lv_obj_t* card = lv_obj_create(root);
        lv_obj_set_size(card, PAGEKIT_CONTENT_WIDTH, PAGEKIT_CARD_HEIGHT);
        lv_obj_set_pos(card, PAGEKIT_MARGIN, PAGEKIT_CARD_TOP);
        lv_obj_set_style_bg_color(card, lv_color_hex(PAGEKIT_SURFACE_COLOR), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(card, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_radius(card, 12, LV_PART_MAIN);
        lv_obj_set_style_border_width(card, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_all(card, 16, LV_PART_MAIN);
        lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);

        /* Everything on this card is evidence, not decoration: how many times the
         * page was built says whether the cache worked, and the phase says where the
         * kernel thinks the page is right now. */
        status_label_ = lv_label_create(card);
        lv_label_set_text_fmt(
            status_label_, "builds=%u\ncache=%s keep_alive=%d\ntransition=%s\nbuilt_at=%u ms",
            static_cast<unsigned>(builds_), auto_cache() ? "auto" : "manual", keep_alive() ? 1 : 0,
            pagekit::transition_name(spec_.transition), static_cast<unsigned>(built_at_ms_));
        lv_obj_set_style_text_color(status_label_, lv_color_hex(PAGEKIT_TEXT_COLOR), LV_PART_MAIN);
        lv_obj_set_style_text_line_space(status_label_, 4, LV_PART_MAIN);
        lv_obj_set_pos(status_label_, 0, 0);

        /* Fixed width and wrap mode: an auto-width label anchored right grows
         * leftwards into the status column as soon as its text gets one word
         * longer, and "keep_alive=1and still parked" is exactly how that reads. */
        lv_obj_t* note = lv_label_create(card);
        lv_label_set_text(note, spec_.keep_alive ? "manual cache:\nstays parked"
                                                 : "auto cache:\nreleased on pop");
        lv_obj_set_width(note, 150);
        lv_label_set_long_mode(note, LV_LABEL_LONG_WRAP);
        lv_obj_set_style_text_color(note, lv_color_hex(PAGEKIT_MUTED_COLOR), LV_PART_MAIN);
        lv_obj_set_style_text_align(note, LV_TEXT_ALIGN_RIGHT, LV_PART_MAIN);
        lv_obj_align(note, LV_ALIGN_TOP_RIGHT, -8, 0);
    }

    void refresh_status()
    {
        if (status_label_ == nullptr) {
            return;
        }
        lv_label_set_text_fmt(
            status_label_, "builds=%u\ncache=%s keep_alive=%d\ntransition=%s\nbuilt_at=%u ms",
            static_cast<unsigned>(builds_), auto_cache() ? "auto" : "manual", keep_alive() ? 1 : 0,
            pagekit::transition_name(spec_.transition), static_cast<unsigned>(built_at_ms_));
    }

    void build_buttons(lv_obj_t* root)
    {
        constexpr int kTotalWidth = 3 * PAGEKIT_BUTTON_WIDTH + 2 * PAGEKIT_BUTTON_GAP;
        const int left = (PAGEKIT_PANEL_WIDTH - kTotalWidth) / 2;
        constexpr int kTop = PAGEKIT_BUTTON_TOP;

        make_button(root, "Back", left, kTop, on_back, this, false);
        make_button(root, "Next page", left + PAGEKIT_BUTTON_WIDTH + PAGEKIT_BUTTON_GAP, kTop, on_next,
                    this, true);
        make_button(root, "Home", left + 2 * (PAGEKIT_BUTTON_WIDTH + PAGEKIT_BUTTON_GAP), kTop, on_home,
                    this, false);

        lv_obj_t* hint = lv_label_create(root);
        lv_label_set_text(hint, "swipe right on the page to go back, or press a button");
        lv_obj_set_style_text_color(hint, lv_color_hex(PAGEKIT_MUTED_COLOR), LV_PART_MAIN);
        lv_obj_set_pos(hint, PAGEKIT_MARGIN, PAGEKIT_HINT_TOP);
    }

    void show_payload(lv_obj_t* root)
    {
        DetailPayload payload{};
        if (!take_snapshot(&payload, sizeof(payload))) {
            return;
        }
        lv_obj_t* label = lv_label_create(root);
        lv_label_set_text_fmt(label, "payload: sequence=%u opened_at=%u ms",
                              static_cast<unsigned>(payload.sequence),
                              static_cast<unsigned>(payload.opened_at_ms));
        lv_obj_set_style_text_color(label, lv_color_hex(spec_.accent), LV_PART_MAIN);
        lv_obj_set_pos(label, PAGEKIT_MARGIN, PAGEKIT_HINT_TOP - 4);
    }

    static lv_obj_t* make_button(lv_obj_t* parent, const char* text, int x, int y,
                                 lv_event_cb_t callback, PageNode* page, bool filled)
    {
        lv_obj_t* button = lv_btn_create(parent);
        lv_obj_set_size(button, PAGEKIT_BUTTON_WIDTH, PAGEKIT_BUTTON_HEIGHT);
        lv_obj_set_pos(button, x, y);
        lv_obj_set_style_radius(button, 10, LV_PART_MAIN);
        if (filled) {
            lv_obj_set_style_bg_color(button, lv_color_hex(PAGEKIT_ACCENT_COLOR), LV_PART_MAIN);
        } else {
            lv_obj_set_style_bg_color(button, lv_color_hex(PAGEKIT_SURFACE_COLOR), LV_PART_MAIN);
        }
        lv_obj_set_style_shadow_width(button, 0, LV_PART_MAIN);
        lv_obj_add_event_cb(button, callback, LV_EVENT_CLICKED, page);

        lv_obj_t* label = lv_label_create(button);
        lv_label_set_text(label, text);
        lv_obj_set_style_text_color(
            label, lv_color_hex(filled ? PAGEKIT_CANVAS_COLOR : PAGEKIT_TEXT_COLOR), LV_PART_MAIN);
        lv_obj_center(label);
        return button;
    }

    static void on_back(lv_event_t* event)
    {
        auto* page = static_cast<PageNode*>(lv_event_get_user_data(event));
        if (page == nullptr || page->owner() == nullptr) {
            return;
        }
        page->owner()->pop();
    }

    static void on_next(lv_event_t* event)
    {
        auto* page = static_cast<GalleryPage*>(lv_event_get_user_data(event));
        if (page == nullptr || page->owner() == nullptr) {
            return;
        }
        Navigator* navigator = page->owner();

        /* The payload belongs to whoever navigates *to* a page that expects one, so
         * the check is on the next page's spec and not on this page's. */
        const PageSpec* next = find_spec(page->spec_.next);
        if (next != nullptr && next->takes_payload) {
            DetailPayload payload{};
            payload.sequence = static_cast<uint32_t>(lv_tick_get());
            payload.opened_at_ms = static_cast<uint32_t>(lv_tick_get());
            Snapshot snapshot{&payload, sizeof(payload)};
            navigator->push(next->type, &snapshot);
            return;
        }

        navigator->push(page->spec_.next);
    }

    static void on_home(lv_event_t* event)
    {
        auto* page = static_cast<PageNode*>(lv_event_get_user_data(event));
        if (page == nullptr || page->owner() == nullptr) {
            return;
        }
        page->owner()->back_home();
    }

    const PageSpec& spec_;
    uint32_t builds_ = 0;
    uint32_t built_at_ms_ = 0;
    lv_obj_t* status_label_ = nullptr;
};

class GalleryBuilder : public pagekit::PageBuilder {
public:
    PageNode* create(const char* type_name) override
    {
        const PageSpec* spec = find_spec(type_name);
        if (spec == nullptr) {
            return nullptr;
        }
        return new GalleryPage(*spec);
    }
};

GalleryBuilder& gallery_builder()
{
    static GalleryBuilder builder;
    return builder;
}

}  // namespace

pagekit::PageBuilder& builder()
{
    return gallery_builder();
}

bool advance(pagekit::Navigator& navigator, const char* from)
{
    const PageSpec* spec = find_spec(from);
    if (spec == nullptr) {
        return navigator.push(kSpecs[0].type);
    }

    /* The payload belongs to whoever navigates *to* a page that expects one, so the
     * check is on the next page's spec and not on this page's. */
    const PageSpec* next = find_spec(spec->next);
    if (next != nullptr && next->takes_payload) {
        DetailPayload payload{};
        payload.sequence = static_cast<uint32_t>(lv_tick_get());
        payload.opened_at_ms = static_cast<uint32_t>(lv_tick_get());
        Snapshot snapshot{&payload, sizeof(payload)};
        return navigator.push(next->type, &snapshot);
    }

    return navigator.push(spec->next);
}

int page_count()
{
    return kSpecCount;
}

const char* const* page_names()
{
    static const char* names[kSpecCount] = {};
    for (int i = 0; i < kSpecCount; ++i) {
        names[i] = kSpecs[i].type;
    }
    return names;
}

int install_all(pagekit::Navigator& navigator)
{
    int installed = 0;
    for (const PageSpec& spec : kSpecs) {
        if (navigator.install(spec.type)) {
            ++installed;
        }
    }
    return installed;
}

}  // namespace demo
