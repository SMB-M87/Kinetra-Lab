#include "evo/hand.h"

namespace evo {

std::string_view hand_tool_label(HandTool tool) {
    return tool == HandTool::fire ? "FIRE" : "FOOD";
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

std::optional<HandTool> picked_tool(const std::array<bool, hand_tools.size()> &started, bool clicked,
                                    kinetra::Vec2 pointer, bool fire_available) {
    const kinetra::Aabb point{pointer, pointer};
    for (std::size_t index = 0; index < hand_tools.size(); ++index) {
        const auto tool = hand_tools[index];
        if (tool == HandTool::fire && !fire_available)
            continue;
        if (started[index] || (clicked && HandToolbar::button(index).overlaps(point)))
            return tool;
    }
    return std::nullopt;
}

std::optional<HandTool> picked_tool(const kinetra::Input &input, bool fire_available) {
    return picked_tool({input.hit(kinetra::Key::one), input.hit(kinetra::Key::two)}, input.clicked,
                       input.mouse, fire_available);
}

bool over_toolbar(kinetra::Vec2 screen_point) {
    return HandToolbar::bounds().overlaps(kinetra::Aabb{screen_point, screen_point});
}

} // namespace evo
