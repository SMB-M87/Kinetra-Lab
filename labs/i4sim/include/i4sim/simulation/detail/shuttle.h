#pragma once
#include "i4sim/simulation/detail/carried_pieces.h"
#include "i4sim/simulation/model.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <kinetra/simulation/state_text.h>
#include <optional>
#include <vector>

namespace i4sim::detail {
struct ShuttleLeg {
    std::size_t mover;
    Vec2 destination;
};

class Shuttle {
  public:
    void join(std::size_t mover, Vec2 from, Vec2 to);
    void leave(std::size_t mover);
    bool contains(std::size_t mover) const;
    std::vector<ShuttleLeg> update(const std::vector<Mover> &movers, std::uint64_t tick,
                                   std::uint64_t pause_steps);
    void carry_over(const Shuttle &before, const CarriedUnits &movers);

    void store_state(kinetra::StateWriter &out) const;
    void restore_state(kinetra::StateReader &in, std::size_t movers);

  private:
    struct Member {
        std::size_t mover;
        std::array<Vec2, 2> ends;
        std::size_t heading;
    };
    std::vector<Member> members_;
    std::optional<std::uint64_t> arrived_;
};
}
