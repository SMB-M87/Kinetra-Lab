#include "demo/frame/snapshots.h"

namespace demo {

std::vector<TickSnapshots::Taken> TickSnapshots::poses(const kinetra::World &world) {
    std::vector<Taken> result;
    result.reserve(world.bodies().size());
    for (std::size_t i = 0; i < world.bodies().size(); ++i) {
        const auto &body = world.body(i);
        result.push_back({world.handle(i), {body.position, body.angle}});
    }
    return result;
}

void TickSnapshots::take_before(const kinetra::World &world) {
    before_ = poses(world);
}

void TickSnapshots::take_after(const kinetra::World &world) {
    after_ = poses(world);
}

void TickSnapshots::restart(const kinetra::World &world) {
    before_ = after_ = poses(world);
}

Pose TickSnapshots::presented(const kinetra::World &world, kinetra::BodyHandle body, float blend) const {
    const std::size_t index = world.index(body);
    const auto &simulated = world.body(index);
    const Pose exact{simulated.position, simulated.angle};
    // A removal since the tick moved this body to another index, or the snapshots lack it.
    if (index >= after_.size() || index >= before_.size() || after_[index].body != body ||
        before_[index].body != body)
        return exact;
    // Anything but the last tick moved this body.
    const auto &after = after_[index].pose;
    if (after.position != simulated.position || after.angle != simulated.angle)
        return exact;
    const auto &before = before_[index].pose;
    return {kinetra::lerp(before.position, simulated.position, blend),
            kinetra::lerp_angle(before.angle, simulated.angle, blend)};
}

} // namespace demo
