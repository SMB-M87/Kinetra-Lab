#pragma once
#include "i4sim/simulation/detail/goals.h"
#include "i4sim/simulation/detail/production.h"
#include "i4sim/simulation/motion_aids.h"

#include <kinetra/simulation/avoidance.h>
#include <kinetra/simulation/math.h>
#include <kinetra/simulation/physics.h>
#include <kinetra/simulation/right_of_way.h>
#include <kinetra/simulation/spatial_grid.h>
#include <kinetra/simulation/stall_detector.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

namespace i4sim::detail {
/// One movement tick for every mover: route following, traffic and passing coordination,
/// steering under the selected profile, integration, arrival, and contact resolution.
///
/// Every mover steers against the same snapshot of the bodies taken before anyone moves,
/// so the result does not depend on mover order. Contacts are counted before they are
/// resolved: a pair that keeps touching counts as one contact for as long as it lasts.
class MotionStep {
  public:
    /// Moves all movers by one tick. Adds each mover's travelled distance to its product.
    void run(Goals &goals, Production &production);

    /// Contacts that started, over the whole run: a mover pair or mover-border pair that keeps
    /// touching counts once.
    std::uint64_t collisions() const { return collisions_; }
    /// Ticks summed over all touching mover and mover-border pairs.
    std::uint64_t contact_ticks() const { return contact_ticks_; }
    /// Movers whose reciprocal avoidance was infeasible or overridden in the last tick.
    std::size_t avoidance_limited() const { return avoidance_limited_; }
    /// SAFETY STOP: stops that started, over the whole run, and ticks summed over every
    /// mover that the safety stop shortened. A mover stopped in consecutive ticks counts once;
    /// each stop is a tick in which steering would have let it touch.
    std::uint64_t safety_stops() const { return safety_stops_; }
    std::uint64_t safety_stop_ticks() const { return safety_stop_ticks_; }
    /// Whether steering fills the diagnostic parts of each mover's forces
    /// (Simulation::diagnose_forces()).
    void diagnose_forces(bool enabled) { diagnose_forces_ = enabled; }
    bool diagnosing_forces() const { return diagnose_forces_; }
    /// Which movers' aids steering records (Simulation::record_aids()), and what it recorded:
    /// what mover `mover`'s steering took into account in the last tick, while it is aided.
    /// Null for a mover that did not steer in that tick (held, standing, a manual target it
    /// reached) or is not aided, and while nothing is recorded. Valid until the next tick.
    void record_aids(AidedMovers movers, std::optional<std::size_t> selected) {
        aided_ = movers;
        aided_mover_ = selected;
        if (movers == AidedMovers::none)
            aids_.clear();
    }
    const MoverAids *aids(std::size_t mover) const {
        return mover < aids_.size() && aids_[mover] ? &*aids_[mover] : nullptr;
    }
    /// Ends every right of way at once, with an event per holder; for turning RIGHT OF WAY off
    /// or choosing a profile that ignores it.
    void end_right_of_way(Fleet &fleet, std::uint64_t tick, EventLog &log);

  private:
    /// What one mover steers around: nearby movers from the snapshot and their indices, the
    /// same movers as avoidance agents (Reciprocal only), and nearby borders followed by its
    /// stop lines; `border_ids` index `Simulation::floor_plan().borders()` for the first entries of `edges`.
    struct Surroundings {
        std::vector<kinetra::ValidBody> neighbors;
        std::vector<std::size_t> neighbor_ids;
        std::vector<kinetra::AvoidanceAgent> agents;
        std::vector<kinetra::Segment> edges;
        std::vector<std::size_t> border_ids;
        /// Half the side of the square in which movers were taken, and the distance within
        /// which borders were.
        float reach{}, border_limit{};
    };
    /// Touching pairs of the last tick, ascending; a border is `movers + border index`.
    std::vector<std::pair<std::size_t, std::size_t>> contacts_;
    std::uint64_t contact_ticks_{}, collisions_{};
    std::size_t avoidance_limited_{};
    bool diagnose_forces_{};
    AidedMovers aided_{AidedMovers::none};
    std::optional<std::size_t> aided_mover_;
    /// Per mover, while aided_ is not none: the aids of the last tick.
    std::vector<std::optional<MoverAids>> aids_;
    std::uint64_t safety_stops_{}, safety_stop_ticks_{};
    /// Per mover, the last tick in which the safety stop shortened its move, plus one; zero
    /// before the first.
    std::vector<std::uint64_t> stopped_until_;
    /// RIGHT OF WAY: which pushed-back movers the others do not count on to make room.
    kinetra::RightOfWay right_of_way_;
    /// Whether right_of_way_ may hold a grant: it has stepped since it was last cleared. With
    /// RIGHT OF WAY off, as by default, it never does, and the tick skips asking per mover.
    bool right_of_way_stepped_{};
    /// Per mover, the direction in which it clears the leg of a head-on holder that RIGHT OF
    /// WAY names it for, decided at the start of the tick; empty when it yields to none.
    std::vector<std::optional<kinetra::Vec2>> clearing_;

    /// Grants and ends rights of way from the state at the end of the last tick, and logs it.
    void update_right_of_way(Goals &goals);

    static bool follow_route(Goals &goals, std::size_t mover);
    /// Fills `around` with mover `mover`'s neighbors and nearby borders, reusing its storage
    /// and `ids`, the buffer of spatial queries: one mover's lists replace the last one's.
    void surroundings(const Goals &goals, std::size_t mover, const std::vector<kinetra::Body> &snapshot,
                      const kinetra::SpatialGrid &index, Surroundings &around, std::vector<std::size_t> &ids);
    /// The borders that a query of the floor's border index over a wider square found, kept for
    /// the areas inside it.
    struct BorderCandidates {
        bool valid{};
        kinetra::Aabb wide;
        std::vector<std::size_t> ids;
        /// Whether `ids` serve `area`: it lies inside the square they were found for.
        bool covers(kinetra::Aabb area) const {
            return valid && area.min.x >= wide.min.x && area.min.y >= wide.min.y &&
                   area.max.x <= wide.max.x && area.max.y <= wide.max.y;
        }
    };
    /// Borders, ascending, among them every border whose box overlaps `area`. They are
    /// `known.ids`, which a query of the floor's border index refills, for a square wider than
    /// `area`, only when `area` leaves the one it holds. When the index rejects the wider
    /// square, `known` is invalid and they are what the exact query writes into `exact`,
    /// which throws for an area the index rejects too.
    static const std::vector<std::size_t> &candidates(const FloorPlan &floor, BorderCandidates &known,
                                                      kinetra::Aabb area, std::vector<std::size_t> &exact);
    /// Writes into `result` what `floor.border_index().query(area, result)` writes: the borders
    /// whose boxes overlap `area`, ascending, picked from candidates().
    static void borders_in(const FloorPlan &floor, BorderCandidates &known, kinetra::Aabb area,
                           std::vector<std::size_t> &result);
    /// Per mover, the candidates of its steering borders in surroundings() and of the borders
    /// it may touch in resolve_contacts().
    std::vector<BorderCandidates> steering_borders_, contact_borders_;
    /// Storage that surroundings() reuses from mover to mover and tick to tick, so a tick
    /// allocates no lists per mover.
    Surroundings around_;
    std::vector<std::size_t> ids_;
    /// Storage that run() and resolve_contacts() refill every tick, so a tick allocates no
    /// snapshot, bounds, mover index or contact list: the bodies and their bounds before the
    /// movers move, the index over those bounds (made for the floor's cell size), and the
    /// bounds and touching pairs after they moved, with the bodies as they moved once the
    /// tick resolves a contact.
    std::vector<kinetra::Body> snapshot_, integrated_;
    /// The snapshot's bodies as valid bodies, kept from tick to tick: each is assigned once in
    /// a tick, when it first becomes a neighbor, with assign_valid(), which checks only what
    /// changed since the tick it was last read in. `valid_in_` holds the run() of that tick,
    /// counted by `run_` from one, so a new mover's zero matches none.
    std::vector<kinetra::ValidBody> valid_snapshot_;
    std::vector<std::uint64_t> valid_in_;
    std::uint64_t run_{};
    /// Per mover, its own body as steering last took it, assigned the same way.
    std::vector<kinetra::ValidBody> valid_agents_;
    /// The neighbors as plain bodies, for the experimental RVO profile's tangent steering.
    std::vector<kinetra::Body> plain_neighbors_;
    std::vector<kinetra::Aabb> boxes_, contact_boxes_;
    std::optional<kinetra::SpatialGrid> index_;
    float index_cell_{};
    std::vector<std::pair<std::size_t, std::size_t>> current_;
    /// The movers as RIGHT OF WAY sees them, refilled every tick.
    std::vector<kinetra::StallMover> stall_movers_;
    void choose_acceleration(const Goals &goals, Mover &mover, const kinetra::Body &start,
                             const Surroundings &around, Vec2 target, bool arrival);
    /// `around.neighbors` as plain bodies, in plain_neighbors_.
    const std::vector<kinetra::Body> &plain_neighbors(const Surroundings &around);
    void integrate(Goals &goals, Production &production, std::size_t mover, const Surroundings &around,
                   bool controlled);
    /// SAFETY STOP: the part of `move` that mover `mover` can travel this tick without coming
    /// closer than `safety_gap_mm` to a neighbor, as it stands now, or a border. Sets
    /// `blocker` to the neighbor, or `movers + border index` for a border, that shortened it.
    Vec2 safe_move(const Goals &goals, std::size_t mover, Vec2 move, const Surroundings &around,
                   std::optional<std::size_t> &blocker) const;
    /// `kinetra::bounds(body)` for mover `mover`'s body: an unrotated box's directly, a rotated
    /// box's remembered per mover until its position, extents or angle change.
    struct KnownBox {
        bool valid{};
        Vec2 position, half_extents;
        float angle{};
        kinetra::Aabb box;
    };
    std::vector<KnownBox> boxes_of_;
    kinetra::Aabb box_of(std::size_t mover, const kinetra::Body &body);
    /// Where contact resolution last saw a mover, as its body was before the tick's contacts,
    /// and what follows from it: how near a border's segment must be to touch the body
    /// (`reach`, in millimeters) and how far around the body the border index is asked for
    /// such borders (`limit`), both from `half_extents`. Once the mover stood there for a
    /// second tick (`listed`), `borders` are the borders of its area whose segment lies
    /// within reach, ascending.
    struct NearBorders {
        bool valid{}, listed{};
        Vec2 position, half_extents;
        float reach{}, limit{};
        std::vector<std::size_t> borders;
        /// The square in which a border within `reach` has its bounding box.
        kinetra::Aabb area() const { return {position - Vec2{limit, limit}, position + Vec2{limit, limit}}; }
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
    void resolve_contacts(Goals &goals);
};
} // namespace i4sim::detail
