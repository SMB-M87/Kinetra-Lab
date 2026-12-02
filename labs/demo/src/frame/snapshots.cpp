#include "demo/frame/snapshots.h"

namespace demo {
namespace {
std::vector<Pose> poses(const kinetra::World &world) {
    std::vector<Pose> result;
    result.reserve(world.bodies().size());
    for (const auto &body : world.bodies())
        result.push_back({body.position, body.angle});
    return result;
}
} // namespace

void TickSnapshots::take_before(const kinetra::World &world) {
    before_ = poses(world);
}

void TickSnapshots::take_after(const kinetra::World &world) {
    after_ = poses(world);
}

void TickSnapshots::restart(const kinetra::World &world) {
    before_ = after_ = poses(world);
}

Pose TickSnapshots::presented(const kinetra::World &world, std::size_t id, float blend) const {
    const auto &body = world.body(id);
    const Pose exact{body.position, body.angle};
    if (id >= after_.size() || id >= before_.size())
        return exact;
    // Anything but the last tick moved this body, or the id now names another body.
    const auto &after = after_[id];
    if (after.position != body.position || after.angle != body.angle)
        return exact;
    const auto &before = before_[id];
    return {kinetra::lerp(before.position, body.position, blend),
            kinetra::lerp_angle(before.angle, body.angle, blend)};
}

} // namespace demo
