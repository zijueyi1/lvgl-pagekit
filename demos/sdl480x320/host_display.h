/*
 * host_display.h - the SDL panel the kernel is demonstrated on
 *
 * Responsibility: own the window, the streaming texture, the pointer device and
 * the tick source; hand LVGL a display driver and an input driver.
 * Does not: know what a page is, style anything, or draw UI of its own.
 * Called by: demos/sdl480x320/main.cpp.
 * Context: main thread only; LVGL calls back into the flush and read callbacks
 * from lv_timer_handler() on that same thread.
 *
 * One instance per process: the LVGL callbacks are plain C function pointers with
 * no user-data slot for the display driver, so the panel keeps a file-scope
 * pointer to itself and refuses a second open().
 */
#ifndef PAGEKIT_DEMO_HOST_DISPLAY_H
#define PAGEKIT_DEMO_HOST_DISPLAY_H

#include <cstdint>

#include "lvgl.h"

namespace host {

/* Milliseconds since the panel opened. Free function because LVGL and the tracer
 * both want a plain function pointer, with no object to hand them. */
uint32_t uptime();

class Display {
public:
    Display() = default;
    ~Display();

    Display(const Display&) = delete;
    Display& operator=(const Display&) = delete;

    /* Create the window and register a display plus a pointer device.
     * Returns false with a message on the last line of stderr when SDL refuses -
     * typically a headless session without a video driver. */
    bool open(int width, int height, const char* title);

    void close();

    /* Poll SDL events. Returns false once the user asked to quit. */
    bool pump();

    /* Feed LVGL's tick from SDL's millisecond clock and run its timers. */
    void step();

    /* Sleep whatever is left of a `budget_ms` frame after step(). Keeps the frame
     * budget in one place so the demo's timing numbers stay comparable. */
    void pace(uint32_t budget_ms);

    /* Uptime in milliseconds, used for both LVGL ticks and trace timestamps. */
    uint32_t uptime_ms() const { return uptime(); }

    /* Drive the pointer from a script instead of the real mouse: press at
     * (x0,y0), travel to (x1,y1) over `steps` reads, release. This is the only
     * honest way to test the drag gesture headless - it goes through the same
     * read callback and produces the same per-frame vectors a hand would. */
    void script_drag(int x0, int y0, int x1, int y1, int steps);

    /* Write the last presented frame to `path` as BMP. Works with the dummy video
     * driver too, because the panel keeps its own shadow copy of every flushed
     * area rather than reading back from the renderer. */
    bool screenshot(const char* path) const;

    int width() const { return width_; }
    int height() const { return height_; }

private:
    static void on_flush(lv_disp_drv_t* driver, const lv_area_t* area, lv_color_t* pixels);
    static void on_pointer(lv_indev_drv_t* driver, lv_indev_data_t* data);

    void flush(lv_disp_drv_t* driver, const lv_area_t* area, lv_color_t* pixels);
    void read_pointer(lv_indev_drv_t* driver, lv_indev_data_t* data);
    void present();

    int width_ = 0;
    int height_ = 0;

    /* Opaque SDL handles; kept as void* so this header stays free of SDL types and
     * the kernel never sees SDL at all. */
    void* window_ = nullptr;
    void* renderer_ = nullptr;
    void* texture_ = nullptr;

    lv_color_t* frame_ = nullptr; /* LVGL draw buffer, one full panel          */
    lv_color_t* shadow_ = nullptr;/* last flushed pixels, for screenshots      */

    lv_disp_draw_buf_t draw_buf_{};
    lv_disp_drv_t disp_drv_{};
    lv_indev_drv_t indev_drv_{};

    uint32_t started_ms_ = 0;
    uint32_t last_step_ms_ = 0;
    uint32_t frame_started_ms_ = 0;

    bool script_active_ = false;
    int script_x0_ = 0;
    int script_y0_ = 0;
    int script_x1_ = 0;
    int script_y1_ = 0;
    int script_step_ = 0;
    int script_steps_ = 0;
    bool quit_ = false;
};

}  // namespace host

#endif /* PAGEKIT_DEMO_HOST_DISPLAY_H */
