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
    case HandTool::flood:
        return "FLOOD";
    case HandTool::drought:
        return "DROUGHT";
    case HandTool::hunters:
        return "HUNTERS";
    case HandTool::move:
        return "MOVE";
    }
    return "FOOD";
}

std::vector<HandTool> tools_for(HandTarget target, bool lab) {
    std::vector<HandTool> tools;
    for (const auto &use : hand_tool_uses) {
        const bool works = target == HandTarget::ground ? use.ground
                           : target == HandTarget::camp ? use.camp
                                                        : use.creature;
        if (works && (lab || play_tool(use.tool)))
            tools.push_back(use.tool);
    }
    return tools;
}

int HandCharges::left(HandTool tool) const {
    return play_tool(tool) ? left_[static_cast<std::size_t>(tool)] : full;
}

float HandCharges::filled(HandTool tool) const {
    if (!play_tool(tool) || left(tool) == full)
        return 0;
    return filling_[static_cast<std::size_t>(tool)] / refill_seconds;
}

float HandCharges::seconds_to_next(HandTool tool) const {
    if (left(tool) == full)
        return 0;
    return refill_seconds - filling_[static_cast<std::size_t>(tool)];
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
