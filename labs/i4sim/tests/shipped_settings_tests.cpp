#include "i4sim/control/compare.h"
#include "i4sim/control/controller_menu.h"
#include "i4sim/testing/showcase.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <functional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {
using i4sim::MotionSettings;

bool alone(const MotionSettings &settings) {
    return i4sim::plans_drive(settings) && !settings.planning.demand_parking;
}

MotionSettings ready_for_plans() {
    MotionSettings settings;
    settings.profile = i4sim::SteeringProfile::reciprocal;
    settings.geometry.guaranteed_avoidance = true;
    settings.planning.wait_for_graph = true;
    return settings;
}

MotionSettings both_on() {
    auto settings = ready_for_plans();
    settings.planning.reservations = true;
    settings.planning.demand_parking = true;
    return settings;
}

struct Start {
    std::string name;
    MotionSettings settings;
};

std::vector<Start> starts() {
    std::vector<Start> result{
        {"the defaults", {}}, {"ready for plans", ready_for_plans()}, {"both on", both_on()}};
    for (std::size_t i = 0, count = result.size(); i < count; ++i) {
        auto other = result[i];
        other.name += ", the other planner";
        other.settings.heatmap = !other.settings.heatmap;
        result.push_back(std::move(other));
    }
    return result;
}

struct Press {
    std::string name;
    std::function<void()> act;
};

std::vector<Press> presses(const kinetra::DebugEntry &row) {
    std::vector<Press> result;
    if (row.action)
        result.push_back({row.id, row.action});
    if (row.decrease)
        result.push_back({row.id + " down", row.decrease});
    if (row.increase)
        result.push_back({row.id + " up", row.increase});
    if (row.set)
        result.push_back({row.id + " typed", [set = row.set] { set(100); }});
    return result;
}

std::set<std::string> press_every_row(i4sim::ControllerMenu &menu, const std::function<void()> &before,
                                      const std::function<void(const std::string &)> &after) {
    std::set<std::string> pressed, finished;
    for (std::size_t round = 0; round < 2000; ++round) {
        const auto rows = menu.entries();
        const auto next = [&]() -> Press {
            for (const auto &row : rows)
                if (row.kind != kinetra::DebugEntryKind::group)
                    for (auto &press : presses(row))
                        if (!pressed.contains(press.name))
                            return press;
            return {};
        }();
        if (next.act) {
            pressed.insert(next.name);
            before();
            next.act();
            after(next.name);
            continue;
        }
        for (const auto &row : rows)
            if (row.kind == kinetra::DebugEntryKind::group && row.active && row.active())
                finished.insert(row.id);
        const auto group = std::ranges::find_if(rows, [&](const kinetra::DebugEntry &row) {
            return row.kind == kinetra::DebugEntryKind::group && row.action && !finished.contains(row.id);
        });
        if (group == rows.end())
            return pressed;
        group->action();
    }
    FAIL("the walk through the menu did not end");
    return pressed;
}
}

TEST_CASE("no default and no shipped floor or scene lets movers drive by plans without parking by demand") {
    CHECK_FALSE(alone(MotionSettings{}));
    CHECK_FALSE(alone(i4sim::Scenario{}.motion));
    CHECK_FALSE(alone(i4sim::parse_motion_settings("{}", "motion")));
    std::size_t scenes = 0, floors = 0;
    for (const auto &card : i4sim::catalog_cards(i4sim::test::blueprint_directory())) {
        CAPTURE(card.path.string());
        i4sim::BlueprintSession session(42, false, 200);
        REQUIRE(session.load(card.path));
        CHECK_FALSE(alone(session.simulation().motion_settings()));
        ++(card.showcase ? scenes : floors);
    }
    CHECK(scenes >= 6);
    CHECK(floors >= 5);
}

TEST_CASE("no choice of the control menu lets movers drive by plans without parking by demand") {
    for (const auto &start : starts()) {
        CAPTURE(start.name);
        i4sim::BlueprintSession session(42, false, 200);
        i4sim::ViewControl view;
        i4sim::ControllerMenu menu(session, view);
        REQUIRE(session.load(i4sim::test::blueprint_directory() / "1680x960+.json"));
        const auto pressed = press_every_row(
            menu,
            [&] {
                session.motion_setter().set(start.settings);
                REQUIRE(session.message().empty());
            },
            [&](const std::string &press) {
                CAPTURE(press);
                REQUIRE(session.loaded());
                CHECK_FALSE(alone(session.simulation().motion_settings()));
            });
        for (const char *part : {"i4sim.motion.", "i4sim.traffic.", "i4sim.simulation."})
            CHECK_MESSAGE(std::ranges::any_of(pressed, [&](const auto &id) { return id.starts_with(part); }),
                          part);
    }
}

TEST_CASE("no choice of the comparison lets movers drive by plans without parking by demand") {
    for (const auto &start : starts())
        for (const auto choice : i4sim::compare_choices) {
            CAPTURE(start.name);
            CAPTURE(i4sim::compare_name(choice));
            CHECK_FALSE(alone(i4sim::compared(start.settings, choice)));
        }
}

TEST_CASE("no own floor, floor change, restart or compared run lets movers drive by plans without parking by "
          "demand") {
    const auto floor = i4sim::load_blueprint(i4sim::test::blueprint_directory() / "1680x960+.json");
    auto smaller = floor;
    smaller.movers.pop_back();
    for (const auto &start : starts()) {
        CAPTURE(start.name);
        i4sim::BlueprintSession session(42, false, 200);
        const auto motion = [&]() -> const MotionSettings & {
            return session.simulation().motion_settings();
        };
        REQUIRE(session.run(floor));
        CHECK_FALSE(alone(motion()));
        for (const auto choice : i4sim::compare_choices) {
            CAPTURE(i4sim::compare_name(choice));
            const auto other = i4sim::compared(start.settings, choice);
            if (i4sim::plans_drive(other) && !i4sim::can_drive_by_plans(other))
                continue;
            session.motion_setter().set({});
            i4sim::ComparedRun follower(session, choice);
            CHECK_FALSE(alone(follower.simulation().motion_settings()));
            session.motion_setter().set(start.settings);
            REQUIRE(session.message().empty());
            follower.follow(session);
            CHECK_FALSE(alone(follower.simulation().motion_settings()));
            CHECK_FALSE(alone(i4sim::ComparedRun(session, choice).simulation().motion_settings()));
        }
        session.motion_setter().set(start.settings);
        REQUIRE(session.message().empty());
        const auto generation = session.generation();
        REQUIRE(session.change_floor(smaller));
        CHECK(session.generation() == generation + 1);
        CHECK(i4sim::plans_drive(motion()) == i4sim::plans_drive(start.settings));
        CHECK_FALSE(alone(motion()));
        session.restart();
        REQUIRE(session.loaded());
        CHECK(i4sim::plans_drive(motion()) == i4sim::plans_drive(start.settings));
        CHECK_FALSE(alone(motion()));
    }
}
