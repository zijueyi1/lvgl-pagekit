/*
 * nav_snapshot.cpp - payload arena and the page side of it
 *
 * Responsibility: hand out fixed slots, clear them on release, and let a page
 * copy its payload out exactly once.
 * Does not: interpret the payload, or decide whether a route may carry one.
 * Called by: Navigator::stage_snapshot() and PageNode::on_build().
 * Context: LVGL thread; not reentrant, no locks.
 *
 * Clearing a slot on release costs 4 KiB of memset per page switch that carried a
 * payload. That is ~40 us on the host and well under the 180 ms transition
 * budget, and it buys the property that a page which forgets to take its payload
 * cannot read another page's leftovers.
 */
#include <cstring>

#include "pagekit/trace.h"
#include "pagekit/navigator.h"
#include "pagekit/snapshot.h"

namespace pagekit {

void* SnapshotStore::reserve(std::size_t bytes)
{
    if (bytes == 0 || bytes > kSlotBytes) {
        return nullptr;
    }

    for (uint8_t i = 0; i < kSlots; ++i) {
        if (!busy_[i]) {
            busy_[i] = true;
            ++used_;
            return slots_[i];
        }
    }

    return nullptr;
}

void SnapshotStore::release(void* slot)
{
    if (slot == nullptr) {
        return;
    }

    for (uint8_t i = 0; i < kSlots; ++i) {
        if (static_cast<void*>(slots_[i]) != slot) {
            continue;
        }
        if (busy_[i]) {
            busy_[i] = false;
            --used_;
            std::memset(slots_[i], 0, kSlotBytes);
        }
        return;
    }

    NAV_LOGE(TraceModule::Snapshot, "release", "ptr=%p cause=not_owned", slot);
}

bool PageNode::take_snapshot(void* dst, std::size_t bytes)
{
    if (incoming_.data == nullptr) {
        NAV_LOGW(TraceModule::Snapshot, "take", "name=%s cause=absent",
             name_ != nullptr ? name_ : "?");
        return false;
    }

    if (incoming_.bytes != bytes) {
        NAV_LOGW(TraceModule::Snapshot, "take", "name=%s want=%u have=%u cause=size_mismatch",
                 name_ != nullptr ? name_ : "?", static_cast<unsigned>(bytes),
                 static_cast<unsigned>(incoming_.bytes));
        return false;
    }

    std::memcpy(dst, incoming_.data, bytes);

    if (owner_ != nullptr) {
        owner_->release_snapshot(&incoming_);
    } else {
        incoming_.data = nullptr;
        incoming_.bytes = 0;
    }

    return true;
}

void Navigator::release_snapshot(Snapshot* snapshot)
{
    if (snapshot == nullptr || snapshot->data == nullptr) {
        return;
    }
    snapshots_.release(snapshot->data);
    snapshot->data = nullptr;
    snapshot->bytes = 0;
}

}  // namespace pagekit
