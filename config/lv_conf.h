/*
 * pagekit - LVGL configuration
 *
 * Only the knobs this kernel actually depends on are pinned here; everything
 * else falls back to the LVGL defaults in lv_conf_internal.h, which keeps the
 * file readable and makes an upstream LVGL bump a no-op unless a pinned knob
 * changes meaning.
 *
 * The config lives outside third_party/lvgl on purpose: the same LVGL archive is
 * linked by the SDL demo and by the board build, so the only difference between
 * the two is a -DPAGEKIT_BOARD_* switch and this file's size budget.
 */
#ifndef LV_CONF_H
#define LV_CONF_H

/* ---- colour ---- */
/* 32-bit XRGB matches the SDL streaming texture one-to-one, so the host flush
 * callback can memcpy whole scanlines instead of converting them. */
#define LV_COLOR_DEPTH 32
#define LV_COLOR_16_SWAP 0

/* ---- memory ---- */
#define LV_MEM_CUSTOM 0
#define LV_MEM_SIZE (96U * 1024U)
#define LV_MEM_ADR 0
#define LV_MEM_BUF_MAX_NUM 16

/* ---- display / input timing ---- */
#define LV_DPI_DEF 130
#define LV_DISP_DEF_REFR_PERIOD 16
#define LV_INDEV_DEF_READ_PERIOD 16

/* ---- features ---- */
#define LV_USE_LOG 0
#define LV_USE_ASSERT_NULL 1
#define LV_USE_ASSERT_MALLOC 1
#define LV_USE_PERF_MONITOR 0
#define LV_USE_MEM_MONITOR 0
#define LV_USE_REFR_DEBUG 0
#define LV_DRAW_COMPLEX 1
#define LV_SHADOW_CACHE_SIZE 0
#define LV_IMG_CACHE_DEF_SIZE 0

/* ---- fonts ---- */
#define LV_FONT_MONTSERRAT_14 1
#define LV_FONT_MONTSERRAT_20 1
#define LV_FONT_MONTSERRAT_28 1
#define LV_FONT_DEFAULT &lv_font_montserrat_14

/* ---- layout ---- */
#define LV_USE_FLEX 1
#define LV_USE_GRID 1

/* ---- widgets used by the demo shell ---- */
#define LV_USE_LABEL 1
#define LV_USE_BTN 1
#define LV_USE_BAR 1
#define LV_USE_SLIDER 1
#define LV_USE_LINE 1
#define LV_USE_TABLE 1
#define LV_USE_CHART 0
#define LV_USE_TEXTAREA 1
#define LV_USE_ROLLER 1
#define LV_USE_ANIMIMG 1
#define LV_USE_BTNMATRIX 1
#define LV_USE_OBJ_PROPERTY 0

/* ---- themes ---- */
#define LV_USE_THEME_DEFAULT 1
#define LV_THEME_DEFAULT_DARK 1
#define LV_THEME_DEFAULT_GROW 1
#define LV_THEME_DEFAULT_TRANSITION_TIME 80

#endif /* LV_CONF_H */
