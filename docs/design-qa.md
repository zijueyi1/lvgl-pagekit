# Design questions

The nine questions a reviewer of this kernel actually asks, answered against the
implementation rather than against what the design was supposed to be. Each answer
states its evidence as a file, a table row or a number from a run, and each one
names the cost it is buying. Where the honest answer is "the risk is real and the
guard is not written yet", it says that instead of a nicer sentence.

Status: **eight answered, one partly answered.** Question 1 was written before the
rest of the kernel existed; questions 2–9 were written when it could be read whole.
The one still open (question 7) is open because its measurement needs a driver that
does not exist yet — that driver is named there rather than approximated here.

---

## 1. During a push, both pages carry their own button row, so two sets of buttons are visible at once. Keep that, or show chrome only on the top page?

**Decision: keep both — with a guard the current code does not have yet.**

The screenshot that shows it is a mid-drag frame: the incoming page has slid part
way over the outgoing one and each brings its own `Back / Next page / Home`. Two
Back buttons on screen at once look like an accident until you decide they are not.

**Why keep it.** A page owns its chrome because a page is a card. The buttons are
laid out by the page, sized by the page, and live in the page's object tree; the
navigator does not know they exist. That is what makes `demo_pages.cpp` able to
give the six pages different controls without the kernel growing an opinion, and it
is what makes the drag legible: you can see that the thing sliding over is another
complete page, not a sheet of content under a shared toolbar. iOS can use one shared
navigation bar because its bar represents the stack, not the page; here the card
metaphor is carried by the page itself, so the second row of buttons is information
rather than noise.

**The cost, stated plainly.** A parked page is hidden; a drag calls `reveal_below()`
so the page underneath becomes visible and its buttons become hit-testable. The
route helpers guard on `switching_` (`nav_router.cpp`, `route_ready()` → `W busy
request=ignored` and a `refused` count), but `switching_` is only set inside
`push()`/`pop()` — it is **not** set while a finger is dragging. So a tap landing on
the revealed page's `Back` during a drag reaches `Navigator::pop()` on a stack that
is mid-gesture, which is precisely the state the guard exists to prevent.

**Why the decision is still "keep"** rather than "show one row": option B does not
remove the race, it hides it. Restricting chrome to the top page means the page has
to ask the navigator "am I covered?", which couples page layout to stack position —
the one dependency this kernel spends `page_node.h` avoiding — and the hidden page's
buttons would still be in the tree unless they are also disabled. The guard is one
flag either way; paying it once buys the card metaphor.

**What "done" looks like**: a `dragging_`
flag on the navigator, set on `LV_EVENT_PRESSED` and cleared on settle, checked by
`route_ready()` alongside `switching_`, so a mid-gesture tap is refused and counted
the same way a mid-transition tap already is. **Still not written** as of the commit
that adds this file: `grep -n dragging_ include/ src/` returns nothing. Until it
lands, the behaviour is "a tap during a drag can pop", and this paragraph is the
record that it was known.

**How it was found.** Not by reasoning about the layout — by looking at what a
mid-drag frame actually contains (`--walkthrough --shot`, the second of three
frames) and then reading the two call sites that decide whether a tap is allowed
through.

---

## 2. Why six phases rather than eight states?

**Because two of the eight differed only in a fact the kernel already stores, and a
state machine should not keep a second copy of a fact.**

The eight states exist to tell apart `WILL_APPEAR` from `DID_APPEAR` and
`WILL_DISAPPEAR` from `DID_DISAPPEAR`. Each pair is separated by exactly one thing:
whether the animation is still running. The kernel tracks that directly —
`page->animating_` in `page_node.h` — so the second state in each pair was a flag
that had to be kept in sync with the flag that already existed. Two copies of one
fact is a synchronisation rule, and a synchronisation rule is a bug that has not
happened yet.

The six phases are `Dormant, Loading, Visible, Idle, Hiding, Released`
(`page_node.h`, `kPagePhaseCount = 6`, and `phase_name()` in `nav_lifecycle.cpp`
which is total over the enum). The two instants an eight-state machine has to spell
as separate states are hooks on the page here: `entering()` fires at Loading,
`leaving_` is a request consumed by `begin_hide()`. So "the animation is running" is
expressible without being a phase, and the transition is expressible as a bool on
the page rather than as a state pair.

**What the six buy.** Every step of `step()` runs inside the budget from
`nav_conf.h`: `kAdvanceBudget = 12`, with `static_assert(kAdvanceBudget >= 6)`
because the machine needs at least one step per phase and the walk needs room for
hooks that re-enter the router once. A twelve-step ceiling on a six-phase machine is
a bound that can be reasoned about; the same ceiling on an eight-state machine with
four animation-driven pairs is a number nobody can check by eye. Hitting the budget
logs `E phase.budget` and increments `stats_.budget_hits`.

**The cost.** Callers lose the ability to ask "is it appearing or has it appeared?"
as a state query. They ask `page->animating()` instead, or they use the hooks. That
is a smaller surface, not a smaller capability — but it is a migration for any
caller that was reading a state enum by name.

**Evidence in a run.** The three-push walk in question 6 executes 19 phase steps for
4 accepted routes (`steps=19` at shutdown, `budget=0`), i.e. under five steps per
route against a ceiling of twelve.

---

## 3. Why do snapshots go through a four-slot arena instead of `lv_mem_alloc`?

**Because an out-of-memory inside a route call has nobody to report to, and the
arena turns that into an observable payload drop instead of a heap crash.**

`nav_conf.h`: `kSnapshotSlotBytes = 4096`, `kSnapshotSlots = 4`, so the arena is
16 KiB of static storage — the one place in the kernel where a fixed reservation is
large enough to be worth naming as a cost. `SnapshotStore` (`snapshot.h`,
`nav_snapshot.cpp`) hands out a slot, marks it busy, and on release memsets the
whole 4 KiB before returning it to the free list.

**Why not the allocator.** `push(name, payload)` is called from an event callback,
on the LVGL thread, in the middle of a UI interaction. If the payload copy can fail
because the heap is fragmented, then the route has a failure mode that the UI cannot
express cleanly: an allocation failure mid-transition. Allocating one payload per
push is fine on a desktop and is a coin flip on a device that has been running for
a week.

**What the arena buys, concretely:**

- A payload larger than 4 KiB, or a full arena, is a **dropped payload** — counted
  in `stats_.snapshot_drops` and logged as `E snap.stage name=… cause=arena_full
  used=…/4` while the route itself still runs (`take_snapshot()` returns `false`),
  not an allocation failure. The shutdown line prints that counter, so the drop is
  visible without a debugger.
- `stage_snapshot()` reuses a page's existing slot when the incoming payload has the
  same size, so a page that is pushed repeatedly with a same-shaped payload does not
  churn the arena (`I snap.stage mode=reuse`).
- Slots are cleared on release, so a page that forgets to take its payload cannot
  read the previous page's bytes. That is a security property bought with a memset.
- The 4 KiB memset on release costs about 40 µs on the host (`nav_snapshot.cpp`
  states it) against a 180 ms transition budget — three orders of magnitude of
  headroom, on the one code path where a copy is already happening.

**Costs, stated.** 16 KiB of `.bss` that a product which never passes a payload
still pays for. Only four pages can be parked with data at once. `take_snapshot()`
copies out and invalidates; there is no zero-copy handle. A product that needs to
hand a 40 KiB image between pages should pass a pointer or a flash address and do
its own lifetime management — the kernel is not a transport.

**Evidence.** Across the scripted walk, `drops=0`: the demo stages an 8-byte
payload for the detail page and takes it on build, so the arena is exercised but
never exhausted.

---

## 4. Why are transitions two tables instead of a `switch` per kind?

**Because the geometry is data, and a `switch` arm per kind is the code that gets
copied between projects verbatim.**

`nav_transition.cpp` holds `kGeometry[]` (10 rows: the nine named transitions plus
`None`) and `kStyles[]` (11 rows: the same nine plus `Global` and `None`). One row
is `{kind, axis, forward_in{from,to}, forward_out{from,to}, backward_in{from,to},
backward_out{from,to}}`, all in **panel units**, where `+1` means one panel width on
the horizontal axis, one panel height on the vertical axis, or full opacity on the
opacity axis. `resolve_transition()` multiplies by the extent taken from
`lv_disp_get_hor_res()/ver_res()`, which is why one table serves a 480×320 simulator
and a 320×240 panel with no second copy of the numbers — `--size 320x240` needs no
new code.

The old shape is named in the file's header comment: one case per kind, ~15 lines
each, 10 kinds. That is 150 lines whose only variation is four integers, and 150
lines is what gets copied into the next product and then diverges.

**The second table matters as much as the first.** Duration is separate from
geometry because retuning the *feel* of the UI is a one-number edit per transition —
`180` for slide-over, `220` for push, `160` for fade — and it does not require
touching a span. `duration_for()` also clips against `kMaxTransitionMs = 1000`
because a transition longer than a second reads to the user as a hang, and the clip
is a warning rather than a silent acceptance.

**Cost.** A transition whose geometry is not expressible as two linear spans cannot
be a row. A spring, a multi-stage curve, or anything that animates two properties at
once needs code, and the table does not pretend otherwise: the `curve` is a
per-request `lv_anim_path_cb_t`, so easing is already open, but *shape* is not. If a
later stage needs a real spring, it adds a second animator, not a row.

---

## 5. Why is the tracer a compile-time level plus a runtime mask instead of one flag?

**Because the two filters answer different questions and cost different things, and
one flag can only be one of them.**

`trace.h` documents three layers and they are genuinely three:

1. **Compile time** — `PAGEKIT_TRACE_LEVEL`, default 3. `NAV_LOG_AT` is
   `if constexpr`-guarded, so a level that is compiled out takes **its string
   literals** out of the image with it. That is the filter that saves flash, and it
   is the only one that can.
2. **Run time** — `trace_set_level()` and `trace_set_mask()`, a bit per
   `TraceModule` (`Registry, Router, Lifecycle, Gesture, Transition, Snapshot, Bus`).
   The demo exposes them as `--trace N` and `--mask 0x..`. A support call can raise
   verbosity on a device in the field without a rebuild; a developer can watch the
   gesture module alone while a router bug is what they are chasing.
3. **Sink** — `trace_set_sink()`. The demo shell paints the last two lines in the
   bottom panel zone; the default is stdout. A sink is what makes the same tracer
   usable on a board with a UART, a board with no UART, and a CI job.

**Why one flag fails.** A single on/off switch forces the choice between shipping
the debug strings (flash cost, on a target where the whole kernel is 8.6 KiB) and
being unable to raise verbosity in the field. A single *level* without a mask means
the module you need is buried in the module you do not. The mask is 4 bytes of
state and it is the difference between a log you can read and a log you scroll.

**The cost.** Three ways to silence a line means three ways to be surprised by a
missing line. The mitigation is shape, not configuration: every line is
`[uptime] level module.event field=value`, the event key is never a sentence, so a
missing line is noticed by its absence from a census —
`grep -oE '] [IWEDV] [a-z_]+\.[a-z_]+' | sort | uniq -c` — rather than by reading.
The demo's census over one walk is the table in question 6.

**Evidence that the layers are real.** The compile-time default is 3 — the header's
own default, and also the demo's (`main.cpp` starts at `int trace_level = 3`), so a
plain run is already filtered at compile time. The census in question 6 passes
`--trace 5` and still gets no `Debug`/`Verbose` lines, because the binary was built
with `PAGEKIT_TRACE_LEVEL` at 3 and those statements are not in the image. The runbook
in `docs/BUILD-NOTES.md` passes `--mask 0x08` to watch only the gesture module (bit 3).
Same binary in all three cases; two of them could not be done with one flag.

---

## 6. What does the caching policy cost in practice?

**Measured: 3 widget trees built for 4 accepted routes, and 1 page served warm from
the cache.** The measurement is a census of the trace, not an estimate.

```sh
SDL_VIDEODRIVER=dummy ./build/host-sdl/demos/sdl480x320/pagekit-sdl \
    --walkthrough --trace 5 --run-ms 4000 > /tmp/xt_walk.log
grep -oE '] [IWEDV] [a-z_]+\.[a-z_]+' /tmp/xt_walk.log | sed 's/^] //' \
  | sort | uniq -c | sort -rn
```

The route is `home → stats → route → (scripted back-swipe) → stats → home`, four
accepted switches. `phase.cache` appears **3** times — `home` (manual,
`keep_alive=1`), `stats` (manual, `keep_alive=1`), `route` (auto,
`keep_alive=1`). `phase.reuse name=stats cause=cached` appears **once**: the
back-swipe pops `route`, and `stats` comes back with its widget tree already built
and only `lv_obj_clear_flag(root, LV_OBJ_FLAG_HIDDEN)` to do (`build_root()`'s
warm path). `phase.release` appears 3 times: `route` at the pop, `stats` and `home`
at shutdown.

So the policy's cost is three builds where a no-cache kernel would do four, plus the
parked trees' RAM; and its benefit is that the one page the user returned to did not
re-run `on_build()`.

**Where the policy is decided**, and why it is two modes rather than one:

- A page with `auto_cache_` set keeps itself alive across a push and is **released
  when popped** — `pop()` logs `name=route cache=auto_disabled` and clears
  `keep_alive_` before the switch. Parking a page the user is explicitly walking away
  from is how a heap fills with dead trees.
- A page that manages its own cache keeps whatever it asked for. That is what a
  gallery page wants and what a detail page usually does not.

**What this does not measure.** There is no measurement of a long walk (30 routes) or
of peak pool occupancy, because the demo only has six pages and the walk is four
routes. A 30-route walk with revisits is the measurement that would test the eviction
policy rather than the hit path, and it needs a driver that revisits pages in a
pattern — see question 7, which needs the same kind of driver.

---

## 7. What does a route refusal cost?

**Partly answered: the cost of one refusal is fully known; the count under a re-entry
storm is not measured, and this section says why instead of inventing a number.**

`route_ready()` in `nav_router.cpp` is the whole mechanism:

```cpp
if (switch_timed_out()) {
    finish_switch_if_idle();
}
if (switching_) {
    ++stats_.refused;
    NAV_LOGW(TraceModule::Router, "busy", "request=ignored active=%s", active_name());
    return false;
}
return true;
```

One timeout check, one bool test, one counter increment, one warning line through the trace formatter,
one `false` returned to the caller. No allocation, no history mutation, no phase
step, no animation started. The caller learns "not accepted" from the return value
and can retry; the operator learns it from `refused` in the shutdown line and from
the `W route.busy` line.

**The one cost worth naming** is that the log line is not free: it is a `vsnprintf`
of `active_name()` on a path whose whole point is being called repeatedly under
contention. `PAGEKIT_TRACE_LEVEL`'s default of 3 keeps `Warn` (2) compiled in, so a
production image at level 2 still pays it per refused tap. If a storm ever shows up
in a profile, the fix is to make that one line conditional on the router's mask bit,
and this paragraph is the record that it is currently unconditional.

**Measured today:** the scripted walk refuses nothing — `routes=4 refused=0` — which
is the correct result and tells us nothing about contention. Refusals need two route
requests to overlap, and the demo never does that: `--auto` advances every 1400 ms
against a 180–220 ms transition, so consecutive requests cannot collide by
construction.

**The measurement this question needs** is a driver that routes from *inside* a
transition: a page whose `on_build()` (or an event callback fired during
`lv_timer_handler()`) calls `push()` N times in one frame, reporting
`refused = N − 1` and the wall-clock cost of the N calls. It is worth writing only
once, and it should be written **after** question 1's `dragging_` flag exists,
because the interesting storm is the mid-drag one: at that point `route_ready()`
refuses for two reasons and the measurement can separate them. Until then a storm
harness would measure a gate that the gesture path bypasses, which is a number that
would read as reassurance and mean nothing.

---

## 8. Why does the demo shell write its own SDL backend instead of using `lv_drivers`?

**Because the surface this demo needs is four callbacks, and `lv_drivers` arrives
with a configuration surface larger than the code it would replace.**

`demos/sdl480x320/host_display.cpp` is 341 lines, with a 110-line header in front of
it, and it provides exactly: a
display driver with one flush callback, an input driver with one pointer read
callback, a tick fed from SDL's millisecond clock, and a screenshot taken from a
shadow copy of the flushed pixels. `docs/BUILD-NOTES.md` records it as "341 lines in
`demos/sdl480x320/host_display.cpp`, verified against both the `cocoa` and the
`dummy` SDL video driver".

**What the alternative costs.** `lv_drivers` is a separate repository with its own
`lv_drv_conf.h` (every driver guarded by a `USE_*` macro), its own directory layout —
the v8 branch is `display/`, `indev/`, `gtkdrv/` — and its SDL driver expects the
`USE_SDL` / `USE_WIN32DRV` / `USE_EVDEV` switch set. Pulling that tree in, together
with `lv_fs_if` and a board `HAL/`, and compiling one binary out of everything,
which is why it needs `filter-out` in its makefile. This build has none of those, and
`docs/BUILD-NOTES.md` has a section on each of the three as "verified absent".

**The specific thing the custom backend buys** is the shadow frame buffer. Under
`SDL_VIDEODRIVER=dummy` nothing is rendered, so reading back from the renderer would
give garbage; the panel instead copies every flushed area into its own buffer, so
`--shot` produces a real 480×320 BMP in a headless session. That is what lets the
whole demo — router, phase machine, gesture, screenshot — run unattended in CI with
no window server. A stock driver does not have that property.

**Costs, stated.** No `evdev`, no `fbdev`, no GTK, no Win32: this backend only knows
SDL. A product that wants a real framebuffer driver takes `lv_drivers` back and
should expect to re-examine the three switches above. The demo also cannot be a
deliverable of its own — it demonstrates the kernel, and its backend is not a
library.

---

## 9. Why is the panel partitioned into three fixed zones rather than laid out per page?

**Because the failure it prevents was real, it was found from a screenshot, and a
boundary that two files each compute is a boundary that will disagree.**

`board/board_sim.h` declares the whole panel once as horizontal bands — status 0–24,
header 24–88, card 92–200, hint 204–222, **button row 226–270**, **ticker 272–320** —
and the three zones are: chrome/status at the top, page content in the middle, one
overlay at the bottom. Then it turns the arrangement into a build failure with seven
`#error` guards:

```c
#if (PAGEKIT_BUTTON_TOP + PAGEKIT_BUTTON_HEIGHT) > PAGEKIT_TICKER_TOP
#error "layout: the button row reaches into the trace ticker - buttons must stay readable"
#endif
```

**Why per-page layout loses.** The shell owns the ticker; the page owns its buttons.
If each page decides where its bottom is, then the shell's ticker and the page's
button row are two independent computations of one boundary, and the failure mode is
not a crash — it is a log line printed over a button, which is a screenshot nobody
re-reads. That is precisely what happened: the ticker and the counters shared a line
until it was fixed, and the fix was to give the bottom zone exactly one widget.

**The two supporting rules matter as much as the bands.** Both overlay labels have a
fixed width and `LV_LABEL_LONG_CLIP` with an ellipsis (`PAGEKIT_TICKER_TEXT_WIDTH`,
`PAGEKIT_STATUS_TEXT_WIDTH = 336`), because an auto-width label grows with its text —
which is the other way a line ends up somewhere it was never laid out for. The status
strip shares its row with the `pagekit <sha>` version string, so its budget is
"what is left", spelled as a number.

**Cost.** The layout is a desktop-window layout: it assumes 480×320, and the bands
are header macros rather than a layout engine, so a 320×240 panel needs the bands
re-derived by hand — the `#error`s will catch an overlap but they cannot invent
proportions. A page that wants a full-bleed layout cannot have one. That is the trade
for a partition where "the buttons are readable" is checked by the compiler.

**Evidence.** `docs/shot-fixed.png` is the settled `home` frame from this tree:
three buttons fully inside their zone, two trace lines below them, nothing
overlapping. It is referenced from the runbook section of `docs/BUILD-NOTES.md` with
the command that reproduces it.

---

## Where the nine stand

| # | Question | State | Evidence |
|---|---|---|---|
| 1 | two button rows during a push | **answered**, guard not written | mid-drag frame; `route_ready()` |
| 2 | six phases vs eight states | answered | `page_node.h`, `step()`, `kAdvanceBudget` |
| 3 | four-slot snapshot arena | answered | `nav_snapshot.cpp`, `drops=0` |
| 4 | two transition tables | answered | `kGeometry[10]`, `kStyles[11]` |
| 5 | compile-time level + runtime mask | answered | `trace.h`, `--mask 0x08` |
| 6 | caching cost | answered, measured | 3 builds / 1 reuse over 4 routes |
| 7 | route refusal cost | **partly answered** | mechanism read; storm count unmeasured |
| 8 | own SDL backend | answered | `host_display.cpp`, absent-dependency list |
| 9 | three fixed zones | answered | `board_sim.h`, 7 `#error` guards |

Two follow-ups are owed and neither is a paragraph away:

1. `Navigator::dragging_`, so a mid-gesture tap is refused (question 1).
2. A storm driver — route N times from inside a transition, and from inside a drag
   once (1) exists — to turn question 7's mechanism into a count (question 7).
