/*
 * pagekit/nav_conf.h - compile-time budget of the navigation kernel
 *
 * Responsibility: every number the kernel's behaviour depends on, in one place,
 * so a product can retune capacity without reading the implementation.
 * Does not: hold runtime state (see Navigator for that).
 * Called by: every kernel translation unit.
 * Context: constants only, no memory, no side effects.
 *
 * Why these are `constexpr` and not build options: a firmware image should fail
 * to compile when someone asks for a pool the RAM budget cannot hold, not at the
 * first push on a customer's desk. The static_asserts at the bottom are the
 * contract.
 */
#ifndef PAGEKIT_NAV_CONF_H
#define PAGEKIT_NAV_CONF_H

#include <cstddef>
#include <cstdint>

namespace pagekit {

/* Pages that can exist at once: installed, cached, or on the history. Eight
 * covers the demo shell (six screens plus two spares) and a 480x320 frame: each
 * parked page costs its widget tree, not a framebuffer. */
inline constexpr uint8_t kPoolCapacity = 8;

/* Navigation depth, root included. Overflow drops the oldest intermediate page
 * instead of growing the stack: a heap-allocated history is how a navigation
 * kernel ends up with an allocation failure path on a device that has no
 * allocator left. */
inline constexpr uint8_t kHistoryDepth = 6;

/* One snapshot slot per page that can be parked with data. The arena is fixed at
 * compile time; payloads larger than a slot or arriving when full are dropped
 * (and logged in `stats_.snapshot_drops`) rather than malloc'd, because an
 * out-of-memory path inside a route call cannot be reported safely. */
inline constexpr size_t kSnapshotSlotBytes = 4096;
inline constexpr uint8_t kSnapshotSlots = 4;

/* Upper bound on phase steps a single settle() may take. Six phases with one
 * animation wait between them needs four; twelve leaves room for hooks that
 * re-enter the router once. Hitting it is a bug, not a slow frame. */
inline constexpr uint16_t kAdvanceBudget = 12;

/* Release prediction: each sampled drag vector keeps 80% of its magnitude when
 * projected forward, i.e. 20% is thrown away per iteration. Tuned so a 60 px
 * flick on a 480 px panel crosses the half-screen commit threshold. */
inline constexpr int32_t kDragThrowPercent = 20;
inline constexpr int32_t kDragPercentBase = 100;

/* Default transition length. Used when a page names a transition but no duration,
 * and as the global default. */
inline constexpr uint16_t kDefaultTransitionMs = 180;

/* Longest transition a page may request. Anything above this reads as a watchdog
 * reset to the user, so it is clipped with a warning instead. */
inline constexpr uint16_t kMaxTransitionMs = 1000;

/* How deep the build-time event-bubble walk goes. Pages are shallow (root ->
 * container -> widget); six levels leaves room and makes an accidental cycle
 * impossible. */
inline constexpr uint8_t kMaxBubbleDepth = 6;

/* Name reported for "there is no previous page". */
inline constexpr const char* kNoPage = "none";

static_assert(kPoolCapacity >= 4, "a pool smaller than 4 pages cannot host a gallery");
static_assert(kHistoryDepth >= 2, "the history needs at least a root and one pushed page");
static_assert(kHistoryDepth <= kPoolCapacity, "history cannot be deeper than the pool");
static_assert(kSnapshotSlots >= 1, "at least one snapshot slot is required");
static_assert(kSnapshotSlotBytes >= 64, "a snapshot slot below 64 bytes is never useful");
static_assert(kAdvanceBudget >= 6, "the phase machine needs one step per phase");
static_assert(kDragThrowPercent > 0 && kDragThrowPercent < kDragPercentBase,
              "the throw factor must keep a positive fraction of the drag vector");
static_assert(kDefaultTransitionMs <= kMaxTransitionMs, "the default must be a legal request");

}  // namespace pagekit

#endif /* PAGEKIT_NAV_CONF_H */
