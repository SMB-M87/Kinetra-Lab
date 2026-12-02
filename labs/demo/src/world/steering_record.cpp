#include "demo/world/steering_record.h"

namespace demo {

void SteeringRecord::record_forces(bool record) {
    records_forces_ = record;
    if (!record)
        for (auto &entry : entries_)
            entry.forces.reset();
}

void SteeringRecord::record_aids(AidedBodies bodies) {
    aided_ = bodies;
    if (bodies == AidedBodies::none)
        for (auto &entry : entries_)
            entry.aids.reset();
}

void SteeringRecord::begin_tick(std::span<const kinetra::BodyHandle> movers,
                                std::optional<kinetra::BodyHandle> selected) {
    avoidance_limited_ = 0;
    entries_.clear();
    if (records_forces_ || aided_ != AidedBodies::none)
        for (const auto mover : movers) {
            if (mover.slot >= entries_.size())
                entries_.resize(mover.slot + 1);
            entries_[mover.slot].body = mover;
        }
    aided_body_ = aided_ == AidedBodies::selected ? selected : std::nullopt;
}

void SteeringRecord::forget() {
    entries_.clear();
}

} // namespace demo
