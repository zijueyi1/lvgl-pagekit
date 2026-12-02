# Build notes

Facts recorded while getting the host build off the ground. Anything that cost
more than ten minutes the first time is written down here so it costs nothing the
second time.

## Toolchain that produced the current tree

| Item | Value |
|---|---|
| Host | macOS 27.0.1 (arm64), Apple M-series |
| Compiler | Apple clang 21.0.0 |
| CMake | 4.4.5 |
| Ninja | 1.13.2 |
| SDL2 | 2.32.74 (`/opt/homebrew`, CMake config package present) |
| Cross compiler | GNU Arm Embedded 14.2.1 (`arm-none-eabi-gcc 14.2.1`), at `~/opt/arm-gnu-toolchain-14.2.rel1-darwin-arm64-arm-none-eabi`; not on `PATH` by default |

## LVGL

- **Version in use: LVGL 8.3.0 release** (`LVGL_VERSION_MAJOR 8`, `MINOR 3`,
  `PATCH 0`, `INFO ""`). This is the tagged release, and it is what
  `tools/fetch_lvgl.sh` installs; a `8.3.0-dev` source snapshot of the same API also
  circulates, and has no hash to pin.
- **Source: fetched on demand, not committed.** `tools/fetch_lvgl.sh` shallow-clones
  `v8.3.0` into `third_party/lvgl` (or links an existing checkout when `LVGL_DIR` is
  set). The tree is unmodified, MIT licence byte-identical in
  `third_party/lvgl/LICENCE.txt`, `third_party/lvgl` is in `.gitignore`, and nothing
  under that path is edited by this project.
- **Which 8.3.0: the release, pinned by commit.** `fetch_lvgl.sh` clones the tag
  `v8.3.0` and checks the resulting HEAD against
  `49c59f4615857759cc8caf88424324ab6386c888` (the peeled commit behind that annotated
  tag). If the tag is ever moved, the script warns instead of
  silently delivering different bytes. Pinning a commit rather than a tag is the
  difference between "the tree we tested" and "a tree with the same name".
- **What the release tree contains, counted.** The whole tree holds **449 `.c`
  files** (examples, demos and tests included); `third_party/lvgl/src/` holds **185
  `.c` files** and **341 `.c`/`.h` files** together. Three counters because they
  answer different questions: 449 is "how much source ships", 185 is "how much gets
  compiled" (`cmake/lvgl.cmake` globs `src/*.c` only), and 341 is the header-inclusive
  size of the library proper.
- **`src/driver/` does not exist in the 8.3 line.** Display and input drivers still
  live beside the library, not inside it: they ship as a sibling `lv_drivers/`
  directory (with `lv_drv_conf.h`), and LVGL only folded drivers into `src/driver/` in
  v9. This project compiles neither: `demos/sdl480x320/host_display.cpp` talks to SDL
  directly.
- **The clone was verified from scratch.** `tools/fetch_lvgl.sh` on a machine with no
  `third_party/lvgl` clones `v8.3.0`, prints the resolved commit
  (`49c59f461585`), and the resulting tree configures, links
  (`[199/200] Linking CXX executable demos/sdl480x320/pagekit-sdl`) and runs
  (`bus.shutdown uptime_ms=606 routes=1 refused=0 steps=3 drops=0 budget=0`).
- **The pinned commit is checked, not assumed.** The script resolves the annotated tag
  to `refs/tags/v8.3.0^{}` and compares; if the tag is ever moved it prints
  `warning: v8.3.0 resolved to <sha>, expected 49c59f4…` and finishes anyway, so a
  moved tag is visible in the build log instead of silently swapping the bytes under
  the measurements.
- **Why this LVGL and not a newer one.** This is a real 8.x tree, it compiles clean
  with clang 21 and drives the SDL demo, so there is no version story to tell. The
  rule going forward: pin 8.x, and only move to a newer tree if a kernel dependency
  actually breaks.
- **How to swap it.** `LVGL_DIR=/path/to/lvgl tools/fetch_lvgl.sh`, or
  `-DPAGEKIT_LVGL_DIR=/path/to/lvgl` at configure time, then re-run
  `cmake --preset host-sdl`. `cmake/lvgl.cmake` validates that `lvgl.h` exists and
  fails with the fetch command in the message instead of building half a library.

### One structural note about LVGL 8

This tree has no `src/driver/` directory: it predates the point where LVGL began
shipping its own display/input drivers, which is why an SDL backend on LVGL 8 needs
the separate `lv_drivers` tree. This project does not take that dependency -
`demos/sdl480x320/host_display.cpp` implements the SDL panel and pointer in 341
lines against the public `lv_disp_drv_t` / `lv_indev_drv_t` API. That keeps the
build at one third-party dependency and puts the host backend under this project's
own tests.

## `config/lv_conf.h` decisions

| Knob | Value | Why |
|---|---|---|
| `LV_COLOR_DEPTH` | 32 | Matches an `SDL_PIXELFORMAT_ARGB8888` streaming texture, so the host flush is a row memcpy with no conversion loop. |
| `LV_MEM_SIZE` | 96 KiB | Static arena. The demo shell peaks well under this with six cached pages; the number is a deliberate ceiling, not a discovery. |
| `LV_USE_LOG` | 0 | The kernel has its own tracer; two loggers fighting over stdout is noise. |
| `LV_DPI_DEF` | 130 | The LVGL default; the demo overrides any spacing it cares about explicitly instead of relying on DPI scaling. |
| `LV_USE_PERF_MONITOR` / `LV_USE_MEM_MONITOR` | 0 | The demo paints its own overlay; the stock monitors would fight it for the corner. |
| Themes | default, dark | The dark default theme is what the palette in `board/board_sim.h` was picked against. |

Because LVGL only falls back to defaults for options that are *not* defined, the
config file stays short: undefining a knob means "take upstream's default", which
is what a reader expects and what makes an upstream bump cheap.

## Cross build

The `arm-none-eabi` preset produces the kernel and LVGL for the board: static
archives only, no executable, because there is no linker script yet and the demo is
host-only.

Verified with GNU Arm Embedded 14.2.rel1
(`~/opt/arm-gnu-toolchain-14.2.rel1-darwin-arm64-arm-none-eabi`; it is not on `PATH`,
so the preset needs it prepended or `CMAKE_C_COMPILER` pointed at it).

**Use the Arm GNU Toolchain, not Homebrew's `arm-none-eabi-gcc`.** The Homebrew
formula ships the bare compiler without newlib, so the first `#include <stdint.h>`
fails with `fatal error: stdint.h: No such file or directory` — which reads like a
project problem and is not. The Arm release bundles newlib and the syscall stubs
(`-specs=nano.specs -specs=nosys.specs`, already in the toolchain file):

```
cmake --preset arm-none-eabi && cmake --build --preset arm-none-eabi
[194/196] Linking C static library liblvgl.a
[195/196] Linking CXX static library libpagekit.a

arm-none-eabi-size -t build/arm-none-eabi/libpagekit.a
    8810      5     13   8828   227c  (TOTALS)
arm-none-eabi-size -t build/arm-none-eabi/liblvgl.a
  254251    152 100796 355199  56b7f  (TOTALS)

arm-none-eabi-objdump -f build/arm-none-eabi/libpagekit.a | head -2
file format elf32-littlearm
architecture: armv7e-m, flags 0x00000011
```

So the cross compile is real, not configuration-only: 8 815 B (8.6 KiB) of text+data
for the kernel and 254 403 B (~248 KiB) for LVGL, every object `elf32-littlearm` /
`armv7e-m` — the same kernel sources that drive the SDL demo, compiled for Cortex-M4.
What is *not* proven is a board image: that needs a linker script, a startup file and
a `main`, none of which exists yet, so the flash budget cannot be checked end to end
on the part itself.

## Host runbook: how the screenshots are produced

The demo writes its own frames, so a screenshot is never a screen capture of
somebody's desktop - it is the pixels LVGL flushed.

```sh
# one frame, no window, exit
SDL_VIDEODRIVER=dummy ./build/host-sdl/demos/sdl480x320/pagekit-sdl \
    --start stats --run-ms 900 --shot /tmp/shot.bmp --quiet

# a scripted tour: before / mid-drag / after, three files
SDL_VIDEODRIVER=dummy ./build/host-sdl/demos/sdl480x320/pagekit-sdl \
    --walkthrough --shot /tmp/walk --trace 3 --mask 0x08
```

Measured on this machine (arm64 macOS 27.0.1):

```
$ file /tmp/chk-stats.bmp
/tmp/chk-stats.bmp: PC bitmap, Windows 3.x format, 480 x 320 x 32, 614538 bytes
```

Why `SDL_VIDEODRIVER=dummy` matters: with it, the whole demo (router, phase
machine, gesture, screenshot) runs with no window server, which is what lets the
same commands run unattended in CI. The shadow buffer in `host_display.cpp` exists
for exactly this case - a dummy driver renders nothing, so reading back from the
renderer would give garbage, and the screenshot is taken from the copied flush
payloads instead.

`--shot` writes BMP; convert with `sips -s format png in.bmp --out out.png`
(macOS) or ImageMagick elsewhere.

## Panel layout: three fixed zones

![the settled home page](shot-fixed.png)

That is `docs/shot-fixed.png`, the settled `home` page, and it is the frame the
layout argument is about: three buttons fully inside the button band, two trace lines
below them in their own band, nothing overlapping anything.

```sh
SDL_VIDEODRIVER=dummy ./build/host-sdl/demos/sdl480x320/pagekit-sdl \
    --start home --run-ms 900 --shot /tmp/shot-home.bmp --quiet
sips -s format png /tmp/shot-home.bmp --out docs/shot-fixed.png
```

The panel is declared once, in `board/board_sim.h`, as six horizontal bands and three
zones — chrome at the top, page in the middle, one overlay at the bottom:

| band | pixels | contents |
|---|---|---|
| status strip | 0–24 | `pagekit <sha>` on the left, `page=… d=… idle routes=…/…` on the right |
| page header | 24–88 | title, caption, page name |
| content card | 92–200 | the page's own widgets |
| gesture hint | 204–222 | one line of instruction |
| button row | 226–270 | `Back / Next page / Home`, 132 px each with 12 px gaps |
| trace ticker | 272–320 | **one** widget: two lines of trace, 464 px wide |

Seven `#error` guards turn the invariants into build failures rather than screenshots
nobody re-reads — the button row reaching the ticker, the ticker falling off the
panel, three buttons not fitting between the margins. Both overlay labels also carry
a fixed width and `LV_LABEL_LONG_CLIP` with an ellipsis, because an auto-width label
grows with its text, which is the other way a line ends up somewhere it was never
laid out for. `docs/design-qa.md` question 9 argues the decision; this section
records the numbers.

**The frame is reproducible, and the stamp in it will not match your clone's.** The
status strip prints `pagekit <version>`, where the version is `git describe --tags
--dirty --always` when the build runs inside a checkout (a short hash, plus `-dirty`
for an unclean tree) and the CMake project version otherwise. This frame was shot
from a tree with no `.git` - the state a source tarball has - so it reads `pagekit
0.1.0`, a string that exists in every build and can never dangle.

That is also why the image is a reference frame rather than a golden file. Shot from
a git checkout the same page carries a short hash instead, and the two frames differ
in **381 of 153 600 pixels, all of them inside the version stamp's bounding box**
(x 68–128, y 6–16). Layout, palette, counters and both trace lines are identical, so
a comparison against this file has to mask the stamp region.

## What it took to build LVGL 8.3.0 on arm64 macOS

**Zero patches to third-party source.** `third_party/lvgl` is unmodified and its
MIT licence file is byte-identical; if it needed a patch, this build would not be
able to claim it links upstream LVGL. Everything below is build configuration.

Six things were needed, in the order they cost time:

1. **Do not use LVGL's own `CMakeLists.txt`.** It expects `LV_CONF_PATH` to be
   passed as a cache variable and derives an include directory from it with
   `get_filename_component`, which produces an empty directory when the option is
   unset - a confusing failure under CMake 4. Instead `cmake/lvgl.cmake` compiles
   `third_party/lvgl/src/*.c` into one static archive. 185 C files; configure stays
   under a second.
2. **`lv_conf.h` must be guarded with `LV_CONF_H`.** This is not cosmetic:
   `src/lv_conf_internal.h` includes the config through `LV_CONF_INCLUDE_SIMPLE`
   and then checks `#if !defined(LV_CONF_H)` to decide whether the include worked.
   With any other guard macro LVGL silently falls back to every default - colour
   depth 16 instead of 32, 64 KiB memory instead of 96 - and the only clue is one
   `#pragma message`. Symptom: the palette is wrong and nothing explains why.
3. **Third-party warnings are turned off at the target, not at the command line.**
   `target_compile_options(lvgl PRIVATE -w)` and `target_include_directories(lvgl
   SYSTEM PUBLIC ...)`: `-isystem` keeps LVGL's headers out of `-Wshadow` and
   `-Wdouble-promotion` reports while pagekit's own headers stay under `-Wall
   -Wextra`. Suppressing by directory would also hide the project's own warnings.
4. **Only `src/*.c` is compiled.** The tree also ships `examples/`, `demos/` and
   `tests/`, which are another ~100 translation units of code this project does not
   use and would have to drag their own config along.
5. **SDL2 comes from CMake, not `sdl2-config`.** Homebrew's SDL2 2.32.74 ships
   `SDL2Config.cmake`, and `find_package(SDL2 CONFIG REQUIRED)` provides both
   `-isystem /opt/homebrew/include` (which `<SDL2/SDL.h>` needs) and
   `-isystem /opt/homebrew/include/SDL2` (which `"SDL.h"` needs). Shelling out to
   `sdl2-config --cflags` would work too but puts a shell call in the middle of a
   cross-platform build.
6. **`SDL_MAIN_HANDLED` before `<SDL2/SDL.h>`.** Without it, SDL2's macOS main shim
   expects `SDL_main` and the link fails on a C++ `main` that takes `(int, char**)`.

Two LVGL-8 API facts that are not build problems but were found the same way, and
that any project embedding LVGL 8 will hit:

- **`LV_HOR_RES` / `LV_VER_RES` are compatibility macros, not configuration** (see
  the Makefile section below). Pin them only if you accept that the theme's
  compile-time size class can disagree with the display you actually create.
- **Pointer events do not bubble by default.** `event_is_bubbled()` in
  `src/core/lv_event.c` requires `LV_OBJ_FLAG_EVENT_BUBBLE` on each object the event
  passes through, so a gesture handler on a page root never sees a press that landed
  on a card filling that root. The kernel enables the flag across the page tree right
  after `on_built()` for this reason.

Finally, one hosted-compiler difference worth writing down: `std::calloc` and
`std::free` need `<cstdlib>` explicitly under Apple clang 21, even when `<cstdio>`
is already included.

- **Host behavioral suite (`tests/host/`)**: `sh tests/host/run.sh` (or `cmake --preset host-tests && cmake --build --preset host-tests && ctest --preset host-tests`) compiles the production `src/*.cpp` units against minimal LVGL stubs in `tests/host/stubs/` with no LVGL checkout required (6 suites covering snapshot arena exhaustion/double-release, the six-phase transition machine plus `lv_anim_start` null recovery and bounded switch timeout, history overflow preserving root, dropped snapshot staging, and per-page exiting transitions).

## Binary size

`tools/size_report.sh [preset]` prints the code size per link unit. It sums the
`__TEXT` of the object files instead of reading the executable's size, because the
host binary is Mach-O and its `__TEXT` includes DWARF - `size pagekit-sdl` would
mostly measure debug info.

Measured on arm64 macOS, Apple clang 21, against the committed tree:

| Link unit | host-sdl (Debug) | host-sdl-release | arm-none-eabi (text+data) |
|---|---|---|---|
| pagekit (navigation kernel) | 25 445 B / 24.8 KiB | 16 405 B / 16.0 KiB | 8 815 B / 8.6 KiB |
| demo shell (main + host display + pages) | 18 233 B / 17.8 KiB | 12 682 B / 12.4 KiB | — (demos off on the board preset) |
| LVGL, all objects unfiltered | 653 666 B / 638.3 KiB | 426 746 B / 416.7 KiB | 254 403 B / 248.4 KiB |
| executable on disk (incl. DWARF) | ~966 KiB (varies with build path) | 525 096 B | — (archives only) |

Two things these numbers are not:

- **They are not a flash budget.** The kernel is ~25 KiB of host code; LVGL at
  638 KiB is the whole library linked without `--gc-sections` and with every widget
  and font enabled. A board image would enable what it uses and let the linker drop
  the rest, so 638 KiB says "this demo links everything", not "this needs 638 KiB
  of flash".
- **They are not comparable across architectures.** arm64 and Cortex-M4 differ in
  instruction density by a factor that varies with the code; use them to watch the
  trend across commits on one machine, not as an estimate of a board image.

The board column is text+data of the archives, before linking. It is the baseline
for tracking archive footprint across revisions, with one caveat stated plainly:
archives are not an image. `--gc-sections`, the linker script
and the startup file will move the final figure, so what this column measures is
"how much code the kernel and this LVGL configuration contribute", not "how full the
part is". A full image needs the board's `main`, startup and linker script, which
does not exist yet.

## Known limits of the host build

- One full-screen draw buffer, no partial refresh. 480x320x4 = 600 KiB of static
  buffer; fine on a desktop, not a statement about the board.
- The SDL window is created with a renderer, so the demo needs a real video
  driver. For a headless check use `SDL_VIDEODRIVER=dummy`, which exercises
  everything except the present step.

## Coming from a Makefile-based LVGL 8 build

Most LVGL 8 host projects use a hand-written `Makefile` that compiles the library,
a driver tree, filesystem or image helpers and the application into one binary.
Three of the four blocks in such a file are decisions this project had to make
again, and one of them is a trap - so if that layout is what you know, this section
maps each piece onto where it lives here.

### LVGL: where it lives, and which version

- Location: in a typical LVGL 8.x simulator layout the library sits alongside the
  application together with sibling `lv_drivers/`, `lv_fs_if/` and board `HAL/`
  trees, rather than being fetched as an isolated dependency.
- Version, read from `lvgl/lvgl.h`:

  ```
  #define LVGL_VERSION_MAJOR 8
  #define LVGL_VERSION_MINOR 3
  #define LVGL_VERSION_PATCH 0
  #define LVGL_VERSION_INFO  ""
  ```

  So: LVGL 8.3.0, the release. See the LVGL section above for why the whole `lvgl/`
  tree is taken unmodified and why `lv_drivers/` is not.

### The Makefile's render macros, and what replaces them

| Makefile define | Here | Why |
|---|---|---|
| `-DLV_COLOR_DEPTH=32` | `config/lv_conf.h`: `LV_COLOR_DEPTH 32` | Same value. This one **must** be compile time: it decides `lv_color_t`, the stride of every draw buffer, and every blit. |
| `-DLV_COLOR_16_SWAP=0` | `config/lv_conf.h`: `LV_COLOR_16_SWAP 0` | Same value, same reason (byte order inside a pixel). |
| `-DLV_HOR_RES=480 -DLV_VER_RES=320` | **not defined** | See below. |
| `-DLV_FS_PC_PATH=\"../../../\"` | not carried | Belongs to `lv_fs_if`. The kernel reads no files. |
| `-DUSE_SDL=1 -DUSE_WIN32DRV=0 -DUSE_EVDEV=0` | not carried | Switches for `lv_drivers`' own builds; this project has no `lv_drivers`. |

`LV_HOR_RES` / `LV_VER_RES` deserve the paragraph. In LVGL 8 they are
**backward-compatibility macros**, not configuration:

```c
/* src/core/lv_disp.h:205 */
#ifndef LV_HOR_RES
#define LV_HOR_RES lv_disp_get_hor_res(lv_disp_get_default())
#endif
```

Defining them pins a compile-time number that the theme then reads
(`src/extra/themes/default/lv_theme_default.c:661`: `if(LV_HOR_RES <= 320)
disp_size = DISP_SMALL;`). That means a pinned value and the real display can
disagree - define `480` and then create a 320-wide display, and the theme silently
lays out for the wrong panel.

This build keeps a single source of truth: `lv_disp_drv_t.hor_res` /
`ver_res`, set in `demos/sdl480x320/host_display.cpp`. Measured consequence: at
480x320 LVGL picks the medium theme; running the same binary with `--size 320x240`
picks the small theme with no rebuild and no macro. The demo's own page layout is
absolute (it is a 480x320 shell), so at 320x240 the page content overflows - the
driver layer adapts, the demo's layout does not claim to.

### Source collection: why this build needs no `filter-out`

A monolithic Makefile compiles one binary out of everything: `lvgl.mk` +
`lv_drivers.mk` + `lv_fs_if/**/*.c` + recursive `**/*.c` and `**/*.cpp` globs over
the application and hardware-abstraction trees. Because that globs the whole
application, it has to maintain `filter-out` rules for vendored helper libraries
(such as bundled JSON parsers or image decoders) to avoid duplicate symbols or
unwanted host dependencies.

This repository replaces subtraction with explicit CMake target boundaries:
`pagekit` compiles `src/*.cpp` and nothing else; `pagekit-sdl` compiles its own
demo sources; and `pagekit-host-tests` (`host-tests` preset) links the same
`pagekit` target against `tests/host/stubs/` without pulling in LVGL or SDL. No
`filter-out` exists because nothing outside those targets enters the build in the
first place. The practical consequence to keep in mind: **do not
graft an application-wide entry point onto this tree**. A host main that pulls in
an application monolith, a board HAL layer and `lv_fs_if` drags the entire product
and its helper libraries back into the build, and the `filter-out` problem returns
with it.

### Verified absent dependencies

Neither an external JSON/image helper library nor `lv_fs_if` is compiled here, and
nothing links against them: the tree configures, builds and links in one pass
(`[199/200] Linking CXX executable demos/sdl480x320/pagekit-sdl`). `lv_drivers` is
likewise absent - the SDL panel and pointer are 341 lines in
`demos/sdl480x320/host_display.cpp`, verified against both the `cocoa` and the
`dummy` SDL video driver.

If `lv_drivers` is ever pulled in, two things about this LVGL version matter: its
layout is the v8 branch (`display/`, `indev/`, `gtkdrv/`), and its SDL driver expects
the three `USE_SDL` / `USE_WIN32DRV` / `USE_EVDEV` switches from the table above.
Neither is needed today.
