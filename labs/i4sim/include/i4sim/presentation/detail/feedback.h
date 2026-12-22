#pragma once
#include "i4sim/simulation/simulation.h"

#include <kinetra/view/motion.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace i4sim {
enum class FeedbackMoment { blocked, freed, order_done };

struct FeedbackRing {
    kinetra::Pulse pulse{kinetra::feedback_tight.pulse_seconds, kinetra::feedback_tight.pulse_growth,
                         kinetra::feedback_tight.pulse_ring};
    std::size_t mover{};
    FeedbackMoment moment{FeedbackMoment::blocked};
};

class Feedback {
  public:
    static constexpr std::size_t ring_count = 16;
    using Rings = std::array<FeedbackRing, ring_count>;

    void advance(double elapsed, const Simulation &simulation, std::uint64_t generation);
    void clear();
    const Rings &rings() const { return rings_; }

  private:
    struct MoverState {
        bool stalled{}, failed{};
        bool blocked() const { return stalled || failed; }
    };

    static MoverState state_of(const Simulation &simulation, std::size_t mover);
    void start(const Simulation &simulation, std::uint64_t generation);
    void observe(const Simulation &simulation);
    void ring(std::size_t mover, FeedbackMoment moment);

    Rings rings_{};
    std::vector<MoverState> seen_movers_;
    std::size_t seen_orders_{};
    std::uint64_t seen_ticks_{};
    std::optional<std::uint64_t> generation_;
};
}
