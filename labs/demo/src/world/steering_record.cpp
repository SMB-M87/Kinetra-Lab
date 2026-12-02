#include "demo/world/steering_record.h"

namespace demo {

void SteeringRecord::record_forces(bool record) {
    records_forces_ = record;
    if (!record) {
        for (auto &entry : entries_)
            entry.forces.reset();
        filled_forces_ = false;
    }
}

void SteeringRecord::record_aids(AidedBodies bodies) {
    aided_ = bodies;
    if (bodies == AidedBodies::none) {
        for (auto &entry : entries_)
            entry.aids.reset();
        filled_aids_ = AidedBodies::none;
        aided_body_.reset();
    }
}

void SteeringRecord::begin_tick(std::span<const kinetra::BodyHandle> movers,
                                std::optional<kinetra::BodyHandle> selected) {
    avoidance_limited_ = 0;
    restart(movers, selected);
}

void SteeringRecord::restart(std::span<const kinetra::BodyHandle> movers,
                             std::optional<kinetra::BodyHandle> selected) {
    entries_.clear();
    filled_forces_ = records_forces_;
    filled_aids_ = aided_;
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
