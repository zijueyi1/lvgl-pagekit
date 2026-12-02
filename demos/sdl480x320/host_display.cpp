/*
 * host_display.cpp - SDL2 display and pointer for the demo
 *
 * Responsibility: window, texture, flush, pointer input, tick, screenshot.
 * Does not: theme, layout, or navigate.
 * Called by: main.cpp.
 * Context: main thread. The flush callback runs inside lv_timer_handler(); it is
 * the only place that touches the renderer.
 *
 * Flush strategy: one full-panel draw buffer, one streaming texture, present on
 * every flush. There is no double buffering here on purpose - a 480x320 panel at
 * 32 bpp is 600 KiB, and spending a second buffer to save half a frame of tearing
 * on a desktop window is not the trade this demo needs. The board build makes the
 * opposite trade (DMA, two buffers) for the same reason.
 */
#include "host_display.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#define SDL_MAIN_HANDLED
#include <SDL2/SDL.h>

#include "pagekit/trace.h"

namespace host {
namespace {

Display* g_panel = nullptr;
uint32_t g_started_ms = 0;
/* Last uptime before the panel closed. SDL_GetTicks is not meaningful after
 * SDL_Quit, and the navigator's destructor still logs. */
uint32_t g_last_uptime = 0;

void set_error(const char* where)
{
    std::fprintf(stderr, "host_display: %s failed: %s\n", where, SDL_GetError());
}

}  // namespace

Display::~Display()
{
    close();
}

bool Display::open(int width, int height, const char* title)
{
    if (g_panel != nullptr && g_panel != this) {
        std::fprintf(stderr, "host_display: one panel per process\n");
        return false;
    }

    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        set_error("SDL_Init");
        return false;
    }

    width_ = width;
    height_ = height;

    SDL_Window* window = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                          width, height, SDL_WINDOW_SHOWN);
    if (window == nullptr) {
        set_error("SDL_CreateWindow");
        SDL_Quit();
        return false;
    }
    window_ = window;

    /* Accelerated first; a headless or remote session has to fall back. Vsync is
     * off so the frame pacing is the loop's own 8 ms, which makes the demo's
     * measured frame timings comparable across machines. */
    SDL_Renderer* renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED);
    if (renderer == nullptr) {
        renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
    }
    if (renderer == nullptr) {
        set_error("SDL_CreateRenderer");
        SDL_DestroyWindow(window);
        SDL_Quit();
        return false;
    }
    renderer_ = renderer;
    SDL_SetRenderDrawColor(renderer, 0x1B, 0x1E, 0x24, 0xFF);
    SDL_RenderClear(renderer);

    SDL_Texture* texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
                                             SDL_TEXTUREACCESS_STREAMING, width, height);
    if (texture == nullptr) {
        set_error("SDL_CreateTexture");
        return false;
    }
    texture_ = texture;

    frame_ = static_cast<lv_color_t*>(std::calloc(static_cast<size_t>(width) * height,
                                                  sizeof(lv_color_t)));
    shadow_ = static_cast<lv_color_t*>(std::calloc(static_cast<size_t>(width) * height,
                                                   sizeof(lv_color_t)));
    if (frame_ == nullptr || shadow_ == nullptr) {
        std::fprintf(stderr, "host_display: out of memory for the panel buffers\n");
        return false;
    }

    lv_disp_draw_buf_init(&draw_buf_, frame_, nullptr, static_cast<uint32_t>(width) * height);

    lv_disp_drv_init(&disp_drv_);
    disp_drv_.draw_buf = &draw_buf_;
    disp_drv_.flush_cb = &Display::on_flush;
    disp_drv_.hor_res = static_cast<lv_coord_t>(width);
    disp_drv_.ver_res = static_cast<lv_coord_t>(height);
    lv_disp_drv_register(&disp_drv_);

    lv_indev_drv_init(&indev_drv_);
    indev_drv_.type = LV_INDEV_TYPE_POINTER;
    indev_drv_.read_cb = &Display::on_pointer;
    lv_indev_drv_register(&indev_drv_);

    g_panel = this;
    started_ms_ = SDL_GetTicks();
    g_started_ms = started_ms_;
    last_step_ms_ = started_ms_;

    NAV_LOGI(pagekit::TraceModule::Bus, "panel", "w=%d h=%d driver=%s", width, height,
             SDL_GetCurrentVideoDriver());
    return true;
}

void Display::close()
{
    if (frame_ != nullptr) {
        std::free(frame_);
        frame_ = nullptr;
    }
    if (shadow_ != nullptr) {
        std::free(shadow_);
        shadow_ = nullptr;
    }
    if (texture_ != nullptr) {
        SDL_DestroyTexture(static_cast<SDL_Texture*>(texture_));
        texture_ = nullptr;
    }
    if (renderer_ != nullptr) {
        SDL_DestroyRenderer(static_cast<SDL_Renderer*>(renderer_));
        renderer_ = nullptr;
    }
    if (window_ != nullptr) {
        SDL_DestroyWindow(static_cast<SDL_Window*>(window_));
        window_ = nullptr;
    }
    if (g_panel == this) {
        g_panel = nullptr;
        SDL_Quit();
    }
}

void Display::on_flush(lv_disp_drv_t* driver, const lv_area_t* area, lv_color_t* pixels)
{
    (void)driver;
    if (g_panel != nullptr) {
        g_panel->flush(driver, area, pixels);
    }
}

void Display::flush(lv_disp_drv_t* driver, const lv_area_t* area, lv_color_t* pixels)
{
    const int32_t w = area->x2 - area->x1 + 1;
    const int32_t h = area->y2 - area->y1 + 1;

    /* Shadow copy first: it is what a screenshot reads, and it has to be complete
     * even when the video driver is a dummy that renders nothing. */
    for (int32_t row = 0; row < h; ++row) {
        const int32_t y = area->y1 + row;
        if (y < 0 || y >= height_) {
            continue;
        }
        const int32_t x = area->x1 < 0 ? 0 : area->x1;
        const int32_t count = (area->x1 + w) > width_ ? width_ - x : w;
        std::memcpy(&shadow_[static_cast<size_t>(y) * width_ + x],
                    &pixels[static_cast<size_t>(row) * w + (x - area->x1)],
                    static_cast<size_t>(count) * sizeof(lv_color_t));
    }

    SDL_Rect rect{static_cast<int>(area->x1), static_cast<int>(area->y1),
                  static_cast<int>(w), static_cast<int>(h)};
    SDL_UpdateTexture(static_cast<SDL_Texture*>(texture_), &rect, pixels,
                      static_cast<int>(w * static_cast<int32_t>(sizeof(lv_color_t))));
    present();

    lv_disp_flush_ready(driver);
}

void Display::present()
{
    SDL_Renderer* renderer = static_cast<SDL_Renderer*>(renderer_);
    if (renderer == nullptr) {
        return;
    }
    SDL_RenderClear(renderer);
    SDL_RenderCopy(renderer, static_cast<SDL_Texture*>(texture_), nullptr, nullptr);
    SDL_RenderPresent(renderer);
}

void Display::on_pointer(lv_indev_drv_t* driver, lv_indev_data_t* data)
{
    if (g_panel != nullptr) {
        g_panel->read_pointer(driver, data);
    }
}

void Display::script_drag(int x0, int y0, int x1, int y1, int steps)
{
    script_x0_ = x0;
    script_y0_ = y0;
    script_x1_ = x1;
    script_y1_ = y1;
    script_steps_ = steps > 0 ? steps : 1;
    script_step_ = 0;
    script_active_ = true;
}

void Display::read_pointer(lv_indev_drv_t* driver, lv_indev_data_t* data)
{
    (void)driver;

    if (script_active_) {
        /* One read = one frame. The first read presses, the next `steps` reads
         * travel, the read after that releases and the script ends. */
        int x = script_x0_;
        int y = script_y0_;
        lv_indev_state_t state = LV_INDEV_STATE_PRESSED;

        if (script_step_ > script_steps_) {
            x = script_x1_;
            y = script_y1_;
            state = LV_INDEV_STATE_RELEASED;
            script_active_ = false;
        } else if (script_step_ > 0) {
            const int t = script_step_;
            x = script_x0_ + (script_x1_ - script_x0_) * t / script_steps_;
            y = script_y0_ + (script_y1_ - script_y0_) * t / script_steps_;
        }

        ++script_step_;

        data->point.x = static_cast<lv_coord_t>(x);
        data->point.y = static_cast<lv_coord_t>(y);
        data->state = state;
        return;
    }

    int x = 0;
    int y = 0;
    const Uint32 mask = SDL_GetMouseState(&x, &y);

    if (x < 0) {
        x = 0;
    }
    if (y < 0) {
        y = 0;
    }
    if (x >= width_) {
        x = width_ - 1;
    }
    if (y >= height_) {
        y = height_ - 1;
    }

    data->point.x = static_cast<lv_coord_t>(x);
    data->point.y = static_cast<lv_coord_t>(y);
    data->state = (mask & SDL_BUTTON(SDL_BUTTON_LEFT)) != 0 ? LV_INDEV_STATE_PRESSED
                                                           : LV_INDEV_STATE_RELEASED;
}

bool Display::pump()
{
    SDL_Event event;
    while (SDL_PollEvent(&event) != 0) {
        if (event.type == SDL_QUIT) {
            quit_ = true;
        } else if (event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_ESCAPE) {
            quit_ = true;
        }
    }
    return !quit_;
}

void Display::step()
{
    frame_started_ms_ = SDL_GetTicks();
    const uint32_t now = frame_started_ms_;
    const uint32_t delta = now - last_step_ms_;
    last_step_ms_ = now;

    if (delta > 0) {
        lv_tick_inc(delta);
    }
    lv_timer_handler();
}

void Display::pace(uint32_t budget_ms)
{
    const uint32_t elapsed = SDL_GetTicks() - frame_started_ms_;
    if (elapsed < budget_ms) {
        SDL_Delay(budget_ms - elapsed);
    }
}

uint32_t uptime()
{
    if (g_panel == nullptr) {
        return g_last_uptime;
    }
    g_last_uptime = SDL_GetTicks() - g_started_ms;
    return g_last_uptime;
}

bool Display::screenshot(const char* path) const
{
    if (path == nullptr || shadow_ == nullptr) {
        return false;
    }

    SDL_Surface* surface = SDL_CreateRGBSurfaceFrom(
        const_cast<lv_color_t*>(shadow_), width_, height_, 32, width_ * 4, 0x00FF0000, 0x0000FF00,
        0x000000FF, 0xFF000000);
    if (surface == nullptr) {
        set_error("SDL_CreateRGBSurfaceFrom");
        return false;
    }

    const bool ok = SDL_SaveBMP(surface, path) == 0;
    if (!ok) {
        set_error("SDL_SaveBMP");
    }
    SDL_FreeSurface(surface);
    return ok;
}

}  // namespace host
