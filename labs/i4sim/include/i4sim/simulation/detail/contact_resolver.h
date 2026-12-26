#pragma once
#include "i4sim/simulation/detail/carried_pieces.h"
#include "i4sim/simulation/detail/floor_plan.h"
#include "i4sim/simulation/detail/motion_tick.h"

#include <kinetra/simulation/broad_phase.h>
#include <kinetra/simulation/contacts.h>
#include <kinetra/simulation/math.h>
#include <kinetra/simulation/physics.h>
#include <kinetra/simulation/state_text.h>

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace i4sim::detail {
struct NumberedBorders {
    std::size_t movers{};
    std::span<const kinetra::Segment> borders;
};

class ContactResolver {
  public:
    void run(MotionTick &tick);

    std::uint64_t collisions() const { return collisions_; }
    std::uint64_t contact_ticks() const { return contact_ticks_; }
    double contact_seconds() const { return contact_seconds_; }
    std::uint64_t border_contact_ticks() const { return border_contact_ticks_; }
    void carry_over(const ContactResolver &before, const CarriedUnits &movers, NumberedBorders from,
                    NumberedBorders to);

    void store_state(kinetra::StateWriter &out) const;
    void restore_state(kinetra::StateReader &in);

  private:
    kinetra::ContactTracker tracker_;
    std::uint64_t contact_ticks_{}, border_contact_ticks_{}, collisions_{};
    double contact_seconds_{};
    std::vector<kinetra::Body> integrated_;
    std::vector<kinetra::Aabb> boxes_;
    std::vector<kinetra::ContactPair> touching_;
    kinetra::BoundsCache boxes_of_;
    kinetra::OverlapSweep sweep_;
    std::vector<kinetra::WideQuery> borders_;
    std::vector<std::size_t> ids_;
    struct NearBorders {
        bool valid{}, listed{};
        kinetra::Vec2 position, half_extents;
        float reach{}, limit{};
        std::vector<std::size_t> borders;
        kinetra::Aabb area() const {
            return {position - kinetra::Vec2{limit, limit}, position + kinetra::Vec2{limit, limit}};
        }
    };
    std::vector<NearBorders> near_;
    void list_borders(const FloorPlan &floor, std::size_t mover, NearBorders &near);
};
}
