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
    fire,
    stone,
    drought,
    hunters,
};

inline constexpr std::array<HandTool, 5> hand_tools{HandTool::food, HandTool::fire, HandTool::stone,
                                                    HandTool::drought, HandTool::hunters};

using HandToolFlags = std::array<bool, hand_tools.size()>;

inline constexpr std::array<kinetra::Key, 6> tool_keys{kinetra::Key::one,   kinetra::Key::two,
                                                       kinetra::Key::three, kinetra::Key::four,
                                                       kinetra::Key::five,  kinetra::Key::six};
static_assert(hand_tools.size() <= tool_keys.size(), "every tool has a digit key");

std::string_view hand_tool_label(HandTool tool);

struct HandToolbar {
    static constexpr bool named_cells = false;
    static constexpr float left = 184, height = 24, inset = 3, label_width = 44,
                           cell_width = named_cells ? 60 : 32;

    static kinetra::Aabb label();
    static kinetra::Aabb button(std::size_t index);
    static kinetra::Aabb bounds();
};

std::optional<HandTool> picked_tool(const kinetra::Input &input, const HandToolFlags &available);
std::optional<HandTool> picked_tool(const HandToolFlags &started, bool clicked, kinetra::Vec2 pointer,
                                    const HandToolFlags &available);

bool over_toolbar(kinetra::Vec2 screen_point);

struct HandPreview {
    kinetra::Vec2 center{};
    float radius{};
    bool ready{};
    std::string_view hint{};
    int pack{};
};

}
