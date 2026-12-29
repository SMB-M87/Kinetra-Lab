#pragma once

#include <kinetra/simulation/math.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace evo {

enum class RoadMode : std::uint8_t { off, watch, on };
inline constexpr std::array<RoadMode, 3> road_modes{RoadMode::off, RoadMode::watch, RoadMode::on};

std::string_view road_mode_name(RoadMode mode);
std::optional<RoadMode> road_mode_named(std::string_view name);

struct RoadSettings {
    RoadMode mode{RoadMode::off};
    float square{2};
    float half_life_seconds{900};
    float road_from{2}, most_counted{4};
    float faster{1.5f};
    float cart_weight{3};
    float camp_edge{4};

    bool operator==(const RoadSettings &) const = default;
};

void validate(const RoadSettings &settings);

inline constexpr float most_wear = 1e6f;

struct RoadSquare {
    int column{}, row{};
    float wear{};

    constexpr std::int64_t place() const { return (std::int64_t{column} << 32) + row; }
};

struct RoadState {
    std::vector<RoadSquare> squares;
    double walked{}, walked_on_road{};
};

class Roads {
  public:
    using Blocked = std::function<bool(kinetra::Vec2 from, kinetra::Vec2 to)>;

    explicit Roads(const RoadSettings &settings, RoadState state = {});

    float worn(kinetra::Vec2 point) const;
    bool is_road(kinetra::Vec2 point) const { return worn(point) >= settings_.road_from; }
    bool carries(kinetra::Vec2 point) const { return settings_.mode == RoadMode::on && is_road(point); }
    kinetra::Vec2 aim(kinetra::Vec2 from, kinetra::Vec2 camp, const Blocked &blocked,
                      const Blocked &under_water = {}) const;

    void wear(kinetra::Vec2 from, kinetra::Vec2 to, float weight);
    void fade();

    const RoadSettings &settings() const { return settings_; }
    const RoadState &state() const { return state_; }

    struct Survey {
        std::size_t worn{}, road{}, largest{}, linked{};
    };
    Survey survey(std::span<const kinetra::Vec2> camps) const;

  private:
    RoadSquare square_at(kinetra::Vec2 point) const;

    RoadSettings settings_;
    float kept_{};
    RoadState state_;
};

}
