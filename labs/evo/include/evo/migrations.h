#pragma once

#include "evo/world.h"

#include <kinetra/simulation/math.h>

#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <span>
#include <vector>

namespace evo {

struct Migration {
    std::uint8_t tribe{};
    kinetra::Vec2 from, to;
    std::size_t grazers{};
    double began{};
    std::optional<double> ended{};
};

class Migrations {
  public:
    static constexpr std::size_t memory_seconds = 120;
    static constexpr std::size_t least_grazers = 4, fewest_grazers = 2;
    static constexpr float least_distance = 40, shortest_distance = 28;
    static constexpr float least_together = 0.8f, loosest_together = 0.6f;
    static constexpr double fade_seconds = 2;

    void observe(const World &world);
    void carried(const World &world, std::uint32_t id);
    void clear();
    std::span<const Migration> shown() const { return shown_; }
    static float strength(const Migration &migration, double seconds);

  private:
    struct Stood {
        std::uint32_t id{};
        std::uint8_t tribe{};
        kinetra::Vec2 at;
        std::optional<std::uint32_t> before{};
    };
    struct Root {
        std::size_t step{};
        std::uint32_t index{};
        auto operator<=>(const Root &) const = default;
    };
    struct Family {
        Root root;
        std::size_t grazers{};
        kinetra::Vec2 middle;
        float walked{};
    };
    void remember(const World &world);
    Root root_of(std::uint32_t index) const;
    const Stood &stood(const Root &root) const { return steps_[root.step][root.index]; }
    std::vector<Family> families() const;

    std::deque<std::vector<Stood>> steps_;
    std::vector<Migration> shown_;
    std::vector<std::optional<Root>> roots_;
    bool slid_{};
};

}
