#include "i4sim/simulation/detail/motion_geometry.h"

#include <stdexcept>

namespace i4sim::detail {
using namespace kinetra;
namespace {
/// How much wider, in millimeters on each side, a mover's border query is than the area it
/// needs: the borders it finds serve until the mover's area leaves the wider square, which
/// at the default 2 mm per step is at least 16 steps later.
constexpr float border_slack_mm = 32;
} // namespace

Aabb MoverBoxes::of(std::size_t mover, const Body &body) {
    // The bounds of a box depend on its position, extents and angle alone: a mover that stands
    // still keeps them from tick to tick. Other shapes are not remembered.
    if (body.shape != Shape::box)
        return bounds(body);
    // An unrotated box's axes are exactly (1, 0) and (-0, 1), so kinetra::bounds() projects
    // its half extents unchanged: the box is its position plus and minus them, bit for bit.
    if (body.angle == 0)
        return {body.position - body.half_extents, body.position + body.half_extents};
    if (known_.size() <= mover)
        known_.resize(mover + 1);
    auto &known = known_[mover];
    if (!known.valid || known.position != body.position || known.half_extents != body.half_extents ||
        known.angle != body.angle) {
        known = {true, body.position, body.half_extents, body.angle, bounds(body)};
    }
    return known.box;
}

const std::vector<std::size_t> &candidates(const FloorPlan &floor, BorderCandidates &known, Aabb area,
                                           std::vector<std::size_t> &exact) {
    if (known.covers(area))
        return known.ids;
    const Vec2 slack{border_slack_mm, border_slack_mm};
    const Aabb wide = area.expanded(slack);
    try {
        floor.border_index().query(wide, known.ids);
    } catch (const std::invalid_argument &) {
        // A square the index rejects only for its size: the exact query then decides, and
        // throws as it did for an area it rejects too.
        known.valid = false;
        floor.border_index().query(area, exact);
        return exact;
    }
    known.valid = true;
    known.wide = wide;
    return known.ids;
}

void borders_in(const FloorPlan &floor, BorderCandidates &known, Aabb area,
                std::vector<std::size_t> &result) {
    const auto &from = candidates(floor, known, area, result);
    if (&from == &result)
        return;
    // The index returns exactly the boxes that overlap a query, so the wider square's borders
    // whose boxes overlap `area` are the ones a query of `area` returns, in the same order.
    const auto boxes = floor.border_boxes();
    result.clear();
    for (const std::size_t id : from)
        if (boxes[id].overlaps(area))
            result.push_back(id);
}
} // namespace i4sim::detail
