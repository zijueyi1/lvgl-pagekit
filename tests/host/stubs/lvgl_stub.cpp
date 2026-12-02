/*
 * Host LVGL stub implementation for behavioral tests of the pagekit kernel.
 */
#include "lvgl_stub.h"

#include <algorithm>
#include <deque>
#include <memory>
#include <vector>

struct _lv_event_dsc_t {
    lv_event_cb_t cb = nullptr;
    lv_event_code_t filter = LV_EVENT_ALL;
    void* user_data = nullptr;
};

struct _lv_event_t {
    lv_event_code_t code = LV_EVENT_ALL;
    lv_obj_t* current_target = nullptr;
    void* user_data = nullptr;
};

struct _lv_obj_t {
    _lv_obj_t* parent = nullptr;
    std::vector<_lv_obj_t*> children;
    lv_coord_t x = 0;
    lv_coord_t y = 0;
    lv_coord_t w = 0;
    lv_coord_t h = 0;
    lv_opa_t bg_opa = LV_OPA_COVER;
    lv_obj_flag_t flags = LV_OBJ_FLAG_SCROLLABLE;
    void* user_data = nullptr;
    std::vector<lv_style_t*> styles;
    std::vector<_lv_event_dsc_t> event_dscs;
    bool deleted_async = false;
};

struct _lv_disp_t {
    lv_coord_t hor_res = 480;
    lv_coord_t ver_res = 320;
};

struct _lv_indev_t {
    lv_point_t vect{0, 0};
};

namespace {

struct AsyncEntry {
    lv_async_cb_t cb = nullptr;
    void* user_data = nullptr;
};

struct StubState {
    _lv_disp_t disp{};
    _lv_indev_t indev{};
    bool indev_active = true;
    uint32_t tick_ms = 0;
    bool fail_obj_create = false;
    bool fail_all_anims = false;
    size_t fail_next_anims = 0;
    size_t anim_del_count = 0;
    size_t async_delete_count = 0;

    std::vector<std::unique_ptr<_lv_obj_t>> owned_objs;
    _lv_obj_t* screen = nullptr;

    std::deque<lv_anim_t> active_anims;
    std::vector<pagekit_stub::StartedAnim> started_anims;
    std::deque<AsyncEntry> async_queue;
};

StubState& state()
{
    static StubState s;
    if (s.screen == nullptr) {
        s.owned_objs.push_back(std::make_unique<_lv_obj_t>());
        s.screen = s.owned_objs.back().get();
        s.screen->w = s.disp.hor_res;
        s.screen->h = s.disp.ver_res;
    }
    return s;
}

bool should_fail_anim(StubState& s)
{
    if (s.fail_all_anims) {
        return true;
    }
    if (s.fail_next_anims > 0) {
        --s.fail_next_anims;
        return true;
    }
    return false;
}

void finish_anim_entry(lv_anim_t copy)
{
    if (copy.exec_cb != nullptr) {
        copy.exec_cb(copy.var, copy.end_value);
        copy.current_value = copy.end_value;
    }
    if (copy.ready_cb != nullptr) {
        copy.ready_cb(&copy);
    }
}

}  // namespace

extern "C" {

lv_obj_t* lv_scr_act(void)
{
    return state().screen;
}

lv_obj_t* lv_obj_create(lv_obj_t* parent)
{
    StubState& s = state();
    if (s.fail_obj_create) {
        return nullptr;
    }
    auto obj = std::make_unique<_lv_obj_t>();
    _lv_obj_t* raw = obj.get();
    raw->parent = parent;
    if (parent != nullptr) {
        parent->children.push_back(raw);
    }
    s.owned_objs.push_back(std::move(obj));
    return raw;
}

void lv_obj_del_async(lv_obj_t* obj)
{
    if (obj == nullptr) {
        return;
    }
    StubState& s = state();
    if (!obj->deleted_async) {
        obj->deleted_async = true;
        ++s.async_delete_count;
    }
    if (obj->parent != nullptr) {
        auto& siblings = obj->parent->children;
        siblings.erase(std::remove(siblings.begin(), siblings.end(), obj), siblings.end());
    }
}

void lv_obj_set_size(lv_obj_t* obj, lv_coord_t w, lv_coord_t h)
{
    if (obj != nullptr) {
        obj->w = w;
        obj->h = h;
    }
}

void lv_obj_add_flag(lv_obj_t* obj, lv_obj_flag_t f)
{
    if (obj != nullptr) {
        obj->flags |= f;
    }
}

void lv_obj_clear_flag(lv_obj_t* obj, lv_obj_flag_t f)
{
    if (obj != nullptr) {
        obj->flags &= ~f;
    }
}

uint32_t lv_obj_get_child_cnt(const lv_obj_t* obj)
{
    return obj != nullptr ? static_cast<uint32_t>(obj->children.size()) : 0u;
}

lv_obj_t* lv_obj_get_child(const lv_obj_t* obj, int32_t id)
{
    if (obj == nullptr || id < 0 || static_cast<size_t>(id) >= obj->children.size()) {
        return nullptr;
    }
    return obj->children[static_cast<size_t>(id)];
}

void lv_obj_set_user_data(lv_obj_t* obj, void* user_data)
{
    if (obj != nullptr) {
        obj->user_data = user_data;
    }
}

void lv_obj_add_style(lv_obj_t* obj, lv_style_t* style, lv_style_selector_t /*selector*/)
{
    if (obj != nullptr && style != nullptr) {
        obj->styles.push_back(style);
    }
}

void lv_obj_move_foreground(lv_obj_t* obj)
{
    if (obj == nullptr || obj->parent == nullptr) {
        return;
    }
    auto& siblings = obj->parent->children;
    auto it = std::find(siblings.begin(), siblings.end(), obj);
    if (it != siblings.end()) {
        siblings.erase(it);
        siblings.push_back(obj);
    }
}

void lv_obj_set_x(lv_obj_t* obj, lv_coord_t x)
{
    if (obj != nullptr) {
        obj->x = x;
    }
}

lv_coord_t lv_obj_get_x(const lv_obj_t* obj)
{
    return obj != nullptr ? obj->x : 0;
}

void lv_obj_set_y(lv_obj_t* obj, lv_coord_t y)
{
    if (obj != nullptr) {
        obj->y = y;
    }
}

lv_coord_t lv_obj_get_y(const lv_obj_t* obj)
{
    return obj != nullptr ? obj->y : 0;
}

void lv_obj_set_style_bg_opa(lv_obj_t* obj, lv_opa_t value, lv_style_selector_t /*selector*/)
{
    if (obj != nullptr) {
        obj->bg_opa = value;
    }
}

lv_opa_t lv_obj_get_style_bg_opa(const lv_obj_t* obj, lv_style_selector_t /*selector*/)
{
    return obj != nullptr ? obj->bg_opa : 0;
}

lv_event_dsc_t* lv_obj_add_event_cb(lv_obj_t* obj, lv_event_cb_t event_cb,
                                    lv_event_code_t filter, void* user_data)
{
    if (obj == nullptr || event_cb == nullptr) {
        return nullptr;
    }
    obj->event_dscs.push_back(_lv_event_dsc_t{event_cb, filter, user_data});
    return &obj->event_dscs.back();
}

lv_event_code_t lv_event_get_code(lv_event_t* e)
{
    if (e == nullptr) {
        return static_cast<lv_event_code_t>(LV_EVENT_ALL);
    }
    return e->code;
}

lv_obj_t* lv_event_get_current_target(lv_event_t* e)
{
    return e != nullptr ? e->current_target : nullptr;
}

void* lv_event_get_user_data(lv_event_t* e)
{
    return e != nullptr ? e->user_data : nullptr;
}

lv_indev_t* lv_indev_get_act(void)
{
    StubState& s = state();
    return s.indev_active ? &s.indev : nullptr;
}

void lv_indev_get_vect(const lv_indev_t* indev, lv_point_t* point)
{
    if (point == nullptr) {
        return;
    }
    if (indev == nullptr) {
        point->x = 0;
        point->y = 0;
        return;
    }
    *point = indev->vect;
}

lv_coord_t lv_disp_get_hor_res(lv_disp_t* disp)
{
    return disp != nullptr ? disp->hor_res : state().disp.hor_res;
}

lv_coord_t lv_disp_get_ver_res(lv_disp_t* disp)
{
    return disp != nullptr ? disp->ver_res : state().disp.ver_res;
}

void lv_anim_init(lv_anim_t* a)
{
    if (a == nullptr) {
        return;
    }
    *a = lv_anim_t{};
    a->path_cb = lv_anim_path_linear;
    a->time = 500;
}

lv_anim_t* lv_anim_start(const lv_anim_t* a)
{
    if (a == nullptr) {
        return nullptr;
    }
    StubState& s = state();
    const bool fail = should_fail_anim(s);
    s.started_anims.push_back(pagekit_stub::StartedAnim{*a, fail});
    if (fail) {
        return nullptr;
    }
    s.active_anims.push_back(*a);
    return &s.active_anims.back();
}

bool lv_anim_del(void* var, lv_anim_exec_xcb_t exec_cb)
{
    StubState& s = state();
    bool removed = false;
    for (auto it = s.active_anims.begin(); it != s.active_anims.end();) {
        const bool match_var = (it->var == var);
        const bool match_cb = (exec_cb == nullptr || it->exec_cb == exec_cb);
        if (match_var && match_cb) {
            it = s.active_anims.erase(it);
            removed = true;
            ++s.anim_del_count;
        } else {
            ++it;
        }
    }
    return removed;
}

int32_t lv_anim_path_ease_out(const lv_anim_t* a)
{
    return a != nullptr ? a->end_value : 0;
}

int32_t lv_anim_path_linear(const lv_anim_t* a)
{
    return a != nullptr ? a->end_value : 0;
}

lv_res_t lv_async_call(lv_async_cb_t async_xcb, void* user_data)
{
    if (async_xcb == nullptr) {
        return LV_RES_INV;
    }
    state().async_queue.push_back(AsyncEntry{async_xcb, user_data});
    return LV_RES_OK;
}

uint32_t lv_tick_get(void)
{
    return state().tick_ms;
}

uint32_t lv_tick_elaps(uint32_t prev_tick)
{
    return state().tick_ms - prev_tick;
}

}  // extern "C"

namespace pagekit_stub {

void reset()
{
    StubState& s = state();
    s.disp = _lv_disp_t{480, 320};
    s.indev = _lv_indev_t{{0, 0}};
    s.indev_active = true;
    s.tick_ms = 0;
    s.fail_obj_create = false;
    s.fail_all_anims = false;
    s.fail_next_anims = 0;
    s.anim_del_count = 0;
    s.async_delete_count = 0;
    s.active_anims.clear();
    s.started_anims.clear();
    s.async_queue.clear();
    s.owned_objs.clear();
    s.screen = nullptr;
    (void)lv_scr_act();
}

void set_panel_size(lv_coord_t w, lv_coord_t h)
{
    StubState& s = state();
    s.disp.hor_res = w;
    s.disp.ver_res = h;
    if (s.screen != nullptr) {
        s.screen->w = w;
        s.screen->h = h;
    }
}

void set_tick_ms(uint32_t now_ms)
{
    state().tick_ms = now_ms;
}

void advance_tick_ms(uint32_t delta_ms)
{
    state().tick_ms += delta_ms;
}

void set_fail_obj_create(bool fail)
{
    state().fail_obj_create = fail;
}

void set_fail_anim_start(bool fail_all)
{
    state().fail_all_anims = fail_all;
}

void set_fail_next_anim_starts(size_t count)
{
    state().fail_next_anims = count;
}

size_t active_anim_count()
{
    return state().active_anims.size();
}

const lv_anim_t* active_anim_at(size_t index)
{
    StubState& s = state();
    return index < s.active_anims.size() ? &s.active_anims[index] : nullptr;
}

const std::vector<StartedAnim>& started_anims()
{
    return state().started_anims;
}

void clear_started_anims()
{
    state().started_anims.clear();
}

bool complete_next_anim()
{
    StubState& s = state();
    if (s.active_anims.empty()) {
        return false;
    }
    lv_anim_t copy = s.active_anims.front();
    s.active_anims.pop_front();
    finish_anim_entry(copy);
    return true;
}

bool complete_anim_for(void* var)
{
    StubState& s = state();
    for (auto it = s.active_anims.begin(); it != s.active_anims.end(); ++it) {
        if (it->var == var) {
            lv_anim_t copy = *it;
            s.active_anims.erase(it);
            finish_anim_entry(copy);
            return true;
        }
    }
    return false;
}

size_t complete_all_anims()
{
    size_t completed = 0;
    while (complete_next_anim()) {
        ++completed;
    }
    return completed;
}

size_t anim_del_count()
{
    return state().anim_del_count;
}

bool obj_has_flag(const lv_obj_t* obj, lv_obj_flag_t flag)
{
    return obj != nullptr && (obj->flags & flag) == flag;
}

lv_coord_t obj_width(const lv_obj_t* obj)
{
    return obj != nullptr ? obj->w : 0;
}

lv_coord_t obj_height(const lv_obj_t* obj)
{
    return obj != nullptr ? obj->h : 0;
}

void* obj_user_data(const lv_obj_t* obj)
{
    return obj != nullptr ? obj->user_data : nullptr;
}

size_t obj_style_count(const lv_obj_t* obj)
{
    return obj != nullptr ? obj->styles.size() : 0;
}

bool obj_was_deleted_async(const lv_obj_t* obj)
{
    return obj != nullptr && obj->deleted_async;
}

size_t async_delete_count()
{
    return state().async_delete_count;
}

int screen_z_index(const lv_obj_t* obj)
{
    StubState& s = state();
    if (s.screen == nullptr || obj == nullptr) {
        return -1;
    }
    for (size_t i = 0; i < s.screen->children.size(); ++i) {
        if (s.screen->children[i] == obj) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

void set_indev_active(bool active)
{
    state().indev_active = active;
}

void set_indev_vect(lv_coord_t dx, lv_coord_t dy)
{
    state().indev.vect = lv_point_t{dx, dy};
}

bool dispatch_event(lv_obj_t* obj, lv_event_code_t code)
{
    if (obj == nullptr) {
        return false;
    }
    bool dispatched = false;
    const auto handlers = obj->event_dscs;
    for (const auto& dsc : handlers) {
        if (dsc.cb != nullptr && (dsc.filter == LV_EVENT_ALL || dsc.filter == code)) {
            _lv_event_t ev{code, obj, dsc.user_data};
            dsc.cb(&ev);
            dispatched = true;
        }
    }
    return dispatched;
}

size_t flush_async_calls()
{
    StubState& s = state();
    size_t ran = 0;
    while (!s.async_queue.empty()) {
        AsyncEntry entry = s.async_queue.front();
        s.async_queue.pop_front();
        if (entry.cb != nullptr) {
            entry.cb(entry.user_data);
        }
        ++ran;
    }
    return ran;
}

}  // namespace pagekit_stub
