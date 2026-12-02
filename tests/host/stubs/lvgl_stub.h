/*
 * Test-harness controls for the LVGL host stub.
 */
#ifndef PAGEKIT_HOST_STUB_CONTROL_H
#define PAGEKIT_HOST_STUB_CONTROL_H

#include <cstddef>
#include <cstdint>
#include <vector>

#include "lvgl.h"

namespace pagekit_stub {

struct StartedAnim {
    lv_anim_t anim{};
    bool failed = false;
};

void reset();

void set_panel_size(lv_coord_t w, lv_coord_t h);
void set_tick_ms(uint32_t now_ms);
void advance_tick_ms(uint32_t delta_ms);

void set_fail_obj_create(bool fail);
void set_fail_anim_start(bool fail_all);
void set_fail_next_anim_starts(size_t count);

size_t active_anim_count();
const lv_anim_t* active_anim_at(size_t index);
const std::vector<StartedAnim>& started_anims();
void clear_started_anims();

/* Complete one active animation (optionally matching var), running exec_cb at
 * end_value and then ready_cb. Returns false if no matching animation exists. */
bool complete_next_anim();
bool complete_anim_for(void* var);
size_t complete_all_anims();
size_t anim_del_count();

/* Object introspection helpers */
bool obj_has_flag(const lv_obj_t* obj, lv_obj_flag_t flag);
lv_coord_t obj_width(const lv_obj_t* obj);
lv_coord_t obj_height(const lv_obj_t* obj);
void* obj_user_data(const lv_obj_t* obj);
size_t obj_style_count(const lv_obj_t* obj);
bool obj_was_deleted_async(const lv_obj_t* obj);
size_t async_delete_count();
int screen_z_index(const lv_obj_t* obj);

/* Input & event injection */
void set_indev_active(bool active);
void set_indev_vect(lv_coord_t dx, lv_coord_t dy);
bool dispatch_event(lv_obj_t* obj, lv_event_code_t code);
size_t flush_async_calls();

}  // namespace pagekit_stub

#endif /* PAGEKIT_HOST_STUB_CONTROL_H */
