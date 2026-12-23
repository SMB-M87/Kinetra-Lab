#pragma once
#include "i4sim/simulation/detail/goals.h"
#include "i4sim/simulation/detail/shuttle.h"
#include "i4sim/simulation/detail/stall_detector.h"

#include <kinetra/simulation/make_way.h>
#include <kinetra/simulation/state_text.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace i4sim::detail {
class MakeWay {
  public:
    void update(Goals &goals, std::span<const Product> products, const Shuttle &shuttle,
                const StallDetector &stalls);
    void cancel(Goals &goals, std::span<const Product> products, const Shuttle &shuttle,
                const StallDetector &stalls);
    void carry_over(const Fleet &fleet, std::uint64_t tick);

    static bool traffic_clear(const Goals &goals, const Mover &mover, std::span<const Vec2> route);
    static bool shortcut_clear(const Goals &goals, const Mover &mover, std::span<const Vec2> remaining);

    void store_state(kinetra::StateWriter &out) const;
    void restore_state(kinetra::StateReader &in, std::size_t movers);

  private:
    kinetra::MakeWay lifecycle_;
    std::vector<std::optional<std::uint64_t>> ended_;
    void release_stranded(Goals &goals);
};
}
