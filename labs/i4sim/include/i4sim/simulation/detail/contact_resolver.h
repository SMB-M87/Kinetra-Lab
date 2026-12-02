#pragma once
#include "i4sim/simulation/detail/floor_plan.h"
#include "i4sim/simulation/detail/motion_geometry.h"
#include "i4sim/simulation/detail/motion_tick.h"

#include <kinetra/simulation/broad_phase.h>
#include <kinetra/simulation/contacts.h>
#include <kinetra/simulation/math.h>
#include <kinetra/simulation/physics.h>

#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace i4sim::detail {
/// Contacts, the last system of a motion tick: finds the movers that touch another mover or
/// a border once every mover has moved, counts the contacts and pushes the bodies apart.
///
/// Contacts are counted before they are resolved, and pairs are found on the bodies as the
/// movers left them, so resolving one pair never changes which pairs follow. A mover pair or
/// mover-border pair that keeps touching counts as one contact for as long as it lasts, and
/// a contact that starts is a `contact` event in the log: Kinetra's `ContactTracker` tells
/// which pairs started touching. It keeps the tracker, the counters and its search buffers
/// from tick to tick.
class ContactResolver {
  public:
    /// Counts and resolves the contacts of this tick: sets each mover's `contacting`, adds
    /// its `collision_ticks`, and clears the leftover move (`RouteProgress::carry`) of a mover
    /// a contact moved.
    void run(MotionTick &tick);

    /// Contacts that started, over the whole run: a mover pair or mover-border pair that keeps
    /// touching counts once.
    std::uint64_t collisions() const { return collisions_; }
    /// Ticks summed over all touching mover and mover-border pairs.
    std::uint64_t contact_ticks() const { return contact_ticks_; }

  private:
    /// Which pairs touch, from tick to tick, by id: a mover's index, or `movers + border
    /// index` for a border. It tells which contacts started in a tick.
    kinetra::ContactTracker tracker_;
    std::uint64_t contact_ticks_{}, collisions_{};
    /// Storage that run() refills every tick, so a tick allocates no bounds or contact list:
    /// the movers' bounds and touching pairs after they moved, and the bodies as they moved
    /// once the tick resolves a contact.
    std::vector<kinetra::Body> integrated_;
    std::vector<kinetra::Aabb> boxes_;
    std::vector<kinetra::ContactPair> touching_;
    /// The movers' bounds after they moved, by mover index.
    kinetra::BoundsCache boxes_of_;
    /// Per mover, the candidates of the borders it may touch.
    std::vector<BorderCandidates> borders_;
    /// The buffer of the border queries: one mover's list replaces the last one's.
    std::vector<std::size_t> ids_;
    /// Where contact resolution last saw a mover, as its body was before the tick's contacts,
    /// and what follows from it: how near a border's segment must be to touch the body
    /// (`reach`, in millimeters) and how far around the body the border index is asked for
    /// such borders (`limit`), both from `half_extents`. Once the mover stood there for a
    /// second tick (`listed`), `borders` are the borders of its area whose segment lies
    /// within reach, ascending.
    struct NearBorders {
        bool valid{}, listed{};
        kinetra::Vec2 position, half_extents;
        float reach{}, limit{};
        std::vector<std::size_t> borders;
        /// The square in which a border within `reach` has its bounding box.
        kinetra::Aabb area() const {
            return {position - kinetra::Vec2{limit, limit}, position + kinetra::Vec2{limit, limit}};
        }
    };
    std::vector<NearBorders> near_;
    /// Fills `near.borders` for mover `mover`, which stands at `near.position`.
    void list_borders(const FloorPlan &floor, std::size_t mover, NearBorders &near);
    /// The pairs `(i, j > i)` of `boxes` that overlap, ascending, found by sweeping the boxes
    /// sorted by their left edge, or by testing every pair when `finite_boxes` is false.
    /// `sweep_order_` keeps that order from tick to tick; `pairs_` is the result's storage.
    const std::vector<std::pair<std::size_t, std::size_t>> &
    overlapping_pairs(const std::vector<kinetra::Aabb> &boxes, bool finite_boxes);
    std::vector<std::size_t> sweep_order_;
    std::vector<std::pair<std::size_t, std::size_t>> pairs_;
};
} // namespace i4sim::detail
