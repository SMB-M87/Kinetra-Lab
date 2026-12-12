#include "evo/hand.h"

#include <algorithm>

namespace evo {

std::size_t hand_tool_index(HandTool tool) {
    return static_cast<std::size_t>(std::ranges::find(hand_tools, tool) - hand_tools.begin());
}

std::string_view hand_tool_label(HandTool tool) {
    switch (tool) {
    case HandTool::food:
        return "FOOD";
    case HandTool::fire:
        return "FIRE";
    case HandTool::stone:
        return "STONE";
    }
    return "FOOD";
}

kinetra::Aabb HandToolbar::label() {
    return {{left, 0}, {left + label_width, height}};
}

kinetra::Aabb HandToolbar::button(std::size_t index) {
    const float x = left + label_width + static_cast<float>(index) * cell_width;
    return {{x, 0}, {x + cell_width, height}};
}

kinetra::Aabb HandToolbar::bounds() {
    return {label().min, button(hand_tools.size() - 1).max};
}

std::optional<HandTool> picked_tool(const HandToolFlags &started, bool clicked, kinetra::Vec2 pointer,
                                    const HandToolFlags &available) {
    const kinetra::Aabb point{pointer, pointer};
    for (std::size_t index = 0; index < hand_tools.size(); ++index) {
        if (!available[index])
            continue;
        if (started[index] || (clicked && HandToolbar::button(index).overlaps(point)))
            return hand_tools[index];
    }
    return std::nullopt;
}

std::optional<HandTool> picked_tool(const kinetra::Input &input, const HandToolFlags &available) {
    HandToolFlags started{};
    for (std::size_t index = 0; index < hand_tools.size(); ++index)
        started[index] = input.hit(tool_keys[index]);
    return picked_tool(started, input.clicked, input.mouse, available);
}

bool over_toolbar(kinetra::Vec2 screen_point) {
    return HandToolbar::bounds().overlaps(kinetra::Aabb{screen_point, screen_point});
}

} // namespace evo
