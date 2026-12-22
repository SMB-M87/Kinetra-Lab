#include "evo/hand.h"

#include <algorithm>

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

kinetra::Aabb HandToolbar::button(std::size_t index) const {
    const std::size_t column = index % columns, row = rows() - 1 - index / columns;
    const kinetra::Vec2 min = corner + kinetra::Vec2{inset + static_cast<float>(column) * (cell_width + gap),
                                                     inset + static_cast<float>(row) * (cell_height + gap)};
    return {min, min + kinetra::Vec2{cell_width, cell_height}};
}

kinetra::Aabb HandToolbar::bounds() const {
    const auto wide = static_cast<float>(columns), high = static_cast<float>(rows());
    return {corner, corner + kinetra::Vec2{2 * inset + wide * cell_width + (wide - 1) * gap,
                                           2 * inset + high * cell_height + (high - 1) * gap}};
}

bool HandToolbar::over(kinetra::Vec2 screen_point) const {
    return bounds().overlaps(kinetra::Aabb{screen_point, screen_point});
}

HandToolbar hand_toolbar(kinetra::Vec2 room_min, kinetra::Vec2 room_max, bool debug) {
    HandToolbar toolbar;
    toolbar.tools = toolbar.columns = shown_tool_count(debug);
    if (toolbar.bounds().max.x > room_max.x - room_min.x - HandToolbar::margin)
        toolbar.columns = play_tool_count;
    const auto size = toolbar.bounds().max;
    toolbar.corner = {std::max(room_min.x, room_max.x - HandToolbar::margin - size.x),
                      std::max(room_min.y, room_max.y - HandToolbar::margin - size.y)};
    return toolbar;
}

std::optional<HandTool> picked_tool(const HandToolFlags &started, std::optional<kinetra::Vec2> clicked,
                                    const HandToolFlags &available, const HandToolbar &toolbar) {
    for (std::size_t index = 0; index < hand_tools.size(); ++index) {
        if (!available[index])
            continue;
        if (started[index] || (clicked && index < toolbar.tools &&
                               toolbar.button(index).overlaps(kinetra::Aabb{*clicked, *clicked})))
            return hand_tools[index];
    }
    return std::nullopt;
}

std::optional<HandTool> picked_tool(const kinetra::Input &input, const HandToolFlags &available,
                                    const HandToolbar &toolbar) {
    HandToolFlags started{};
    for (std::size_t index = 0; index < hand_tools.size(); ++index)
        started[index] = input.hit(tool_keys[index]);
    return picked_tool(started, input.clicked ? std::optional{input.mouse} : std::nullopt, available,
                       toolbar);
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
