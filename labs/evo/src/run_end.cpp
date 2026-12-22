#include "evo/run_end.h"

#include <algorithm>
#include <cmath>

namespace evo {
namespace {
std::optional<std::uint64_t> goal_tick(const World &world, const Ladder &climbed) {
    if (goal_of(world.settings()) == Goal::field) {
        const auto &field = climbed.reached(Rung::field);
        return field ? std::optional{field->tick} : std::nullopt;
    }
    if (!world.reached(Region::river))
        return std::nullopt;
    const auto chronicle = world.chronicle();
    const auto event = std::ranges::find_if(chronicle, [](const Event &told) {
        return told.kind == EventKind::reached && told.region == Region::river;
    });
    return event == chronicle.end() ? std::nullopt : std::optional{event->tick};
}
}

Goal goal_of(const WorldSettings &settings) {
    const bool far_from_river = settings.start == Region::maze || settings.start == Region::rift;
    return settings.habitat == Habitat::regions && far_from_river ? Goal::river : Goal::field;
}

bool has_ending(const WorldSettings &settings) {
    return settings.founders == 1 && settings.rescue_below == 0;
}

std::optional<RunEnd> run_end(const World &world, const Ladder &climbed, const Lineage &lineage,
                              std::uint64_t began) {
    const auto goal = goal_tick(world, climbed);
    const bool won = goal && *goal >= began;
    const bool died_out = lineage.living() == 0 && !lineage.kin().empty();
    if (!won && !died_out)
        return std::nullopt;
    RunEnd end;
    end.ending = !won                                       ? Ending::died_out
                 : goal_of(world.settings()) == Goal::field ? Ending::field
                                                            : Ending::river;
    end.tick = won ? *goal : world.ticks();
    end.seed = world.seed();
    end.generation = lineage.generation();
    end.most_alive = lineage.most_alive();
    end.ladder = climbed;
    end.family.assign(lineage.kin().begin(), lineage.kin().end());
    return end;
}

std::string run_time(std::uint64_t ticks, float tick_seconds) {
    const auto seconds = std::lround(static_cast<double>(ticks) * static_cast<double>(tick_seconds));
    const auto second = seconds % 60;
    return std::to_string(seconds / 60) + (second < 10 ? ":0" : ":") + std::to_string(second);
}

}
