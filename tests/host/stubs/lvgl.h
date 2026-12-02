/*
 * Minimal LVGL 8.x stub header for host behavioral testing of pagekit.
 *
 * Declares only the LVGL types, constants, and functions referenced by
 * include/pagekit/ and src/ so the real production kernel sources
 * compile directly on the host without pulling in the full LVGL library.
 */
#ifndef PAGEKIT_HOST_STUB_LVGL_H
#define PAGEKIT_HOST_STUB_LVGL_H

#include <cstdint>

#ifdef __cplusplus
extern "C" {
#endif

typedef int16_t lv_coord_t;
typedef uint8_t lv_opa_t;
typedef uint8_t lv_res_t;
typedef uint32_t lv_part_t;
typedef uint32_t lv_style_selector_t;

enum {
    LV_OPA_TRANSP = 0,
    LV_OPA_COVER = 255,
};

enum {
    LV_RES_INV = 0,
    LV_RES_OK = 1,
};

enum {
    LV_PART_MAIN = 0,
};

typedef uint32_t lv_obj_flag_t;
enum {
    LV_OBJ_FLAG_HIDDEN = (1U << 0),
    LV_OBJ_FLAG_SCROLLABLE = (1U << 4),
    LV_OBJ_FLAG_EVENT_BUBBLE = (1U << 11),
};

typedef uint32_t lv_event_code_t;
enum {
    LV_EVENT_ALL = 0,
    LV_EVENT_PRESSED = 1,
    LV_EVENT_PRESSING = 2,
    LV_EVENT_RELEASED = 3,
};

typedef struct {
    lv_coord_t x;
    lv_coord_t y;
} lv_point_t;

typedef struct _lv_obj_t lv_obj_t;
typedef struct _lv_disp_t lv_disp_t;
typedef struct _lv_indev_t lv_indev_t;
typedef struct _lv_style_t {
    int id;
} lv_style_t;
typedef struct _lv_event_t lv_event_t;
typedef struct _lv_event_dsc_t lv_event_dsc_t;
struct _lv_anim_t;

typedef int32_t (*lv_anim_path_cb_t)(const struct _lv_anim_t*);
typedef void (*lv_anim_exec_xcb_t)(void*, int32_t);
typedef void (*lv_anim_ready_cb_t)(struct _lv_anim_t*);
typedef void (*lv_async_cb_t)(void*);
typedef void (*lv_event_cb_t)(lv_event_t*);

typedef struct _lv_anim_t {
    void* var;
    lv_anim_exec_xcb_t exec_cb;
    lv_anim_path_cb_t path_cb;
    lv_anim_ready_cb_t ready_cb;
    void* user_data;
    int32_t start_value;
    int32_t current_value;
    int32_t end_value;
    uint32_t time;
} lv_anim_t;

static inline lv_coord_t lv_pct(lv_coord_t x)
{
    return static_cast<lv_coord_t>(10000 + x);
}

lv_obj_t* lv_scr_act(void);
lv_obj_t* lv_obj_create(lv_obj_t* parent);
void lv_obj_del_async(lv_obj_t* obj);
void lv_obj_set_size(lv_obj_t* obj, lv_coord_t w, lv_coord_t h);
void lv_obj_add_flag(lv_obj_t* obj, lv_obj_flag_t f);
void lv_obj_clear_flag(lv_obj_t* obj, lv_obj_flag_t f);
uint32_t lv_obj_get_child_cnt(const lv_obj_t* obj);
lv_obj_t* lv_obj_get_child(const lv_obj_t* obj, int32_t id);
void lv_obj_set_user_data(lv_obj_t* obj, void* user_data);
void lv_obj_add_style(lv_obj_t* obj, lv_style_t* style, lv_style_selector_t selector);
void lv_obj_move_foreground(lv_obj_t* obj);
void lv_obj_set_x(lv_obj_t* obj, lv_coord_t x);
lv_coord_t lv_obj_get_x(const lv_obj_t* obj);
void lv_obj_set_y(lv_obj_t* obj, lv_coord_t y);
lv_coord_t lv_obj_get_y(const lv_obj_t* obj);
void lv_obj_set_style_bg_opa(lv_obj_t* obj, lv_opa_t value, lv_style_selector_t selector);
lv_opa_t lv_obj_get_style_bg_opa(const lv_obj_t* obj, lv_style_selector_t selector);
lv_event_dsc_t* lv_obj_add_event_cb(lv_obj_t* obj, lv_event_cb_t event_cb,
                                    lv_event_code_t filter, void* user_data);

lv_event_code_t lv_event_get_code(lv_event_t* e);
lv_obj_t* lv_event_get_current_target(lv_event_t* e);
void* lv_event_get_user_data(lv_event_t* e);

lv_indev_t* lv_indev_get_act(void);
void lv_indev_get_vect(const lv_indev_t* indev, lv_point_t* point);

lv_coord_t lv_disp_get_hor_res(lv_disp_t* disp);
lv_coord_t lv_disp_get_ver_res(lv_disp_t* disp);

void lv_anim_init(lv_anim_t* a);
static inline void lv_anim_set_var(lv_anim_t* a, void* var) { a->var = var; }
static inline void lv_anim_set_user_data(lv_anim_t* a, void* user_data) { a->user_data = user_data; }
static inline void lv_anim_set_exec_cb(lv_anim_t* a, lv_anim_exec_xcb_t exec_cb)
{
    a->exec_cb = exec_cb;
}
static inline void lv_anim_set_values(lv_anim_t* a, int32_t start, int32_t end)
{
    a->start_value = start;
    a->current_value = start;
    a->end_value = end;
}
static inline void lv_anim_set_time(lv_anim_t* a, uint32_t duration) { a->time = duration; }
static inline void lv_anim_set_path_cb(lv_anim_t* a, lv_anim_path_cb_t path_cb)
{
    a->path_cb = path_cb;
}
static inline void lv_anim_set_ready_cb(lv_anim_t* a, lv_anim_ready_cb_t ready_cb)
{
    a->ready_cb = ready_cb;
}
static inline void* lv_anim_get_user_data(lv_anim_t* a) { return a->user_data; }

lv_anim_t* lv_anim_start(const lv_anim_t* a);
bool lv_anim_del(void* var, lv_anim_exec_xcb_t exec_cb);
int32_t lv_anim_path_ease_out(const lv_anim_t* a);
int32_t lv_anim_path_linear(const lv_anim_t* a);

lv_res_t lv_async_call(lv_async_cb_t async_xcb, void* user_data);

uint32_t lv_tick_get(void);
uint32_t lv_tick_elaps(uint32_t prev_tick);

#ifdef __cplusplus
}
#endif

#endif /* PAGEKIT_HOST_STUB_LVGL_H */
