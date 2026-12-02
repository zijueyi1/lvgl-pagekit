/*
 * board_sim.h - board variant: SDL host simulation
 *
 * Responsibility: every constant the kernel needs when it runs on a desktop
 * instead of a panel. Does not: contain code, state, or SDL headers - the host
 * backend includes this, not the other way round.
 * Called by: demos/sdl480x320 and the kernel's default transition sizing.
 * Context: plain constants, no memory.
 *
 * The values below are the ones the demo shell ships with. The host backend
 * still lets an operator override the window geometry at run time
 * (PAGEKIT_SIM_WIDTH / PAGEKIT_SIM_HEIGHT) so a 320x240 breathing check does not
 * need a rebuild.
 */
#ifndef PAGEKIT_BOARD_SIM_H
#define PAGEKIT_BOARD_SIM_H

/* Panel geometry, in pixels. Same aspect as the 240x320 ST7789 the board uses,
 * rotated to landscape because a desktop window is wider than it is tall. */
#define PAGEKIT_PANEL_WIDTH 480
#define PAGEKIT_PANEL_HEIGHT 320

/* Palette. Deliberately not the stock LVGL theme colours: the shell, the page
 * chrome and the trace overlay all derive from these five values. */
#define PAGEKIT_CANVAS_COLOR 0x1B1E24 /* window / page background   */
#define PAGEKIT_SURFACE_COLOR 0x232830 /* cards, header, footer      */
#define PAGEKIT_TEXT_COLOR 0xE6EAF2 /* primary text               */
#define PAGEKIT_MUTED_COLOR 0x8A93A6 /* captions, phase readout    */
#define PAGEKIT_ACCENT_COLOR 0x4FB3FF /* selection, active page     */

/* ---- panel partition -------------------------------------------------------
 *
 * The demo shell is three fixed horizontal zones, and every widget belongs to
 * exactly one of them. The numbers live here because they are panel geometry, not
 * page layout: the same figure has to be shared by the shell (status strip, trace
 * ticker) and by the pages (header, card, hint, button row), and two copies of a
 * boundary is how a log panel ends up covering a button.
 *
 *   0                24   status strip (version, page, depth, phase)
 *   24               88   page header (title, caption, page name)
 *   92              200   content card
 *  204              222   gesture hint
 *  226              270   button row          <- bottom zone starts here
 *  272              320   trace ticker (two lines, the only widget in this zone)
 *
 * The #error blocks at the bottom turn "the button row must not reach the ticker"
 * into a build failure instead of a screenshot nobody re-reads.
 */
#define PAGEKIT_STATUS_TOP 0
#define PAGEKIT_STATUS_HEIGHT 24
#define PAGEKIT_HEADER_TOP 24
#define PAGEKIT_HEADER_HEIGHT 64
#define PAGEKIT_CARD_TOP 92
#define PAGEKIT_CARD_HEIGHT 108
#define PAGEKIT_HINT_TOP 204
#define PAGEKIT_HINT_HEIGHT 18
#define PAGEKIT_BUTTON_TOP 226
#define PAGEKIT_BUTTON_HEIGHT 44
#define PAGEKIT_TICKER_TOP 272
#define PAGEKIT_TICKER_HEIGHT 48

/* One widget per zone. The ticker zone holds the trace text and nothing else - a
 * second readout anchored to the same corner is how two labels end up sharing a y
 * coordinate and overprinting each other. Both overlay labels also have a fixed
 * width and clip with an ellipsis: an auto-width label grows with its text, which
 * is the other way a line ends up somewhere it was never laid out for. */

/* Text budgets inside the strips: 8 px padding each side for the ticker, and the
 * status strip shares its row with the version string ("pagekit <sha>"), so it gets
 * what is left after that plus a margin. */
#define PAGEKIT_TICKER_TEXT_WIDTH (PAGEKIT_PANEL_WIDTH - 16)
#define PAGEKIT_STATUS_TEXT_WIDTH 336

/* Horizontal rhythm: 24 px margins, three 132 px buttons with 12 px gaps. */
#define PAGEKIT_MARGIN 24
#define PAGEKIT_BUTTON_WIDTH 132
#define PAGEKIT_BUTTON_GAP 12
#define PAGEKIT_CONTENT_WIDTH (PAGEKIT_PANEL_WIDTH - 2 * PAGEKIT_MARGIN)

#if (PAGEKIT_STATUS_TOP + PAGEKIT_STATUS_HEIGHT) > PAGEKIT_HEADER_TOP
#error "layout: the status strip overlaps the page header"
#endif
#if (PAGEKIT_HEADER_TOP + PAGEKIT_HEADER_HEIGHT) > PAGEKIT_CARD_TOP
#error "layout: the page header overlaps the content card"
#endif
#if (PAGEKIT_CARD_TOP + PAGEKIT_CARD_HEIGHT) > PAGEKIT_HINT_TOP
#error "layout: the content card overlaps the gesture hint"
#endif
#if (PAGEKIT_HINT_TOP + PAGEKIT_HINT_HEIGHT) > PAGEKIT_BUTTON_TOP
#error "layout: the gesture hint overlaps the button row"
#endif
#if (PAGEKIT_BUTTON_TOP + PAGEKIT_BUTTON_HEIGHT) > PAGEKIT_TICKER_TOP
#error "layout: the button row reaches into the trace ticker - buttons must stay readable"
#endif
#if (PAGEKIT_TICKER_TOP + PAGEKIT_TICKER_HEIGHT) > PAGEKIT_PANEL_HEIGHT
#error "layout: the trace ticker falls off the bottom of the panel"
#endif
#if (3 * PAGEKIT_BUTTON_WIDTH + 2 * PAGEKIT_BUTTON_GAP) > PAGEKIT_CONTENT_WIDTH
#error "layout: three buttons do not fit between the margins"
#endif

/* Frame pacing for the host loop, in milliseconds. 8 ms keeps the UI
 * responsive at 125 Hz while leaving the CPU idle enough for audio. */
#define PAGEKIT_SIM_FRAME_MS 8

/* Simulated pointer: pixels of travel per frame while a drag is held. The board
 * gets this from the touch controller's reporting rate instead. */
#define PAGEKIT_SIM_DRAG_STEP 6

#endif /* PAGEKIT_BOARD_SIM_H */
