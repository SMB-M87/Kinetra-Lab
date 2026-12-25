#include "dotio/application.h"
#include "dotio/navigation/route.h"
#include "dotio/snapshot.h"
#include "dotio/testing/worlds.h"

#include <kinetra/simulation/snapshot.h>
#include <kinetra/view/camera.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using namespace dotio;

namespace {

std::string state_of(const Application &application) {
    std::ostringstream out;
    application.store(out);
    return out.str();
}

std::string snapshot_of(const Application &application, std::uint64_t at = 0) {
    std::ostringstream out;
    store_snapshot(out, application, at);
    return out.str();
}

std::unique_ptr<Application> restored(const std::string &snapshot) {
    std::istringstream in(snapshot);
    return restored_snapshot(in);
}

kinetra::Camera2D camera() {
    kinetra::Camera2D view;
    view.viewport = {1280, 720};
    view.pixels_per_unit = initial_zoom;
    return view;
}

void frame(Application &application, kinetra::Camera2D &view, int at) {
    const float angle = float(at) * 0.01f;
    Commands commands;
    commands.direction = {std::cos(angle), std::sin(angle)};
    commands.shoot = at % 30 < 15;
    commands.aim = view.position + kinetra::Vec2{std::cos(angle * 3), std::sin(angle * 3)} * 10.f;
    application.advance(1.0 / 60, commands, view);
}

std::unique_ptr<Application> busy_run(std::uint32_t seed, int strength) {
    auto application = std::make_unique<Application>(seed);
    auto &world = application->simulation();
    world.set_passing(true);
    world.enemy_tuning().wander = WanderMode::path;
    world.enemy_tuning().paths.pursuit = true;
    world.enemy_tuning().paths.smoothing = kinetra::PathSmoothing::funnel;
    world.enemy_tuning().strength = strength;
    return application;
}

}

TEST_CASE("a dotio snapshot taken at any frame goes on as the run does" * doctest::test_suite("long")) {
    for (const auto &[seed, strength] : std::vector<std::pair<std::uint32_t, int>>{{42, 0}, {7, 3}}) {
        CAPTURE(seed);
        auto run = busy_run(seed, strength);
        auto view = camera();
        for (int at = 0; at < 1800; ++at) {
            frame(*run, view, at);
            if (at % 150 != 149)
                continue;
            CAPTURE(at);
            auto again = restored(snapshot_of(*run, std::uint64_t(at)));
            auto again_view = view;
            REQUIRE(state_of(*again) == state_of(*run));
            for (int i = 1; i <= 150; ++i) {
                frame(*run, view, at + i);
                frame(*again, again_view, at + i);
            }
            at += 150;
            REQUIRE(again->fingerprint() == run->fingerprint());
            REQUIRE(state_of(*again) == state_of(*run));
        }
    }
}

TEST_CASE("a new dotio run stores and restores before its first tick") {
    const auto run = busy_run(5, 1);
    const auto again = restored(snapshot_of(*run));
    CHECK(again->fingerprint() == run->fingerprint());
    CHECK(state_of(*again) == state_of(*run));
}

TEST_CASE("a dotio snapshot restores with every path smoothing the tuning accepts" *
          doctest::test_suite("long")) {
    for (int value = int(kinetra::PathSmoothing::none); value <= int(kinetra::PathSmoothing::fillet);
         ++value) {
        CAPTURE(value);
        auto run = busy_run(3, 1);
        run->simulation().enemy_tuning().paths.smoothing = kinetra::PathSmoothing(value);
        auto view = camera();
        for (int at = 0; at < 60; ++at)
            frame(*run, view, at);
        auto again = restored(snapshot_of(*run, 59));
        CHECK(again->simulation().enemy_tuning().paths.smoothing == kinetra::PathSmoothing(value));
        REQUIRE(state_of(*again) == state_of(*run));
        auto again_view = view;
        for (int at = 60; at < 120; ++at) {
            frame(*run, view, at);
            frame(*again, again_view, at);
        }
        CHECK(again->fingerprint() == run->fingerprint());
        CHECK(state_of(*again) == state_of(*run));
    }
}

namespace {
std::unique_ptr<Application> hunted_run(kinetra::Camera2D &view, int strength = 3) {
    auto run = busy_run(7, strength);
    for (int at = 0; at < 3600; ++at) {
        frame(*run, view, at);
        const auto plan = run->simulation().expected_pursuit();
        if (plan && plan->pursuers.size() >= std::size_t(strength > 1 ? 2 : 1) && plan->player.size() > 1)
            return run;
    }
    return nullptr;
}

std::string with_line(std::string text, const std::string &tag, const std::string &line) {
    const auto at = text.find("\n" + tag + " ");
    REQUIRE(at != std::string::npos);
    const auto start = at + 1;
    return text.replace(start, text.find('\n', start) - start, line);
}
}

TEST_CASE("a dotio snapshot keeps the expected pursuit, who moves and in which round") {
    auto view = camera();
    const auto run = hunted_run(view);
    REQUIRE(run);
    const auto again = restored(snapshot_of(*run));
    CHECK(again->simulation().expected_pursuit() == run->simulation().expected_pursuit());
    REQUIRE(again->simulation().pursuit_group());
    CHECK(again->simulation().pursuit_group()->slots == run->simulation().pursuit_group()->slots);
    CHECK(again->simulation().pursuit_group()->goals == run->simulation().pursuit_group()->goals);
    CHECK(state_of(*again) == state_of(*run));
}

TEST_CASE("a dotio snapshot restores after the maze moved under a plan") {
    auto view = camera();
    const auto run = hunted_run(view);
    REQUIRE(run);
    auto &world = run->simulation();
    world.get_player().body.position.x += Grid::cell_size * 40;
    REQUIRE(world.stream_around_player() != kinetra::Vec2{});
    CHECK_FALSE(world.expected_pursuit());
    const auto again = restored(snapshot_of(*run));
    CHECK(state_of(*again) == state_of(*run));
}

TEST_CASE("a dotio run restored in a hunt expects the same pursuit as the first run, frame by frame") {
    for (const int strength : {1, 2, 4}) {
        CAPTURE(strength);
        auto view = camera();
        const auto run = hunted_run(view, strength);
        REQUIRE(run);
        const auto again = restored(snapshot_of(*run));
        auto again_view = view;
        int planned = 0;
        for (int at = 0; at < 240; ++at) {
            CAPTURE(at);
            const auto expected = run->simulation().expected_pursuit();
            REQUIRE(again->simulation().expected_pursuit() == expected);
            planned += expected.has_value();
            frame(*run, view, at);
            frame(*again, again_view, at);
        }
        CHECK(planned > 5);
        CHECK(state_of(*again) == state_of(*run));
    }
}

TEST_CASE("a dotio run whose horde and hunter search goes on from a snapshot as the run does, frame by frame "
          "over window shifts (#247, #248)" *
          doctest::test_suite("long")) {
    for (const int strength : {2, 4}) {
        CAPTURE(strength);
        auto run = std::make_unique<Application>(11u + std::uint32_t(strength), Difficulty::hard);
        run->debug = run->invulnerable = true;
        auto &world = run->simulation();
        world.set_passing(true);
        world.enemy_tuning().strength = strength;
        world.settings().first_hunter_seconds = 5;
        REQUIRE(world.enemy_tuning().paths.smoothing == kinetra::PathSmoothing::fillet);
        REQUIRE(world.enemy_tuning().paths.pursuit);
        auto view = camera();
        std::unique_ptr<Application> again;
        auto again_view = view;
        int shifts = 0, planned_since_a_shift = 0, hunted = 0;
        for (int at = 0; at < 3600; ++at) {
            CAPTURE(at);
            if (at % 200 == 100) {
                if (again)
                    REQUIRE(state_of(*again) == state_of(*run));
                again = restored(snapshot_of(*run, std::uint64_t(at)));
                again->debug = again->invulnerable = true;
                again_view = view;
            }
            if (at % 600 == 599) {
                const auto cell = Grid::cell_of(world.get_player().body.position);
                math::GridEntry far{cell.row, cell.column + 34};
                while (world.grid().cell(far.row, far.column) != 0)
                    --far.column;
                for (auto *each : {run.get(), again.get()})
                    each->simulation().get_player().body.position = Grid::center_of(far);
            }
            const auto corner = world.window_corner();
            frame(*run, view, at);
            if (again) {
                frame(*again, again_view, at);
                REQUIRE(again->fingerprint() == run->fingerprint());
                REQUIRE(again->simulation().expected_pursuit() == world.expected_pursuit());
            }
            shifts += world.window_corner() != corner;
            planned_since_a_shift += shifts > 0 && world.expected_pursuit().has_value();
            hunted += world.hunter() != nullptr;
        }
        CHECK(shifts >= 2);
        CHECK(planned_since_a_shift > 60);
        CHECK(hunted > 600);
    }
}

TEST_CASE("a dotio snapshot restores after the player left the plan's window and nobody hunts any more") {
    auto view = camera();
    const auto run = hunted_run(view);
    REQUIRE(run);
    auto &world = run->simulation();
    for (auto &enemy : world.get_enemies())
        enemy.is_active = false;
    const auto from = Grid::cell_of(world.get_player().body.position);
    world.grid().fill(1);
    world.grid().set_cell(from.row, from.column, 0);
    world.plan_pursuits();
    CHECK_FALSE(world.pursuit_group());
    CHECK_FALSE(world.expected_pursuit());
    const auto again = restored(snapshot_of(*run));
    CHECK_FALSE(again->simulation().expected_pursuit());
    CHECK(state_of(*again) == state_of(*run));
}

TEST_CASE("a dotio snapshot refuses a hunting group that its plan does not know") {
    auto view = camera();
    const auto run = hunted_run(view);
    REQUIRE(run);
    const auto text = snapshot_of(*run);
    const auto slots = run->simulation().pursuit_group()->slots;
    std::string repeated = "pursuit.group_slots " + std::to_string(slots.size());
    for (std::size_t i = 0; i < slots.size(); ++i)
        repeated += " " + std::to_string(slots.front());
    std::string fewer = "pursuit.group_slots " + std::to_string(slots.size() - 1);
    for (std::size_t i = 1; i < slots.size(); ++i)
        fewer += " " + std::to_string(slots[i]);
    for (const auto &damaged : {repeated, fewer}) {
        CAPTURE(damaged);
        CHECK_THROWS_WITH_AS(restored(with_line(text, "pursuit.group_slots", damaged)),
                             doctest::Contains("a pursuit plan"), std::runtime_error);
    }
}

TEST_CASE(
    "a dotio snapshot refuses a plan with an empty path, a goal too few or too many, or a player outside "
    "its window") {
    auto view = camera();
    const auto run = hunted_run(view);
    REQUIRE(run);
    const auto text = snapshot_of(*run);
    REQUIRE(text.find("\npursuit.group 1 ") != std::string::npos);
    const auto goals = [](std::size_t count) {
        std::string line = "pursuit.goals " + std::to_string(count);
        for (std::size_t i = 0; i < count; ++i)
            line += " 0";
        return line;
    };
    const auto members = run->simulation().pursuit_group()->slots.size();
    CHECK_NOTHROW(restored(with_line(text, "pursuit.goals", goals(members))));
    for (const auto &[tag, damaged] : {std::pair<std::string, std::string>{"pursuit.path", "pursuit.path 0"},
                                       {"pursuit.goals", goals(members - 1)},
                                       {"pursuit.goals", goals(members + 1)},
                                       {"pursuit.group", "pursuit.group 1 0 0"}}) {
        CAPTURE(damaged);
        CHECK_THROWS_WITH_AS(restored(with_line(text, tag, damaged)), doctest::Contains("a pursuit plan"),
                             std::runtime_error);
    }
}

TEST_CASE("a dotio snapshot refuses an expected line that fits no plan") {
    auto view = camera();
    const auto run = hunted_run(view);
    REQUIRE(run);
    const auto text = snapshot_of(*run);
    const auto replaced = [&text](const std::string &from, const std::string &to) {
        auto changed = text;
        const auto at = changed.find(from);
        REQUIRE(at != std::string::npos);
        return changed.replace(at, from.size(), to);
    };
    const auto start = text.find("pursuit.move ");
    REQUIRE(start != std::string::npos);
    const auto first = text.substr(start, text.find('\n', start) - start);
    REQUIRE(first.starts_with("pursuit.move 0 1 "));
    const auto vertex = first.substr(std::string("pursuit.move 0 1 ").size());
    for (const std::string &damaged : {"pursuit.move 9 1 " + vertex, "pursuit.move 0 0 " + vertex,
                                       "pursuit.move 0 7 " + vertex, std::string("pursuit.move 0 1 4000")}) {
        CAPTURE(damaged);
        CHECK_THROWS_WITH_AS(restored(replaced(first, damaged)), doctest::Contains("a pursuit plan"),
                             std::runtime_error);
    }
}

TEST_CASE("a dotio snapshot refuses a path smoothing that does not exist (#1273)") {
    auto run = busy_run(3, 1);
    for (const int value : {-1, int(kinetra::PathSmoothing::fillet) + 1}) {
        CAPTURE(value);
        run->simulation().enemy_tuning().paths.smoothing = kinetra::PathSmoothing(value);
        const auto text = snapshot_of(*run);
        const auto reason = "Unknown choice " + std::to_string(value) + " on state line 'tuning'";
        CHECK_THROWS_WITH_AS(restored(text), doctest::Contains(reason.c_str()), std::runtime_error);
    }
}

TEST_CASE("a dotio snapshot keeps the search's weights, and today's weights leave its text as it was (#248)" *
          doctest::test_suite("long")) {
    const auto words = [](const std::string &text) {
        const auto from = text.find("\npursuit ") + 1;
        std::istringstream line(text.substr(from, text.find('\n', from) - from));
        std::size_t count = 0;
        for (std::string word; line >> word;)
            ++count;
        return count;
    };
    const auto played = [](std::optional<kinetra::PursuitWeights> weights, int frames) {
        auto run = busy_run(7, 3);
        auto level = strength_levels[3];
        if (weights)
            level.set_weights(*weights);
        run->simulation().override_strength_level(level);
        auto view = camera();
        for (int at = 0; at < frames; ++at)
            frame(*run, view, at);
        return run;
    };
    const kinetra::PursuitWeights other{.territory = 4, .exits = 16, .distance = 1};
    CHECK(snapshot_of(*played(pursuit_weights, 600)) == snapshot_of(*played(std::nullopt, 600)));
    CHECK(words(snapshot_of(*played(other, 0))) == words(snapshot_of(*played(std::nullopt, 0))) + 3);
    const auto own = played(other, 600);
    const auto text = snapshot_of(*own, 600);
    auto again = restored(text);
    REQUIRE(state_of(*again) == state_of(*own));
    auto view = camera();
    auto again_view = view;
    for (int at = 600; at < 1200; ++at) {
        frame(*own, view, at);
        frame(*again, again_view, at);
    }
    CHECK(again->fingerprint() == own->fingerprint());
    CHECK(state_of(*again) == state_of(*own));

    for (const std::string damaged : {" 0 0 0", " -1 16 1", " 4 1001 1"}) {
        CAPTURE(damaged);
        auto broken = text;
        broken.replace(broken.find(" 4 16 1", broken.find("\npursuit ")), 7, damaged);
        CHECK_THROWS_WITH_AS(restored(broken), doctest::Contains("pursuit weights"), std::runtime_error);
    }
}

TEST_CASE(
    "a dotio snapshot writes a level without weights of its own as before weights could be set (#248)") {
    const auto line = [](const std::optional<StrengthLevel> &level) {
        auto run = busy_run(5, 2);
        run->simulation().override_strength_level(level);
        const auto text = snapshot_of(*run);
        CHECK(state_of(*restored(text)) == state_of(*run));
        const auto from = text.find("\npursuit ") + 1;
        return text.substr(from, text.find('\n', from) - from);
    };
    auto level = strength_levels[4];
    CHECK(line(std::nullopt).ends_with(" 0 0 0 0"));
    CHECK(line(level).ends_with(" 0 1 4 3000 3 0 0 0 0"));
    level.set_weights({.territory = 0, .exits = 0, .distance = 7});
    CHECK(line(level).ends_with(" 0 2 4 3000 3 0 0 0 0 7 0 0"));
}

TEST_CASE("a dotio snapshot keeps the weights a plan was made with apart from those set since (#248)" *
          doctest::test_suite("long")) {
    auto run = busy_run(7, 3);
    auto planned = strength_levels[3];
    planned.set_weights({.territory = 4, .exits = 16, .distance = 1});
    run->simulation().override_strength_level(planned);
    auto view = camera();
    const std::string weights = " 4 16 1";
    const auto times_stored = [&weights](const std::string &text) {
        const auto start = text.find("\npursuit ") + 1;
        const auto line = text.substr(start, text.find('\n', start) - start);
        int times = 0;
        for (auto at = line.find(weights); at != std::string::npos; at = line.find(weights, at + 1))
            ++times;
        return times;
    };
    int saved = 0;
    while (saved < 600 || (saved < 1200 && times_stored(snapshot_of(*run, std::uint64_t(saved))) < 2))
        frame(*run, view, saved++);
    auto next = planned;
    next.set_weights({.territory = 0, .exits = 0, .distance = 1000});
    for (const auto &level :
         {std::optional<StrengthLevel>{}, std::optional(strength_levels[3]), std::optional(next)}) {
        CAPTURE(level.has_value());
        run->simulation().override_strength_level(level);
        const auto text = snapshot_of(*run, std::uint64_t(saved));
        REQUIRE_MESSAGE(times_stored(text) == 1, "The run has no plan made with the weights to keep");
        auto live = restored(text);
        auto again = restored(snapshot_of(*live, std::uint64_t(saved)));
        CHECK(state_of(*live) == state_of(*run));
        auto live_view = view;
        auto again_view = view;
        for (int at = saved; at < saved + 300; ++at) {
            frame(*live, live_view, at);
            frame(*again, again_view, at);
        }
        CHECK(state_of(*again) == state_of(*live));
    }
    auto unknown = snapshot_of(*run, std::uint64_t(saved));
    const auto at = unknown.find(" 2 3 2000 3 0 0 0 0 1000", unknown.find("\npursuit "));
    REQUIRE(at != std::string::npos);
    unknown.replace(at, 2, " 3");
    CHECK_THROWS_WITH_AS(restored(unknown), doctest::Contains("Unknown choice 3"), std::runtime_error);
}

TEST_CASE("the dotio fingerprint changes with what decides how the run goes on") {
    auto run = busy_run(3, 0);
    auto view = camera();
    frame(*run, view, 0);
    const auto before = run->fingerprint();
    frame(*run, view, 1);
    CHECK(run->fingerprint() != before);
}

TEST_CASE("a dotio snapshot refuses what is not one, and a state that does not fit") {
    auto run = busy_run(9, 2);
    auto view = camera();
    for (int at = 0; at < 200; ++at)
        frame(*run, view, at);
    const auto text = snapshot_of(*run, 200);
    CHECK_NOTHROW(restored(text));
    const auto changed = [&](const std::string &tag, const std::string &with) {
        std::istringstream lines(text);
        std::string result;
        bool done = false;
        for (std::string line; std::getline(lines, line);) {
            const bool match = !done && line.rfind(tag + ' ', 0) == 0;
            result += (match ? with : line) + '\n';
            done = done || match;
        }
        REQUIRE(done);
        return result;
    };
    CHECK_THROWS_AS(restored(changed("kinetra-snapshot",
                                     "kinetra-snapshot 1 demo 1 tick 200 fingerprint 0000000000000000")),
                    std::runtime_error);
    CHECK_THROWS_AS(restored(changed("dotio-state", "dotio-state 999 9 0")), std::runtime_error);
    CHECK_THROWS_AS(restored(text.substr(0, text.size() / 2)), std::runtime_error);
    CHECK_THROWS_WITH_AS(
        restored(changed("kinetra-snapshot", "kinetra-snapshot 1 dotio " + std::to_string(snapshot_version) +
                                                 " tick 200 fingerprint 0123456789abcdef")),
        "Restored dotio state at tick 200 does not match its stored fingerprint", std::runtime_error);
    CHECK_THROWS_AS(restored(changed("decide", "decide 3 0")), std::runtime_error);
    CHECK_THROWS_AS(restored(changed("arrows", "arrows 666")), std::runtime_error);
    CHECK_THROWS_AS(restored(changed("pursuit.line", "pursuit.line 1 999999")), std::runtime_error);
}

TEST_CASE(
    "a dotio snapshot saved before the full-table flag, the gifts or the hunting group is refused by its "
    "version (#1411, #478)") {
    const Application run(9);
    const auto text = snapshot_of(run);
    const auto as_version = [&](std::uint32_t older, const std::string &tag) {
        const auto version = text.find(tag);
        REQUIRE(version != std::string::npos);
        const auto from = version + tag.size();
        return text.substr(0, from) + std::to_string(older) + text.substr(text.find(' ', from));
    };
    CHECK_NOTHROW(restored(text));
    REQUIRE(snapshot_version == 4);
    for (const std::uint32_t older : {1u, 2u, 3u}) {
        CAPTURE(older);
        const auto refusal = "version " + std::to_string(older) + " is not supported, only 4";
        CHECK_THROWS_WITH_AS(restored(as_version(older, "kinetra-snapshot 1 dotio ")),
                             doctest::Contains(("Dotio snapshot " + refusal).c_str()), std::runtime_error);
        CHECK_THROWS_WITH_AS(restored(as_version(older, "dotio-state ")),
                             doctest::Contains(("Invalid dotio state: " + refusal).c_str()),
                             std::runtime_error);
    }
}

TEST_CASE("a dotio snapshot keeps the gifts in the world, the taken ones and a gift that runs out (#478)") {
    auto run = busy_run(42, 1);
    auto view = camera();
    auto &world = run->simulation();
    const auto home = world.get_player().body.position;
    const auto taken = world.gifts().front();
    world.get_player().body.position = taken.position;
    world.get_player().*traits_of(taken.kind).value -= traits_of(taken.kind).amount;
    world.take_gifts();
    world.get_player().body.position = home;
    world.get_player().health = 50;
    world.add_gift({.kind = GiftKind::health, .position = home, .lasts = 900, .ticks_left = 600});
    const auto text = snapshot_of(*run);
    auto again = restored(text);
    const auto &kept = again->simulation().gifts();
    REQUIRE(kept.size() == world.gifts().size());
    for (std::size_t i = 0; i < kept.size(); ++i) {
        const auto &gift = world.gifts()[i];
        CHECK(kept[i].kind == gift.kind);
        CHECK(kept[i].position == gift.position);
        CHECK(kept[i].dead_end == gift.dead_end);
        CHECK(kept[i].lasts == gift.lasts);
        CHECK(kept[i].ticks_left == gift.ticks_left);
    }
    CHECK(again->simulation().taken_gifts() == std::vector{*taken.dead_end});
    CHECK(again->fingerprint() == run->fingerprint());
    frame(*run, view, 0);
    CHECK(run->simulation().gifts().size() + 1 == kept.size());
    auto view_again = camera();
    frame(*again, view_again, 0);
    CHECK(again->fingerprint() == run->fingerprint());
    REQUIRE(state_of(*again) == state_of(*run));

    auto unknown = text;
    const auto line = unknown.find("\ngift ");
    REQUIRE(line != std::string::npos);
    unknown.replace(line, 6, "\ngift 1");
    CHECK_THROWS_WITH_AS(restored(unknown), doctest::Contains("on state line 'gift'"), std::runtime_error);
}

TEST_CASE(
    "a dotio snapshot keeps struck and broken crates, the chances of gifts and the wait for aid (#478)") {
    auto run = busy_run(42, 1);
    auto &world = run->simulation();
    world.settings().kill_gift_chance = 1;
    const auto cracked = [&] {
        const auto &crates = world.get_objects();
        return std::size_t(
            std::ranges::find_if(crates, [](const auto &crate) { return crate.gift && crate.hits == 0; }) -
            crates.begin());
    };
    const auto strike = [&](std::size_t index) {
        world.add_bolt(world.get_objects()[index].body.position - kinetra::Vec2{40, 0}, {30, 0});
        world.update_bolts(1);
    };
    const auto first = cracked();
    strike(first);
    strike(first);
    REQUIRE(world.crates().broken().size() == 1);
    const auto second = cracked();
    strike(second);
    REQUIRE(world.get_objects()[second].hits == 1);
    for (int i = 0; i < 700; ++i) {
        world.get_player().mana = 0;
        world.take_gifts();
    }
    REQUIRE(world.pickups().aid_pause() > 0);
    REQUIRE(world.pickups().low_mana_ticks() > 0);
    auto again = restored(snapshot_of(*run));
    auto &kept = again->simulation();
    CHECK(state_of(*again) == state_of(*run));
    CHECK(kept.crates().broken() == world.crates().broken());
    CHECK(kept.get_objects()[second].hits == 1);
    CHECK(kept.get_objects()[second].gift == world.get_objects()[second].gift);
    CHECK(kept.pickups().aid_pause() == world.pickups().aid_pause());
    CHECK(kept.pickups().low_mana_ticks() == world.pickups().low_mana_ticks());
    const auto end = [&](Simulation &each) {
        for (int i = 0; i < 40; ++i) {
            const kinetra::Vec2 at = each.get_player().body.position + kinetra::Vec2{200, 0};
            auto &enemy = each.get_enemies()[0];
            enemy.is_active = true;
            enemy.body.position = at;
            enemy.hits_remaining = 1;
            each.settings().kill_gift_chance = 0.5f;
            each.add_bolt(at - kinetra::Vec2{60, 0}, {60, 0});
            each.update_bolts(1);
        }
        return each.fingerprint();
    };
    CHECK(end(kept) == end(world));
}

TEST_CASE("a dotio snapshot keeps the elites with their hits, their gifts and the next draws (#479)") {
    auto run = busy_run(42, 1);
    auto view = camera();
    auto &world = run->simulation();
    world.settings().first_elite_share = 0.4f;
    world.settings().later_elite_share = 0.6f;
    const auto enemies = [](Simulation &each) {
        return std::span(each.get_enemies().get_instances(), each.get_enemies().get_size());
    };
    const auto standing_elite = [](const Enemy &enemy) { return enemy.is_active && enemy.elite(); };
    const auto elites = [&](Simulation &each) {
        return std::ranges::count_if(enemies(each), standing_elite);
    };
    int at = 0;
    for (; elites(world) < 2; ++at)
        frame(*run, view, at);
    auto &elite = *std::ranges::find_if(enemies(world), standing_elite);
    elite.hits_remaining = 4;
    world.add_gift({.kind = GiftKind::mana,
                    .position = world.get_player().body.position + kinetra::Vec2{300, 0},
                    .lasts = 900,
                    .ticks_left = 600,
                    .large = true});
    auto again = restored(snapshot_of(*run));
    auto &kept = again->simulation();
    CHECK(state_of(*again) == state_of(*run));
    CHECK(kept.settings() == world.settings());
    for (std::size_t i = 0; i < world.get_enemies().get_size(); ++i) {
        const auto &enemy = world.get_enemies()[i], &copy = kept.get_enemies()[i];
        CHECK(copy.elite() == enemy.elite());
        CHECK(copy.full_hits() == enemy.full_hits());
        CHECK(copy.hits_remaining == enemy.hits_remaining);
        CHECK(copy.body.radius == enemy.body.radius);
    }
    CHECK(kept.gifts().back().large);
    std::vector<std::uint64_t> before;
    for (const auto &enemy : enemies(world))
        before.push_back(enemy.generation());
    auto view_again = view;
    for (const int last = at + 900; at < last; ++at) {
        frame(*run, view, at);
        frame(*again, view_again, at);
    }
    std::size_t slot = 0;
    CHECK(std::ranges::any_of(enemies(world), [&](const Enemy &enemy) {
        return enemy.generation() != before[slot++] && enemy.elite();
    }));
    CHECK(again->fingerprint() == run->fingerprint());
    REQUIRE(state_of(*again) == state_of(*run));
}

TEST_CASE("a dotio snapshot keeps the ally in each state, its bolts, the opened cages and its draws (#480)") {
    for (const bool falls : {false, true}) {
        CAPTURE(falls);
        auto run = busy_run(42, 1);
        auto view = camera();
        auto &world = run->simulation();
        world.free_ally(world.cages().all().front());
        auto &ally = world.ally();
        ally.free(world.get_player().body.position + kinetra::Vec2{0, 40});
        int at = 0;
        const auto shooting = [&] {
            return ally.is<Fight>() && std::ranges::any_of(std::span(world.get_ally_bolts().get_instances(),
                                                                     world.get_ally_bolts().get_size()),
                                                           &Bolt::is_active);
        };
        for (; at < 3000 && !shooting(); ++at)
            frame(*run, view, at);
        REQUIRE(shooting());
        ally.hit();
        for (int hit = 1; falls && hit < Ally::full_hits; ++hit)
            ally.hit();
        REQUIRE(ally.is<Fall>() == falls);
        if (falls)
            frame(*run, view, at++);
        world.drop_ally_gift({900, 900}, 1);
        auto again = restored(snapshot_of(*run));
        auto &kept = again->simulation();
        CHECK(state_of(*again) == state_of(*run));
        CHECK(kept.ally().states().index() == ally.states().index());
        CHECK(kept.ally().body.position == ally.body.position);
        CHECK(kept.ally().hits_left() == ally.hits_left());
        CHECK(kept.ally().shot_wait() == ally.shot_wait());
        CHECK(kept.ally().gift_wait() == ally.gift_wait());
        CHECK(kept.ally().facing() == ally.facing());
        CHECK(kept.cages().opened() == world.cages().opened());
        CHECK(kept.cages().all().size() == world.cages().all().size());
        CHECK(kept.cages().all().front().opened);
        auto view_again = view;
        for (const int last = at + 400; at < last; ++at) {
            frame(*run, view, at);
            frame(*again, view_again, at);
            for (auto *each : {&world, &kept})
                each->drop_ally_gift({900, 900}, 0.5f);
        }
        CHECK(again->fingerprint() == run->fingerprint());
        REQUIRE(state_of(*again) == state_of(*run));
    }
    {
        auto run = busy_run(42, 1);
        auto view = camera();
        auto &world = run->simulation();
        auto &ally = world.ally();
        const auto walks = [&] { return ally.is<Follow>() && !ally.route().route().empty(); };
        int at = 0;
        for (int cell = 0; cell < 40 && !walks(); ++cell) {
            for (auto &enemy : world.get_enemies())
                enemy.is_active = false;
            const int across = cell % 8 - 4, down = cell / 8 - 2;
            const auto near = dotio::Grid::cell_of(world.get_player().body.position);
            ally.free(dotio::Grid::center_of({near.row + down, near.column + across}));
            for (int tick = 0; tick < 6; ++tick)
                frame(*run, view, at++);
        }
        REQUIRE(walks());
        auto again = restored(snapshot_of(*run));
        const auto &kept = again->simulation().ally();
        CHECK(kept.is<Follow>());
        CHECK(kept.route().goal() == ally.route().goal());
        CHECK(std::ranges::equal(kept.route().route(), ally.route().route()));
        auto view_again = view;
        for (const int last = at + 200; at < last; ++at) {
            frame(*run, view, at);
            frame(*again, view_again, at);
        }
        CHECK(again->fingerprint() == run->fingerprint());
        REQUIRE(state_of(*again) == state_of(*run));
    }
    const Application run(9);
    auto unknown = snapshot_of(run);
    const auto line = unknown.find("\nally ");
    REQUIRE(line != std::string::npos);
    unknown.replace(line, 7, "\nally 4");
    CHECK_THROWS_WITH_AS(restored(unknown), doctest::Contains("the ally's state"), std::runtime_error);
}

TEST_CASE("the dotio fingerprint tells which crate was struck, how often, and which one is broken (#480)") {
    const auto of = [](std::initializer_list<std::size_t> strikes) {
        Application run(42);
        auto &world = run.simulation();
        std::vector<kinetra::Vec2> cracked;
        for (const auto &crate : world.get_objects())
            if (crate.gift)
                cracked.push_back(crate.body.position);
        REQUIRE(cracked.size() > 1);
        for (const auto crate : strikes) {
            world.add_bolt(cracked[crate] - kinetra::Vec2{40, 0}, {30, 0});
            world.update_bolts(1);
        }
        for (int tick = 0; tick < 901; ++tick)
            world.take_gifts();
        REQUIRE(std::ranges::none_of(world.gifts(), &Gift::runs_out));
        return run.fingerprint();
    };
    CHECK(of({0}) == of({0}));
    CHECK(of({0}) != of({1}));
    CHECK(of({0}) != of({}));
    CHECK(of({0, 0}) != of({0}));
    CHECK(of({0, 0}) != of({1, 1}));
}

TEST_CASE("the dotio fingerprint tells an ally, its health, its waits, its bolt and an opened cage (#480)") {
    const auto of = [](auto &&change) {
        Application run(42);
        auto &world = run.simulation();
        world.ally().free(world.get_player().body.position);
        change(world);
        return run.fingerprint();
    };
    const auto plain = of([](Simulation &) {});
    CHECK(plain == of([](Simulation &) {}));
    CHECK(plain != Application(42).fingerprint());
    CHECK(plain != of([](Simulation &world) { world.ally().hit(); }));
    CHECK(plain != of([](Simulation &world) { world.ally().enter<Fight>(); }));
    CHECK(plain != of([](Simulation &world) { world.ally().body.position.x += 1; }));
    CHECK(plain != of([](Simulation &world) { world.add_ally_bolt({900, 900}, {1, 0}); }));
    CHECK(plain != of([](Simulation &world) {
              const auto at = world.ally().body.position;
              world.free_ally(world.cages().all().front());
              world.ally().free(at);
          }));
    const auto waits = [&](int before_shot, int after_shot) {
        return of([=](Simulation &world) {
            auto &ally = world.ally();
            const auto walk = [&](int ticks) {
                for (int tick = 0; tick < ticks; ++tick)
                    ally.update(1);
            };
            walk(before_shot);
            ally.shoot(world.get_enemies()[0]);
            world.get_ally_bolts()[0].is_active = false;
            walk(after_shot);
            REQUIRE(ally.gift_wait() == Ally::ticks_per_gift - before_shot - after_shot);
            REQUIRE(ally.shot_wait() == Ally::ticks_per_shot - after_shot);
        });
    };
    CHECK(waits(0, 5) == waits(0, 5));
    CHECK_MESSAGE(waits(0, 5) != waits(5, 0), "the wait for a shot");
    CHECK_MESSAGE(waits(0, 5) != waits(1, 5), "the wait for a gift");
}

TEST_CASE("a dotio snapshot keeps an announced hunter, a living one and the wait for the next (#479)") {
    auto run = busy_run(42, 1);
    auto view = camera();
    auto &world = run->simulation();
    world.settings().first_hunter_seconds = 14;
    world.settings().later_hunter_seconds = 16;
    int at = 0;
    const auto goes_on = [&](int frames) {
        auto again = restored(snapshot_of(*run));
        auto again_view = view;
        auto &kept = again->simulation();
        CHECK(state_of(*again) == state_of(*run));
        CHECK(kept.hunts().call() == world.hunts().call());
        CHECK(kept.hunts().slot() == world.hunts().slot());
        REQUIRE(bool(kept.hunter()) == bool(world.hunter()));
        if (kept.hunter()) {
            CHECK(&kept.hunter()->simulation() == &kept);
            CHECK(kept.hunter()->body.radius == Enemy::hunter_radius);
            CHECK(kept.hunter()->hits_remaining == world.hunter()->hits_remaining);
            CHECK(kept.hunter()->full_hits() == world.hunter()->full_hits());
            CHECK(std::ranges::equal(kept.hunter()->route.route(), world.hunter()->route.route()));
            CHECK(kept.hunter()->pursuit_goal == world.hunter()->pursuit_goal);
        }
        for (const int end = at + frames; at < end; ++at) {
            frame(*run, view, at);
            frame(*again, again_view, at);
        }
        CHECK(again->fingerprint() == run->fingerprint());
        REQUIRE(state_of(*again) == state_of(*run));
    };
    const auto play_until = [&](const auto &reached) {
        for (const int end = at + 3000; at < end && !reached(); ++at) {
            world.get_player().health = world.get_player().max_health;
            frame(*run, view, at);
        }
        REQUIRE(reached());
    };
    play_until([&] { return world.hunts().call().has_value(); });
    goes_on(60);
    play_until([&] { return world.hunter() != nullptr; });
    world.hunter()->hits_remaining -= 2;
    for (int i = 0; i < 40; ++i)
        frame(*run, view, at++);
    REQUIRE(world.hunter());
    REQUIRE(world.hunter()->route.following());
    goes_on(300);
    if (auto *hunter = world.hunter())
        hunter->is_active = false;
    frame(*run, view, at++);
    REQUIRE_FALSE(world.hunts().slot());
    goes_on(30);
    play_until([&] { return world.hunts().call().has_value(); });
    goes_on(10);
}

TEST_CASE("a dotio snapshot restores while a hunter searches, once it lost the player and after its fall "
          "(#479)") {
    Application run(42);
    auto &world = run.simulation();
    auto &hunter =
        dotio::testing::send_hunter(world, world.get_player().body.position + kinetra::Vec2{400, 0});
    for (auto &enemy : world.get_enemies())
        enemy.is_active = &enemy == &hunter;
    auto &grid = world.grid();
    grid.fill(1);
    dotio::testing::carve(grid, 60, 60, 70, 70);
    grid.set_cell(65, 65, 1);
    dotio::testing::carve(grid, 100, 100, 100, 101);
    const auto restores = [&run] {
        std::unique_ptr<Application> again;
        CHECK_NOTHROW(again = restored(snapshot_of(run)));
        if (again)
            CHECK(state_of(*again) == state_of(run));
    };
    const auto search = [&](kinetra::Vec2 player) {
        world.get_player().body.position = player;
        hunter.body.position = dotio::testing::cell_center(65, 67);
        hunter.line_of_sight = false;
        hunter.frozen = false;
        world.plan_pursuits();
    };
    search(dotio::testing::cell_center(65, 63));
    REQUIRE(world.hunter_search());
    REQUIRE(hunter.pursuit_goal);
    restores();
    SUBCASE("the player is gone to a smaller place") {
        search(dotio::testing::cell_center(100, 100));
        REQUIRE(world.hunter());
        REQUIRE_FALSE(world.hunter_search());
        restores();
    }
    SUBCASE("the hunter fell") {
        hunter.is_active = false;
        world.plan_pursuits();
        REQUIRE_FALSE(world.hunter_search());
        restores();
    }
    SUBCASE("the window of the world moved") {
        world.get_player().body.position = dotio::testing::cell_center(65, 30);
        REQUIRE(world.stream_around_player() != kinetra::Vec2{});
        restores();
    }
}

TEST_CASE("a dotio run restored or copied while the horde and a hunter both search keeps the two plans apart "
          "(#247, #479)" *
          doctest::test_suite("long")) {
    auto view = camera();
    auto run = busy_run(7, 3);
    const auto played = [](Application &each, kinetra::Camera2D &seen, int at) {
        each.simulation().get_player().health = each.simulation().get_player().max_health;
        frame(each, seen, at);
    };
    auto &world = run->simulation();
    world.settings().first_hunter_seconds = 13;
    int at = 0;
    const auto both = [](Simulation &each) {
        const auto plan = each.expected_pursuit();
        return plan && plan->player.size() > 1 && each.hunter_search() &&
               !each.hunter_search()->goals.empty();
    };
    for (; at < 6000 && !both(world); ++at)
        played(*run, view, at);
    REQUIRE(both(world));

    const auto same = [](Simulation &one, Simulation &other) {
        CHECK(one.expected_pursuit() == other.expected_pursuit());
        REQUIRE(one.hunter_search().has_value() == other.hunter_search().has_value());
        if (one.hunter_search()) {
            CHECK(one.hunter_search()->slots == other.hunter_search()->slots);
            CHECK(one.hunter_search()->goals == other.hunter_search()->goals);
            CHECK(one.hunter_search()->nodes == other.hunter_search()->nodes);
        }
    };
    const auto again = restored(snapshot_of(*run, std::uint64_t(at)));
    const auto copy = run->copy();
    auto again_view = view, copy_view = view;
    int searched = 0;
    for (const int end = at + 600; at < end; ++at) {
        CAPTURE(at);
        same(world, again->simulation());
        same(world, copy->simulation());
        searched += both(world);
        played(*run, view, at);
        played(*again, again_view, at);
        played(*copy, copy_view, at);
    }
    CHECK(searched > 5);
    CHECK(state_of(*again) == state_of(*run));
    CHECK(state_of(*copy) == state_of(*run));
}

TEST_CASE("a hunter restored on its way goes on with the plan it had, instead of searching anew (#479)") {
    Application run(42);
    auto &world = run.simulation();
    auto &hunter = dotio::testing::send_hunter(world, world.get_player().body.position);
    for (auto &enemy : world.get_enemies())
        enemy.is_active = &enemy == &hunter;
    auto &grid = world.grid();
    grid.fill(1);
    dotio::testing::carve(grid, 60, 60, 66, 66);
    for (int row = 61; row <= 65; ++row)
        for (int column = 61; column <= 65; ++column)
            grid.set_cell(row, column, 1);
    world.get_player().body.position = dotio::testing::cell_center(60, 60);
    hunter.body.position = dotio::testing::cell_center(66, 66);
    hunter.line_of_sight = false;
    world.plan_pursuits();
    REQUIRE(hunter.pursuit_goal);
    const auto goal = *hunter.pursuit_goal;
    const auto nodes = world.hunter_search()->nodes;
    const auto way = plan_route(grid, hunter.body.position, goal);
    REQUIRE_FALSE(way.empty());
    hunter.body.position = way.front();
    const auto again = restored(snapshot_of(run));
    for (auto *each : {&world, &again->simulation()}) {
        each->plan_pursuits();
        REQUIRE(each->hunter_search());
        CHECK(each->hunter_search()->nodes == nodes);
        CHECK(each->hunter()->pursuit_goal == goal);
    }
}

TEST_CASE("a dotio snapshot keeps the wait between two touches of a hunter (#479)") {
    Application run(42);
    auto &world = run.simulation();
    auto &hunter =
        dotio::testing::send_hunter(world, world.get_player().body.position + kinetra::Vec2{30, 0});
    hunter.tick();
    const float struck = world.get_player().health;
    REQUIRE(struck < world.get_player().max_health);
    const auto again = restored(snapshot_of(run));
    auto &kept = again->simulation();
    kept.hunter()->tick();
    CHECK(kept.get_player().health == struck);
}

TEST_CASE("a dotio snapshot refuses a hunter in a slot that does not exist (#479)") {
    Application run(42);
    auto &world = run.simulation();
    dotio::testing::send_hunter(world, world.get_player().body.position + kinetra::Vec2{300, 0});
    const auto text = snapshot_of(run);
    const auto line = text.find("\nhunts ") + 1;
    REQUIRE(line != 0);
    const auto slot = std::to_string(*world.hunts().slot());
    const auto from = text.find(" 1 " + slot + ' ', line);
    REQUIRE(from < text.find('\n', line));
    auto wrong = text;
    wrong.replace(from + 3, slot.size(), std::to_string(world.get_enemies().get_capacity()));
    CHECK_NOTHROW(restored(text));
    CHECK_THROWS_WITH_AS(restored(wrong), doctest::Contains("the hunter's slot"), std::runtime_error);
}

TEST_CASE("the dotio fingerprint tells an announced hunter, a living one, its hits and its wait (#479)") {
    const auto of = [](auto &&change) {
        Application run(42);
        auto &world = run.simulation();
        dotio::testing::send_hunter(world, world.get_player().body.position + kinetra::Vec2{400, 0});
        change(world);
        return run.fingerprint();
    };
    const auto plain = of([](Simulation &) {});
    CHECK(plain == of([](Simulation &) {}));
    CHECK(plain != of([](Simulation &world) { --world.hunter()->hits_remaining; }));
    CHECK(plain != of([](Simulation &world) { world.hunter()->body.position.x += 1; }));
    CHECK(plain != of([](Simulation &world) { world.hunter()->states().get_if<Hunt>()->touch_wait = 3; }));
    CHECK(plain != of([](Simulation &world) { world.hunter()->weapon().start_cooldown(7); }));
    Application waiting(42), called(42);
    dotio::testing::call_hunter(called.simulation());
    CHECK(waiting.fingerprint() != called.fingerprint());
}

TEST_CASE("the dotio fingerprint tells an elite, its hits and a large gift from ordinary ones (#479)") {
    const auto of = [](bool elite, int hits, bool large) {
        Application run(42);
        auto &world = run.simulation();
        auto &enemy = world.get_enemies()[0];
        enemy.set_elite(elite);
        enemy.reset();
        enemy.hits_remaining = hits;
        world.add_gift({.kind = GiftKind::health, .position = {500, 0}, .large = large});
        return run.fingerprint();
    };
    CHECK(of(true, 3, true) == of(true, 3, true));
    CHECK(of(true, 3, true) != of(false, 3, true));
    CHECK(of(true, 3, true) != of(true, 2, true));
    CHECK(of(true, 3, true) != of(true, 3, false));
}

TEST_CASE("the dotio fingerprint holds the time a gift has left and the wait for aid (#478)") {
    const auto of = [](int ticks_left, float mana) {
        Application run(42);
        auto &world = run.simulation();
        world.get_player().mana = mana;
        world.add_gift({.kind = GiftKind::health,
                        .position = world.get_player().body.position + kinetra::Vec2{500, 0},
                        .lasts = 900,
                        .ticks_left = ticks_left});
        world.take_gifts();
        return run.fingerprint();
    };
    CHECK(of(600, 50) == of(600, 50));
    CHECK(of(600, 50) != of(601, 50));
    CHECK(of(600, 50) != of(600, 5));
}

namespace {

Commands walking(int at) {
    const float angle = float(at) * 0.01f;
    Commands commands;
    commands.direction = {std::cos(angle), std::sin(angle)};
    commands.shoot = at % 30 < 15;
    return commands;
}

void run_on_beside(Application &run, Application &again, const kinetra::Camera2D &view, int from, int frames,
                   double elapsed) {
    auto view_run = view;
    auto view_again = view;
    for (int i = 1; i <= frames; ++i) {
        CAPTURE(i);
        run.advance(elapsed, walking(from + i), view_run);
        again.advance(elapsed, walking(from + i), view_again);
        REQUIRE(again.ticks_run() == run.ticks_run());
    }
    REQUIRE(again.fingerprint() == run.fingerprint());
    REQUIRE(state_of(again) == state_of(run));
}

}

TEST_CASE("a dotio snapshot goes on as the run does at every phase of the decision interval" *
          doctest::test_suite("long")) {
    for (int at = 240; at < 246; ++at) {
        CAPTURE(at);
        auto run = busy_run(42, 1);
        auto view = camera();
        for (int i = 0; i < at; ++i)
            run->advance(1.0 / 60, walking(i), view);
        auto again = restored(snapshot_of(*run, std::uint64_t(at)));
        run_on_beside(*run, *again, view, at, 20, 1.0 / 60);
    }
}

TEST_CASE("a dotio snapshot keeps the run clock's fraction of a tick at an uneven frame time") {
    for (int at = 60; at < 63; ++at) {
        CAPTURE(at);
        auto run = busy_run(11, 0);
        auto view = camera();
        for (int i = 0; i < at; ++i)
            run->advance(1.0 / 45, walking(i), view);
        auto again = restored(snapshot_of(*run, std::uint64_t(at)));
        run_on_beside(*run, *again, view, at, 30, 1.0 / 45);
    }
}

TEST_CASE("a dotio snapshot of a run on the old routes goes on with them, not with the default (#247)") {
    auto run = std::make_unique<Application>(5, Difficulty::hard);
    run->simulation().enemy_tuning().paths = cell_by_cell_paths;
    auto smoothed = std::make_unique<Application>(5, Difficulty::hard);
    auto view = camera(), smoothed_view = camera();
    for (int at = 0; at < 600; ++at) {
        frame(*run, view, at);
        frame(*smoothed, smoothed_view, at);
    }
    REQUIRE(state_of(*run) != state_of(*smoothed));
    auto again = restored(snapshot_of(*run, 600));
    auto smoothed_again = restored(snapshot_of(*smoothed, 600));
    CHECK(again->simulation().enemy_tuning().paths == cell_by_cell_paths);
    CHECK(smoothed_again->simulation().enemy_tuning().paths == PathSettings{});
    auto again_view = view, smoothed_again_view = smoothed_view;
    for (int at = 600; at < 900; ++at) {
        frame(*run, view, at);
        frame(*again, again_view, at);
        frame(*smoothed, smoothed_view, at);
        frame(*smoothed_again, smoothed_again_view, at);
    }
    CHECK(state_of(*again) == state_of(*run));
    CHECK(state_of(*smoothed_again) == state_of(*smoothed));
}

TEST_CASE("a dotio snapshot keeps the systems that are switched off") {
    auto run = busy_run(3, 0);
    auto view = camera();
    for (int at = 0; at < 120; ++at)
        run->advance(1.0 / 60, walking(at), view);
    const auto all_on = run->fingerprint();
    const auto last = GameTick::size - 1;
    run->game_tick().disable(last);
    CHECK(run->fingerprint() != all_on);
    auto again = restored(snapshot_of(*run, 120));
    CHECK(again->systems_off() == run->systems_off());
    CHECK_FALSE(again->game_tick().enabled(last));
    run_on_beside(*run, *again, view, 120, 60, 1.0 / 60);
}

TEST_CASE("storing a dotio run changes nothing in it" * doctest::test_suite("long")) {
    auto stored = busy_run(42, 3);
    auto plain = busy_run(42, 3);
    auto view_stored = camera();
    auto view_plain = camera();
    for (int at = 0; at < 400; ++at) {
        stored->advance(1.0 / 60, walking(at), view_stored);
        plain->advance(1.0 / 60, walking(at), view_plain);
        (void)snapshot_of(*stored, std::uint64_t(at));
    }
    CHECK(stored->fingerprint() == plain->fingerprint());
    CHECK(state_of(*stored) == state_of(*plain));
}

TEST_CASE("a dotio snapshot after a restart keeps the new seed and difficulty") {
    auto run = busy_run(1, 0);
    auto view = camera();
    for (int at = 0; at < 90; ++at)
        run->advance(1.0 / 60, walking(at), view);
    run->restart(1234, Balance(Difficulty::hard));
    for (int at = 0; at < 150; ++at)
        run->advance(1.0 / 60, walking(at), view);
    auto again = restored(snapshot_of(*run, 150));
    CHECK(again->simulation().seed() == 1234);
    CHECK(again->simulation().difficulty_settings().name == "HARD");
    run_on_beside(*run, *again, view, 150, 150, 1.0 / 60);
}

TEST_CASE("a gift taken before a snapshot stays away in the restored round, until the next round (#478)") {
    auto run = busy_run(42, 1);
    auto &world = run->simulation();
    const auto home = world.get_player().body.position;
    const auto taken = world.gifts().front();
    world.get_player().body.position = taken.position;
    world.get_player().*traits_of(taken.kind).value = 10;
    world.take_gifts();
    REQUIRE(world.taken_gifts().size() == 1);
    world.get_player().body.position = home;
    auto again = restored(snapshot_of(*run));
    auto &kept = again->simulation();
    const auto lies = [&] {
        return std::ranges::count_if(kept.gifts(),
                                     [&](const Gift &gift) { return gift.dead_end == taken.dead_end; });
    };
    CHECK(lies() == 0);
    const auto left = kept.gifts().size();
    for (const float away : {40000.f, -40000.f}) {
        kept.get_player().body.position.x += away;
        REQUIRE(kept.stream_around_player().x != 0);
    }
    REQUIRE(kept.window_corner() == world.window_corner());
    CHECK(lies() == 0);
    CHECK(kept.gifts().size() == left);
    kept.reset();
    CHECK(lies() == 1);
    CHECK(kept.gifts().size() == left + 1);
}

TEST_CASE("a copy of a dotio run goes on as the run does, and still does when the run is gone" *
          doctest::test_suite("long")) {
    for (const int strength : {0, 2})
        for (const int at : {0, 91, 240}) {
            CAPTURE(strength);
            CAPTURE(at);
            auto run = busy_run(42, strength);
            auto view = camera();
            for (int i = 0; i < at; ++i)
                frame(*run, view, i);
            auto copy = run->copy();
            auto copy_view = view;
            CHECK(state_of(*copy) == state_of(*run));
            for (int i = at; i < at + 60; ++i) {
                frame(*run, view, i);
                frame(*copy, copy_view, i);
            }
            CHECK(state_of(*copy) == state_of(*run));
            auto second = copy->copy();
            auto second_view = copy_view;
            for (int i = at + 60; i < at + 120; ++i)
                frame(*run, view, i);
            const auto expected = state_of(*run);
            run.reset();
            copy.reset();
            for (int i = at + 60; i < at + 120; ++i)
                frame(*second, second_view, i);
            CHECK(state_of(*second) == expected);
        }
}

TEST_CASE(
    "a copy of a dotio run holds its elites, their gifts and the next draws, and rolls those anew (#479)") {
    auto run = busy_run(42, 1);
    auto view = camera();
    auto &world = run->simulation();
    world.settings().first_elite_share = 0.4f;
    world.settings().later_elite_share = 0.6f;
    const auto enemies = [](Simulation &each) {
        return std::span(each.get_enemies().get_instances(), each.get_enemies().get_size());
    };
    const auto standing_elite = [](const Enemy &enemy) { return enemy.is_active && enemy.elite(); };
    int at = 0;
    for (; std::ranges::count_if(enemies(world), standing_elite) < 2; ++at)
        frame(*run, view, at);
    std::ranges::find_if(enemies(world), standing_elite)->hits_remaining = 4;
    world.add_gift({.kind = GiftKind::health,
                    .position = world.get_player().body.position + kinetra::Vec2{300, 0},
                    .lasts = 900,
                    .ticks_left = 600,
                    .large = true});
    const auto before = state_of(*run);
    const auto holds_the_same = [&](Simulation &other) {
        for (std::size_t i = 0; i < world.get_enemies().get_size(); ++i) {
            const auto &enemy = world.get_enemies()[i], &copied = other.get_enemies()[i];
            CHECK(copied.elite() == enemy.elite());
            CHECK(copied.full_hits() == enemy.full_hits());
            CHECK(copied.hits_remaining == enemy.hits_remaining);
            CHECK(copied.body.radius == enemy.body.radius);
        }
        REQUIRE(other.gifts().size() == world.gifts().size());
        CHECK(other.gifts().back().large);
        CHECK(other.gifts().back().ticks_left == 600);
    };
    const auto draws = [](const Application &each) {
        const auto state = state_of(each);
        const auto from = state.find("random.elites");
        REQUIRE(from != std::string::npos);
        return state.substr(from, state.find('\n', from) - from);
    };

    auto copy = run->copy();
    CHECK(state_of(*copy) == before);
    holds_the_same(copy->simulation());
    CHECK(draws(*copy) == draws(*run));

    auto rolled = run->copy();
    rolled->simulation().roll_anew(5);
    holds_the_same(rolled->simulation());
    CHECK(draws(*rolled) != draws(*run));

    auto copy_view = view, rolled_view = view;
    for (int i = at; i < at + 600; ++i)
        frame(*rolled, rolled_view, i);
    CHECK(state_of(*run) == before);
    std::vector<std::uint64_t> old;
    for (const auto &enemy : enemies(world))
        old.push_back(enemy.generation());
    for (int i = at; i < at + 600; ++i) {
        frame(*run, view, i);
        frame(*copy, copy_view, i);
    }
    std::size_t slot = 0;
    CHECK(std::ranges::any_of(enemies(world), [&](const Enemy &enemy) {
        return enemy.generation() != old[slot++] && enemy.elite();
    }));
    CHECK(state_of(*copy) == state_of(*run));
}

TEST_CASE("a copy of a dotio run holds its ally, the ally's bolts, the opened cages and the next draws, and "
          "rolls those anew (#480)") {
    for (const bool falls : {false, true}) {
        CAPTURE(falls);
        auto run = busy_run(42, 1);
        auto view = camera();
        auto &world = run->simulation();
        world.free_ally(world.cages().all().front());
        auto &ally = world.ally();
        ally.free(world.get_player().body.position + kinetra::Vec2{0, 40});
        const auto bolts = [](Simulation &each) {
            return std::ranges::count_if(
                std::span(each.get_ally_bolts().get_instances(), each.get_ally_bolts().get_size()),
                &Bolt::is_active);
        };
        int at = 0;
        for (; at < 3000 && (!ally.is<Fight>() || bolts(world) == 0); ++at)
            frame(*run, view, at);
        REQUIRE(bolts(world) > 0);
        for (int hit = 0; hit < (falls ? Ally::full_hits : 1); ++hit)
            ally.hit();
        const auto before = state_of(*run);
        const auto holds_the_same = [&](Simulation &other) {
            CHECK(&other.ally().simulation() == &other);
            CHECK(other.ally().states().index() == ally.states().index());
            CHECK(other.ally().body.position == ally.body.position);
            CHECK(other.ally().hits_left() == ally.hits_left());
            CHECK(other.ally().shot_wait() == ally.shot_wait());
            CHECK(other.ally().gift_wait() == ally.gift_wait());
            CHECK(bolts(other) == bolts(world));
            CHECK(other.cages().opened() == world.cages().opened());
        };
        const auto draws = [](const Application &each) {
            const auto state = state_of(each);
            const auto from = state.find("random.allies");
            REQUIRE(from != std::string::npos);
            return state.substr(from, state.find('\n', from) - from);
        };
        const auto play = [&](Application &each, kinetra::Camera2D seen) {
            for (int i = at; i < at + 400; ++i) {
                frame(each, seen, i);
                each.simulation().drop_ally_gift({900, 900}, 0.5f);
            }
        };

        auto copy = run->copy();
        CHECK(state_of(*copy) == before);
        holds_the_same(copy->simulation());
        CHECK(draws(*copy) == draws(*run));

        auto rolled = run->copy();
        rolled->simulation().roll_anew(5);
        holds_the_same(rolled->simulation());
        CHECK(draws(*rolled) != draws(*run));

        play(*rolled, view);
        CHECK(state_of(*run) == before);
        play(*run, view);
        const auto after = state_of(*run);
        run.reset();
        play(*copy, view);
        CHECK(state_of(*copy) == after);
    }
}

TEST_CASE("a copy of a dotio run holds its hunter and the next draws, and rolls those anew (#479)") {
    for (const bool lives : {false, true}) {
        CAPTURE(lives);
        auto run = busy_run(42, 0);
        auto view = camera();
        auto &world = run->simulation();
        world.settings().first_hunter_seconds = 13;
        world.settings().later_hunter_seconds = 13;
        int at = 0;
        const auto ready = [&] {
            return lives ? world.hunter() != nullptr : world.hunts().call().has_value();
        };
        for (; at < 3000 && !ready(); ++at)
            frame(*run, view, at);
        REQUIRE(ready());
        if (lives)
            world.hunter()->hits_remaining -= 3;
        const auto before = state_of(*run);
        const auto draws = [](const Application &each) {
            const auto state = state_of(each);
            const auto from = state.find("random.hunter");
            REQUIRE(from != std::string::npos);
            return state.substr(from, state.find('\n', from) - from);
        };
        const auto play = [&](Application &each, kinetra::Camera2D seen) {
            for (int i = at; i < at + 900; ++i)
                frame(each, seen, i);
        };
        auto copy = run->copy();
        CHECK(state_of(*copy) == before);
        CHECK(copy->simulation().hunts().call() == world.hunts().call());
        if (lives) {
            CHECK(copy->simulation().hunter() != world.hunter());
            CHECK(&copy->simulation().hunter()->simulation() == &copy->simulation());
        }
        CHECK(draws(*copy) == draws(*run));
        auto rolled = run->copy();
        rolled->simulation().roll_anew(5);
        CHECK(draws(*rolled) != draws(*run));

        play(*rolled, view);
        CHECK(state_of(*run) == before);
        play(*run, view);
        const auto after = state_of(*run);
        run.reset();
        play(*copy, view);
        CHECK(state_of(*copy) == after);
    }
}

TEST_CASE("a hunter in a copy of a dotio run shoots, strikes and falls in that copy only (#479)") {
    auto run = busy_run(42, 0);
    auto &world = run->simulation();
    dotio::testing::send_hunter(world, world.get_player().body.position + kinetra::Vec2{30, 0});
    const auto before = state_of(*run);
    auto copy = run->copy();
    auto &copied = copy->simulation();
    auto &hunter = *copied.hunter();
    const float health = copied.get_player().health;
    hunter.weapon().start_cooldown(0);
    hunter.tick();
    CHECK(copied.get_player().health < health);
    CHECK(std::ranges::any_of(std::span(copied.get_arrows().get_instances(), copied.get_arrows().get_size()),
                              &Arrow::is_active));
    hunter.hits_remaining = 1;
    copied.add_bolt(hunter.body.position - kinetra::Vec2{1, 0}, {1, 0});
    copied.update_bolts(1);
    CHECK_FALSE(copied.hunter());
    CHECK(state_of(*run) == before);
}

TEST_CASE("a hunter comes, walks, shoots, strikes and falls with draws of its own stream only (#479)") {
    Application run(42);
    auto &world = run.simulation();
    const auto streams = [&run] {
        std::istringstream state(state_of(run));
        std::vector<std::string> lines;
        for (std::string line; std::getline(state, line);)
            if (line.starts_with("random."))
                lines.push_back(line);
        return lines;
    };
    dotio::testing::call_hunter(world);
    auto &hunter = dotio::testing::send_hunter(world, world.place_of(world.hunts().call()->from));
    for (auto &enemy : world.get_enemies())
        enemy.is_active = &enemy == &hunter;
    const auto before = streams();
    REQUIRE(before.size() >= 9);
    for (int decision = 0; decision < 2000 && kinetra::length(hunter.body.position - hunter.target) > 40;
         ++decision) {
        world.plan_pursuits();
        hunter.tick();
        for (int tick = 0; tick < 3; ++tick)
            world.update_enemies(1, true);
    }
    hunter.hits_remaining = 1;
    world.add_bolt(hunter.body.position - kinetra::Vec2{1, 0}, {1, 0});
    world.update_bolts(1);
    REQUIRE_FALSE(world.hunter());
    const auto after = streams();
    REQUIRE(after.size() == before.size());
    for (std::size_t i = 0; i < before.size(); ++i)
        CHECK((after[i] == before[i] || before[i].starts_with("random.hunter")));
}

TEST_CASE("an ally freed in a copy of a dotio run is free in that copy only (#480)") {
    auto run = busy_run(42, 1);
    auto view = camera();
    const auto before = state_of(*run);
    auto copy = run->copy();
    auto &copied = copy->simulation();
    for (int at = 0; at < 10 && !copied.ally().standing(); ++at) {
        copied.get_player().body.position = copied.cages().all().front().position;
        frame(*copy, view, at);
    }
    CHECK(copied.ally().standing());
    CHECK(copied.cages().opened().size() == 1);
    CHECK(state_of(*run) == before);
}

TEST_CASE("what happens in a copy of a dotio run leaves the run alone") {
    auto run = busy_run(7, 2);
    auto view = camera();
    for (int i = 0; i < 120; ++i)
        frame(*run, view, i);
    const auto before = state_of(*run);
    auto copy = run->copy();
    auto copy_view = view;
    for (int i = 120; i < 240; ++i)
        frame(*copy, copy_view, i);
    CHECK(state_of(*copy) != before);
    CHECK(state_of(*run) == before);
}

TEST_CASE("a copy that rolls its dice anew plays another future in the same maze") {
    auto run = busy_run(7, 0);
    auto view = camera();
    for (int i = 0; i < 60; ++i)
        frame(*run, view, i);
    const auto future = [&](std::uint32_t dice) {
        auto copy = run->copy();
        copy->simulation().roll_anew(dice);
        CHECK(copy->simulation().seed() == run->simulation().seed());
        CHECK(copy->simulation().terrain_cell(40, 40) == run->simulation().terrain_cell(40, 40));
        auto copy_view = view;
        for (int i = 60; i < 240; ++i)
            frame(*copy, copy_view, i);
        return copy->fingerprint();
    };
    CHECK(future(1) == future(1));
    CHECK(future(1) != future(2));
}
