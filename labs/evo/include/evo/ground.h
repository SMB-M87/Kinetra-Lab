#pragma once

#include "evo/regions.h"

#include <kinetra/simulation/geometry.h>
#include <kinetra/simulation/math.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <random>
#include <span>
#include <string_view>
#include <utility>

namespace evo {

enum class GroundMode : std::uint8_t { off, watch, on };
inline constexpr std::array<GroundMode, 3> ground_modes{GroundMode::off, GroundMode::watch, GroundMode::on};

std::string_view ground_mode_name(GroundMode mode);
std::optional<GroundMode> ground_mode_named(std::string_view name);

struct GroundPlace {
    float richness{1}, recovery{1};

    bool operator==(const GroundPlace &) const = default;
};

inline constexpr GroundPlace ordinary_ground{};

struct GroundSettings {
    GroundMode mode{GroundMode::off};
    float cell{8};
    float balance{1};
    float recovery_seconds{300};
    float richest{1.5f};
    float feet{0.2f}, ash{1.5f}, smoke{1.5f};
    std::array<GroundPlace, region_count> places{{ordinary_ground, {0.6f, 1}, {1.5f, 0.25f}, {1, 2}}};
    float river_reach{16};

    bool operator==(const GroundSettings &) const = default;
};

void validate(const GroundSettings &settings);

std::optional<Region> ground_region(const GroundSettings &settings, kinetra::Vec2 point);
GroundPlace ground_place(const GroundSettings &settings, kinetra::Vec2 point);

struct GroundState {
    std::map<std::pair<int, int>, float> cells;
    std::uint64_t barren{};
    std::mt19937 random;
};

inline constexpr std::size_t ground_choices = 3;

class Ground {
  public:
    Ground(const GroundSettings &settings, float food_per_second, kinetra::Vec2 half_extents,
           std::uint32_t seed, bool with_places = false);
    Ground(const GroundSettings &settings, float food_per_second, kinetra::Vec2 half_extents,
           GroundState state, bool with_places = false);

    float richness(kinetra::Vec2 point) const;
    std::optional<std::size_t> choose(std::span<const kinetra::Vec2> places);
    void refuse() { ++state_.barren; }

    void enrich(kinetra::Vec2 point, float amount);
    void wear(kinetra::Vec2 point, float amount);
    void graze(kinetra::Vec2 point, float food_share) { wear(point, meal(food_share)); }
    void tread(kinetra::Vec2 point) { wear(point, second_ * settings_.feet); }
    void feed_ash(kinetra::Vec2 fire) { enrich(fire, second_ * settings_.ash); }
    void smoke(kinetra::Vec2 kiln, float reach);
    void recover();

    float meal(float food_share) const { return food_share > 0 ? meal_ / food_share : 0; }
    std::mt19937 &random() { return state_.random; }
    const GroundState &state() const { return state_; }

    struct Survey {
        std::size_t worn{}, fed{};
        float poorest_changed{1};
    };
    Survey survey() const;
    float mean_richness(kinetra::Aabb area) const;
    float mean_richness(Region region) const;

  private:
    using Cell = std::pair<int, int>;
    Cell cell_at(kinetra::Vec2 point) const;
    GroundPlace own(Cell cell) const;
    std::optional<float> mean_richness(kinetra::Aabb area, std::optional<Region> only) const;
    void change(Cell cell, float amount);

    GroundSettings settings_;
    float meal_{}, second_{};
    bool with_places_{};
    GroundState state_;
};

}
