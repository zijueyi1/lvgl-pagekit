/*
 * pagekit/snapshot.h - the payload a page inherits from its caller
 *
 * Responsibility: describe a page-to-page payload and own the fixed arena that
 * backs it.
 * Does not: know what the bytes mean; a page decides that in on_build().
 * Called by: Navigator (staging a route) and PageNode (taking it).
 * Context: single-threaded; the arena is not reentrant.
 *
 * The arena exists because the obvious implementation - allocate on push, free
 * on take - puts a `malloc` in the middle of a route call. On a device that has
 * already fragmented its heap, that failure lands inside a transition and there is
 * nothing left to render an error with. A fixed arena turns an exhausted or
 * oversized payload into a dropped snapshot (`stats_.snapshot_drops` + error log)
 * while the route itself continues and `take_snapshot()` returns false.
 */
#ifndef PAGEKIT_SNAPSHOT_H
#define PAGEKIT_SNAPSHOT_H

#include <cstddef>
#include <cstdint>

#include "pagekit/nav_conf.h"

namespace pagekit {

/* A borrowed view of a payload. The producer keeps ownership of `data`; the
 * kernel only ever reads `bytes` worth of it. */
struct Snapshot {
    void* data = nullptr;
    std::size_t bytes = 0;
};

/* Fixed slot arena. Slots are handed out first-fit and never merged: a page that
 * arrives with a payload holds its slot until it takes the payload with
 * PageNode::take_snapshot(), which is the same instant the page is built. */
class SnapshotStore {
public:
    /* Reserve a slot of `bytes`. Returns null when the payload is bigger than a
     * slot or every slot is taken - both are refusals, not errors to recover
     * from inside the caller. */
    void* reserve(std::size_t bytes);

    /* Give a slot back. Passing null is a no-op. */
    void release(void* slot);

    uint8_t used() const { return used_; }
    uint8_t capacity() const { return kSlots; }

private:
    static constexpr uint8_t kSlots = kSnapshotSlots;
    static constexpr std::size_t kSlotBytes = kSnapshotSlotBytes;

    /* 16-byte alignment: payloads in practice are structs holding pointers and
     * 64-bit counters, and a misaligned uint64_t is a fault on the target. */
    alignas(16) uint8_t slots_[kSlots][kSlotBytes] = {};
    bool busy_[kSlots] = {};
    uint8_t used_ = 0;
};

}  // namespace pagekit

#endif /* PAGEKIT_SNAPSHOT_H */
