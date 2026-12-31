#include "dotio/application.h"
#include "dotio/killcam.h"
#include "dotio/presentation/end_screen.h"
#include "dotio/round.h"
#include "dotio/zoom.h"

#include <kinetra/runtime/debug_menu.h>
#include <kinetra/runtime/ui/draw.h>
#include <kinetra/runtime/ui/end_screen.h>
#include <kinetra/runtime/ui/frame.h>
#include <kinetra/view/camera.h>
#include <kinetra/view/synthetic_input.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace {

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

const kinetra::ui::EndNotes *notes_of(const kinetra::ui::EndScreen &screen) {
    for (const auto &section : screen.sections)
        if (const auto *notes = std::get_if<kinetra::ui::EndNotes>(&section))
            return notes;
    return nullptr;
}

std::uint64_t ticks_at(double factor, int frames = 120) {
    auto application = std::make_unique<dotio::Application>(42, dotio::Difficulty::medium);
    application->debug = application->invulnerable = true;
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

}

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

TEST_CASE("the end screen names the hunter whose touch ended the round, and its side (#479)") {
    auto end = counted_round();
    end.cause = dotio::DeathCause::hunter;
    end.from = {1, 0};
    const auto subtitle = dotio::end_screen_of(end, {}).subtitle;
    CHECK(subtitle.find("hunter") != std::string::npos);
    CHECK(subtitle.find("the right") != std::string::npos);
    CHECK(subtitle.find("kamikaze") == std::string::npos);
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

namespace {
const std::vector<kinetra::ui::EndFigure> &figures_of(const kinetra::ui::EndScreen &screen) {
    for (const auto &section : screen.sections)
        if (const auto *figures = std::get_if<kinetra::ui::EndFigures>(&section))
            return figures->figures;
    FAIL("the card has no figures");
    static const std::vector<kinetra::ui::EndFigure> none;
    return none;
}

dotio::Record long_record() {
    return {261.0f, 61, 9.5f, "2026-12-01"};
}
}

TEST_CASE("Dotio's card compares a round that falls short with the record as it was (#476)") {
    const auto screen = dotio::end_screen_of(counted_round(), {}, {.before = long_record()});
    CHECK_MESSAGE(screen.badge.empty(), "no badge for a round that does not beat the record");
    const auto &figures = figures_of(screen);
    REQUIRE(figures.size() == 4);
    CHECK(figures[0].comparison == "3:06 short of 4:21");
    CHECK(figures[0].trend == kinetra::ui::Trend::worse);
    CHECK(figures[1].comparison == "record 61");
    CHECK(figures[1].trend == kinetra::ui::Trend::none);
    CHECK(figures[2].comparison == "record 9.5");
    CHECK_MESSAGE(figures[3].comparison.empty(), "the difficulty has no comparison");
    CHECK(notes_of(screen) == nullptr);

    auto close = counted_round();
    close.numbers.seconds_survived = 222.4f;
    CHECK(figures_of(dotio::end_screen_of(close, {}, {.before = long_record()}))[0].comparison ==
          "39 s short of 4:21");
    close.numbers.seconds_survived = 261.9f;
    CHECK_MESSAGE(figures_of(dotio::end_screen_of(close, {}, {.before = long_record()}))[0].comparison ==
                      "ties 4:21",
                  "the same whole second ties");
}

TEST_CASE("Dotio's card of a new record has the badge and the gain over the old record (#476)") {
    auto end = counted_round();
    end.numbers.seconds_survived = 272.5f;
    end.numbers.kills = 70;
    const auto screen = dotio::end_screen_of(end, {}, {.before = long_record(), .new_record = true});
    CHECK(screen.badge == "NEW RECORD");
    const auto &figures = figures_of(screen);
    CHECK(figures[0].comparison == "+11 s");
    CHECK(figures[0].trend == kinetra::ui::Trend::better);
    CHECK(figures[1].comparison == "record 61");
    CHECK(figures[1].trend == kinetra::ui::Trend::better);

    const auto first = dotio::end_screen_of(end, {}, {.before = {}, .new_record = true});
    CHECK(first.badge == "NEW RECORD");
    for (const auto &figure : figures_of(first))
        CHECK(figure.comparison.empty());
}

TEST_CASE("Dotio's card says when a new record could not be saved, and never crashes on it (#476)") {
    const auto screen =
        dotio::end_screen_of(counted_round(), {}, {.before = {}, .new_record = true, .save_failed = true});
    CHECK(screen.badge == "NEW RECORD");
    const auto *notes = notes_of(screen);
    REQUIRE(notes);
    CHECK(notes->lines == std::vector<std::string>{"The new record could not be saved."});
}

TEST_CASE("a Dotio round counts only when neither the logic nor the session's time keeps it out (#476)") {
    auto end = counted_round();
    CHECK(dotio::counts(end, {}));
    CHECK_FALSE(dotio::counts(end, {.slowed = true}));
    CHECK_FALSE(dotio::counts(end, {.stepped = true}));
    end.invulnerable_used = true;
    CHECK_FALSE(dotio::counts(end, {}));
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
}

TEST_CASE("Dotio's end screen fades in 0.25 s, at once in calm, without a calm case of its own") {
    auto state = dotio::end_screen_state();
    CHECK(state.lock == doctest::Approx(0.5));
    CHECK(state.fade == doctest::Approx(0.25));
    CHECK_FALSE(state.unlocked());
    CHECK(state.opacity(kinetra::ui::calm_motion) == 1);
    CHECK(state.opacity({}) < 1);
    state.advance(0.25);
    CHECK(state.opacity({}) == 1);
}

TEST_CASE("Dotio's run_factor scales the world's time and keeps the fraction of a tick (#476)") {
    const auto full = ticks_at(1);
    CHECK(full == 120);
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

TEST_CASE("Dotio's card of a record won on kills at the same second ties the time, a gain of a minute reads "
          "m:ss (#476)") {
    auto kills = counted_round();
    kills.numbers.seconds_survived = 261.9f;
    kills.numbers.kills = 62;
    const auto screen = dotio::end_screen_of(kills, {}, {.before = long_record(), .new_record = true});
    CHECK(screen.badge == "NEW RECORD");
    const auto &figures = figures_of(screen);
    CHECK(figures[0].comparison == "ties 4:21");
    CHECK(figures[1].comparison == "record 61");
    CHECK(figures[1].trend == kinetra::ui::Trend::better);

    auto longer = counted_round();
    longer.numbers.seconds_survived = 326.5f;
    const auto gained = dotio::end_screen_of(longer, {}, {.before = long_record(), .new_record = true});
    CHECK(figures_of(gained)[0].comparison == "+1:05");
    CHECK(figures_of(gained)[0].trend == kinetra::ui::Trend::better);
}

TEST_CASE("a typed seed reads as that seed, empty as random, anything else is refused (#477)") {
    using Kind = dotio::SeedEntry::Kind;
    const auto kind = [](std::string_view text) { return dotio::parse_seed_entry(text).kind; };
    CHECK(kind("") == Kind::random);
    CHECK(kind("   ") == Kind::random);
    CHECK(dotio::parse_seed_entry("0").seed == 0);
    CHECK(dotio::parse_seed_entry(" 42 ").seed == 42);
    CHECK(kind(" 42 ") == Kind::seed);
    CHECK(dotio::parse_seed_entry("4294967295").seed == 4294967295u);
    CHECK(dotio::parse_seed_entry("0000000007").seed == 7);
    for (const std::string_view refused : {"4294967296", "99999999999", "00000000007", "-1", "+1", "12a",
                                           "abc", "1 2", "1.5", "１２", "\t1"}) {
        CAPTURE(refused);
        CHECK(kind(refused) == Kind::refused);
        CHECK(dotio::parse_seed_entry(refused).seed == 0);
    }
}

TEST_CASE(
    "Dotio's card has the seed's control in its title row and no section for it, and a refusal is a flag "
    "on that control (#477, #1918)") {
    const auto without = dotio::end_screen_of(counted_round(), {});
    CHECK_FALSE(without.title_control);
    auto screen = dotio::end_screen_of(counted_round(), {}, {}, 3141592653u);
    REQUIRE(screen.title_control);
    CHECK_FALSE(screen.title_control->refusal);
    CHECK(screen.sections.size() == without.sections.size());
    dotio::show_seed_refused(screen, true);
    CHECK(screen.title_control->refusal);
    dotio::show_seed_refused(screen, false);
    CHECK_FALSE(screen.title_control->refusal);
    auto plain = without;
    dotio::show_seed_refused(plain, true);
    CHECK_FALSE(plain.title_control);
    CHECK(plain.sections.size() == without.sections.size());
}

TEST_CASE("Dotio's card has the seed's control for seed zero and for the largest seed (#477)") {
    for (const std::uint32_t seed : {0u, 4294967295u}) {
        CAPTURE(seed);
        CHECK(dotio::end_screen_of(counted_round(), {}, {}, seed).title_control);
        const auto read = dotio::parse_seed_entry(std::to_string(seed));
        CHECK(read.kind == dotio::SeedEntry::Kind::seed);
        CHECK(read.seed == seed);
    }
}

TEST_CASE("a typed seed of ten digits with spaces around it still reads as that seed (#477)") {
    using Kind = dotio::SeedEntry::Kind;
    for (const std::string_view text : {"  4294967295  ", " 0000000000", "4294967295 "}) {
        CAPTURE(text);
        CHECK(dotio::parse_seed_entry(text).kind == Kind::seed);
    }
    CHECK(dotio::parse_seed_entry("  4294967295  ").seed == 4294967295u);
    CHECK(dotio::parse_seed_entry(" 0000000000").seed == 0);
    CHECK(dotio::parse_seed_entry(" 42949672950 ").kind == Kind::refused);
}

TEST_CASE(
    "the seed's field stands in the title row behind its label, with room for ten digits, and NEW right "
    "of PLAY AGAIN and smaller (#477, #1884, #1918)") {
    using kinetra::ui::TextRole;
    kinetra::SyntheticInput synthetic;
    const auto none = synthetic.next_frame();
    const auto theme = kinetra::ui::default_theme();
    for (const kinetra::Vec2 size : {kinetra::Vec2{1280, 800}, kinetra::Vec2{800, 480},
                                     kinetra::Vec2{1280, 640}, kinetra::Vec2{320, 568}}) {
        CAPTURE(size.x);
        CAPTURE(size.y);
        for (const bool badge : {false, true}) {
            CAPTURE(badge);
            dotio::RecordShown record;
            record.new_record = badge;
            auto screen = dotio::end_screen_of(counted_round(), {}, record, 4294967295u);
            dotio::show_killcam(screen, dotio::killcam_seconds);
            kinetra::ui::FrameState state;
            const float scale = kinetra::DebugMenu::scale(size);
            const kinetra::ui::Frame frame(none, theme, scale, state, nullptr);
            const kinetra::ui::Rect area{{0, 0}, size};
            dotio::fit_end_screen(screen, frame, area, true);
            const auto card = kinetra::ui::end_screen_layout(frame, area, screen);
            const auto seed = dotio::seed_entry_layout(frame, area, screen);
            REQUIRE(seed);
            CHECK(seed->field.size.y == doctest::Approx(card.action.size.y));
            CHECK(seed->field.right() == doctest::Approx(seed->control.right()));
            CHECK(seed->field.left() - seed->control.left() >=
                  kinetra::ui::text_width(theme, TextRole::small, dotio::seed_label) * scale + scale);
            CHECK(seed->field.size.x >=
                  (kinetra::ui::text_width(theme, TextRole::body, "4294967295") + 2 * theme.metrics.padding) *
                      scale);
            CHECK(seed->field.bottom() <= card.subtitle.top());
            if (size.x > 320 || !badge) {
                CHECK(seed->control.left() >= card.title.right());
                CHECK(seed->control.center().y == doctest::Approx(card.title.center().y));
                if (badge)
                    CHECK(seed->field.right() < card.badge.left());
            } else {
                CHECK(seed->control.left() == doctest::Approx(card.title.left()));
                CHECK(seed->control.top() >= card.title.bottom());
            }
            CHECK(seed->refusal.size.y == 0);
            CHECK(seed->fresh.left() > card.action.right());
            CHECK(seed->fresh.top() == card.action.top());
            CHECK(seed->fresh.size.y == card.action.size.y);
            CHECK(seed->fresh.size.x < card.action.size.x);
            CHECK(seed->fresh.size.x >=
                  kinetra::ui::text_width(theme, TextRole::body, dotio::new_button_label) * scale);
            CHECK(seed->fresh.right() <= card.card.right());

            const auto launcher = dotio::launcher_layout(frame, area, screen);
            const auto replays = dotio::replay_buttons_layout(frame, area, screen, launcher, true);
            CHECK(launcher.top() == card.action.top());
            CHECK(replays.list.right() < replays.watch.left());
            CHECK(replays.list.top() == replays.watch.top());
            if (size.x > 320) {
                CHECK(replays.list.top() == card.action.top());
                CHECK((replays.list.left() + seed->fresh.right()) / 2 ==
                      doctest::Approx(card.card.center().x));
            } else
                CHECK(replays.list.bottom() < card.action.top());
        }
    }
}

TEST_CASE(
    "Dotio's card with its not-counted lines keeps the seed's field, NEW and those lines, in three window "
    "sizes (#1918)") {
    kinetra::SyntheticInput synthetic;
    const auto none = synthetic.next_frame();
    const auto theme = kinetra::ui::default_theme();
    dotio::RoundEnd end = counted_round();
    end.invulnerable_used = true;
    for (const kinetra::Vec2 size :
         {kinetra::Vec2{1280, 800}, kinetra::Vec2{800, 480}, kinetra::Vec2{320, 568}}) {
        CAPTURE(size.x);
        auto screen = dotio::end_screen_of(end, {}, {}, 4294967295u);
        dotio::show_killcam(screen, dotio::killcam_seconds);
        const auto notes = screen.sections.size() - 1;
        REQUIRE(std::holds_alternative<kinetra::ui::EndNotes>(screen.sections[notes]));
        kinetra::ui::FrameState state;
        const kinetra::ui::Frame frame(none, theme, kinetra::DebugMenu::scale(size), state, nullptr);
        const kinetra::ui::Rect area{{0, 0}, size};
        dotio::fit_end_screen(screen, frame, area, true);
        const auto card = kinetra::ui::end_screen_layout(frame, area, screen);
        const auto seed = dotio::seed_entry_layout(frame, area, screen);
        REQUIRE(seed);
        CHECK(seed->field.size.y == doctest::Approx(card.action.size.y));
        CHECK(seed->field.bottom() <= card.subtitle.top());
        CHECK(card.sections[notes].size.y > 0);
        CHECK(card.sections[notes].bottom() <= seed->fresh.top());
        CHECK(seed->fresh.right() <= card.card.right());
        CHECK(card.card.bottom() <= area.bottom());
    }
}

TEST_CASE("a refused seed's line stands under the seed's field and above the subtitle, wide enough for its "
          "text, and only while it is refused (#1884, #1918)") {
    using kinetra::ui::TextRole;
    kinetra::SyntheticInput synthetic;
    const auto none = synthetic.next_frame();
    const auto theme = kinetra::ui::default_theme();
    for (const kinetra::Vec2 size :
         {kinetra::Vec2{1280, 800}, kinetra::Vec2{800, 480}, kinetra::Vec2{320, 568}}) {
        CAPTURE(size.x);
        auto screen = dotio::end_screen_of(counted_round(), {}, {}, 42u);
        dotio::show_killcam(screen, dotio::killcam_seconds);
        kinetra::ui::FrameState state;
        const float scale = kinetra::DebugMenu::scale(size);
        const kinetra::ui::Frame frame(none, theme, scale, state, nullptr);
        const kinetra::ui::Rect area{{0, 0}, size};
        for (const bool refused : {true, false}) {
            CAPTURE(refused);
            dotio::show_seed_refused(screen, refused);
            dotio::fit_end_screen(screen, frame, area, true);
            const auto seed = dotio::seed_entry_layout(frame, area, screen);
            REQUIRE(seed);
            CHECK(seed->field.size.y > 0);
            if (!refused) {
                CHECK(seed->refusal.size.y == 0);
                continue;
            }
            const auto card = kinetra::ui::end_screen_layout(frame, area, screen);
            CHECK(seed->refusal.top() >= seed->field.bottom());
            CHECK(seed->refusal.bottom() <= card.subtitle.top());
            CHECK(seed->refusal.size.y >= kinetra::ui::text_height(theme, TextRole::small) * scale);
            CHECK(seed->refusal.size.x >=
                  kinetra::ui::text_width(theme, TextRole::small, dotio::seed_refusal) * scale);
            CHECK(dotio::killcam_view(frame, area, screen));
        }
    }
}

TEST_CASE(
    "LAUNCHER stands left of PLAY AGAIN inside the card, with room for its label, on any window (#1056)") {
    kinetra::SyntheticInput synthetic;
    const auto none = synthetic.next_frame();
    const auto theme = kinetra::ui::default_theme();
    const auto screen = dotio::end_screen_of(counted_round(), {}, {}, 42);
    for (const kinetra::Vec2 size :
         {kinetra::Vec2{1280, 800}, kinetra::Vec2{390, 844}, kinetra::Vec2{844, 390}, kinetra::Vec2{360, 640},
          kinetra::Vec2{320, 568}, kinetra::Vec2{568, 320}, kinetra::Vec2{3840, 2160}}) {
        CAPTURE(size.x);
        CAPTURE(size.y);
        kinetra::ui::FrameState state;
        const kinetra::ui::Frame frame(none, theme, kinetra::DebugMenu::scale(size), state, nullptr);
        const kinetra::ui::Rect area{{0, 0}, size};
        const auto layout = kinetra::ui::end_screen_layout(frame, area, screen);
        const auto launcher = dotio::launcher_layout(frame, area, screen);
        CHECK(launcher.left() >= layout.card.left());
        CHECK(launcher.right() < layout.action.left());
        CHECK(launcher.top() == layout.action.top());
        CHECK(launcher.size.y == layout.action.size.y);
        CHECK(launcher.bottom() <= area.bottom());
        CHECK_MESSAGE(launcher.size.x >=
                          kinetra::ui::text_width(theme, kinetra::ui::TextRole::body, dotio::launcher_label) *
                              frame.scale(),
                      "the label fits");
    }
}

TEST_CASE("LAUNCHER on Dotio's fullest card stays in the window and the card and overlaps neither "
          "PLAY AGAIN nor the seed's field nor NEW (#1056)") {
    kinetra::SyntheticInput synthetic;
    const auto none = synthetic.next_frame();
    const auto theme = kinetra::ui::default_theme();
    dotio::RoundEnd end = counted_round();
    end.invulnerable_used = true;
    dotio::RecordShown record;
    record.before = dotio::Record{};
    record.new_record = true;
    record.save_failed = true;
    auto screen = dotio::end_screen_of(end, {.slowed = true, .stepped = true}, record, 4294967295u);
    dotio::show_seed_refused(screen, true);
    const auto overlaps = [](kinetra::ui::Rect a, kinetra::ui::Rect b) {
        return a.left() < b.right() && b.left() < a.right() && a.top() < b.bottom() && b.top() < a.bottom();
    };
    for (const kinetra::Vec2 size :
         {kinetra::Vec2{320, 480}, kinetra::Vec2{320, 568}, kinetra::Vec2{480, 320}, kinetra::Vec2{375, 667},
          kinetra::Vec2{412, 915}}) {
        CAPTURE(size.x);
        CAPTURE(size.y);
        kinetra::ui::FrameState state;
        const kinetra::ui::Frame frame(none, theme, kinetra::DebugMenu::scale(size), state, nullptr);
        const kinetra::ui::Rect area{{0, 0}, size};
        const auto layout = kinetra::ui::end_screen_layout(frame, area, screen);
        const auto launcher = dotio::launcher_layout(frame, area, screen);
        CHECK(launcher.size.x >=
              kinetra::ui::text_width(theme, kinetra::ui::TextRole::body, dotio::launcher_label) *
                  frame.scale());
        CHECK(launcher.size.y > 0);
        CHECK(launcher.left() >= area.left());
        CHECK(launcher.top() >= area.top());
        CHECK(launcher.right() <= area.right());
        CHECK(launcher.bottom() <= area.bottom());
        CHECK(launcher.left() >= layout.card.left());
        CHECK(launcher.bottom() <= layout.card.bottom());
        CHECK_FALSE(overlaps(launcher, layout.action));
        if (const auto seed = dotio::seed_entry_layout(frame, area, screen))
            for (const auto rect : {seed->control, seed->fresh})
                CHECK_FALSE(overlaps(launcher, rect));
        for (const auto &section : layout.sections)
            CHECK_FALSE(overlaps(launcher, section));
    }
}

TEST_CASE(
    "Dotio's card with a killcam puts it beside the health of the same seconds, from its start (#477)") {
    auto screen = dotio::end_screen_of(counted_round(), {}, {}, 42u);
    const auto index = dotio::killcam_section(screen);
    REQUIRE(index);
    dotio::show_killcam(screen, dotio::killcam_seconds);
    const auto &series = std::get<kinetra::ui::EndSeries>(screen.sections[*index]);
    REQUIRE(series.view);
    CHECK(series.view->label == dotio::killcam_label);
    CHECK(series.label == dotio::killcam_health_label);
    CHECK(series.samples.size() == dotio::RoundEnd::trace_samples);
    REQUIRE(series.marker);
    CHECK(*series.marker == doctest::Approx(0));

    auto short_run = dotio::end_screen_of(counted_round(), {}, {}, 42u);
    dotio::show_killcam(short_run, 2);
    const auto &whole = std::get<kinetra::ui::EndSeries>(short_run.sections[*index]);
    CHECK(whole.view->label == dotio::killcam_whole_label);
    CHECK(*whole.marker == doctest::Approx(0.6f));
}

TEST_CASE("the killcam's playhead walks the health line's last seconds and stays on it (#477)") {
    CHECK(dotio::killcam_marker(0, 5) == doctest::Approx(0));
    CHECK(dotio::killcam_marker(0.5, 5) == doctest::Approx(0.5f));
    CHECK(dotio::killcam_marker(1, 5) == doctest::Approx(1));
    CHECK(dotio::killcam_marker(0, 1) == doctest::Approx(0.8f));
    CHECK(dotio::killcam_marker(1, 1) == doctest::Approx(1));
    CHECK(dotio::killcam_marker(-1, 5) == doctest::Approx(0));
    CHECK(dotio::killcam_marker(2, 5) == doctest::Approx(1));
    CHECK(dotio::killcam_marker(std::numeric_limits<double>::quiet_NaN(), 5) == doctest::Approx(0));
    CHECK(dotio::killcam_marker(0, 9) == doctest::Approx(0));

    auto plain = dotio::end_screen_of(counted_round(), {}, {}, 42u);
    dotio::show_killcam_at(plain, 0.5, 5);
    CHECK_FALSE(std::get<kinetra::ui::EndSeries>(plain.sections[*dotio::killcam_section(plain)]).marker);
    dotio::show_killcam(plain, 5);
    dotio::show_killcam_at(plain, 0.25, 5);
    CHECK(*std::get<kinetra::ui::EndSeries>(plain.sections[*dotio::killcam_section(plain)]).marker ==
          doctest::Approx(0.25f));
}

TEST_CASE("the killcam's view lies in the card beside the plot, and the seed, LAUNCHER and PLAY AGAIN keep "
          "clear of it (#477)") {
    kinetra::SyntheticInput synthetic;
    const auto none = synthetic.next_frame();
    const auto theme = kinetra::ui::default_theme();
    auto screen = dotio::end_screen_of(counted_round(), {}, {}, 42u);
    kinetra::ui::FrameState plain_state;
    const kinetra::ui::Frame plain_frame(none, theme, 1, plain_state, nullptr);
    CHECK_FALSE(dotio::killcam_view(plain_frame, {{0, 0}, {1280, 800}}, screen));
    dotio::show_killcam(screen, 5);
    const auto overlaps = [](kinetra::ui::Rect a, kinetra::ui::Rect b) {
        return a.left() < b.right() && b.left() < a.right() && a.top() < b.bottom() && b.top() < a.bottom();
    };
    for (const kinetra::Vec2 size :
         {kinetra::Vec2{1280, 800}, kinetra::Vec2{1920, 1080}, kinetra::Vec2{412, 915}}) {
        CAPTURE(size.x);
        kinetra::ui::FrameState state;
        const kinetra::ui::Frame frame(none, theme, kinetra::DebugMenu::scale(size), state, nullptr);
        const kinetra::ui::Rect area{{0, 0}, size};
        const auto layout = kinetra::ui::end_screen_layout(frame, area, screen);
        const auto view = dotio::killcam_view(frame, area, screen);
        REQUIRE(view);
        const auto section = layout.sections[*dotio::killcam_section(screen)];
        CHECK(view->left() >= section.left());
        CHECK(view->right() <= section.right());
        CHECK(view->top() >= section.top());
        CHECK(view->bottom() <= section.bottom());
        CHECK(view->size.x / view->size.y == doctest::Approx(16.f / 9.f).epsilon(0.05));
        if (layout.card.size.x >= screen.narrow_width)
            CHECK(view->size.x < 0.55f * section.size.x);
        CHECK_FALSE(overlaps(*view, layout.action));
        CHECK_FALSE(overlaps(*view, dotio::launcher_layout(frame, area, screen)));
        if (const auto seed = dotio::seed_entry_layout(frame, area, screen))
            for (const auto rect : {seed->control, seed->fresh})
                CHECK_FALSE(overlaps(*view, rect));
    }
}

TEST_CASE("the killcam's camera follows the re-run's player and shows a wider piece of the world than the "
          "panel would at the game's zoom (#477)") {
    dotio::Application shown(42, dotio::Difficulty::medium);
    kinetra::Camera2D live;
    live.viewport = {1280, 800};
    live.pixels_per_unit = dotio::initial_zoom;
    const kinetra::ui::Rect view{{100, 100}, {320, 180}};
    const auto camera = dotio::killcam_camera(shown, view, live);
    CHECK(camera.viewport.x == view.size.x);
    CHECK(camera.viewport.y == view.size.y);
    CHECK(camera.position.x ==
          doctest::Approx(dotio::to_world(shown.simulation().get_player().body.position).x));
    CHECK(camera.position.y ==
          doctest::Approx(dotio::to_world(shown.simulation().get_player().body.position).y));
    CHECK(camera.viewport.x / camera.pixels_per_unit ==
          doctest::Approx(dotio::killcam_screen_share * live.viewport.x / live.pixels_per_unit));
}

TEST_CASE(
    "Dotio's death overview on a phone, upright and on its side, shows the killcam and all its buttons, "
    "apart (#1168)") {
    kinetra::SyntheticInput synthetic;
    const auto none = synthetic.next_frame();
    const auto theme = kinetra::ui::default_theme();
    const auto overlaps = [](kinetra::ui::Rect a, kinetra::ui::Rect b) {
        return a.left() < b.right() && b.left() < a.right() && a.top() < b.bottom() && b.top() < a.bottom();
    };
    const auto inside = [](kinetra::ui::Rect inner, kinetra::ui::Rect outer) {
        return inner.left() >= outer.left() && inner.right() <= outer.right() && inner.top() >= outer.top() &&
               inner.bottom() <= outer.bottom();
    };
    dotio::RoundEnd fullest = counted_round();
    fullest.invulnerable_used = true;
    dotio::RecordShown record;
    record.before = dotio::Record{};
    for (const bool full : {false, true})
        for (const bool watch : {true, false})
            for (const kinetra::Vec2 size :
                 {kinetra::Vec2{390, 844}, kinetra::Vec2{844, 390}, kinetra::Vec2{412, 915},
                  kinetra::Vec2{915, 412}, kinetra::Vec2{844, 340}, kinetra::Vec2{915, 330},
                  kinetra::Vec2{1280, 800}}) {
                CAPTURE(full);
                CAPTURE(watch);
                CAPTURE(size.x);
                CAPTURE(size.y);
                auto screen = full ? dotio::end_screen_of(fullest, {}, record, 42u)
                                   : dotio::end_screen_of(counted_round(), {}, {}, 42u);
                dotio::show_killcam(screen, dotio::killcam_seconds);
                kinetra::ui::FrameState state;
                const kinetra::ui::Frame frame(none, theme, kinetra::DebugMenu::scale(size), state, nullptr);
                const kinetra::ui::Rect area{{0, 0}, size};
                dotio::fit_end_screen(screen, frame, area, watch);
                const auto layout = kinetra::ui::end_screen_layout(frame, area, screen);
                const auto view = dotio::killcam_view(frame, area, screen);
                REQUIRE_MESSAGE(view, "the killcam's preview is shown");
                CHECK(inside(*view, layout.card));
                const auto launcher = dotio::launcher_layout(frame, area, screen);
                const auto replays = dotio::replay_buttons_layout(frame, area, screen, launcher, watch);
                std::vector<std::pair<kinetra::ui::Rect, std::string_view>> buttons{
                    {layout.action, "PLAY AGAIN"},
                    {launcher, dotio::launcher_label},
                    {replays.list, dotio::replays_button_label}};
                if (watch)
                    buttons.emplace_back(replays.watch, dotio::watch_button_label);
                else
                    CHECK(replays.watch.size.x == 0);
                const auto seed = dotio::seed_entry_layout(frame, area, screen);
                REQUIRE(seed);
                CHECK_MESSAGE(seed->field.size.y > 0, "the seed's field is shown");
                buttons.emplace_back(seed->fresh, dotio::new_button_label);
                for (std::size_t index = 0; index < buttons.size(); ++index) {
                    const auto [rect, label] = buttons[index];
                    CAPTURE(label);
                    CHECK(rect.size.x >=
                          kinetra::ui::text_width(theme, kinetra::ui::TextRole::body, label) * frame.scale());
                    CHECK(rect.size.y == doctest::Approx(layout.action.size.y));
                    CHECK(inside(rect, layout.card));
                    CHECK(inside(rect, area));
                    CHECK_FALSE(overlaps(rect, *view));
                    CHECK_FALSE(overlaps(rect, seed->control));
                    for (std::size_t other = index + 1; other < buttons.size(); ++other)
                        CHECK_FALSE(overlaps(rect, buttons[other].first));
                    for (std::size_t section = 0; section < layout.sections.size(); ++section)
                        if (section != dotio::button_row_section(screen))
                            CHECK_FALSE(overlaps(rect, layout.sections[section]));
                }
            }
}

TEST_CASE("fitting Dotio's card to the window again keeps one button row at most: a blank row only where the "
          "centred row does not fit, and none once it does (#1168, #1185)") {
    kinetra::SyntheticInput synthetic;
    const auto none = synthetic.next_frame();
    const auto theme = kinetra::ui::default_theme();
    auto screen = dotio::end_screen_of(counted_round(), {}, {}, 42u);
    const auto sections = screen.sections.size();
    const auto fit = [&](kinetra::Vec2 size, float scale, bool watch) {
        kinetra::ui::FrameState state;
        const kinetra::ui::Frame frame(none, theme, scale, state, nullptr);
        dotio::fit_end_screen(screen, frame, {{0, 0}, size}, watch);
        CHECK(screen.narrow_width == doctest::Approx(dotio::end_narrow_width * frame.scale()));
    };
    fit({390, 844}, 2, true);
    fit({390, 844}, 2, true);
    CHECK_FALSE(screen.row);
    CHECK(screen.sections.size() == sections + 1);
    REQUIRE(dotio::button_row_section(screen));
    CHECK(*dotio::button_row_section(screen) == sections);
    fit({844, 390}, kinetra::DebugMenu::scale({844, 390}), true);
    CHECK(screen.row);
    CHECK(screen.sections.size() == sections);
    CHECK_FALSE(dotio::button_row_section(screen));
    fit({1280, 800}, kinetra::DebugMenu::scale({1280, 800}), false);
    REQUIRE(screen.row);
    CHECK(screen.row->widths.size() == 3);
    CHECK(screen.sections.size() == sections);
    CHECK(notes_of(dotio::end_screen_of(counted_round(), {}, {}, 42u)) == nullptr);
}

TEST_CASE(
    "Dotio's death overview puts REPLAYS, WATCH, LAUNCHER, PLAY AGAIN and NEW on one row centred on the "
    "card, "
    "and REPLAYS and WATCH in a row above on an upright phone, each a touch target around its whole label "
    "(#1185, #1918)") {
    kinetra::SyntheticInput synthetic;
    const auto none = synthetic.next_frame();
    const auto theme = kinetra::ui::default_theme();
    dotio::RoundEnd fullest = counted_round();
    fullest.invulnerable_used = true;
    dotio::RecordShown record;
    record.before = dotio::Record{};
    record.save_failed = true;
    for (const bool full : {false, true})
        for (const bool watch : {true, false})
            for (const kinetra::Vec2 size :
                 {kinetra::Vec2{360, 640}, kinetra::Vec2{640, 360}, kinetra::Vec2{412, 915},
                  kinetra::Vec2{915, 412}, kinetra::Vec2{320, 568}, kinetra::Vec2{390, 844},
                  kinetra::Vec2{844, 340}, kinetra::Vec2{1280, 800}}) {
                CAPTURE(full);
                CAPTURE(watch);
                CAPTURE(size.x);
                CAPTURE(size.y);
                auto screen = full ? dotio::end_screen_of(fullest, {}, record, 42u)
                                   : dotio::end_screen_of(counted_round(), {}, {}, 42u);
                dotio::show_killcam(screen, dotio::killcam_seconds);
                kinetra::ui::FrameState state;
                const float scale = kinetra::DebugMenu::scale(size);
                const kinetra::ui::Frame frame(none, theme, scale, state, nullptr);
                const kinetra::ui::Rect area{{0, 0}, size};
                dotio::fit_end_screen(screen, frame, area, watch);
                const bool two_rows = watch && size.x < size.y;
                CHECK(dotio::button_row_section(screen).has_value() == two_rows);
                const auto layout = kinetra::ui::end_screen_layout(frame, area, screen);
                const auto launcher = dotio::launcher_layout(frame, area, screen);
                const auto replays = dotio::replay_buttons_layout(frame, area, screen, launcher, watch);
                const auto seed = dotio::seed_entry_layout(frame, area, screen);
                REQUIRE(seed);
                using Row = std::vector<std::pair<kinetra::ui::Rect, std::string_view>>;
                Row above{{replays.list, dotio::replays_button_label}};
                if (watch)
                    above.emplace_back(replays.watch, dotio::watch_button_label);
                else
                    CHECK(replays.watch.size.x == 0);
                Row row{{launcher, dotio::launcher_label},
                        {layout.action, "PLAY AGAIN"},
                        {seed->fresh, dotio::new_button_label}};
                if (!two_rows) {
                    row.insert(row.begin(), above.begin(), above.end());
                    above.clear();
                }
                const float pad = theme.metrics.padding * scale;
                for (const Row &buttons : {above, row})
                    for (std::size_t index = 0; index < buttons.size(); ++index) {
                        const auto [rect, label] = buttons[index];
                        CAPTURE(label);
                        CHECK(rect.size.x >=
                              kinetra::ui::text_width(theme, kinetra::ui::TextRole::body, label) * scale +
                                  pad - 0.01f);
                        CHECK(rect.size.y == doctest::Approx(layout.action.size.y));
                        CHECK(rect.top() == doctest::Approx(buttons.front().first.top()));
                        CHECK(rect.left() >= layout.card.left() + 2 * pad - 0.01f);
                        CHECK(rect.right() <= layout.card.right() - 2 * pad + 0.01f);
                        if (index > 0)
                            CHECK(rect.left() > buttons[index - 1].first.right());
                    }
                CHECK(row.front().first.top() == doctest::Approx(layout.action.top()));
                if (two_rows) {
                    CHECK(above.front().first.bottom() < layout.action.top());
                    CHECK(layout.action.center().x == doctest::Approx(layout.card.center().x).epsilon(0.001));
                }
                const Row &centred = two_rows ? above : row;
                const float middle = (centred.front().first.left() + centred.back().first.right()) / 2;
                CHECK(middle == doctest::Approx(layout.card.center().x).epsilon(0.001));
            }
}

TEST_CASE("beside its button rows, Dotio's card shows its not-counted reason and save note again, upright, "
          "on its side and on a larger phone (#1185)") {
    kinetra::SyntheticInput synthetic;
    const auto none = synthetic.next_frame();
    const auto theme = kinetra::ui::default_theme();
    dotio::RoundEnd end = counted_round();
    end.invulnerable_used = true;
    dotio::RecordShown record;
    record.before = dotio::Record{};
    record.save_failed = true;
    for (const kinetra::Vec2 size : {kinetra::Vec2{360, 640}, kinetra::Vec2{640, 360},
                                     kinetra::Vec2{412, 915}, kinetra::Vec2{915, 412}}) {
        CAPTURE(size.x);
        CAPTURE(size.y);
        auto screen = dotio::end_screen_of(end, {}, record, 42u);
        dotio::show_killcam(screen, dotio::killcam_seconds);
        kinetra::ui::FrameState state;
        const kinetra::ui::Frame frame(none, theme, kinetra::DebugMenu::scale(size), state, nullptr);
        const kinetra::ui::Rect area{{0, 0}, size};
        dotio::fit_end_screen(screen, frame, area, true);
        const auto layout = kinetra::ui::end_screen_layout(frame, area, screen);
        std::size_t shown = 0;
        for (std::size_t index = 0; index < screen.sections.size(); ++index)
            if (std::holds_alternative<kinetra::ui::EndNotes>(screen.sections[index]) &&
                index != dotio::button_row_section(screen) && layout.sections[index].size.y > 0)
                ++shown;
        CHECK(shown == 2);
    }
}

namespace {

struct FittedCard {
    std::size_t sections{};
    std::optional<kinetra::ui::Rect> view;
    kinetra::ui::Rect card, action, launcher, watch, list;
};

FittedCard fit_card(kinetra::ui::EndScreen &screen, kinetra::Vec2 size, bool watch) {
    kinetra::SyntheticInput synthetic;
    const auto none = synthetic.next_frame();
    const auto theme = kinetra::ui::default_theme();
    kinetra::ui::FrameState state;
    const kinetra::ui::Frame frame(none, theme, kinetra::DebugMenu::scale(size), state, nullptr);
    const kinetra::ui::Rect area{{0, 0}, size};
    dotio::fit_end_screen(screen, frame, area, watch);
    const auto layout = kinetra::ui::end_screen_layout(frame, area, screen);
    const auto launcher = dotio::launcher_layout(frame, area, screen);
    const auto replays = dotio::replay_buttons_layout(frame, area, screen, launcher, watch);
    return {screen.sections.size(),
            dotio::killcam_view(frame, area, screen),
            layout.card,
            layout.action,
            launcher,
            replays.watch,
            replays.list};
}

bool same_rect(kinetra::ui::Rect a, kinetra::ui::Rect b) {
    return a.corner.x == doctest::Approx(b.corner.x) && a.corner.y == doctest::Approx(b.corner.y) &&
           a.size.x == doctest::Approx(b.size.x) && a.size.y == doctest::Approx(b.size.y);
}

}

TEST_CASE(
    "Dotio's death overview with every note, the whole-run killcam and a refused seed keeps the killcam "
    "and every button on common phone sizes, upright, on its side and in device pixels (#1168)") {
    const auto overlaps = [](kinetra::ui::Rect a, kinetra::ui::Rect b) {
        return a.left() < b.right() && b.left() < a.right() && a.top() < b.bottom() && b.top() < a.bottom();
    };
    const auto inside = [](kinetra::ui::Rect inner, kinetra::ui::Rect outer) {
        return inner.left() >= outer.left() && inner.right() <= outer.right() && inner.top() >= outer.top() &&
               inner.bottom() <= outer.bottom();
    };
    dotio::RoundEnd end = counted_round();
    end.invulnerable_used = true;
    end.balance_changed = true;
    dotio::RecordShown record;
    record.before = dotio::Record{};
    record.new_record = true;
    record.save_failed = true;
    for (const kinetra::Vec2 size :
         {kinetra::Vec2{360, 640}, kinetra::Vec2{640, 360}, kinetra::Vec2{360, 800}, kinetra::Vec2{800, 360},
          kinetra::Vec2{412, 915}, kinetra::Vec2{915, 412}, kinetra::Vec2{1080, 2400},
          kinetra::Vec2{2400, 1080}}) {
        CAPTURE(size.x);
        CAPTURE(size.y);
        auto screen = dotio::end_screen_of(end, {.slowed = true, .stepped = true}, record, 4294967295u);
        dotio::show_killcam(screen, dotio::killcam_seconds / 2);
        dotio::show_seed_refused(screen, true);
        const FittedCard fitted = fit_card(screen, size, true);
        const kinetra::ui::Rect area{{0, 0}, size};
        REQUIRE_MESSAGE(fitted.view, "the killcam's preview is shown");
        CHECK(fitted.view->size.x >= 1);
        CHECK(inside(*fitted.view, area));
        const std::vector<std::pair<kinetra::ui::Rect, std::string_view>> buttons{
            {fitted.action, "PLAY AGAIN"},
            {fitted.launcher, dotio::launcher_label},
            {fitted.watch, dotio::watch_button_label},
            {fitted.list, dotio::replays_button_label}};
        for (std::size_t index = 0; index < buttons.size(); ++index) {
            const auto [rect, label] = buttons[index];
            CAPTURE(label);
            CHECK(rect.size.x > 0);
            CHECK(rect.size.y > 0);
            CHECK(inside(rect, area));
            CHECK_FALSE(overlaps(rect, *fitted.view));
            for (std::size_t other = index + 1; other < buttons.size(); ++other)
                CHECK_FALSE(overlaps(rect, buttons[other].first));
        }
    }
}

TEST_CASE("fitting Dotio's death overview keeps every section the card was made with, in order, and a card "
          "turned from side to side lays out as one fitted fresh at that size (#1168)") {
    dotio::RoundEnd end = counted_round();
    end.invulnerable_used = true;
    dotio::RecordShown record;
    record.save_failed = true;
    const auto made = [&] {
        auto screen = dotio::end_screen_of(end, {}, record, 42u);
        dotio::show_killcam(screen, dotio::killcam_seconds);
        return screen;
    };
    const auto original = made();
    auto turned = made();
    for (const kinetra::Vec2 size :
         {kinetra::Vec2{412, 915}, kinetra::Vec2{915, 412}, kinetra::Vec2{1280, 800}, kinetra::Vec2{390, 844},
          kinetra::Vec2{915, 330}, kinetra::Vec2{412, 915}, kinetra::Vec2{1280, 800},
          kinetra::Vec2{915, 412}}) {
        CAPTURE(size.x);
        CAPTURE(size.y);
        for (const bool watch : {false, true}) {
            CAPTURE(watch);
            const FittedCard again = fit_card(turned, size, watch);
            auto fresh_screen = made();
            const FittedCard fresh = fit_card(fresh_screen, size, watch);
            CHECK(again.sections == fresh.sections);
            CHECK(again.sections <= original.sections.size() + 1);
            for (std::size_t index = 0; index < original.sections.size(); ++index) {
                CAPTURE(index);
                CHECK(turned.sections[index].index() == original.sections[index].index());
            }
            if (const auto *notes = std::get_if<kinetra::ui::EndNotes>(&turned.sections.back());
                notes && turned.sections.size() == original.sections.size())
                CHECK(notes->lines == std::vector<std::string>{"The new record could not be saved."});
            REQUIRE(again.view);
            REQUIRE(fresh.view);
            CHECK(same_rect(*again.view, *fresh.view));
            CHECK(same_rect(again.card, fresh.card));
            CHECK(same_rect(again.action, fresh.action));
            CHECK(same_rect(again.launcher, fresh.launcher));
            CHECK(same_rect(again.watch, fresh.watch));
            CHECK(same_rect(again.list, fresh.list));
        }
    }
}

TEST_CASE("on a desktop window Dotio's REPLAYS, WATCH and LAUNCHER keep two paddings beside their label, and "
          "only on a phone does that padding shrink (#1185)") {
    kinetra::SyntheticInput synthetic;
    const auto none = synthetic.next_frame();
    const auto theme = kinetra::ui::default_theme();
    for (const kinetra::Vec2 size : {kinetra::Vec2{1280, 720}, kinetra::Vec2{1920, 1080},
                                     kinetra::Vec2{360, 640}, kinetra::Vec2{412, 915}}) {
        CAPTURE(size.x);
        CAPTURE(size.y);
        auto screen = dotio::end_screen_of(counted_round(), {}, {}, 42u);
        kinetra::ui::FrameState state;
        const float scale = kinetra::DebugMenu::scale(size);
        const kinetra::ui::Frame frame(none, theme, scale, state, nullptr);
        const kinetra::ui::Rect area{{0, 0}, size};
        const bool desktop = size.x >= 1280;
        dotio::fit_end_screen(screen, frame, area, desktop);
        REQUIRE(screen.row);
        const auto launcher = dotio::launcher_layout(frame, area, screen);
        const auto replays = dotio::replay_buttons_layout(frame, area, screen, launcher, desktop);
        const float pad = theme.metrics.padding * scale;
        for (const auto &[rect, label] : {std::pair{replays.list, dotio::replays_button_label},
                                          std::pair{replays.watch, dotio::watch_button_label},
                                          std::pair{launcher, dotio::launcher_label}}) {
            CAPTURE(label);
            if (!desktop && label == dotio::watch_button_label)
                continue;
            const float full =
                kinetra::ui::text_width(theme, kinetra::ui::TextRole::body, label) * scale + 4 * pad;
            if (desktop)
                CHECK(rect.size.x == doctest::Approx(full));
            else
                CHECK(rect.size.x < full - 0.5f);
        }
    }
}

TEST_CASE(
    "where the centred row does not fit Dotio's card, REPLAYS, WATCH, LAUNCHER and PLAY AGAIN all still "
    "show inside the card, none on another (#1185)") {
    kinetra::SyntheticInput synthetic;
    const auto none = synthetic.next_frame();
    const auto theme = kinetra::ui::default_theme();
    const auto overlaps = [](kinetra::ui::Rect a, kinetra::ui::Rect b) {
        return a.left() < b.right() && b.left() < a.right() && a.top() < b.bottom() && b.top() < a.bottom();
    };
    for (const bool watch : {true, false})
        for (const kinetra::Vec2 size : {kinetra::Vec2{390, 844}, kinetra::Vec2{412, 915}}) {
            CAPTURE(watch);
            CAPTURE(size.x);
            auto screen = dotio::end_screen_of(counted_round(), {}, {}, 42u);
            kinetra::ui::FrameState state;
            const kinetra::ui::Frame frame(none, theme, 2, state, nullptr);
            const kinetra::ui::Rect area{{0, 0}, size};
            dotio::fit_end_screen(screen, frame, area, watch);
            CHECK_FALSE(screen.row);
            const auto layout = kinetra::ui::end_screen_layout(frame, area, screen);
            const auto launcher = dotio::launcher_layout(frame, area, screen);
            const auto replays = dotio::replay_buttons_layout(frame, area, screen, launcher, watch);
            std::vector<kinetra::ui::Rect> buttons{layout.action, launcher, replays.list};
            if (watch)
                buttons.push_back(replays.watch);
            for (std::size_t i = 0; i < buttons.size(); ++i) {
                CAPTURE(i);
                CHECK(buttons[i].size.x > 0);
                CHECK(buttons[i].size.y > 0);
                CHECK(buttons[i].left() >= layout.card.left() - 0.01f);
                CHECK(buttons[i].right() <= layout.card.right() + 0.01f);
                CHECK(buttons[i].top() >= layout.card.top() - 0.01f);
                CHECK(buttons[i].bottom() <= layout.card.bottom() + 0.01f);
                for (std::size_t j = i + 1; j < buttons.size(); ++j)
                    CHECK_FALSE(overlaps(buttons[i], buttons[j]));
            }
        }
}

namespace {

struct CardParts {
    std::vector<std::pair<kinetra::ui::Rect, std::string_view>> buttons, others;
    kinetra::ui::Rect card, field, refusal;
    float fresh_wanted{};
};

CardParts parts_of(kinetra::ui::EndScreen screen, kinetra::Vec2 size) {
    namespace ui = kinetra::ui;
    kinetra::SyntheticInput synthetic;
    const auto none = synthetic.next_frame();
    const auto theme = ui::default_theme();
    ui::FrameState state;
    const ui::Frame frame(none, theme, kinetra::DebugMenu::scale(size), state, nullptr);
    const ui::Rect area{{0, 0}, size};
    dotio::show_killcam(screen, dotio::killcam_seconds);
    dotio::fit_end_screen(screen, frame, area, true);
    const auto layout = ui::end_screen_layout(frame, area, screen);
    const auto launcher = dotio::launcher_layout(frame, area, screen);
    const auto replays = dotio::replay_buttons_layout(frame, area, screen, launcher, true);
    const auto seed = dotio::seed_entry_layout(frame, area, screen);
    REQUIRE(seed);
    CardParts parts;
    parts.buttons = {{replays.list, dotio::replays_button_label},
                     {replays.watch, dotio::watch_button_label},
                     {launcher, dotio::launcher_label},
                     {layout.action, "PLAY AGAIN"},
                     {seed->fresh, dotio::new_button_label}};
    parts.others = {{layout.title, "title"},
                    {layout.badge, "badge"},
                    {layout.subtitle, "subtitle"},
                    {seed->control, dotio::seed_label},
                    {seed->refusal, "refusal"}};
    for (std::size_t index = 0; index < layout.sections.size(); ++index)
        if (index != dotio::button_row_section(screen))
            parts.others.emplace_back(layout.sections[index], "section");
    parts.card = layout.card;
    parts.field = seed->field;
    parts.refusal = seed->refusal;
    parts.fresh_wanted =
        (ui::text_width(theme, ui::TextRole::body, dotio::new_button_label) + 4 * theme.metrics.padding) *
        frame.scale();
    return parts;
}

void check_apart_inside_card(const CardParts &parts) {
    constexpr float slack = 0.01f;
    auto all = parts.buttons;
    all.insert(all.end(), parts.others.begin(), parts.others.end());
    std::erase_if(all, [](const auto &part) { return part.first.size.x <= 0 || part.first.size.y <= 0; });
    for (std::size_t index = 0; index < all.size(); ++index) {
        const auto [rect, name] = all[index];
        CAPTURE(name);
        CHECK(rect.left() >= parts.card.left() - slack);
        CHECK(rect.right() <= parts.card.right() + slack);
        CHECK(rect.top() >= parts.card.top() - slack);
        CHECK(rect.bottom() <= parts.card.bottom() + slack);
        for (std::size_t other = index + 1; other < all.size(); ++other) {
            const auto [next, next_name] = all[other];
            CAPTURE(next_name);
            CHECK_FALSE((rect.left() + slack < next.right() && next.left() + slack < rect.right() &&
                         rect.top() + slack < next.bottom() && next.top() + slack < rect.bottom()));
        }
    }
}

}

TEST_CASE(
    "REPLAYS, WATCH, LAUNCHER, PLAY AGAIN and NEW all show on Dotio's card in an upright window that is "
    "not tall, such as a phone's browser with its bars (#1918)") {
    for (const kinetra::Vec2 size : {kinetra::Vec2{320, 480}, kinetra::Vec2{375, 553},
                                     kinetra::Vec2{420, 600}, kinetra::Vec2{480, 640}}) {
        CAPTURE(size.x);
        CAPTURE(size.y);
        const auto parts = parts_of(dotio::end_screen_of(counted_round(), {}, {}, 42u), size);
        for (const auto &[rect, label] : parts.buttons) {
            CAPTURE(label);
            CHECK(rect.size.x > 0);
            CHECK(rect.size.y > 0);
        }
        const float gap = 2 * kinetra::ui::default_theme().metrics.gap * kinetra::DebugMenu::scale(size);
        CHECK_MESSAGE(parts.buttons[0].first.bottom() == doctest::Approx(parts.buttons[3].first.top() - gap),
                      "the upper row stands right above PLAY AGAIN");
        check_apart_inside_card(parts);
    }
}

TEST_CASE("the seed's field, its refusal and NEW at its full width lie on nothing else of Dotio's card, with "
          "and without the badge and the notes, on phones and desktops (#1918)") {
    dotio::RoundEnd noted = counted_round();
    noted.invulnerable_used = true;
    for (const bool badge : {false, true})
        for (const bool full : {false, true})
            for (const bool refused : {false, true})
                for (const kinetra::Vec2 size :
                     {kinetra::Vec2{320, 568}, kinetra::Vec2{360, 640}, kinetra::Vec2{412, 915},
                      kinetra::Vec2{568, 320}, kinetra::Vec2{800, 480}, kinetra::Vec2{1280, 800},
                      kinetra::Vec2{1920, 1080}}) {
                    CAPTURE(badge);
                    CAPTURE(full);
                    CAPTURE(refused);
                    CAPTURE(size.x);
                    dotio::RecordShown record;
                    record.new_record = badge;
                    record.save_failed = full;
                    auto screen =
                        dotio::end_screen_of(full ? noted : counted_round(), {}, record, 4294967295u);
                    dotio::show_seed_refused(screen, refused);
                    const auto parts = parts_of(screen, size);
                    CHECK(parts.field.size.y > 0);
                    CHECK((parts.refusal.size.y > 0) == refused);
                    CHECK(parts.buttons.back().first.size.x == doctest::Approx(parts.fresh_wanted));
                    check_apart_inside_card(parts);
                }
}
