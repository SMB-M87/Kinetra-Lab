#pragma once

#include "kinetra_lab/input.h"

#include <kinetra/simulation/math.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

namespace evo {

enum class HandTool : std::uint8_t {
    food,
    wood,
    stone,
    fire,
    drought,
    hunters,
};

inline constexpr std::array<HandTool, 6> hand_tools{HandTool::food, HandTool::wood,    HandTool::stone,
                                                    HandTool::fire, HandTool::drought, HandTool::hunters};
inline constexpr std::size_t play_tool_count = 3;

constexpr bool play_tool(HandTool tool) {
    return static_cast<std::size_t>(tool) < play_tool_count;
}

constexpr std::size_t shown_tool_count(bool debug) {
    return debug ? hand_tools.size() : play_tool_count;
}

using HandToolFlags = std::array<bool, hand_tools.size()>;

inline constexpr std::array<kinetra::Key, 6> tool_keys{kinetra::Key::one,   kinetra::Key::two,
                                                       kinetra::Key::three, kinetra::Key::four,
                                                       kinetra::Key::five,  kinetra::Key::six};
static_assert(hand_tools.size() <= tool_keys.size(), "every tool has a digit key");

std::string_view hand_tool_label(HandTool tool);

struct HandToolbar {
    static constexpr float cell_width = 84, cell_height = 54, gap = 6, inset = 8, margin = 4;

    kinetra::Vec2 corner{};
    std::size_t tools{play_tool_count}, columns{play_tool_count};

    std::size_t rows() const { return (tools + columns - 1) / columns; }
    kinetra::Aabb button(std::size_t index) const;
    kinetra::Aabb bounds() const;
    bool over(kinetra::Vec2 screen_point) const;
};

HandToolbar hand_toolbar(kinetra::Vec2 room_min, kinetra::Vec2 room_max, bool debug);

std::optional<HandTool> picked_tool(const kinetra::Input &input, const HandToolFlags &available,
                                    const HandToolbar &toolbar);
std::optional<HandTool> picked_tool(const HandToolFlags &started, std::optional<kinetra::Vec2> clicked,
                                    const HandToolFlags &available, const HandToolbar &toolbar);

class HandCharges {
  public:
    static constexpr int full = 3;
    static constexpr float refill_seconds = 10;

    int left(HandTool tool) const;
    float filled(HandTool tool) const;
    bool spend(HandTool tool);
    void refill(float seconds);

  private:
    std::array<int, play_tool_count> left_{full, full, full};
    std::array<float, play_tool_count> filling_{};
};

struct HandPreview {
    kinetra::Vec2 center{};
    float radius{};
    bool ready{};
    std::string_view hint{};
    int pack{};
};

}
