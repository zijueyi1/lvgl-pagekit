/*
 * board_at32f435.h - board variant: AT32F435 + 2.4" SPI panel
 *
 * Responsibility: the constants the kernel needs on the shipped board -
 * geometry, bus timing, backlight and key pins.
 * Does not: initialise anything. Pin muxing belongs to the platform layer that
 * this header is included from; the kernel only reads the numbers.
 * Called by: the board build of the demo app and by lv_port_disp glue.
 * Context: plain constants, no memory.
 *
 * Status: configuration only. The arm-none-eabi preset compiles the same archive,
 * but no board image is produced yet - there is no linker script, startup file or
 * board main - so nothing here has been measured on silicon.
 */
#ifndef PAGEKIT_BOARD_AT32F435_H
#define PAGEKIT_BOARD_AT32F435_H

/* Panel: ST7789, portrait native, mounted rotated for the landscape UI. */
#define PAGEKIT_PANEL_WIDTH 320
#define PAGEKIT_PANEL_HEIGHT 240
#define PAGEKIT_PANEL_X_OFFSET 0
#define PAGEKIT_PANEL_Y_OFFSET 0
#define PAGEKIT_PANEL_COLOR_DEPTH 16

/* SPI bus to the panel. 54 MHz is the fastest the ST7789 datasheet allows for
 * write-only traffic, and the trace overlay's redraw budget was sized against
 * it. */
#define PAGEKIT_PANEL_SPI_HZ 54000000U
#define PAGEKIT_PANEL_DMA_CHANNEL 3U

/* Backlight: TIM3 channel 2, active low through the MOSFET on the carrier. */
#define PAGEKIT_BACKLIGHT_TIM_CHANNEL 2U
#define PAGEKIT_BACKLIGHT_ACTIVE_LOW 1
#define PAGEKIT_BACKLIGHT_DEFAULT_PERCENT 80U

/* Keys: the two side buttons and the encoder push. */
#define PAGEKIT_KEY_BACK_GPIO 0x04U
#define PAGEKIT_KEY_OK_GPIO 0x05U
#define PAGEKIT_ENCODER_A_GPIO 0x06U
#define PAGEKIT_ENCODER_B_GPIO 0x07U

/* Refresh: one panel write per LVGL flush, no double buffering yet. */
#define PAGEKIT_PANEL_FULL_REFRESH 1
#define PAGEKIT_TICK_HZ 1000U

#endif /* PAGEKIT_BOARD_AT32F435_H */
