#include "dotio/presentation/end_screen.h"
#include "dotio/difficulty.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

namespace dotio {

kinetra::Slowdown end_slowdown(bool calm) {
    return kinetra::Slowdown{calm ? 0.0 : end_slowdown_seconds, end_hold_seconds};
}

kinetra::ui::EndScreenState end_screen_state(bool calm) {
    kinetra::ui::EndScreenState state;
    state.lock = end_lock_seconds;
    if (calm)
        state.fade = 0;
    return state;
}

std::string hit_side(kinetra::Vec2 from) {
    if (from.x == 0 && from.y == 0)
        return {};
    if (std::abs(from.x) >= std::abs(from.y))
        return from.x < 0 ? "the left" : "the right";
    // Legacy coordinates: +Y points down the screen.
    return from.y < 0 ? "above" : "below";
}

std::string survival_time(float seconds) {
    // Capped at 100 000 hours, so the cast stays in range for any float.
    constexpr float most = 3.6e8f;
    const long whole = std::isfinite(seconds) && seconds > 0 ? static_cast<long>(std::min(seconds, most)) : 0;
    char text[32];
    std::snprintf(text, sizeof text, "%ld:%02ld", whole / 60, whole % 60);
    return text;
}

std::vector<std::string> not_counted_reasons(const RoundEnd &end, RoundTime time) {
    std::vector<std::string> reasons;
    if (end.invulnerable_used)
        reasons.emplace_back("INVULNERABLE was on.");
    if (end.balance_changed)
        reasons.emplace_back("The balance left its difficulty's preset.");
    if (time.slowed)
        reasons.emplace_back("Time ran slower than real time.");
    if (time.stepped)
        reasons.emplace_back("Time was stepped one tick at a time.");
    return reasons;
}

kinetra::ui::EndScreen end_screen_of(const RoundEnd &end, RoundTime time) {
    namespace ui = kinetra::ui;
    ui::EndScreen screen;
    screen.title = "ROUND OVER";
    const std::string side = hit_side(end.from);
    const std::string from = side.empty() ? "" : " from " + side;
    screen.subtitle = end.cause == DeathCause::arrow ? "An arrow" + from + " took your last health."
                                                     : "A kamikaze" + from + " blew up beside you.";
    char speed[32];
    std::snprintf(speed, sizeof speed, "%.1f", double(end.numbers.highest_bolt_speed));
    // Without comparisons until the record is shown (#476 step 3).
    const auto figure = [](std::string label, std::string value) {
        ui::EndFigure shown;
        shown.label = std::move(label);
        shown.value = std::move(value);
        return shown;
    };
    ui::EndFigures figures;
    figures.figures = {figure("SURVIVED", survival_time(end.numbers.seconds_survived)),
                       figure("KILLS", std::to_string(end.numbers.kills)), figure("TOP BULLET SPEED", speed),
                       figure("DIFFICULTY", std::string(settings_for(end.numbers.difficulty).name))};
    screen.sections.emplace_back(std::move(figures));
    screen.sections.emplace_back(
        ui::EndSeries{"HEALTH, LAST 5 SECONDS",
                      std::vector<float>(end.health_trace.begin(), end.health_trace.end()), 0, 1});
    if (auto reasons = not_counted_reasons(end, time); !reasons.empty()) {
        reasons.insert(reasons.begin(), "Not counted for the record:");
        screen.sections.emplace_back(ui::EndNotes{std::move(reasons)});
    }
    screen.action = "PLAY AGAIN";
    screen.hint = "Space, Enter, click or tap";
    screen.card = std::string(end_screen_card);
    return screen;
}

} // namespace dotio
