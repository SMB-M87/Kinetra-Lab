#include "evo/hand.h"

namespace evo {

std::string_view hand_tool_label(HandTool tool) {
    switch (tool) {
    case HandTool::food:
        return "FOOD";
    case HandTool::wood:
        return "WOOD";
    case HandTool::fire:
        return "FIRE";
    case HandTool::stone:
        return "STONE";
    case HandTool::drought:
        return "DROUGHT";
    case HandTool::hunters:
        return "HUNTERS";
    }
    return "FOOD";
}

kinetra::Aabb HandToolbar::label() {
    return {{left, 0}, {left + label_width, height}};
}

kinetra::Aabb HandToolbar::button(std::size_t index) {
    float x = left + label_width;
    for (std::size_t before = 0; before < index; ++before)
        x += cell_width(before);
    return {{x, 0}, {x + cell_width(index), height}};
}

kinetra::Aabb HandToolbar::bounds(bool debug) {
    return {label().min, button(shown_tool_count(debug) - 1).max};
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

bool over_toolbar(kinetra::Vec2 screen_point, bool debug) {
    return HandToolbar::bounds(debug).overlaps(kinetra::Aabb{screen_point, screen_point});
}

int HandCharges::left(HandTool tool) const {
    return play_tool(tool) ? left_[static_cast<std::size_t>(tool)] : full;
}

float HandCharges::filled(HandTool tool) const {
    if (!play_tool(tool) || left(tool) == full)
        return 0;
    return filling_[static_cast<std::size_t>(tool)] / refill_seconds;
}

bool HandCharges::spend(HandTool tool) {
    if (!play_tool(tool))
        return true;
    auto &charges = left_[static_cast<std::size_t>(tool)];
    if (charges == 0)
        return false;
    --charges;
    return true;
}

void HandCharges::refill(float seconds) {
    if (!(seconds > 0))
        return;
    for (std::size_t index = 0; index < play_tool_count; ++index) {
        if (left_[index] == full)
            continue;
        filling_[index] += seconds;
        while (filling_[index] >= refill_seconds && left_[index] < full) {
            filling_[index] -= refill_seconds;
            ++left_[index];
        }
        if (left_[index] == full)
            filling_[index] = 0;
    }
}

}
