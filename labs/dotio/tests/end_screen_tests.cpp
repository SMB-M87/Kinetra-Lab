// The end of a Dotio round, without a window (#476): the card that end_screen_of() fills from a
// RoundEnd (dotio/presentation/end_screen.h), the slow-down and the card's state it starts, and
// Application::run_factor, the factor on the time the world runs for that the slow-down feeds.
// Written by a tester from the contract, not from the code.
#include "dotio/application.h"
#include "dotio/presentation/end_screen.h"
#include "dotio/round.h"
#include "dotio/zoom.h"

#include <kinetra/runtime/ui/end_screen.h>
#include <kinetra/view/camera.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <string>
#include <variant>
#include <vector>

namespace {

/// A round that counts: an arrow from the left at MEDIUM, after 75 s, 12 kills.
dotio::RoundEnd counted_round() {
    dotio::RoundEnd end;
    end.numbers = {.difficulty = dotio::Difficulty::medium,
                   .seconds_survived = 75.0f,
                   .kills = 12,
                   .highest_bolt_speed = 7.0f};
    end.cause = dotio::DeathCause::arrow;
    end.from = {-1, 0};
    for (std::size_t sample = 0; sample < dotio::RoundEnd::trace_samples; ++sample)
        end.health_trace[sample] = 1.0f - float(sample) / float(dotio::RoundEnd::trace_samples - 1);
    return end;
}

/// The notes section of `screen`, or null without one.
const kinetra::ui::EndNotes *notes_of(const kinetra::ui::EndScreen &screen) {
    for (const auto &section : screen.sections)
        if (const auto *notes = std::get_if<kinetra::ui::EndNotes>(&section))
            return notes;
    return nullptr;
}

/// Ticks an application runs over `frames` frames of 1/60 s with its run_factor at `factor`.
std::uint64_t ticks_at(double factor, int frames = 120) {
    auto application = std::make_unique<dotio::Application>(42, dotio::Difficulty::medium);
    application->debug = application->invulnerable = true; // No death ends the count.
    kinetra::Camera2D camera;
    camera.viewport = {1280, 720};
    camera.pixels_per_unit = dotio::initial_zoom;
    application->run_factor = factor;
    std::uint64_t ticks = 0;
    for (int frame = 0; frame < frames; ++frame) {
        application->advance(1.0 / 60, {}, camera);
        ticks += application->ticks_run();
    }
    return ticks;
}

} // namespace

TEST_CASE("the hit's side on Dotio's end screen goes by the larger component, with +Y down") {
    CHECK(dotio::hit_side({-1, 0}) == "the left");
    CHECK(dotio::hit_side({1, 0}) == "the right");
    CHECK(dotio::hit_side({0, -1}) == "above");
    CHECK(dotio::hit_side({0, 1}) == "below");
    CHECK(dotio::hit_side({-0.3f, 0.9f}) == "below");
    CHECK(dotio::hit_side({0.2f, -0.6f}) == "above");
    CHECK(dotio::hit_side({0, 0}).empty());
}

TEST_CASE("the time survived reads m:ss, rounded down, and zero for a negative or non-finite time") {
    CHECK(dotio::survival_time(0) == "0:00");
    CHECK(dotio::survival_time(0.99f) == "0:00");
    CHECK(dotio::survival_time(9) == "0:09");
    CHECK(dotio::survival_time(60) == "1:00");
    CHECK(dotio::survival_time(119.99f) == "1:59");
    CHECK(dotio::survival_time(3599) == "59:59");
    CHECK(dotio::survival_time(3600) == "60:00");
    CHECK(dotio::survival_time(-30) == "0:00");
    CHECK(dotio::survival_time(std::numeric_limits<float>::quiet_NaN()) == "0:00");
    CHECK(dotio::survival_time(std::numeric_limits<float>::infinity()) == "0:00");
    CHECK(dotio::survival_time(-std::numeric_limits<float>::infinity()) == "0:00");
}

TEST_CASE("a round's reasons not to count come one each, in the contract's order, and none when it counts") {
    auto end = counted_round();
    CHECK(dotio::not_counted_reasons(end, {}).empty());

    end.invulnerable_used = true;
    end.balance_changed = true;
    const auto all = dotio::not_counted_reasons(end, {.slowed = true, .stepped = true});
    REQUIRE(all.size() == 4);
    CHECK(all[0].find("INVULNERABLE") != std::string::npos);
    CHECK(all[1].find("balance") != std::string::npos);
    CHECK(all[2].find("slower") != std::string::npos);
    CHECK(all[3].find("step") != std::string::npos);

    // Each condition alone gives its own line only.
    const auto alone = [](dotio::RoundEnd round, dotio::RoundTime time) {
        return dotio::not_counted_reasons(round, time);
    };
    auto invulnerable = counted_round();
    invulnerable.invulnerable_used = true;
    CHECK(alone(invulnerable, {}) == std::vector<std::string>{all[0]});
    auto balance = counted_round();
    balance.balance_changed = true;
    CHECK(alone(balance, {}) == std::vector<std::string>{all[1]});
    CHECK(alone(counted_round(), {.slowed = true}) == std::vector<std::string>{all[2]});
    CHECK(alone(counted_round(), {.stepped = true}) == std::vector<std::string>{all[3]});
}

TEST_CASE("Dotio's card of a counted round has the cause, four figures, the health trace and no notes") {
    const auto end = counted_round();
    const auto screen = dotio::end_screen_of(end, {});
    CHECK(screen.subtitle == "An arrow from the left took your last health.");
    CHECK_FALSE(screen.action.empty());
    CHECK(screen.badge.empty());
    CHECK(screen.card == dotio::end_screen_card);
    CHECK_MESSAGE(notes_of(screen) == nullptr, "a round that counts says nothing about the record");

    const kinetra::ui::EndFigures *figures = nullptr;
    const kinetra::ui::EndSeries *series = nullptr;
    for (const auto &section : screen.sections) {
        if (const auto *found = std::get_if<kinetra::ui::EndFigures>(&section))
            figures = found;
        if (const auto *found = std::get_if<kinetra::ui::EndSeries>(&section))
            series = found;
    }
    REQUIRE(figures);
    REQUIRE(figures->figures.size() == 4);
    CHECK(figures->figures[0].label == "SURVIVED");
    CHECK(figures->figures[0].value == "1:15");
    CHECK(figures->figures[1].label == "KILLS");
    CHECK(figures->figures[1].value == "12");
    CHECK(figures->figures[2].label == "TOP BULLET SPEED");
    CHECK(figures->figures[3].label == "DIFFICULTY");
    CHECK(figures->figures[3].value == "MEDIUM");

    REQUIRE(series);
    REQUIRE(series->samples.size() == dotio::RoundEnd::trace_samples);
    for (std::size_t sample = 0; sample < dotio::RoundEnd::trace_samples; ++sample)
        CHECK_MESSAGE(series->samples[sample] == end.health_trace[sample],
                      "the trace, oldest first, unchanged");
    CHECK(series->samples.back() == 0.0f);
}

TEST_CASE("Dotio's card names the cause without a side when the hit came from the player's own point") {
    auto end = counted_round();
    end.from = {};
    CHECK(dotio::end_screen_of(end, {}).subtitle == "An arrow took your last health.");
    end.cause = dotio::DeathCause::kamikaze;
    end.from = {0.7f, 0.7f};
    const auto subtitle = dotio::end_screen_of(end, {}).subtitle;
    CHECK(subtitle.find("kamikaze") != std::string::npos);
    CHECK(subtitle.find("the right") != std::string::npos);
}

TEST_CASE("Dotio's card of a round that does not count lists every reason, the session's included") {
    auto end = counted_round();
    end.balance_changed = true;
    const auto screen = dotio::end_screen_of(end, {.stepped = true});
    const auto *notes = notes_of(screen);
    REQUIRE(notes);
    const auto reasons = dotio::not_counted_reasons(end, {.stepped = true});
    REQUIRE(reasons.size() == 2);
    for (const auto &reason : reasons)
        CHECK_MESSAGE(std::find(notes->lines.begin(), notes->lines.end(), reason) != notes->lines.end(),
                      "the card shows the reason: " << reason);
}

TEST_CASE("Dotio's slow-down lasts 1.0 s then holds 0.3 s, and in calm mode stops at once") {
    auto slow = dotio::end_slowdown(false);
    CHECK(slow.length() == doctest::Approx(1.0));
    CHECK(slow.hold() == doctest::Approx(0.3));
    CHECK_FALSE(slow.started());
    auto calm = dotio::end_slowdown(true);
    CHECK(calm.length() == 0);
    CHECK(calm.hold() == doctest::Approx(0.3));
    CHECK(calm.rate_factor(0.0) == 0);

    const auto state = dotio::end_screen_state(false);
    CHECK(state.lock == doctest::Approx(0.5));
    CHECK(state.fade > 0);
    CHECK_FALSE(state.unlocked());
    const auto calm_state = dotio::end_screen_state(true);
    CHECK(calm_state.lock == doctest::Approx(0.5));
    CHECK(calm_state.fade == 0);
    CHECK_FALSE(calm_state.unlocked());
}

TEST_CASE("Dotio's run_factor scales the world's time and keeps the fraction of a tick (#476)") {
    // 2 s of frames at 60 FPS and 60 UPS: 120 ticks at full time.
    const auto full = ticks_at(1);
    CHECK(full == 120);
    // Half the time is half the ticks, although no frame is worth a whole tick on its own.
    const auto half = ticks_at(0.5);
    CHECK(half >= 59);
    CHECK(half <= 61);
    const auto tenth = ticks_at(0.1);
    CHECK(tenth >= 11);
    CHECK(tenth <= 13);
    CHECK(ticks_at(0) == 0);
}

TEST_CASE("Dotio's run_factor is clamped to [0, 1] and reads NaN as 1 (#476)") {
    CHECK(ticks_at(2) == 120);
    CHECK(ticks_at(1e9) == 120);
    CHECK(ticks_at(-1) == 0);
    CHECK(ticks_at(std::numeric_limits<double>::quiet_NaN()) == 120);
    CHECK(ticks_at(std::numeric_limits<double>::infinity()) == 120);
}

TEST_CASE("a single step queued while Dotio's run is frozen runs no tick and stays queued (#476)") {
    auto application = std::make_unique<dotio::Application>(42, dotio::Difficulty::medium);
    kinetra::Camera2D camera;
    camera.viewport = {1280, 720};
    camera.pixels_per_unit = dotio::initial_zoom;
    application->run_factor = 0;
    application->time().request_step();
    application->advance(1.0 / 60, {}, camera);
    CHECK(application->ticks_run() == 0);
    CHECK(application->time().step_pending());
    application->run_factor = 1;
    application->advance(1.0 / 60, {}, camera);
    CHECK_MESSAGE(application->ticks_run() == 1, "the queued step runs once the factor is back");
    CHECK_FALSE(application->time().step_pending());
}
