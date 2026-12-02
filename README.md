# lvgl-pagekit

[![CI](https://github.com/zijueyi1/lvgl-pagekit/actions/workflows/ci.yml/badge.svg)](https://github.com/zijueyi1/lvgl-pagekit/actions/workflows/ci.yml)

A page navigation kernel for LVGL products: it owns the page lifecycle, the
navigation history, the transition animations and the pointer gesture that drives
them, so product code only declares pages and asks for a route.

The library is `pagekit`. Its point is the boundary: a product embeds
`pagekit::Navigator`, registers page classes, and never touches
`lv_obj_move_foreground`, never tracks "am I switching right now", never leaks a
cached root object on teardown.

## Why it is worth reading

Two things here are claims with a number or a compile-time guarantee behind them
rather than a description.

**A six-phase machine instead of eight states.** iOS-style page stacks tend to carry
`idle / load / will-appear / did-appear / active / will-disappear / did-disappear /
unload`. Each of those "will/did" pairs differs by exactly one thing: whether the
transition animation is still running. The kernel already knows that
(`page->animating()`), so a second copy of the fact would need a rule to keep both in
sync — and that rule is where "the page appeared twice" bugs come from. Here the
phases are `Dormant → Loading → Visible → Idle → Hiding → Released`, and the two
instants are hooks on the page (`entering()`, and a `leaving_` request consumed by
`begin_hide()`). `Navigator::step()` runs under `kAdvanceBudget = 12` with
`static_assert(kAdvanceBudget >= 6)`, so a re-entrant hook trips a build-time bound
instead of an animation that never settles.

**Capacity that fails at compile time, not on a customer's desk.** Every number the
kernel's behaviour depends on lives in one header as `inline constexpr` —
`nav_conf.h`, 11 constants, 8 `static_assert`s. Ask for a history deeper than the
pool and the build stops:

```
static_assert(kHistoryDepth <= kPoolCapacity, "history cannot be deeper than the pool");
```

That is the trade the library makes everywhere: no allocator on the navigation path,
in exchange for capacity being a build-time decision. A 4 KiB payload slot arena
replaces a per-push `malloc` for the same reason — a route whose payload exceeds
a slot or arrives when all 4 slots are taken drops the payload with an error log
(`E snap.stage`), increments `stats_.snapshot_drops`, and lets `take_snapshot()`
return `false`, rather than risking an allocation failure in the middle of a
transition.

## Build

```sh
./tools/fetch_lvgl.sh && cmake --preset host-sdl && cmake --build --preset host-sdl
./build/host-sdl/demos/sdl480x320/pagekit-sdl
```

![480x320 home page, three-zone layout](docs/shot-fixed.png)

That frame is the demo's own output, not a screen capture: `--shot` writes the
pixels LVGL flushed.

Requirements: CMake >= 3.20, Ninja, SDL2 (`brew install sdl2 cmake ninja`), and a
network once — or `LVGL_DIR=/path/to/lvgl ./tools/fetch_lvgl.sh` to use a checkout
you already have. LVGL is a dependency, not source: nothing under
`third_party/lvgl` is in git.

Other presets: `host-sdl-release` (optimised), `host-sdl-asan` (ASan + UBSan),
`host-tests` (standalone behavioral suite against LVGL stubs), and
`arm-none-eabi` (board build; needs `arm-none-eabi-gcc` on `PATH`; produces the two
static archives, demos off).

Standalone host behavioral tests (no LVGL checkout required):

```sh
sh tests/host/run.sh
cmake --preset host-tests && cmake --build --preset host-tests && ctest --preset host-tests
```

Headless runs, which is what CI would use:

```sh
SDL_VIDEODRIVER=dummy ./build/host-sdl/demos/sdl480x320/pagekit-sdl \
    --walkthrough --trace 3 --mask 0x08
SDL_VIDEODRIVER=dummy ./build/host-sdl/demos/sdl480x320/pagekit-sdl \
    --start home --run-ms 900 --shot /tmp/home.bmp --quiet
```

### Known issues

- **Use the Arm GNU Toolchain, not Homebrew's `arm-none-eabi-gcc`.** The formula
  ships the compiler without newlib, so the first `#include <stdint.h>` fails with
  `fatal error: stdint.h: No such file or directory`, which reads like a project
  problem and is not. The Arm release bundles newlib and the syscall stubs.
- **`arm-none-eabi` produces archives, not an image.** There is no linker script,
  startup file or board `main` yet, so the flash figure for the part itself is
  still unknown; the archive size is what `tools/size_report.sh` reports.
- **The board preset needs the toolchain prepended to `PATH`** on a default shell
  setup; the preset does not hard-code a toolchain path.

## Numbers

Measured on arm64 macOS, Apple clang 21, LVGL 8.3.0 release:

| What | Value |
|---|---|
| `libpagekit.a`, text+data (`arm-none-eabi-size -t`) | **8 810 B** text + 5 B data + 13 B bss = 8 828 B |
| `libpagekit.a` archive on disk | **53 440 B** (8 objects, pre-link) |
| `liblvgl.a`, text+data (`arm-none-eabi-size -t`) | 254 251 B + 152 B = 254 403 B (248.4 KiB) |
| Kernel, host Debug / Release (`__TEXT` sum) | 25 445 B / 16 405 B |
| Demo shell, host Debug / Release | 18 233 B / 12 682 B |
| Phase machine | **6 phases**, 12-step advance budget |
| Transitions | **9 animatable kinds** + `Global` / `None`; `kGeometry[10]` rows, `kStyles[11]` rows |
| Capacity constants / `static_assert`s in `nav_conf.h` | **11 / 8** |
| `Navigator::step()` advance budget | 12 steps, `static_assert(>= 6)` |
| Scripted walk: routes / steps / drops / budget | 4 / 19 / 0 / 0 |
| Host behavioral suite (`tests/host/run.sh`) | **6 suites, 0 failures** |

The archive is larger than its contents because a static archive carries symbol
tables and paddings; the `size` figures are the ones to quote for code volume. Both
are stated because they answer different questions.

Three names are the whole public surface: `Navigator` (what product code calls),
`PageNode` (what a page subclasses) and the payload types in `snapshot.h`. The rest
of `include/pagekit/` is what those three need in order to compile — a consumer
includes it and never has a reason to read it.

## Layout

```
board/            hardware variant headers (pins, panel, timing) - constants only
config/           lv_conf.h: the LVGL options this kernel depends on
include/pagekit/  the public headers; navigator.h is the only entry point
src/              the kernel implementation
tests/            standalone host behavioral suite with minimal LVGL stubs
demos/            host targets that run the kernel without hardware
cmake/            build glue: LVGL wiring, version stamping, cross toolchain
tools/            LVGL fetch and the per-link-unit size report
third_party/      LVGL (MIT, fetched on demand) - see third_party/README.md
```

Two of those deserve a note:

- **`board/` is constants, not a platform layer.** It exists so the demo shell and a
  future board image agree on the panel geometry and the band partition, and it
  carries `#error` guards that turn an overlapping layout into a build failure. No
  initialisation code lives there.
- **`demos/` is a consumer of the library, not part of it.** `pagekit` compiles
  `src/*.cpp` and nothing else; the SDL shell links the same archive a firmware
  would, which is why an SDL run is evidence about the kernel rather than about a
  second copy of it.

## Documentation

- `docs/BUILD-NOTES.md` — toolchain, the LVGL wiring decisions, the cross build, the
  host runbook, and the three-zone panel layout with the frame that shows it.
- `docs/design-qa.md` — nine design questions answered against the code, each with
  its cost, plus what is still unmeasured.

## Licence

MIT for this library. See `LICENSE`. LVGL keeps its own MIT licence under
`third_party/lvgl`; third-party components are listed in `third_party/README.md`.
