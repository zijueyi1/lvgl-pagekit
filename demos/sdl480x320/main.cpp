/*
 * main.cpp - the 480x320 host demo shell
 *
 * Responsibility: parse the command line, bring up LVGL on the SDL panel, install
 * the gallery, paint the shell overlay (version, active page, phase, last trace
 * lines) and run the frame loop.
 * Does not: own pages (demo_pages.cpp) or touch the renderer (host_display.cpp).
 * Called by: the executable entry point.
 * Context: main thread.
 *
 * The overlay is the demo's evidence layer. A video of a page sliding is easy to
 * fake; a page sliding while a label reports 'page=route depth=3 phase=hiding'
 * from the kernel's own state is a claim a reader can check against the trace
 * dump in the same terminal.
 */
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "lvgl.h"

#include "board_sim.h"
#include "demo_pages.h"
#include "host_display.h"
#include "pagekit/navigator.h"
#include "pagekit/trace.h"
#include "pagekit/version.h"

namespace {

constexpr int kTraceLines = 2;
constexpr std::size_t kTraceLineBytes = 120;
constexpr uint16_t kAutoAdvanceMs = 1400;
constexpr uint16_t kOverlayRefreshMs = 120;

struct Options {
    int width = PAGEKIT_PANEL_WIDTH;
    int height = PAGEKIT_PANEL_HEIGHT;
    int run_ms = 0;   /* 0 = until the window closes */
    const char* shot = nullptr;
    const char* start = "home";
    int trace_level = 3; /* info */
    uint32_t trace_mask = pagekit::kTraceModuleAll;
    bool auto_advance = false;
    bool walkthrough = false;
    bool console = true;
};

void usage()
{
    std::printf(
        "pagekit-sdl - LVGL page kernel on an SDL panel\n"
        "  --start NAME    root page to open (default home)\n"
        "  --auto          advance the gallery every %u ms\n"
        "  --walkthrough   push two pages, then run a scripted back-swipe\n"
        "  --run-ms N      stop after N milliseconds (0 = forever)\n"
        "  --shot PATH     write the last frame to PATH as BMP, then exit\n"
        "  --trace N       trace level 0..5 (default 3)\n"
        "  --mask HEX      module mask, e.g. 0x1F (default all)\n"
        "  --size WxH      panel geometry (default %dx%d)\n"
        "  --quiet         keep the trace off the console\n",
        static_cast<unsigned>(kAutoAdvanceMs), PAGEKIT_PANEL_WIDTH, PAGEKIT_PANEL_HEIGHT);
}

bool parse(int argc, char** argv, Options* options)
{
    for (int i = 1; i < argc; ++i) {
        const char* arg = argv[i];
        const bool has_value = i + 1 < argc;

        if (std::strcmp(arg, "--help") == 0 || std::strcmp(arg, "-h") == 0) {
            usage();
            return false;
        }
        if (std::strcmp(arg, "--start") == 0 && has_value) {
            options->start = argv[++i];
        } else if (std::strcmp(arg, "--auto") == 0) {
            options->auto_advance = true;
        } else if (std::strcmp(arg, "--walkthrough") == 0) {
            options->walkthrough = true;
        } else if (std::strcmp(arg, "--quiet") == 0) {
            options->console = false;
        } else if (std::strcmp(arg, "--run-ms") == 0 && has_value) {
            options->run_ms = std::atoi(argv[++i]);
        } else if (std::strcmp(arg, "--shot") == 0 && has_value) {
            options->shot = argv[++i];
        } else if (std::strcmp(arg, "--trace") == 0 && has_value) {
            options->trace_level = std::atoi(argv[++i]);
        } else if (std::strcmp(arg, "--mask") == 0 && has_value) {
            options->trace_mask = static_cast<uint32_t>(std::strtoul(argv[++i], nullptr, 0));
        } else if (std::strcmp(arg, "--size") == 0 && has_value) {
            int w = 0;
            int h = 0;
            if (std::sscanf(argv[++i], "%dx%d", &w, &h) == 2 && w > 0 && h > 0) {
                options->width = w;
                options->height = h;
            }
        } else {
            std::fprintf(stderr, "unknown option: %s\n", arg);
            usage();
            return false;
        }
    }
    return true;
}

class Shell {
public:
    void install_pages()
    {
        demo::install_all(navigator_);
    }

    /* Two strips in the top layer: a status bar along the top edge and a ticker
     * along the bottom. Pages are laid out between them (kChromeTop/kChromeBottom
     * in demo_pages.cpp), so nothing overlaps whatever the page draws. */
    void build_overlay()
    {
        lv_obj_t* top = lv_layer_top();
        lv_obj_clear_flag(top, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_style_pad_all(top, 0, LV_PART_MAIN);

        /* Both strips are pinned to their panel partition, and the ticker is
         * clamped so a smaller --size cannot push it off the bottom. */
        const int ticker_y =
            std::min<int>(PAGEKIT_TICKER_TOP, panel_height_ - PAGEKIT_TICKER_HEIGHT);

        strip(top, PAGEKIT_STATUS_TOP, PAGEKIT_STATUS_HEIGHT, 0);
        strip(top, ticker_y, PAGEKIT_TICKER_HEIGHT, 1);

        version_ = lv_label_create(top);
        lv_obj_set_style_text_color(version_, lv_color_hex(PAGEKIT_MUTED_COLOR), LV_PART_MAIN);
        lv_obj_set_pos(version_, 8, 4);

        /* Fixed widths, ellipsis on overflow. An auto-width label grows with its
         * text: the status line grows leftwards under the version string, and a long
         * trace line grows past the panel edge. Neither is visible in a screenshot
         * until the day the text gets one word longer. */
        status_ = lv_label_create(top);
        lv_obj_set_style_text_color(status_, lv_color_hex(PAGEKIT_ACCENT_COLOR), LV_PART_MAIN);
        lv_obj_set_width(status_, PAGEKIT_STATUS_TEXT_WIDTH);
        lv_label_set_long_mode(status_, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_align(status_, LV_TEXT_ALIGN_RIGHT, LV_PART_MAIN);
        lv_obj_align(status_, LV_ALIGN_TOP_RIGHT, -8, 4);

        trace_ = lv_label_create(top);
        lv_obj_set_style_text_color(trace_, lv_color_hex(PAGEKIT_MUTED_COLOR), LV_PART_MAIN);
        lv_obj_set_style_text_line_space(trace_, 0, LV_PART_MAIN);
        lv_obj_set_width(trace_, PAGEKIT_TICKER_TEXT_WIDTH);
        lv_obj_set_height(trace_, PAGEKIT_TICKER_HEIGHT - 6);
        lv_label_set_long_mode(trace_, LV_LABEL_LONG_CLIP);
        lv_obj_set_pos(trace_, 8, ticker_y + 3);


        lv_label_set_text_fmt(version_, "pagekit %s", pagekit::version());

        lv_timer_create(&Shell::on_refresh, kOverlayRefreshMs, this);
        refresh();
    }

    void set_panel_height(int height) { panel_height_ = height; }

    /* Trace sink. Runs inside the emitting call, on the LVGL thread, so it only
     * copies into a ring; the label is refreshed from a timer. */
    static void on_trace(const char* line, void* user)
    {
        auto* shell = static_cast<Shell*>(user);
        if (shell == nullptr || line == nullptr) {
            return;
        }
        if (shell->console_) {
            std::fputs(line, stdout);
            std::fputc('\n', stdout);
        }
        std::strncpy(shell->lines_[shell->write_], line, kTraceLineBytes - 1);
        shell->lines_[shell->write_][kTraceLineBytes - 1] = '\0';
        shell->write_ = static_cast<uint8_t>((shell->write_ + 1) % kTraceLines);
    }

    void set_console(bool on) { console_ = on; }

    bool open_root(const char* name)
    {
        if (!navigator_.push(name)) {
            std::fprintf(stderr, "cannot open root page '%s'\n", name);
            return false;
        }
        return true;
    }

    /* Auto mode walks the ring; the point is that a plain `--auto` run shows page
     * switching without a hand on the mouse. The last page walks home instead of
     * pushing, which exercises back_home() in the same run. */
    void advance()
    {
        const char* active = navigator_.active_name();
        if (std::strcmp(active, "detail") == 0) {
            navigator_.back_home();
            return;
        }
        demo::advance(navigator_, active);
    }

    pagekit::Navigator& navigator() { return navigator_; }

private:
    static void on_refresh(lv_timer_t* timer)
    {
        auto* shell = static_cast<Shell*>(timer->user_data);
        if (shell != nullptr) {
            shell->refresh();
        }
    }

    void refresh()
    {
        const auto& stats = navigator_.stats();
        /* Counters live in the status strip, not at the bottom: the bottom zone holds
         * exactly one widget (the two-line ticker), which is what stops a trace line
         * and a readout from being laid out on the same pixels. */
        /* Abbreviated on purpose: this strip shares 480 px with the version string
         * on the left, and the longest page name still has to fit. `routes=3/0`
         * reads as accepted/refused. */
        lv_label_set_text_fmt(status_, "page=%s d=%u %s routes=%u/%u",
                              navigator_.active_name(),
                              static_cast<unsigned>(navigator_.depth()),
                              navigator_.active() != nullptr
                                  ? pagekit::phase_name(navigator_.active()->phase())
                                  : "none",
                              static_cast<unsigned>(stats.switches),
                              static_cast<unsigned>(stats.refused));

        /* Two lines of history, newest last, so a state change can be seen together
         * with what caused it. Timestamps are dropped: they are in the console dump
         * and the ticker only has the panel width. */
        static constexpr std::size_t kStampWidth = 14;
        char joined[2 * kTraceLineBytes + 4];
        joined[0] = '\0';
        for (int i = 0; i < kTraceLines; ++i) {
            const int index = (write_ + i) % kTraceLines;
            if (lines_[index][0] == '\0') {
                continue;
            }
            const char* line = lines_[index];
            if (std::strlen(line) > kStampWidth && line[0] == '[') {
                line += kStampWidth;
            }
            std::strncat(joined, line, sizeof(joined) - std::strlen(joined) - 2);
            std::strncat(joined, "\n", sizeof(joined) - std::strlen(joined) - 1);
        }
        const std::size_t length = std::strlen(joined);
        if (length > 0 && joined[length - 1] == '\n') {
            joined[length - 1] = '\0';
        }
        lv_label_set_text(trace_, joined[0] != '\0' ? joined : "(trace idle)");

    }

    static void strip(lv_obj_t* parent, int y, int height, int id)
    {
        lv_obj_t* bar = lv_obj_create(parent);
        lv_obj_set_size(bar, lv_pct(100), height);
        lv_obj_set_pos(bar, 0, y);
        lv_obj_set_style_bg_color(bar, lv_color_hex(PAGEKIT_SURFACE_COLOR), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_border_width(bar, 0, LV_PART_MAIN);
        lv_obj_set_style_radius(bar, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_all(bar, 0, LV_PART_MAIN);
        lv_obj_clear_flag(bar, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_user_data(bar, reinterpret_cast<void*>(static_cast<intptr_t>(id)));
    }

    pagekit::Navigator navigator_{&demo::builder()};
    lv_obj_t* version_ = nullptr;
    lv_obj_t* status_ = nullptr;
    lv_obj_t* trace_ = nullptr;
    int panel_height_ = PAGEKIT_PANEL_HEIGHT;

    char lines_[kTraceLines][kTraceLineBytes] = {};
    uint8_t write_ = 0;
    bool console_ = true;
};

/* Screenshot with a derived name: <base>.1.bmp, <base>.2.bmp ... Used by the
 * walkthrough so one run yields the before/mid/after frames of a back-swipe. */
void shoot(host::Display& panel, const char* base, int index)
{
    if (base == nullptr) {
        return;
    }
    char path[512];
    std::snprintf(path, sizeof(path), "%s.%d.bmp", base, index);
    const bool ok = panel.screenshot(path);
    std::printf("screenshot %s: %s\n", path, ok ? "ok" : "failed");
}

void apply_shell_theme()
{
    lv_obj_t* screen = lv_scr_act();
    lv_obj_set_style_bg_color(screen, lv_color_hex(PAGEKIT_CANVAS_COLOR), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_clear_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
}

}  // namespace

int main(int argc, char** argv)
{
    Options options;
    if (!parse(argc, argv, &options)) {
        return 1;
    }

    pagekit::trace_set_level(static_cast<pagekit::TraceLevel>(options.trace_level));
    pagekit::trace_set_mask(options.trace_mask);

    lv_init();
    pagekit::trace_attach_clock(&host::uptime);

    host::Display panel;
    if (!panel.open(options.width, options.height, "pagekit - page navigation kernel")) {
        return 1;
    }

    apply_shell_theme();

    /* Static: the navigator owns a 4 x 4 KiB snapshot arena and the page pool, and
     * the demo never tears it down before exit. */
    static Shell shell;
    shell.set_console(options.console);
    shell.set_panel_height(options.height);

    shell.install_pages();
    shell.build_overlay();
    pagekit::trace_set_sink(&Shell::on_trace, &shell);

    NAV_LOGI(pagekit::TraceModule::Bus, "boot", "version=%s panel=%dx%d pages=%d",
             pagekit::version(), options.width, options.height, demo::page_count());

    if (!shell.open_root(options.start)) {
        panel.close();
        return 1;
    }

    const uint32_t start_ms = panel.uptime_ms();
    uint32_t last_advance = start_ms;

    /* Walkthrough: depth 1 -> 2 -> 3, then a scripted back-swipe that has to end in
     * a pop. Every step waits for the kernel to be idle first, so the run says
     * something about the router's re-entry gate rather than about luck. */
    int stage = 0;
    uint32_t drag_finished_ms = 0;
    bool mid_shot_taken = false;

    while (panel.pump()) {
        panel.step();

        if (options.walkthrough) {
            const uint32_t now = panel.uptime_ms() - start_ms;
            const bool idle = !shell.navigator().switching();

            switch (stage) {
            case 0:
                if (idle && now >= 250) {
                    shell.navigator().push("stats");
                    stage = 1;
                }
                break;
            case 1:
                if (idle && now >= 450) {
                    shell.navigator().push("route");
                    stage = 2;
                }
                break;
            case 2:
                if (idle && now >= 650) {
                    shoot(panel, options.shot, 1);
                    panel.script_drag(180, 160, 430, 160, 26);
                    stage = 3;
                }
                break;
            case 3: {
                pagekit::PageNode* active = shell.navigator().active();
                if (!mid_shot_taken && active != nullptr && active->root() != nullptr &&
                    lv_obj_get_x(active->root()) > 110) {
                    shoot(panel, options.shot, 2);
                    mid_shot_taken = true;
                }
                if (idle && shell.navigator().depth() < 3) {
                    drag_finished_ms = panel.uptime_ms();
                    stage = 4;
                }
                break;
            }
            case 4:
                if (panel.uptime_ms() - drag_finished_ms >= 300) {
                    shoot(panel, options.shot, 3);
                    stage = 5;
                }
                break;
            default:
                break;
            }

            if (stage >= 5) {
                break;
            }
        }

        if (options.auto_advance) {
            const uint32_t now = panel.uptime_ms();
            if (now - last_advance >= kAutoAdvanceMs) {
                last_advance = now;
                if (!shell.navigator().switching()) {
                    shell.advance();
                }
            }
        }

        if (options.run_ms > 0 &&
            panel.uptime_ms() - start_ms >= static_cast<uint32_t>(options.run_ms)) {
            break;
        }
        panel.pace(PAGEKIT_SIM_FRAME_MS);
    }

    if (options.shot != nullptr && !options.walkthrough) {
        const bool ok = panel.screenshot(options.shot);
        std::printf("screenshot %s: %s\n", options.shot, ok ? "ok" : "failed");
    }

    const auto& stats = shell.navigator().stats();
    NAV_LOGI(pagekit::TraceModule::Bus, "shutdown",
             "uptime_ms=%u routes=%u refused=%u steps=%u drops=%u budget=%u",
             static_cast<unsigned>(panel.uptime_ms()), static_cast<unsigned>(stats.switches),
             static_cast<unsigned>(stats.refused), static_cast<unsigned>(stats.phase_steps),
             static_cast<unsigned>(stats.snapshot_drops), static_cast<unsigned>(stats.budget_hits));

    panel.close();
    return 0;
}
