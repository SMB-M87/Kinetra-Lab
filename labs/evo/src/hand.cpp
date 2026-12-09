#include "evo/hand.h"

namespace evo {

std::string_view hand_tool_label(HandTool tool) {
    return tool == HandTool::fire ? "FIRE" : "FOOD";
}

kinetra::Aabb HandToolbar::button(std::size_t index) {
    const float x = left + static_cast<float>(index) * (button_width + gap);
    return {{x, top}, {x + button_width, top + button_height}};
}

kinetra::Aabb HandToolbar::bounds() {
    return {button(0).min, button(hand_tools.size() - 1).max};
}

std::optional<HandTool> picked_tool(const kinetra::Input &input, bool fire_available) {
    static constexpr std::array<kinetra::Key, hand_tools.size()> keys{kinetra::Key::one, kinetra::Key::two};
    const kinetra::Aabb pointer{input.mouse, input.mouse};
    for (std::size_t index = 0; index < hand_tools.size(); ++index) {
        const auto tool = hand_tools[index];
        if (tool == HandTool::fire && !fire_available)
            continue;
        if (input.hit(keys[index]) || (input.clicked && HandToolbar::button(index).overlaps(pointer)))
            return tool;
    }
    return std::nullopt;
}

bool over_toolbar(kinetra::Vec2 screen_point) {
    return HandToolbar::bounds().overlaps(kinetra::Aabb{screen_point, screen_point});
}

} // namespace evo
