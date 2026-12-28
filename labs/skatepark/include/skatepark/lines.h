#pragma once

#include "skatepark/park.h"
#include "skatepark/pieces.h"

#include <kinetra/simulation/math.h>
#include <kinetra/simulation/solid_scene.h>
#include <kinetra/simulation/weighted_grid.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <random>
#include <span>
#include <vector>

namespace skatepark {

struct Line {
    static constexpr float elbow_room = 0.3f;

    std::size_t part{}, number{};
    kinetra::Vec2 middle{}, way{};
    float half_length{}, half_width{};
    std::vector<float> run_ups{};
    std::uint32_t region{};
    bool hop{}, uphill{};

    float reach() const { return std::max(half_width - elbow_room, 0.f); }
    float along(kinetra::Vec2 place) const { return kinetra::dot(place - middle, way); }
    float aside(kinetra::Vec2 place) const { return kinetra::cross(way, place - middle); }
    kinetra::Vec2 at(float along, float aside) const {
        return middle + way * along + kinetra::perpendicular(way) * aside;
    }
    bool over(kinetra::Vec2 place) const {
        return std::abs(along(place)) <= half_length && std::abs(aside(place)) <= half_width;
    }
};

class Lines {
  public:
    Lines(const Park &park, const ParkScene &place);

    std::span<const Line> lines() const { return lines_; }
    bool open(kinetra::Vec2 place) const { return !grid_.blocked(grid_.cell(on_grid(place))); }
    bool level(kinetra::Vec2 place) const;
    std::optional<std::uint32_t> region(kinetra::Vec2 place) const;
    bool any_from(kinetra::Vec2 place) const;
    std::vector<kinetra::Vec2> route(kinetra::Vec2 from, kinetra::Vec2 to) const;
    kinetra::Vec2 ahead(kinetra::Vec2 place, std::vector<kinetra::Vec2> &route, float sight) const;
    std::vector<kinetra::Vec2> resting_places(kinetra::Vec2 near, float reach) const;
    std::vector<kinetra::Vec2> straight_on(kinetra::Vec2 from, kinetra::Vec2 way) const;
    std::vector<Spot> starts(std::size_t count, std::mt19937 &random,
                             const std::function<bool(const Spot &)> &stands) const;

  private:
    struct LevelPlace {
        kinetra::Vec2 place{};
        std::uint32_t region{};
        float up{};
    };
    const LevelPlace *nearest_level(kinetra::Vec2 place) const;
    void find_level_ground(const ParkScene &place);
    void find_lines(const Park &park, const kinetra::SolidScene &scene);
    kinetra::Vec2 on_grid(kinetra::Vec2 place) const { return place - origin_; }

    kinetra::Vec2 origin_;
    kinetra::WeightedGrid grid_;
    std::vector<LevelPlace> level_;
    std::vector<int> level_at_;
    std::vector<Line> lines_;
};

}
