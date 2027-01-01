#pragma once
#include "i4sim/simulation/detail/goals.h"
#include "i4sim/simulation/detail/shuttle.h"
#include "i4sim/simulation/detail/stall_detector.h"

#include <kinetra/simulation/graph.h>
#include <kinetra/simulation/make_way.h>
#include <kinetra/simulation/state_text.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace i4sim::detail {
struct Searched {
    float aside{}, any{};
};

struct Wait {
    std::uint64_t since;
    Vec2 position, destination;
    unsigned round{};
    std::optional<std::size_t> cycle{};
    std::size_t holder{};
    std::optional<unsigned> failed_round{};
    std::optional<std::uint64_t> acted{};
    float closest{};
    std::uint64_t moved{};
    unsigned remedies{};
    std::uint64_t rests_until{};
    Searched searched{};
    bool open{}, sealed{};
};

class MakeWay {
  public:
    void observe(Goals &goals, const kinetra::WaitForGraph &graph, std::span<const Product> products = {});
    void resolve_cycles(Goals &goals);
    void forget_waits(Goals &goals);
    static void steer_yields(const FloorPlan &floor, Fleet &fleet, const PerTickSettings &motion);
    void update(Goals &goals, std::span<const Product> products, const Shuttle &shuttle,
                const StallDetector &stalls);
    void cancel(Goals &goals, std::span<const Product> products, const Shuttle &shuttle,
                const StallDetector &stalls);
    void carry_over(const Fleet &fleet, std::uint64_t tick);

    enum class Regions { avoided, crossed };
    static bool traffic_clear(const Goals &goals, const Mover &mover, std::span<const Vec2> route,
                              Regions regions = Regions::avoided);
    static bool shortcut_clear(const Goals &goals, const Mover &mover, std::span<const Vec2> remaining);

    void store_state(kinetra::StateWriter &out) const;
    void restore_state(kinetra::StateReader &in, std::size_t movers);
    void store_waits(kinetra::StateWriter &out, const Fleet &fleet) const;
    void restore_waits(kinetra::StateReader &in, Fleet &fleet);

  private:
    kinetra::MakeWay lifecycle_, yields_, second_yields_;
    std::vector<std::optional<Wait>> waits_;
    std::vector<std::optional<std::uint64_t>> ended_;
    std::optional<std::size_t> settled_;
    void release_stranded(Goals &goals);
};
}
