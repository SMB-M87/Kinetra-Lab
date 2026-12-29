#pragma once

#include <kinetra/simulation/math.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace evo {

enum class HandTool : std::uint8_t {
    food,
    wood,
    stone,
    fire,
    flood,
    drought,
    hunters,
    move,
};

inline constexpr std::array<HandTool, 8> hand_tools{HandTool::food,    HandTool::wood,  HandTool::stone,
                                                    HandTool::fire,    HandTool::flood, HandTool::drought,
                                                    HandTool::hunters, HandTool::move};
inline constexpr std::size_t play_tool_count = 3;

constexpr bool play_tool(HandTool tool) {
    return static_cast<std::size_t>(tool) < play_tool_count;
}

enum class HandTarget : std::uint8_t { ground, camp, creature };

struct HandToolUse {
    HandTool tool{};
    bool ground{}, camp{}, creature{};
};

inline constexpr std::array<HandToolUse, hand_tools.size()> hand_tool_uses{
    {{.tool = HandTool::food, .ground = true, .camp = true, .creature = true},
     {.tool = HandTool::wood, .camp = true},
     {.tool = HandTool::stone, .camp = true},
     {.tool = HandTool::fire, .camp = true},
     {.tool = HandTool::flood, .ground = true},
     {.tool = HandTool::drought, .ground = true},
     {.tool = HandTool::hunters, .ground = true},
     {.tool = HandTool::move, .creature = true}}};

std::vector<HandTool> tools_for(HandTarget target, bool lab);

std::string_view hand_tool_label(HandTool tool);

class HandCharges {
  public:
    static constexpr int full = 3;
    static constexpr float refill_seconds = 10;

    int left(HandTool tool) const;
    float filled(HandTool tool) const;
    float seconds_to_next(HandTool tool) const;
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
    std::string hint{};
    int pack{};
};

}
