#include "demo/world/steering_record.h"

namespace demo {

void SteeringRecord::record_forces(bool record) {
    records_forces_ = record;
    if (!record)
        forces_.clear();
}

void SteeringRecord::record_aids(AidedBodies bodies) {
    aided_ = bodies;
    if (bodies == AidedBodies::none)
        aids_.clear();
}

void SteeringRecord::begin_tick(std::size_t moving_count, std::optional<std::size_t> selected) {
    avoidance_limited_ = 0;
    if (records_forces_)
        forces_.assign(moving_count, std::nullopt);
    if (aided_ != AidedBodies::none)
        aids_.assign(moving_count, std::nullopt);
    aided_body_ = aided_ == AidedBodies::selected ? selected : std::nullopt;
}

void SteeringRecord::forget() {
    forces_.clear();
    aids_.clear();
}

} // namespace demo
