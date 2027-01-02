#include "i4sim/blueprint/scenario.h"
#include "i4sim/simulation/detail/floor_plan.h"
#include "i4sim/simulation/detail/geometry.h"
#include "i4sim/simulation/detail/make_way.h"
#include "i4sim/simulation/detail/motion_step.h"
#include "i4sim/simulation/detail/mover_steering.h"
#include "i4sim/simulation/detail/predictive_passing.h"
#include "i4sim/simulation/detail/production.h"
#include "i4sim/simulation/detail/routing.h"
#include "i4sim/simulation/detail/simulation_constants.h"
#include "i4sim/simulation/detail/stall_detector.h"
#include "i4sim/simulation/detail/traffic.h"
#include "i4sim/simulation/flow_metrics.h"
#include "i4sim/simulation/inspector.h"
#include "i4sim/simulation/run_report.h"
#include "i4sim/simulation/simulation.h"
#include "i4sim/simulation/snapshot.h"
#include "i4sim/testing/event_counts.h"
#include "i4sim/testing/named_motion.h"
#include "i4sim/testing/new_default.h"
#include "i4sim/testing/policy_work.h"
#include "i4sim/testing/recorder.h"
#include "i4sim/testing/room_floor.h"
#include "i4sim/testing/showcase.h"
#include "i4sim/testing/two_cell_lane.h"
#include "i4sim/testing/walled_floor.h"
#include "kinetra_lab/inspector_trace.h"
#include "kinetra_lab/testing/test_support.h"

#include <doctest/doctest.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <initializer_list>
#include <iostream>
#include <iterator>
#include <limits>
#include <optional>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace i4sim;
using i4sim::detail::per_tick_settings;
namespace {
const auto default_steps = per_tick_settings(MotionSettings{});
const std::uint64_t stall_steps = default_steps.stall, departure_wait_steps = default_steps.departure_wait,
                    passing_retry_steps = default_steps.passing_retry,
                    shuttle_pause_steps = steps_in(shuttle_pause_seconds, MotionSettings{});
}

namespace {
std::string inspection_value(const kinetra::InspectorSnapshot &snapshot, std::string_view label) {
    for (const auto &group : snapshot.groups)
        for (const auto &row : group.rows)
            if (row.label == label)
                return row.value;
    return {};
}
}

namespace {
using kinetra_lab::testing::long_run_ticks;

constexpr int production_checkpoint_ticks = 50'000;

Blueprint fixture() {
    Blueprint b;
    b.name = "local factory";
    b.dimension = {2400, 1600};
    b.cell_size = {200, 200};
    b.mover_max_extent = 155;
    b.producer_max_queue = 2;
    b.time_cap = 5000;
    b.movers = {{"APM4220_1", Model::apm4220, {1000, 700}}};
    b.producers = {{"Kuka_1", Model::kuka, {100, 100}, {300, 250}},
                   {"Staubli_1", Model::staubli, {2300, 100}, {1800, 250}},
                   {"Viper_1", Model::viper, {100, 1500}, {300, 1200}},
                   {"Manuel_1", Model::manuel, {2300, 1500}, {1800, 1200}, true}};
    return b;
}
Blueprint crossing_fixture() {
    return load_blueprint(i4sim::test::showcase_blueprint("junction-crossing"));
}

void start_crossing(Simulation &s, bool enabled, MotionSettings config) {
    s.set_workload(false);
    config.junction_traffic = enabled;
    s.configure_motion(config);
    REQUIRE_MESSAGE((s.move_to(0, {1100, 700}) && s.move_to(1, {700, 1100})), "Crossing goals rejected");
    s.run();
}

Blueprint opposing_fixture() {
    auto b = crossing_fixture();
    b.movers.push_back({"east approach", Model::apm4220, {1143.5f, 643.5f}});
    return b;
}

Blueprint corridor_fixture() {
    return load_blueprint(i4sim::test::showcase_blueprint("corridor-passing"));
}

void start_corridor(Simulation &s, bool enabled, Vec2 west_goal, Vec2 east_goal, MotionSettings config) {
    s.set_workload(false);
    config.corridor_traffic = enabled;
    s.configure_motion(config);
    REQUIRE_MESSAGE((s.move_to(0, west_goal) && s.move_to(1, east_goal)), "Corridor goals rejected");
    s.run();
}

void start_corridor(Simulation &s, bool enabled, Vec2 west_goal, Vec2 east_goal) {
    auto config = s.motion_settings();
    config.profile = SteeringProfile::reciprocal;
    start_corridor(s, enabled, west_goal, east_goal, config);
}

Blueprint recovery_fixture() {
    return load_blueprint(i4sim::test::showcase_blueprint("corridor-recovery"));
}

Blueprint near_wall_fixture() {
    auto b = load_blueprint(i4sim::test::showcase_blueprint("predictive-passing"));
    b.movers[0].position.y = b.movers[1].position.y = 43.5f;
    return b;
}

MotionSettings passing_motion(SteeringProfile profile) {
    MotionSettings config;
    config.profile = profile;
    config.predictive_passing = true;
    config.heatmap = false;
    return config;
}

MotionSettings plain_passing() {
    auto config = i4sim::test::with_plain_reciprocal();
    config.predictive_passing = true;
    config.heatmap = false;
    return config;
}

MotionSettings passing_with_planner_off() {
    auto config = i4sim::test::with_planner_off();
    config.predictive_passing = true;
    return config;
}

Simulation passing_pair(const MotionSettings &motion, bool record = true) {
    Simulation pair(load_blueprint(i4sim::test::showcase_blueprint("predictive-passing")));
    pair.set_workload(false);
    pair.configure_motion(motion);
    REQUIRE_MESSAGE((pair.move_to(0, {1900, 800}) && pair.move_to(1, {500, 800})), "Passing goals rejected");
    pair.record_events(record);
    pair.run();
    return pair;
}

void run_until_pair(Simulation &simulation) {
    while (simulation.passing().pairs() == 0 && simulation.ticks() < 5000)
        simulation.tick();
    REQUIRE_MESSAGE(simulation.passing().pairs() == 1, "No passing plan formed");
}

void check_encounters(bool crossing) {
    std::uint64_t reference_contacts{};
    for (auto profile : {SteeringProfile::original, SteeringProfile::reciprocal}) {
        CAPTURE(profile);
        auto b = fixture();
        b.producers.clear();
        b.movers = {{"A", Model::apm4220, {500, 700}},
                    {"B", Model::apm4220, crossing ? Vec2{1000, 200} : Vec2{1500, 700}}};
        Simulation trial(b);
        trial.set_workload(false);
        auto settings = trial.motion_settings();
        settings.profile = profile;
        trial.configure_motion(settings);
        const auto a = trial.fleet().movers[0].body.position;
        const auto c = trial.fleet().movers[1].body.position;
        REQUIRE_MESSAGE(trial.move_to(0, crossing ? Vec2{1700, a.y} : c), "Encounter goal A rejected");
        REQUIRE_MESSAGE(trial.move_to(1, crossing ? Vec2{c.x, 1300} : a), "Encounter goal B rejected");
        trial.run();
        for (int tick = 0; tick < 5000; ++tick)
            trial.tick();
        INFO("contacts " << trial.motion().collisions() << " moving " << trial.fleet().movers[0].moving()
                         << trial.fleet().movers[1].moving());
        if (profile == SteeringProfile::original)
            reference_contacts = trial.motion().collisions();
        else {
            CHECK_MESSAGE((!trial.fleet().movers[0].moving() && !trial.fleet().movers[1].moving()),
                          "Encounter did not reach both goals");
            CHECK_MESSAGE(
                (trial.motion().collisions() == 0 && trial.motion().collisions() <= reference_contacts),
                "Encounter increased contacts");
        }
    }
}

void check_large_factory_recovery(const char *name) {
    const auto large = load_blueprint(default_blueprint_directory() / name);
    Simulation recovery(large, 915839214);
    auto recovery_settings = i4sim::test::with_original();
    recovery_settings.route_recovery = true;
    recovery.configure_motion(recovery_settings);
    recovery.run();
    bool recovered = false;
    for (int tick = 0; tick < long_run_ticks; ++tick) {
        recovery.tick();
        const auto movers = recovery.fleet().movers;
        recovered = recovered ||
                    std::any_of(movers.begin(), movers.end(), [](const auto &mover) { return mover.detour; });
        REQUIRE_MESSAGE(std::all_of(movers.begin(), movers.end(),
                                    [](const auto &mover) { return kinetra::finite(mover.body.position); }),
                        "Route recovery produced an invalid pose at tick " << recovery.ticks());
    }
    CHECK(recovery.ticks() == long_run_ticks);
    CHECK_MESSAGE(recovered, "Large factory regression never exercised route recovery");
    CHECK_MESSAGE(recovery.production().completed() > 0,
                  "Large factory workload did not complete any products");
}

Simulation seeded_run() {
    Simulation simulation(fixture(), 7);
    simulation.run();
    for (int i = 0; i < 2000; ++i)
        simulation.tick();
    return simulation;
}

std::string recipe_diagnostics(const Simulation &simulation) {
    std::ostringstream text;
    for (const auto &p : simulation.production().products())
        text << "stuck product step=" << p.step << " state=" << int(p.state) << '\n';
    const auto &m = simulation.fleet().movers[0];
    text << "mover=" << m.body.position.x << "," << m.body.position.y << " dest=" << m.destination.x << ","
         << m.destination.y << " moving=" << m.moving();
    return text.str();
}

std::string workload_diagnostics(const Simulation &factory) {
    std::ostringstream text;
    text << "test-environment completed=" << factory.production().completed();
    for (const auto &m : factory.fleet().movers)
        text << '\n'
             << m.definition.id << " pos=" << m.body.position.x << ',' << m.body.position.y
             << " goal=" << m.destination.x << ',' << m.destination.y << " moving=" << m.moving()
             << " unreachable=" << (m.lifecycle == MoverLifecycle::unreachable)
             << " route=" << m.route.route().size() << " blocked-start="
             << !factory.floor_plan().grid().clear(m.body.position, m.body.position, m.body.half_extents);
    return text.str();
}
}

TEST_CASE("reciprocal control keeps physical tick units at any update rate") {
    Simulation normal(fixture()), accelerated(fixture());
    for (auto *simulation : {&normal, &accelerated}) {
        simulation->set_workload(false);
        auto config = simulation->motion_settings();
        config.profile = SteeringProfile::reciprocal;
        simulation->configure_motion(config);
        REQUIRE_MESSAGE(simulation->move_to(0, {1300, 800}), "Reciprocal tick goal rejected");
    }
    accelerated.updates_per_second(most_updates_per_second);
    normal.single_step();
    accelerated.run();
    accelerated.advance(1.0 / most_updates_per_second);
    REQUIRE(accelerated.ticks() == normal.ticks());
    CHECK_MESSAGE((kinetra::distance(normal.fleet().movers[0].body.position,
                                     accelerated.fleet().movers[0].body.position) == 0 &&
                   std::abs(kinetra::length(normal.fleet().movers[0].body.velocity) -
                            acceleration_limit_per_step(normal.motion_settings())) < 0.00001f),
                  "Reciprocal controller changed physical tick units with UPS");
    CHECK_MESSAGE(normal.motion().avoidance_limited() == 0,
                  "Unobstructed reciprocal control reported a limitation");
}

TEST_CASE("reciprocal departure through a narrow gap stays bounded and leaves parked neighbors in place") {
    auto b = fixture();
    b.producers.clear();
    const auto size = mover_spec(Model::apm4220).dimension;
    const Vec2 home{800, 500};
    b.movers = {{"moving", Model::apm4220, home},
                {"left", Model::apm4220, home - Vec2{size.x + 8, 0}},
                {"right", Model::apm4220, home + Vec2{size.x + 8, 0}}};
    Simulation narrow(b);
    narrow.set_workload(false);
    auto config = narrow.motion_settings();
    config.profile = SteeringProfile::reciprocal;
    narrow.configure_motion(config);
    const auto parked = narrow.fleet().movers[1].body.position;
    REQUIRE_MESSAGE(narrow.move_to(0, Vec2{800, 950} + size / 2), "Reciprocal departure goal rejected");
    narrow.single_step();
    CHECK_MESSAGE((narrow.motion().avoidance_limited() == 0 &&
                   kinetra::length(narrow.fleet().movers[0].body.acceleration) <=
                       acceleration_limit_per_step(config) + 0.00001f),
                  "Valid rectangular gap was rejected or exceeded acceleration bounds");
    CHECK_MESSAGE(kinetra::distance(parked, narrow.fleet().movers[1].body.position) == 0,
                  "Reciprocal avoidance displaced a parked mover");
}

TEST_CASE("junction admission resolves the narrow crossing exclusively and deterministically") {
    Simulation reference(crossing_fixture()), trial(crossing_fixture()), replay(crossing_fixture());
    start_crossing(reference, false, i4sim::test::with_original());
    start_crossing(trial, true, i4sim::test::with_original());
    start_crossing(replay, true, i4sim::test::with_original());
    CHECK_MESSAGE(
        (trial.floor_plan().junction_count() == 1 && trial.floor_plan().junction_center(0) == Vec2{700, 700}),
        "Isolated crossing detection failed");
    bool waited = false, checked_block = false, checked_late_cancel = false;
    for (int tick = 0; tick < 1000; ++tick) {
        trial.tick();
        replay.tick();
        int occupying = 0;
        for (std::size_t i = 0; i < trial.fleet().movers.size(); ++i) {
            const auto &m = trial.fleet().movers[i];
            CHECK_MESSAGE(kinetra::distance(m.body.position, replay.fleet().movers[i].body.position) == 0,
                          "Junction traffic was nondeterministic");
            CHECK_MESSAGE(kinetra::length(m.body.acceleration) <=
                              acceleration_limit_per_step(trial.motion_settings()) + 0.00001f,
                          "Junction stopping exceeded acceleration bounds");
            const auto goal = i == 0 ? Vec2{1100, 700} : Vec2{700, 1100};
            CHECK_MESSAGE(m.destination == goal, "Junction admission changed a manual goal");
            const auto delta = m.body.position - Vec2{700, 700};
            if (std::abs(delta.x) < 102 + m.body.half_extents.x &&
                std::abs(delta.y) < 102 + m.body.half_extents.y)
                ++occupying;
        }
        CHECK_MESSAGE(occupying <= 1, "Two movers entered an exclusively reserved crossing");
        const auto &approach = trial.fleet().movers[0].body;
        const float front = approach.position.x + approach.half_extents.x;
        if (!checked_late_cancel && front > 596 && front < 598) {
            auto cancelled = trial;
            REQUIRE_MESSAGE(cancelled.move_to(0, {100, 700}), "Late cancellation goal rejected");
            for (int t = 0; t < 1000; ++t) {
                cancelled.tick();
                int present = 0;
                for (const auto &m : cancelled.fleet().movers) {
                    const auto delta = m.body.position - Vec2{700, 700};
                    if (std::abs(delta.x) < 102 + m.body.half_extents.x &&
                        std::abs(delta.y) < 102 + m.body.half_extents.y)
                        ++present;
                }
                CHECK_MESSAGE(present <= 1, "Late goal change released a coasting approach too early");
            }
            CHECK_MESSAGE((!cancelled.fleet().movers[0].moving() && !cancelled.fleet().movers[1].moving() &&
                           cancelled.motion().collisions() == 0),
                          "Late cancellation failed to release after braking");
            checked_late_cancel = true;
        }
        waited = waited || trial.fleet().junction_waiting() > 0;
        if (!checked_block && occupying == 1 && trial.fleet().junction_waiting() == 1) {
            auto blocked = trial;
            blocked.toggle_mover(0);
            const auto held = blocked.fleet().movers[0].body.position;
            for (int t = 0; t < 200; ++t)
                blocked.tick();
            CHECK_MESSAGE(
                (kinetra::distance(held, blocked.fleet().movers[0].body.position) == 0 &&
                 blocked.fleet().movers[1].body.position.y + blocked.fleet().movers[1].body.half_extents.y <=
                     598.001f),
                "Blocked physical occupant released the crossing");
            blocked.toggle_mover(0);
            for (int t = 0; t < 1000; ++t)
                blocked.tick();
            CHECK_MESSAGE((!blocked.fleet().movers[0].moving() && !blocked.fleet().movers[1].moving()),
                          "Crossing did not resume after its occupant was unblocked");
            auto disabled = trial;
            disabled.pause();
            auto config = disabled.motion_settings();
            config.junction_traffic = false;
            disabled.configure_motion(config);
            CHECK_MESSAGE((disabled.fleet().junction_waiting() == 0 &&
                           kinetra::distance(disabled.fleet().movers[0].body.position, held) == 0),
                          "Disabling junction traffic retained a wait or teleported a mover");
            checked_block = true;
        }
    }
    for (int t = 0; t < 5000; ++t)
        reference.tick();
    CHECK_MESSAGE((reference.fleet().movers[1].moving() && waited && checked_block && checked_late_cancel &&
                   trial.fleet().junction_waiting() == 0 && !trial.fleet().movers[0].moving() &&
                   !trial.fleet().movers[1].moving() && trial.motion().collisions() == 0),
                  "Junction admission did not resolve the narrow crossing regression");
}

TEST_CASE("open floor is not mistaken for a corridor crossing") {
    CHECK_MESSAGE(Simulation(fixture()).floor_plan().junction_count() == 0,
                  "Open floor was mistaken for a corridor crossing");
}

TEST_CASE("crossing admission works for every approach orientation") {
    for (const auto &motion : {i4sim::test::with_plain_reciprocal(), i4sim::test::with_planner_off()})
        for (int orientation = 1; orientation <= 3; ++orientation) {
            CAPTURE(motion.path_planning);
            CAPTURE(orientation);
            auto b = crossing_fixture();
            const float angle = float(orientation) * 1.57079632679f;
            const Vec2 half = mover_spec(Model::apm4220).dimension / 2;
            for (auto &m : b.movers)
                m.position =
                    Vec2{700, 700} + kinetra::rotated(m.position + half - Vec2{700, 700}, angle) - half;
            Simulation rotated(b);
            rotated.set_workload(false);
            auto config = motion;
            config.junction_traffic = true;
            rotated.configure_motion(config);
            REQUIRE_MESSAGE((rotated.move_to(0, Vec2{700, 700} + kinetra::rotated({400, 0}, angle)) &&
                             rotated.move_to(1, Vec2{700, 700} + kinetra::rotated({0, 400}, angle))),
                            "Rotated crossing goal rejected");
            rotated.run();
            bool waited = false;
            for (int t = 0; t < 1500; ++t) {
                rotated.tick();
                waited = waited || rotated.fleet().junction_waiting() > 0;
            }
            if (!motion.path_planning)
                CHECK_MESSAGE(waited, "Crossing admission never held a mover");
            CHECK_MESSAGE((!rotated.fleet().movers[0].moving() && !rotated.fleet().movers[1].moving() &&
                           rotated.motion().collisions() == 0),
                          "Crossing admission depended on approach orientation");
        }
}

TEST_CASE("a T-junction admits a turning movement") {
    for (const auto &motion : {i4sim::test::with_plain_reciprocal(), i4sim::test::with_planner_off()}) {
        CAPTURE(motion.path_planning);
        auto tee_blueprint = crossing_fixture();
        tee_blueprint.zones.push_back({"closed south", {600, 800}, {200, 600}});
        Simulation tee(tee_blueprint);
        tee.set_workload(false);
        auto config = motion;
        config.junction_traffic = true;
        tee.configure_motion(config);
        CHECK_MESSAGE((tee.floor_plan().junction_count() == 1 && tee.move_to(0, {1100, 700}) &&
                       tee.move_to(1, {300, 700})),
                      "T-junction detection or goals failed");
        tee.run();
        bool waited = false;
        for (int t = 0; t < 2000; ++t) {
            tee.tick();
            waited = waited || tee.fleet().junction_waiting() > 0;
        }
        if (!motion.path_planning)
            CHECK_MESSAGE(waited, "The T-junction never held a mover");
        CHECK_MESSAGE((!tee.fleet().movers[0].moving() && !tee.fleet().movers[1].moving() &&
                       tee.motion().collisions() == 0),
                      "T-junction admission failed to clear a turning movement");
    }
}

TEST_CASE("a cancelled approach releases its junction admission") {
    for (const auto &motion : {i4sim::test::with_plain_reciprocal(), i4sim::test::with_planner_off()}) {
        CAPTURE(motion.path_planning);
        Simulation cancelled(crossing_fixture());
        start_crossing(cancelled, true, motion);
        cancelled.tick();
        if (!motion.path_planning)
            REQUIRE_MESSAGE(cancelled.fleet().junction_waiting() == 1, "The crossing admitted both movers");
        REQUIRE_MESSAGE(cancelled.move_to(0, {100, 700}), "Cancelled approach goal rejected");
        for (int t = 0; t < 1000; ++t)
            cancelled.tick();
        CHECK_MESSAGE((!cancelled.fleet().movers[0].moving() && !cancelled.fleet().movers[1].moving() &&
                       cancelled.motion().collisions() == 0),
                      "Cancelled approach retained a stale junction admission");
    }
}

TEST_CASE("a mover waits outside a junction until its blocked exit clears in every orientation") {
    for (int orientation = 0; orientation < 4; ++orientation) {
        CAPTURE(orientation);
        auto b = crossing_fixture();
        b.movers.push_back({"blocked east", Model::apm4220, {843.5f, 643.5f}});
        const float angle = float(orientation) * 1.57079632679f;
        const Vec2 half = mover_spec(Model::apm4220).dimension / 2;
        auto rotate = [&](Vec2 point) {
            return Vec2{700, 700} + kinetra::rotated(point - Vec2{700, 700}, angle);
        };
        for (auto &m : b.movers)
            m.position = rotate(m.position + half) - half;
        Simulation trial(b);
        trial.set_workload(false);
        auto config = i4sim::test::with_original();
        config.junction_traffic = true;
        trial.configure_motion(config);
        trial.toggle_mover(2);
        REQUIRE_MESSAGE((trial.move_to(0, rotate({1100, 700})) && trial.move_to(1, rotate({700, 1100}))),
                        "Blocked-exit goals rejected");
        trial.run();
        bool saw_exit_wait = false, saw_free_exit = false;
        for (int t = 0; t < 1000; ++t) {
            trial.tick();
            saw_exit_wait = saw_exit_wait || trial.fleet().movers[0].coordination.exit_waiting;
            saw_free_exit = saw_free_exit || !trial.fleet().movers[1].moving();
            const auto &west = trial.fleet().movers[0];
            const auto approach = kinetra::rotated({1, 0}, angle);
            CHECK_MESSAGE(kinetra::dot(west.body.position - Vec2{700, 700}, approach) + half.x <= -101.999f,
                          "Mover entered a junction with a blocked exit");
            CHECK_MESSAGE(kinetra::length(west.body.acceleration) <=
                              acceleration_limit_per_step(config) + 0.00001f,
                          "Blocked-exit wait bypassed bounded acceleration");
        }
        CHECK_MESSAGE((saw_exit_wait && saw_free_exit && !trial.traffic().junction_exit_reservation(0)),
                      "Blocked request prevented another exit from clearing or retained stale space");
        auto disabled = trial;
        disabled.pause();
        config.junction_traffic = false;
        disabled.configure_motion(config);
        CHECK_MESSAGE((disabled.fleet().exit_waiting() == 0 &&
                       !disabled.traffic().junction_exit_reservation(0) &&
                       kinetra::distance(disabled.fleet().movers[0].body.position,
                                         trial.fleet().movers[0].body.position) == 0),
                      "Disabling traffic left an exit wait or moved a body");
        trial.toggle_mover(2);
        CHECK_MESSAGE(trial.move_to(2, rotate({1250, 700})), "Exit blocker could not move away");
        bool reserved_after_release = false;
        for (int t = 0; t < 1500; ++t) {
            trial.tick();
            reserved_after_release =
                reserved_after_release || trial.traffic().junction_exit_reservation(0).has_value();
        }
        CHECK_MESSAGE((reserved_after_release && trial.motion().collisions() == 0 &&
                       trial.motion().contact_ticks() == 0 && !trial.fleet().movers[0].moving() &&
                       !trial.fleet().movers[1].moving() && !trial.fleet().movers[2].moving() &&
                       trial.fleet().exit_waiting() == 0 && !trial.traffic().junction_exit_reservation(0)),
                      "Clearing the exit did not resume and release crossing traffic");
    }
}

TEST_CASE("an exit reservation keeps an opposing approach outside its pocket") {
    Simulation protected_exit(opposing_fixture());
    protected_exit.set_workload(false);
    auto config = i4sim::test::with_original();
    config.junction_traffic = true;
    protected_exit.configure_motion(config);
    REQUIRE_MESSAGE((protected_exit.move_to(0, {1100, 700}) && protected_exit.move_to(1, {700, 1100}) &&
                     protected_exit.move_to(2, {300, 700})),
                    "Opposing-approach goals rejected");
    protected_exit.run();
    bool held_outside_exit = false;
    for (int t = 0; t < 200; ++t) {
        protected_exit.tick();
        const auto area = protected_exit.traffic().junction_exit_reservation(0);
        REQUIRE_MESSAGE((area && area->min.x > 799), "First mover did not retain its east exit");
        const auto &other = protected_exit.fleet().movers[2];
        CHECK_MESSAGE(other.body.position.x - other.body.half_extents.x >= area->max.x - 0.001f,
                      "Another approach occupied reserved exit space");
        CHECK_MESSAGE(kinetra::length(other.body.acceleration) <=
                          acceleration_limit_per_step(config) + 0.00001f,
                      "Reserved-exit stop exceeded the acceleration limit");
        held_outside_exit = held_outside_exit || other.coordination.exit_waiting;
    }
    CHECK_MESSAGE((held_outside_exit && protected_exit.motion().collisions() == 0),
                  "Exit reservation did not constrain competing traffic");
}

TEST_CASE("a coasting approach prevents an unsafe exit reservation") {
    Simulation coasting(opposing_fixture());
    coasting.set_workload(false);
    auto config = i4sim::test::with_planner_off();
    config.junction_traffic = false;
    coasting.configure_motion(config);
    REQUIRE_MESSAGE(coasting.move_to(2, {300, 700}), "Coasting approach goal rejected");
    coasting.run();
    for (int t = 0; t < 109; ++t)
        coasting.tick();
    CHECK_MESSAGE(
        coasting.fleet().movers[2].body.position.x - coasting.fleet().movers[2].body.half_extents.x > 925.2f,
        "Coasting fixture already physically occupied the exit pocket");
    coasting.pause();
    config.junction_traffic = true;
    coasting.configure_motion(config);
    REQUIRE_MESSAGE((coasting.move_to(0, {1100, 700}) && coasting.move_to(1, {700, 1100})),
                    "Late-enabled crossing goals rejected");
    coasting.single_step();
    const auto admitted_exit = coasting.traffic().junction_exit_reservation(0);
    CHECK_MESSAGE(
        (coasting.fleet().movers[0].coordination.exit_waiting && admitted_exit && admitted_exit->min.y > 799),
        "A coasting approach was ignored when admitting an exit reservation");
}

TEST_CASE("the corridor fixture stalls head-on without corridor traffic") {
    Simulation reference(corridor_fixture());
    start_corridor(reference, false, {1900, 700}, {300, 700}, i4sim::test::with_original());
    for (int t = 0; t < 5000; ++t)
        reference.tick();
    CHECK_MESSAGE((reference.fleet().movers[0].moving() && reference.fleet().movers[1].moving()),
                  "Corridor fixture no longer reproduces the head-on stall");
}

TEST_CASE("right of way unlocks the corridor fixture's head-on standstill") {
    Simulation corridor(corridor_fixture());
    corridor.set_workload(false);
    auto config = i4sim::test::with_planner_off();
    config.right_of_way = true;
    corridor.configure_motion(config);
    REQUIRE((corridor.move_to(0, {1900, 700}) && corridor.move_to(1, {300, 700})));
    corridor.record_events(true);
    corridor.run();
    std::uint64_t arrived = 0;
    for (int tick = 0; tick < 5000 && !arrived; ++tick) {
        corridor.tick();
        if (!corridor.fleet().movers[0].moving() && !corridor.fleet().movers[1].moving())
            arrived = corridor.ticks();
    }
    CAPTURE(arrived);
    CHECK(arrived > 0);
    CHECK(kinetra::distance(corridor.fleet().movers[0].body.position, {1900, 700}) < 1);
    CHECK(kinetra::distance(corridor.fleet().movers[1].body.position, {300, 700}) < 1);
    CHECK(corridor.motion().collisions() == 0);
    const auto &events = corridor.event_log().events();
    const auto granted = std::find_if(events.begin(), events.end(), [](const SimulationEvent &event) {
        return event.kind == EventKind::right_of_way_granted;
    });
    REQUIRE(granted != events.end());
    CHECK(granted->movers[1] == 1 - granted->movers[0]);
}

TEST_CASE("the time a stall was detected stays when STEP changes, also after a restore") {
    for (const unsigned rate : {100u, 400u}) {
        CAPTURE(rate);
        auto standstill = i4sim::test::swapping_in_a_two_cell_lane(i4sim::test::with_planner_off());
        std::size_t in_a_cycle = 0;
        for (int tick = 0; tick < 1500; ++tick) {
            standstill.tick();
            in_a_cycle += standstill.wait_graph().cycles().size();
        }
        REQUIRE(in_a_cycle > 1000);
        const auto stall = standstill.stalls().details(0);
        REQUIRE(stall);
        const auto detected = "AT " + kinetra::inspector_number(double(stall->detected_at) / 200) + " S";
        CHECK(inspection_value(inspect_mover(standstill, 0), "STALL DETECTED") == detected);

        auto settings = standstill.motion_settings();
        settings.steps_per_second = rate;
        standstill.configure_motion(settings);
        CHECK(inspection_value(inspect_mover(standstill, 0), "STALL DETECTED") == detected);
        standstill.tick();
        REQUIRE(standstill.stalls().details(0));
        CHECK(inspection_value(inspect_mover(standstill, 0), "STALL DETECTED") == detected);

        std::stringstream stored;
        i4sim::store_snapshot(stored, standstill);
        const auto again = i4sim::restored_snapshot(stored);
        CHECK(inspection_value(inspect_mover(again, 0), "STALL DETECTED") == detected);
    }
}

TEST_CASE(
    "the contact time of a mover keeps the seconds that passed when STEP changes, also after a restore") {
    for (const unsigned rate : {100u, 400u}) {
        CAPTURE(rate);
        auto blueprint = fixture();
        blueprint.movers.push_back({"overlap", Model::apm4220, blueprint.movers[0].position + Vec2{10, 0}});
        Simulation simulation(blueprint);
        simulation.set_workload(false);
        simulation.toggle_mover(0);
        simulation.toggle_mover(1);
        simulation.run();
        REQUIRE(simulation.motion_settings().steps_per_second == 200);
        for (int tick = 0; tick < 400; ++tick)
            simulation.tick();
        REQUIRE(simulation.fleet().movers[0].collision_ticks == 400);
        const auto check_shown = [](const Simulation &shown, double seconds) {
            for (const std::size_t mover : {0u, 1u}) {
                CAPTURE(mover);
                CHECK(inspection_value(inspect_mover(shown, mover), "CONTACT") ==
                      kinetra::inspector_number(seconds) + " S");
            }
        };
        check_shown(simulation, 2);

        auto settings = simulation.motion_settings();
        settings.steps_per_second = rate;
        simulation.configure_motion(settings);
        check_shown(simulation, 2);
        for (unsigned tick = 0; tick < rate; ++tick)
            simulation.tick();
        REQUIRE(simulation.fleet().movers[0].collision_ticks == 400 + rate);
        check_shown(simulation, 3);

        std::stringstream stored;
        i4sim::store_snapshot(stored, simulation);
        auto again = i4sim::restored_snapshot(stored);
        check_shown(again, 3);
        for (unsigned tick = 0; tick < rate; ++tick)
            again.tick();
        check_shown(again, 4);
    }
}

TEST_CASE("a contact that never ends lasts as long as the run, whatever STEP does") {
    auto blueprint = fixture();
    blueprint.movers.push_back({"overlap", Model::apm4220, blueprint.movers[0].position + Vec2{10, 0}});
    Simulation simulation(blueprint);
    simulation.set_workload(false);
    simulation.toggle_mover(0);
    simulation.toggle_mover(1);
    simulation.run();
    auto settings = simulation.motion_settings();
    const auto rate = [&](unsigned steps) {
        settings.steps_per_second = steps;
        simulation.configure_motion(settings);
    };
    struct Stretch {
        unsigned rate, ticks;
        double seconds_so_far;
    };
    std::uint64_t ticks = 0;
    for (const auto &stretch : {Stretch{200, 1, 0.005}, Stretch{25, 50, 2.005}, Stretch{6400, 1600, 2.255},
                                Stretch{1, 3, 5.255}, Stretch{200, 149, 6}}) {
        CAPTURE(stretch.rate);
        rate(3200);
        rate(stretch.rate);
        for (unsigned tick = 0; tick < stretch.ticks; ++tick)
            simulation.tick();
        ticks += stretch.ticks;
        CHECK(simulation.time() == doctest::Approx(stretch.seconds_so_far).epsilon(1e-9));
        CHECK(simulation.motion().contact_seconds() == doctest::Approx(stretch.seconds_so_far).epsilon(1e-9));
        for (const auto &mover : simulation.fleet().movers)
            CHECK(mover.contact_seconds == doctest::Approx(stretch.seconds_so_far).epsilon(1e-9));
        const auto report = run_report(simulation);
        CHECK(report.contact_ticks == ticks);
        CHECK(report.movers.at(0).contact_ticks == ticks);
        CHECK(report.movers.at(1).contact_ticks == ticks);
    }
    CHECK(simulation.motion().collisions() == 1);
}

TEST_CASE("a mover's contact time counts each neighbor and wall it touches, and the total each pair once") {
    auto blueprint = fixture();
    blueprint.movers = {{"left", Model::apm4220, {1000, 700}},
                        {"middle", Model::apm4220, {1100, 700}},
                        {"right", Model::apm4220, {1200, 700}},
                        {"wall", Model::apm4220, {-10, 700}},
                        {"alone", Model::apm4220, {1800, 700}}};
    Simulation simulation(blueprint);
    simulation.set_workload(false);
    for (std::size_t mover = 0; mover < blueprint.movers.size(); ++mover)
        simulation.toggle_mover(mover);
    simulation.run();
    for (int tick = 0; tick < 100; ++tick)
        simulation.tick();
    auto settings = simulation.motion_settings();
    settings.steps_per_second = 50;
    simulation.configure_motion(settings);
    for (int tick = 0; tick < 75; ++tick)
        simulation.tick();
    REQUIRE(simulation.motion().contact_ticks() == 3 * 175);
    REQUIRE(simulation.motion().border_contact_ticks() == 175);
    CHECK(simulation.motion().contact_seconds() == doctest::Approx(3 * 2.0));
    const std::array<double, 5> expected{2, 4, 2, 2, 0};
    for (std::size_t mover = 0; mover < expected.size(); ++mover) {
        CAPTURE(mover);
        CHECK(inspection_value(inspect_mover(simulation, mover), "CONTACT") ==
              kinetra::inspector_number(expected[mover]) + " S");
    }
}

TEST_CASE("the time of a contact that ended stays when STEP changes") {
    auto blueprint = fixture();
    blueprint.movers.push_back({"overlap", Model::apm4220, blueprint.movers[0].position + Vec2{100, 0}});
    Simulation simulation(blueprint);
    simulation.set_workload(false);
    simulation.toggle_mover(0);
    simulation.toggle_mover(1);
    simulation.run();
    for (int tick = 0; tick < 200; ++tick)
        simulation.tick();
    REQUIRE(simulation.motion().contact_ticks() == 200);
    simulation.toggle_mover(1);
    REQUIRE(simulation.move_to(1, {1900, 700}));
    for (int tick = 0; tick < 2000 && simulation.fleet().movers[0].contacting; ++tick)
        simulation.tick();
    REQUIRE_FALSE(simulation.fleet().movers[0].contacting);
    const double lasted = simulation.motion().contact_seconds();
    const auto shown = inspection_value(inspect_mover(simulation, 0), "CONTACT");
    CHECK(lasted == doctest::Approx(double(simulation.motion().contact_ticks()) / 200));
    for (const unsigned rate : {25u, 1600u}) {
        CAPTURE(rate);
        auto settings = simulation.motion_settings();
        settings.steps_per_second = rate;
        simulation.configure_motion(settings);
        for (int tick = 0; tick < 20; ++tick)
            simulation.tick();
        CHECK(simulation.motion().contact_seconds() == lasted);
        CHECK(inspection_value(inspect_mover(simulation, 0), "CONTACT") == shown);
    }
}

TEST_CASE("a head-on stall reports its neighbor and ends when the mover is held") {
    Simulation standstill(corridor_fixture());
    start_corridor(standstill, false, {1900, 700}, {300, 700}, i4sim::test::with_plain_reciprocal());
    standstill.record_events(true);
    for (int tick = 0; tick < 1500; ++tick)
        standstill.tick();

    for (std::size_t mover = 0; mover < 2; ++mover) {
        const auto diagnosis = standstill.stalls().details(mover);
        CAPTURE(mover);
        REQUIRE(diagnosis);
        CHECK(diagnosis->reason == StallReason::opposing_mover);
        CHECK(diagnosis->blocker == 1 - mover);
        CHECK(diagnosis->detected_at < standstill.ticks());
        const auto snapshot = inspect_mover(standstill, mover);
        CHECK(inspection_value(snapshot, "STALLED") == "YES");
        CHECK(inspection_value(snapshot, "STALL REASON") == "opposing_mover");
        CHECK(inspection_value(snapshot, "STALL NEIGHBOR") ==
              standstill.fleet().movers[1 - mover].definition.id);
    }
    CHECK(i4sim::test::count(standstill.event_log().events(), EventKind::stall_started) == 2);
    CHECK(i4sim::test::count(standstill.event_log().events(), EventKind::stall_ended) == 0);
    const auto before = standstill.stalls().details(0);
    standstill.toggle_mover(0);
    standstill.tick();
    CHECK_FALSE(standstill.stalls().details(0));
    const auto &event = standstill.event_log().events().back();
    CHECK(event.kind == EventKind::stall_ended);
    CHECK(event.movers[0] == 0);
    CHECK(event.tick == standstill.ticks());
    REQUIRE(event.stall);
    CHECK(event.stall->detected_at == before->detected_at);
    CHECK_THROWS_AS(standstill.stalls().details(2), std::out_of_range);
}

TEST_CASE("a head-on stall in a lane of two cells reports its neighbor and ends when the mover is held") {
    auto standstill = i4sim::test::swapping_in_a_two_cell_lane(i4sim::test::with_planner_off());
    standstill.record_events(true);
    for (int tick = 0; tick < 1500; ++tick)
        standstill.tick();

    for (std::size_t mover = 0; mover < 2; ++mover) {
        const auto diagnosis = standstill.stalls().details(mover);
        CAPTURE(mover);
        REQUIRE(diagnosis);
        CHECK(diagnosis->reason == StallReason::opposing_mover);
        CHECK(diagnosis->blocker == 1 - mover);
        CHECK(diagnosis->detected_at < standstill.ticks());
        const auto snapshot = inspect_mover(standstill, mover);
        CHECK(inspection_value(snapshot, "STALLED") == "YES");
        CHECK(inspection_value(snapshot, "STALL REASON") == "opposing_mover");
        CHECK(inspection_value(snapshot, "STALL NEIGHBOR") ==
              standstill.fleet().movers[1 - mover].definition.id);
    }
    CHECK(i4sim::test::count(standstill.event_log().events(), EventKind::stall_started) == 2);
    CHECK(i4sim::test::count(standstill.event_log().events(), EventKind::stall_ended) == 0);
    const auto before = standstill.stalls().details(0);
    standstill.toggle_mover(0);
    standstill.tick();
    CHECK_FALSE(standstill.stalls().details(0));
    CHECK(i4sim::test::count(standstill.event_log().events(), EventKind::stall_ended) == 1);
    const auto &event = *std::ranges::find(standstill.event_log().events(), EventKind::stall_ended,
                                           [](const auto &each) { return each.kind; });
    CHECK(event.movers[0] == 0);
    CHECK(event.tick == standstill.ticks());
    REQUIRE(event.stall);
    CHECK(event.stall->detected_at == before->detected_at);
    CHECK_THROWS_AS(standstill.stalls().details(2), std::out_of_range);
}

TEST_CASE("the run report keeps each stall with its mover, place and length without the event log") {
    Simulation standstill(corridor_fixture());
    start_corridor(standstill, false, {1900, 700}, {300, 700}, i4sim::test::with_plain_reciprocal());
    for (int tick = 0; tick < 1500; ++tick)
        standstill.tick();
    CHECK(standstill.event_log().events().empty());

    auto report = i4sim::run_report(standstill);
    CHECK(report.stall_count == 2);
    REQUIRE(report.stalls.size() == 2);
    for (const auto &stall : report.stalls) {
        CAPTURE(stall.mover);
        const auto diagnosis = standstill.stalls().details(stall.mover);
        REQUIRE(diagnosis);
        CHECK(stall.ongoing);
        CHECK(stall.started == diagnosis->detected_at);
        CHECK(stall.ticks == standstill.ticks() - stall.started);
        CHECK(stall.reason == StallReason::opposing_mover);
        CHECK(stall.blocker == 1 - stall.mover);
        CHECK(kinetra::distance(stall.position, standstill.fleet().movers[stall.mover].body.position) <
              standstill.floor_plan().cell_size().x);
    }

    standstill.toggle_mover(0);
    standstill.tick();
    report = i4sim::run_report(standstill);
    const auto ended =
        std::ranges::find_if(report.stalls, [](const auto &stall) { return stall.mover == 0; });
    REQUIRE(ended != report.stalls.end());
    CHECK_FALSE(ended->ongoing);
    CHECK(ended->ticks == standstill.ticks() - ended->started);
    CHECK(report.stall_count == 2);
}

TEST_CASE("the run report keeps each stall in a lane of two cells with its mover, place and length") {
    auto standstill = i4sim::test::swapping_in_a_two_cell_lane(i4sim::test::with_planner_off());
    for (int tick = 0; tick < 1500; ++tick)
        standstill.tick();
    CHECK(standstill.event_log().events().empty());

    auto report = i4sim::run_report(standstill);
    CHECK(report.stall_count == 2);
    REQUIRE(report.stalls.size() == 2);
    for (const auto &stall : report.stalls) {
        CAPTURE(stall.mover);
        const auto diagnosis = standstill.stalls().details(stall.mover);
        REQUIRE(diagnosis);
        CHECK(stall.ongoing);
        CHECK(stall.started == diagnosis->detected_at);
        CHECK(stall.ticks == standstill.ticks() - stall.started);
        CHECK(stall.reason == StallReason::opposing_mover);
        CHECK(stall.blocker == 1 - stall.mover);
        CHECK(kinetra::distance(stall.position, standstill.fleet().movers[stall.mover].body.position) <
              standstill.floor_plan().cell_size().x);
    }

    standstill.toggle_mover(0);
    standstill.tick();
    report = i4sim::run_report(standstill);
    const auto ended =
        std::ranges::find_if(report.stalls, [](const auto &stall) { return stall.mover == 0; });
    REQUIRE(ended != report.stalls.end());
    CHECK_FALSE(ended->ongoing);
    CHECK(ended->ticks == standstill.ticks() - ended->started);
    CHECK(report.stall_count == 2);
}

TEST_CASE("a stall record lasts to its end, or to now while it goes on") {
    using i4sim::detail::kept_stall_records;
    i4sim::detail::StallRecord record{.started = 10, .ended = 15};
    CHECK(record.length(100) == 5);
    record.ended.reset();
    CHECK(record.length(100) == 90);
    CHECK(kept_stall_records >= i4sim::report_stall_count);
}

TEST_CASE("stall diagnosis uses stationary obstacles and meaningful direction reversals") {
    using namespace i4sim::detail;
    Fleet fleet;
    fleet.movers.resize(2);
    fleet.progress.resize(2);
    auto &mover = fleet.movers[0];
    mover.lifecycle = MoverLifecycle::moving;
    mover.route.follow({{300, 100}});
    mover.destination = mover.route.route().front();
    mover.body.shape = kinetra::Shape::box;
    mover.body.half_extents = {20, 20};
    mover.body.position = {100, 100};
    auto &neighbor = fleet.movers[1];
    neighbor.body.shape = kinetra::Shape::box;
    neighbor.body.half_extents = mover.body.half_extents;
    neighbor.body.position = {150, 100};
    StallDetector detector(fleet.movers.size());
    EventLog log;
    log.stop();

    StallReason expected = StallReason::stationary_blocker;
    bool coordinated = false;
    bool change_axis = false;
    bool straddle_anchor = false;
    SUBCASE("a neighbor blocks the swept next leg") {
    }
    SUBCASE("repeated excursions without progress") {
        neighbor.body.position.y = 300;
        expected = StallReason::oscillating;
    }
    SUBCASE("oscillation begins on a different axis after an initial drift") {
        neighbor.body.position.y = 300;
        expected = StallReason::oscillating;
        change_axis = true;
    }
    SUBCASE("oscillation spans an excursion anchor") {
        neighbor.body.position.y = 300;
        expected = StallReason::oscillating;
        straddle_anchor = true;
    }
    SUBCASE("a controlled hold is not a stall") {
        mover.coordination.exit_waiting = true;
        coordinated = true;
    }
    SUBCASE("minor jitter alone cannot diagnose oscillation") {
        neighbor.body.position.y = 300;
        expected = StallReason::unknown;
    }
    const auto motion = per_tick_settings(MotionSettings{});
    const auto stall_ticks = unsigned(motion.stall);
    for (unsigned tick = 1; tick <= stall_ticks; ++tick) {
        fleet.progress[0].no_progress = tick;
        if (change_axis && tick > 1)
            mover.body.position = {103, tick % 2 ? 105.f : 100.f};
        else if (straddle_anchor && tick > 1)
            mover.body.position.x = tick == 2 ? 102.f : (tick % 2 ? 103.5f : 100.5f);
        else if (expected == StallReason::oscillating)
            mover.body.position.x = tick % 2 ? 100.f : 105.f;
        else if (expected == StallReason::unknown)
            mover.body.position.x = tick % 2 ? 100.f : 101.f;
        detector.observe(fleet, motion, tick, log);
        if (tick < stall_ticks)
            CHECK_FALSE(detector.details(0));
    }
    CHECK(log.events().empty());
    if (coordinated) {
        CHECK_FALSE(detector.details(0));
        return;
    }
    const auto diagnosis = detector.details(0);
    REQUIRE(diagnosis);
    CHECK(diagnosis->reason == expected);
    CHECK(diagnosis->detected_at == stall_ticks);
    if (expected == StallReason::stationary_blocker)
        CHECK(diagnosis->blocker == 1);
    else
        CHECK_FALSE(diagnosis->blocker);

    for (const bool new_goal : {false, true}) {
        CAPTURE(new_goal);
        auto changed = fleet;
        auto observing = detector;
        EventLog transitions;
        changed.progress[0].no_progress = new_goal ? stall_ticks + 1 : 1;
        if (new_goal)
            changed.movers[0].destination.x += 1;
        observing.observe(changed, motion, stall_ticks + 1, transitions);
        CHECK_FALSE(observing.details(0));
        REQUIRE(transitions.events().size() == 1);
        CHECK(transitions.events().front().kind == EventKind::stall_ended);
    }
}

TEST_CASE("corridor admission passes opposing movers one at a time in every orientation" *
          doctest::test_suite("long")) {
    const auto original = corridor_fixture();
    for (int orientation = 0; orientation < 4; ++orientation) {
        CAPTURE(orientation);
        auto b = original;
        const float angle = float(orientation) * 1.57079632679f;
        if (orientation % 2)
            b.dimension = {original.dimension.y, original.dimension.x};
        auto rotate = [&](Vec2 point) {
            return b.dimension / 2 + kinetra::rotated(point - original.dimension / 2, angle);
        };
        for (auto &m : b.movers) {
            const auto half = mover_spec(m.model).dimension / 2;
            m.position = rotate(m.position + half) - half;
        }
        for (auto &zone : b.zones) {
            const auto first = rotate(zone.position), opposite = rotate(zone.position + zone.dimension);
            zone.position = {std::min(first.x, opposite.x), std::min(first.y, opposite.y)};
            zone.dimension = {std::abs(first.x - opposite.x), std::abs(first.y - opposite.y)};
            zone.position.x = std::round(zone.position.x);
            zone.position.y = std::round(zone.position.y);
            zone.dimension.x = std::round(zone.dimension.x);
            zone.dimension.y = std::round(zone.dimension.y);
        }
        Simulation trial(b);
        start_corridor(trial, true, rotate({1900, 700}), rotate({300, 700}), i4sim::test::with_planner_off());
        CHECK_MESSAGE((trial.floor_plan().corridor_count() == 1 && trial.floor_plan().junction_count() == 0),
                      "Straight room-to-room corridor detection failed");
        auto replay = trial;
        const auto bounds = trial.floor_plan().corridor_bounds(0);
        bool saw_wait = false, saw_exit = false, checked_block = false;
        for (int t = 0; t < 5000; ++t) {
            trial.tick();
            replay.tick();
            int occupying = 0;
            for (std::size_t i = 0; i < trial.fleet().movers.size(); ++i) {
                const auto &m = trial.fleet().movers[i];
                CHECK_MESSAGE(kinetra::distance(m.body.position, replay.fleet().movers[i].body.position) == 0,
                              "Corridor coordination was nondeterministic");
                CHECK_MESSAGE(kinetra::length(m.body.acceleration) <=
                                  acceleration_limit_per_step(trial.motion_settings()) + 0.00001f,
                              "Corridor admission exceeded acceleration bounds");
                const auto goal = rotate(i == 0 ? Vec2{1900, 700} : Vec2{300, 700});
                CHECK_MESSAGE(kinetra::distance(m.destination, goal) == 0,
                              "Corridor admission changed a manual goal");
                if (m.body.position.x + m.body.half_extents.x > bounds.min.x - 2 &&
                    m.body.position.x - m.body.half_extents.x < bounds.max.x + 2 &&
                    m.body.position.y + m.body.half_extents.y > bounds.min.y - 2 &&
                    m.body.position.y - m.body.half_extents.y < bounds.max.y + 2)
                    ++occupying;
            }
            CHECK_MESSAGE(occupying <= 1, "Opposing movers entered the reserved corridor together");
            saw_wait = saw_wait || trial.fleet().corridor_waiting() > 0;
            saw_exit = saw_exit || trial.traffic().corridor_exit_reservation(0).has_value();
            if (!checked_block && occupying == 1 && trial.fleet().corridor_waiting() == 1) {
                auto blocked = trial;
                blocked.toggle_mover(0);
                const auto position = blocked.fleet().movers[0].body.position;
                for (int step = 0; step < 200; ++step)
                    blocked.tick();
                CHECK_MESSAGE((kinetra::distance(position, blocked.fleet().movers[0].body.position) == 0 &&
                               blocked.fleet().movers[1].coordination.corridor_waiting),
                              "Blocked occupant released corridor admission");
                blocked.toggle_mover(0);
                for (int step = 0; step < 5000; ++step)
                    blocked.tick();
                CHECK_MESSAGE((!blocked.fleet().movers[0].moving() && !blocked.fleet().movers[1].moving() &&
                               blocked.motion().collisions() == 0),
                              "Corridor traffic failed to resume after unblocking");
                auto independent = trial;
                independent.pause();
                auto config = independent.motion_settings();
                config.junction_traffic = true;
                independent.configure_motion(config);
                config.junction_traffic = false;
                independent.configure_motion(config);
                CHECK_MESSAGE(independent.traffic().corridor_exit_reservation(0).has_value(),
                              "Junction toggle cancelled an active corridor reservation");
                auto disabled = trial;
                disabled.pause();
                config = disabled.motion_settings();
                config.corridor_traffic = false;
                disabled.configure_motion(config);
                CHECK_MESSAGE((disabled.fleet().corridor_waiting() == 0 &&
                               !disabled.traffic().corridor_exit_reservation(0) &&
                               kinetra::distance(disabled.fleet().movers[0].body.position, position) == 0),
                              "Disabling corridor traffic retained state or teleported a mover");
                checked_block = true;
            }
        }
        CHECK_MESSAGE((saw_wait && saw_exit && checked_block && !trial.fleet().movers[0].moving() &&
                       !trial.fleet().movers[1].moving() && trial.motion().collisions() == 0 &&
                       trial.motion().contact_ticks() == 0 && trial.fleet().corridor_waiting() == 0 &&
                       !trial.traffic().corridor_exit_reservation(0)),
                      "Corridor traffic did not clear both goals without contact");
    }
}

TEST_CASE("a parked corridor occupant keeps its exit space and can depart") {
    auto parked = corridor_fixture();
    parked.movers[0].position.x = 1043.5f;
    Simulation stopped(parked);
    stopped.set_workload(false);
    auto config = i4sim::test::with_planner_off();
    config.corridor_traffic = true;
    stopped.configure_motion(config);
    stopped.toggle_mover(0);
    REQUIRE_MESSAGE(stopped.move_to(1, {300, 700}), "Occupied corridor goal rejected");
    stopped.run();
    for (int t = 0; t < 300; ++t)
        stopped.tick();
    CHECK_MESSAGE(
        (stopped.fleet().movers[0].body.position.x == 1100 &&
         stopped.fleet().movers[1].coordination.corridor_waiting &&
         stopped.fleet().movers[1].body.position.x - stopped.fleet().movers[1].body.half_extents.x > 1725.7f),
        "Waiting traffic consumed an unassigned occupant's exit space");
    stopped.toggle_mover(0);
    CHECK_MESSAGE(stopped.move_to(0, {1900, 700}), "Parked corridor occupant could not depart");
    for (int t = 0; t < 5000; ++t)
        stopped.tick();
    CHECK_MESSAGE((!stopped.fleet().movers[0].moving() && !stopped.fleet().movers[1].moving() &&
                   stopped.motion().collisions() == 0),
                  "A previously parked occupant could not clear the corridor");
}

TEST_CASE("dead ends and overlong lanes are not registered as passing corridors") {
    const auto original = corridor_fixture();
    auto dead_end = original;
    dead_end.movers.resize(1);
    dead_end.zones.push_back({"closed room", {1600, 200}, {600, 1000}});
    CHECK_MESSAGE(Simulation(dead_end).floor_plan().corridor_count() == 0,
                  "Dead end was registered as a passing corridor");
    auto long_lane = original;
    long_lane.dimension.x = 52600;
    long_lane.zones[0].dimension.x = long_lane.zones[1].dimension.x = 52600;
    long_lane.zones[2].dimension.x = long_lane.zones[3].dimension.x = 51400;
    long_lane.movers[1].position.x = 52243.5f;
    CHECK_MESSAGE(Simulation(long_lane).floor_plan().corridor_count() == 0,
                  "Corridor indexing budget was not bounded");
}

TEST_CASE("retreat recovery resolves a corridor standstill in every orientation" *
          doctest::test_suite("long")) {
    const auto original = recovery_fixture();
    for (int orientation = 0; orientation < 4; ++orientation) {
        CAPTURE(orientation);
        auto b = original;
        const float angle = float(orientation) * 1.57079632679f;
        if (orientation % 2)
            b.dimension = {original.dimension.y, original.dimension.x};
        auto rotate = [&](Vec2 p) {
            return b.dimension / 2 + kinetra::rotated(p - original.dimension / 2, angle);
        };
        for (auto &m : b.movers)
            m.position = rotate(m.position + Vec2{56.5f, 56.5f}) - Vec2{56.5f, 56.5f};
        for (auto &zone : b.zones) {
            const auto a = rotate(zone.position), c = rotate(zone.position + zone.dimension);
            zone.position = {std::round(std::min(a.x, c.x)), std::round(std::min(a.y, c.y))};
            zone.dimension = {std::round(std::abs(a.x - c.x)), std::round(std::abs(a.y - c.y))};
        }
        Simulation trial(b);
        trial.set_workload(false);
        auto config = i4sim::test::with_plain_reciprocal();
        trial.configure_motion(config);
        REQUIRE_MESSAGE((trial.move_to(0, rotate({1900, 700})) && trial.move_to(1, rotate({300, 700}))),
                        "Recovery goals rejected");
        trial.run();
        for (int t = 0; t < 1500; ++t)
            trial.tick();
        CHECK_MESSAGE((trial.fleet().movers[0].moving() && trial.fleet().movers[1].moving()),
                      "Recovery fixture did not stall");
        trial.pause();
        config.corridor_traffic = true;
        trial.configure_motion(config);
        trial.run();
        auto replay = trial;
        bool saw_retreat = false, saw_reverse = false, checked_lifecycle = false;
        for (int t = 0; t < 6000; ++t) {
            trial.tick();
            replay.tick();
            for (std::size_t i = 0; i < trial.fleet().movers.size(); ++i) {
                const auto &m = trial.fleet().movers[i];
                CHECK_MESSAGE(kinetra::distance(m.body.position, replay.fleet().movers[i].body.position) == 0,
                              "Retreat recovery was nondeterministic");
                CHECK_MESSAGE(
                    (kinetra::length(m.body.acceleration) <= acceleration_limit_per_step(config) + 0.00001f &&
                     kinetra::distance(m.destination, rotate(i == 0 ? Vec2{1900, 700} : Vec2{300, 700})) ==
                         0),
                    "Retreat exceeded acceleration limits or replaced a goal");
                if (!m.coordination.corridor_retreating)
                    continue;
                CHECK(inspection_value(inspect_mover(trial, i), "COORDINATION") == "CORRIDOR RETREAT");
                saw_retreat = true;
                saw_reverse =
                    saw_reverse || kinetra::dot(m.body.velocity, m.destination - m.body.position) < -1;
                CHECK_MESSAGE(trial.traffic().retreat_target(i).has_value(),
                              "Active retreat has no control target");
                if (checked_lifecycle)
                    continue;
                auto cancelled = trial;
                CHECK_MESSAGE(
                    (cancelled.move_to(i, m.destination) && cancelled.traffic().corridor_recoveries() == 0 &&
                     !cancelled.traffic().retreat_target(i) &&
                     kinetra::distance(cancelled.fleet().movers[i].body.position, m.body.position) == 0),
                    "New manual goal failed to cancel retreat without teleporting");
                auto disabled = trial;
                disabled.pause();
                auto off = disabled.motion_settings();
                off.corridor_traffic = false;
                disabled.configure_motion(off);
                CHECK_MESSAGE(
                    (disabled.traffic().corridor_recoveries() == 0 &&
                     !disabled.fleet().movers[i].coordination.corridor_retreating &&
                     kinetra::distance(disabled.fleet().movers[i].body.position, m.body.position) == 0),
                    "Disabling traffic retained retreat state or moved a body");
                auto blocked = trial;
                blocked.toggle_mover(i);
                for (int step = 0; step < 200; ++step)
                    blocked.tick();
                CHECK_MESSAGE(kinetra::distance(blocked.fleet().movers[i].body.position, m.body.position) ==
                                  0,
                              "Recovery moved a blocked yielding mover");
                blocked.toggle_mover(i);
                for (int step = 0; step < 6000; ++step)
                    blocked.tick();
                CHECK_MESSAGE((!blocked.fleet().movers[0].moving() && !blocked.fleet().movers[1].moving() &&
                               blocked.motion().collisions() == 0),
                              "Retreat did not resume after a temporary blockage");
                checked_lifecycle = true;
            }
        }
        CHECK_MESSAGE((saw_retreat && saw_reverse && checked_lifecycle &&
                       trial.traffic().corridor_recoveries() == 0 && !trial.fleet().movers[0].moving() &&
                       !trial.fleet().movers[1].moving() && trial.motion().collisions() == 0 &&
                       trial.motion().contact_ticks() == 0),
                      "Retreat failed to restore both original goals without contact");
    }
}

TEST_CASE("retreat refuges fit long rectangular movers") {
    for (const auto &motion : {i4sim::test::with_plain_reciprocal(), i4sim::test::with_planner_off()}) {
        CAPTURE(motion.path_planning);
        auto rectangular = recovery_fixture();
        rectangular.dimension = {1400, 2200};
        for (auto &zone : rectangular.zones) {
            const auto low = zone.position, high = zone.position + zone.dimension;
            zone.position = {1400 - high.y, low.x};
            zone.dimension = {high.y - low.y, high.x - low.x};
        }
        rectangular.movers = {{"long north", Model::apm4350, {622.5f, 782.5f}},
                              {"long south", Model::apm4350, {622.5f, 1182.5f}}};
        Simulation long_movers(rectangular);
        long_movers.set_workload(false);
        auto long_config = motion;
        long_config.corridor_traffic = true;
        long_movers.configure_motion(long_config);
        REQUIRE_MESSAGE((long_movers.move_to(0, {700, 2050}) && long_movers.move_to(1, {700, 300})),
                        "Long rectangular mover goals rejected");
        long_movers.run();
        bool long_recovery = false;
        for (int t = 0; t < 8000; ++t) {
            long_movers.tick();
            long_recovery = long_recovery || long_movers.traffic().corridor_recoveries() > 0;
        }
        CHECK_MESSAGE((long_recovery && !long_movers.fleet().movers[0].moving() &&
                       !long_movers.fleet().movers[1].moving() && long_movers.motion().collisions() == 0),
                      "Retreat refuge failed to fit long rectangular movers");
    }
}

TEST_CASE("recovery avoids occupied refuges and retries once one is free") {
    auto b = recovery_fixture();
    for (auto point : {Vec2{500, 500}, Vec2{500, 900}, Vec2{1700, 500}, Vec2{1700, 900}})
        b.movers.push_back({"occupied refuge " + std::to_string(b.movers.size()), Model::apm4220,
                            point - Vec2{56.5f, 56.5f}});
    Simulation obstructed(b);
    obstructed.set_workload(false);
    auto config = i4sim::test::with_plain_reciprocal();
    config.corridor_traffic = true;
    obstructed.configure_motion(config);
    REQUIRE_MESSAGE((obstructed.move_to(0, {1900, 700}) && obstructed.move_to(1, {300, 700})),
                    "Obstructed recovery goals rejected");
    obstructed.run();
    for (int t = 0; t < 1500; ++t) {
        obstructed.tick();
        CHECK_MESSAGE(obstructed.traffic().corridor_recoveries() == 0,
                      "Recovery selected an occupied refuge");
    }
    CHECK_MESSAGE(obstructed.move_to(2, {100, 300}), "Refuge blocker could not move away");
    bool recovered = false;
    for (int t = 0; t < 8000; ++t) {
        obstructed.tick();
        recovered = recovered || obstructed.traffic().corridor_recoveries() > 0;
    }
    CHECK_MESSAGE((recovered && !obstructed.fleet().movers[0].moving() &&
                   !obstructed.fleet().movers[1].moving() && obstructed.motion().collisions() == 0),
                  "Freeing a refuge did not permit a safe retry");
}

TEST_CASE("predictive passing completes open-floor encounters in every orientation" *
          doctest::test_suite("long")) {
    for (int orientation = 0; orientation < 8; ++orientation) {
        CAPTURE(orientation);
        Blueprint b;
        b.name = "open-floor passing";
        b.dimension = {4000, 4000};
        b.cell_size = {200, 200};
        b.mover_max_extent = 235;
        const float angle = float(orientation) * 0.78539816339f;
        const auto forward = kinetra::rotated({1, 0}, angle);
        const Vec2 first = Vec2{2000, 2000} - forward * 600, second = Vec2{2000, 2000} + forward * 600;
        b.movers = {{"first", Model::apm4220, first - Vec2{56.5f, 56.5f}},
                    {"second", Model::apm4350, second - Vec2{77.5f, 117.5f}}};
        Simulation trial(b);
        trial.set_workload(false);
        auto config = i4sim::test::with_planner_off();
        config.predictive_passing = true;
        trial.configure_motion(config);
        REQUIRE_MESSAGE((trial.move_to(0, second) && trial.move_to(1, first)), "Passing goals rejected");
        trial.run();
        auto replay = trial;
        bool saw_pair = false, checked_lifecycle = false;
        for (int tick = 0; tick < 5000; ++tick) {
            trial.tick();
            replay.tick();
            for (std::size_t i = 0; i < 2; ++i) {
                const auto &m = trial.fleet().movers[i];
                CHECK_MESSAGE(kinetra::distance(m.body.position, replay.fleet().movers[i].body.position) == 0,
                              "Predictive passing was nondeterministic");
                CHECK_MESSAGE(
                    (kinetra::distance(m.destination, i == 0 ? second : first) == 0 &&
                     kinetra::length(m.body.acceleration) <= acceleration_limit_per_step(config) + 0.00001f),
                    "Passing changed a goal or exceeded acceleration bounds");
                CHECK_MESSAGE(!m.coordination.corridor_retreating,
                              "Open-floor passing invoked corridor retreat");
            }
            if (!trial.passing().pairs())
                continue;
            if (!saw_pair)
                CHECK_MESSAGE((!trial.stalled(0) && !trial.stalled(1) &&
                               kinetra::distance(trial.fleet().movers[0].body.position,
                                                 trial.fleet().movers[1].body.position) > 300),
                              "Passing was detected only after a packed standstill");
            saw_pair = true;
            CHECK_MESSAGE((trial.fleet().movers[0].coordination.passing &&
                           trial.fleet().movers[1].coordination.passing && trial.passing().target(0) &&
                           trial.passing().target(1)),
                          "Pair did not share temporary targets");
            if (checked_lifecycle)
                continue;
            auto cancelled = trial;
            CHECK_MESSAGE((cancelled.move_to(0, second) && cancelled.passing().pairs() == 0 &&
                           !cancelled.passing().target(1) &&
                           kinetra::distance(cancelled.fleet().movers[0].body.position,
                                             trial.fleet().movers[0].body.position) == 0),
                          "Manual command did not cancel passing without teleportation");
            auto disabled = trial;
            disabled.pause();
            auto off = disabled.motion_settings();
            off.predictive_passing = false;
            disabled.configure_motion(off);
            CHECK_MESSAGE((disabled.passing().pairs() == 0 &&
                           kinetra::distance(disabled.fleet().movers[1].body.position,
                                             trial.fleet().movers[1].body.position) == 0),
                          "Disabling predictive passing retained a pair or moved a body");
            auto blocked = trial;
            blocked.toggle_mover(1);
            blocked.tick();
            CHECK_MESSAGE((blocked.passing().pairs() == 0 &&
                           kinetra::distance(blocked.fleet().movers[1].body.position,
                                             trial.fleet().movers[1].body.position) == 0),
                          "Blocked participant retained a stale passing commitment");
            checked_lifecycle = true;
        }
        CHECK_MESSAGE((saw_pair && checked_lifecycle && trial.passing().pairs() == 0 &&
                       !trial.fleet().movers[0].moving() && !trial.fleet().movers[1].moving() &&
                       trial.motion().collisions() == 0),
                      "Predictive passing failed to complete without contact");
    }
}

TEST_CASE("shared passing lanes shift away from a wall") {
    Simulation wall(near_wall_fixture());
    wall.set_workload(false);
    wall.configure_motion(passing_with_planner_off());
    REQUIRE_MESSAGE((wall.move_to(0, {1900, 100}) && wall.move_to(1, {500, 100})),
                    "Near-wall goals rejected");
    wall.run();
    bool shifted = false;
    for (int t = 0; t < 5000; ++t) {
        wall.tick();
        shifted = shifted || wall.passing().pairs() > 0;
    }
    CHECK_MESSAGE((shifted && !wall.fleet().movers[0].moving() && !wall.fleet().movers[1].moving() &&
                   wall.motion().collisions() == 0),
                  "Shared passing lanes did not shift away from a wall");
}

TEST_CASE("passing without free space keeps the original routes") {
    auto b = near_wall_fixture();
    b.dimension.y = 200;
    Simulation narrow(b);
    narrow.set_workload(false);
    narrow.configure_motion(passing_with_planner_off());
    REQUIRE_MESSAGE((narrow.move_to(0, {1900, 100}) && narrow.move_to(1, {500, 100})),
                    "Narrow goals rejected");
    narrow.run();
    for (int t = 0; t < 1000; ++t) {
        narrow.tick();
        CHECK_MESSAGE((narrow.passing().pairs() == 0 && !narrow.fleet().movers[0].route.route().empty() &&
                       !narrow.fleet().movers[1].route.route().empty()),
                      "No-space passing created an unsafe detour or cleared the original path");
    }
}

TEST_CASE("the legacy steering profile never forms passing pairs") {
    Simulation legacy(load_blueprint(i4sim::test::showcase_blueprint("predictive-passing")));
    legacy.set_workload(false);
    legacy.configure_motion(passing_motion(SteeringProfile::original));
    REQUIRE_MESSAGE((legacy.move_to(0, {1900, 800}) && legacy.move_to(1, {500, 800})),
                    "Legacy goals rejected");
    legacy.run();
    for (int t = 0; t < 1000; ++t) {
        legacy.tick();
        CHECK_MESSAGE(legacy.passing().pairs() == 0, "Predictive policy changed the legacy steering profile");
    }
}

TEST_CASE("the event log records a passing plan from formation to completion") {
    auto pair = passing_pair(passing_with_planner_off());
    run_until_pair(pair);
    const auto formed_at = pair.ticks();
    const std::array entries{*pair.passing().target(0), *pair.passing().target(1)};
    for (int tick = 0; tick < 5000; ++tick)
        pair.tick();
    REQUIRE_MESSAGE((!pair.fleet().movers[0].moving() && !pair.fleet().movers[1].moving() &&
                     pair.motion().collisions() == 0),
                    "Passing fixture did not complete without contact");
    const auto events = pair.event_log().events();
    REQUIRE(events.size() == 3);
    CHECK(events[0].kind == EventKind::passing_formed);
    CHECK(events[1].kind == EventKind::passing_crossing);
    CHECK(events[2].kind == EventKind::passing_ended);
    CHECK(events[2].end == PassingEnd::completed);
    CHECK(events[0].tick == formed_at);
    CHECK((events[0].tick < events[1].tick && events[1].tick < events[2].tick));
    for (std::size_t side = 0; side < 2; ++side)
        CHECK(kinetra::distance(events[0].entry[side], entries[side]) == 0);
    for (const auto &event : events) {
        CHECK(event.plan == 1);
        CHECK(event.movers == std::array<std::size_t, 2>{0, 1});
        CHECK((event.kind == EventKind::passing_ended) == event.end.has_value());
    }
}

TEST_CASE("a passing plan never forms with a lane across a parked mover") {
    Simulation run(load_blueprint(i4sim::test::fixture_blueprint("pressure-lane-intrusion")));
    run.set_workload(false);
    run.configure_motion(passing_motion(SteeringProfile::reciprocal));
    run.record_events(true);
    REQUIRE(run.move_to(2, {1100, 636}));
    run.run();
    while (run.fleet().movers[2].moving() && run.ticks() < 2000)
        run.tick();
    REQUIRE(!run.fleet().movers[2].moving());
    REQUIRE((run.move_to(0, {1900, 800}) && run.move_to(1, {500, 800})));
    const auto &parked = run.fleet().movers[2].body;
    for (std::size_t seen = 0; run.ticks() < 5000;) {
        std::vector<Vec2> positions;
        for (const auto &mover : run.fleet().movers)
            positions.push_back(mover.body.position);
        run.tick();
        for (const auto events = run.event_log().events(); seen < events.size(); ++seen) {
            const auto &formed = events[seen];
            if (formed.kind != EventKind::passing_formed)
                continue;
            for (std::size_t side = 0; side < 2; ++side) {
                CAPTURE(side);
                const auto extent = run.fleet().movers[formed.movers[side]].body.half_extents;
                const auto crosses = [&](Vec2 from, Vec2 to) {
                    for (float f = 0; f <= 1; f += 0.01f) {
                        const auto p = from + (to - from) * f;
                        if (std::abs(p.x - parked.position.x) < extent.x + parked.half_extents.x &&
                            std::abs(p.y - parked.position.y) < extent.y + parked.half_extents.y)
                            return true;
                    }
                    return false;
                };
                CHECK(!crosses(positions[formed.movers[side]], formed.entry[side]));
                CHECK(!crosses(formed.entry[side], formed.exit[side]));
            }
        }
    }
    CHECK(run.motion().collisions() == 0);
}

TEST_CASE("the event log records why a passing plan ends") {
    auto pair = passing_pair(passing_with_planner_off());
    run_until_pair(pair);

    auto commanded = pair;
    REQUIRE(commanded.move_to(0, {1900, 1000}));
    REQUIRE(!commanded.event_log().events().empty());
    const auto &goal = commanded.event_log().events().back();
    CHECK(goal.kind == EventKind::passing_ended);
    CHECK(goal.end == PassingEnd::goal_changed);
    CHECK(goal.tick == commanded.ticks());

    auto held = pair;
    held.toggle_mover(1);
    held.tick();
    REQUIRE(!held.event_log().events().empty());
    const auto &hold = held.event_log().events().back();
    CHECK(hold.kind == EventKind::passing_ended);
    CHECK(hold.end == PassingEnd::participant_held);
    CHECK(hold.tick == held.ticks());
}

TEST_CASE("turning predictive passing off ends a plan as disabled") {
    auto pair = passing_pair(passing_with_planner_off());
    CHECK(inspection_value(inspect_mover(pair, 0), "PLAN") == "NONE");
    run_until_pair(pair);
    const auto inspecting = inspect_mover(pair, 0);
    CHECK(inspecting.title == "MOVER 0 / " + pair.fleet().movers[0].definition.id);
    CHECK(inspection_value(inspecting, "PHASE") == "ENTRY");
    CHECK(inspection_value(inspecting, "PARTNER") == pair.fleet().movers[1].definition.id);
    auto settings = pair.motion_settings();
    settings.predictive_passing = false;
    pair.configure_motion(settings);
    CHECK(inspection_value(inspect_mover(pair, 0), "PLAN") == "NONE");
    CHECK(pair.passing().pairs() == 0);
    REQUIRE(!pair.event_log().events().empty());
    const auto &end = pair.event_log().events().back();
    CHECK(end.kind == EventKind::passing_ended);
    CHECK(end.end == PassingEnd::disabled);
    CHECK(end.tick == pair.ticks());
}

namespace {
Simulation pressure_run(std::string_view fixture, const std::vector<Vec2> &goals,
                        const MotionSettings &motion) {
    Simulation simulation(load_blueprint(i4sim::test::fixture_blueprint(fixture)));
    simulation.set_workload(false);
    simulation.configure_motion(motion);
    for (std::size_t mover = 0; mover < goals.size(); ++mover)
        REQUIRE(simulation.move_to(mover, goals[mover]));
    simulation.record_events(true);
    simulation.run();
    return simulation;
}

std::optional<SimulationEvent> first_event(const Simulation &simulation, EventKind kind,
                                           std::size_t from = 0) {
    const auto events = simulation.event_log().events();
    for (std::size_t i = from; i < events.size(); ++i)
        if (events[i].kind == kind)
            return events[i];
    return std::nullopt;
}
}

TEST_CASE("a mover that stops on a remaining passing leg ends the plan as obstructed") {
    auto run = pressure_run("pressure-lane-intrusion", {{1900, 800}, {500, 800}, {1330, 636}},
                            passing_with_planner_off());
    std::uint64_t stopped_at = 0;
    while (!first_event(run, EventKind::passing_ended) && run.ticks() < 5000) {
        run.tick();
        if (!stopped_at && !run.fleet().movers[2].moving())
            stopped_at = run.ticks();
    }
    const auto end = first_event(run, EventKind::passing_ended);
    REQUIRE(end);
    CHECK(end->end == PassingEnd::obstructed);
    REQUIRE(stopped_at > 0);
    CHECK(end->tick == stopped_at + 1);
    CHECK(run.motion().collisions() == 0);
}

TEST_CASE("a mover crossing a passing lane makes the participant wait and the plan still completes") {
    auto run =
        pressure_run("pressure-lane-intrusion", {{1900, 800}, {500, 800}, {1300, 1500}}, plain_passing());
    run_until_pair(run);
    const auto formed = *first_event(run, EventKind::passing_formed);
    bool waited = false;
    while (run.passing().pairs() == 1 && run.ticks() < 5000) {
        run.tick();
        for (std::size_t side = 0; side < 2; ++side)
            if (const auto target = run.passing().target(side))
                waited = waited || (kinetra::distance(*target, formed.entry[side]) > 1 &&
                                    kinetra::distance(*target, formed.exit[side]) > 1);
    }
    CHECK(waited);
    const auto end = first_event(run, EventKind::passing_ended);
    REQUIRE(end);
    CHECK(end->end == PassingEnd::completed);
    CHECK(run.motion().collisions() == 0);
}

TEST_CASE("with path planning off a mover crossing a passing lane one cell on makes the participant wait and "
          "the plan still completes") {
    auto blueprint = load_blueprint(i4sim::test::fixture_blueprint("pressure-lane-intrusion"));
    blueprint.movers[2].position.x -= blueprint.cell_size.x;
    Simulation run(blueprint);
    run.set_workload(false);
    run.configure_motion(passing_with_planner_off());
    REQUIRE((run.move_to(0, {1900, 800}) && run.move_to(1, {500, 800}) && run.move_to(2, {1300, 1500})));
    run.record_events(true);
    run.run();
    run_until_pair(run);
    const auto formed = *first_event(run, EventKind::passing_formed);
    int together = 0, waited = 0;
    while (run.passing().pairs() == 1 && run.ticks() < 5000) {
        run.tick();
        ++together;
        for (std::size_t side = 0; side < 2; ++side)
            if (const auto target = run.passing().target(side))
                waited += kinetra::distance(*target, formed.entry[side]) > 1 &&
                          kinetra::distance(*target, formed.exit[side]) > 1;
    }
    CHECK(together > 0);
    CHECK(waited > 0);
    const auto end = first_event(run, EventKind::passing_ended);
    REQUIRE(end);
    CHECK(end->end == PassingEnd::completed);
    CHECK(run.motion().collisions() == 0);
}

TEST_CASE("a mover driving toward a participant along its lane ends the plan as obstructed") {
    auto blueprint = load_blueprint(i4sim::test::fixture_blueprint("pressure-lane-intrusion"));
    blueprint.movers[2].position = {2273.5, 679};
    Simulation run(blueprint);
    run.set_workload(false);
    auto motion = passing_motion(SteeringProfile::reciprocal);
    motion.path_planning = false;
    run.configure_motion(motion);
    run.record_events(true);
    REQUIRE(run.move_to(2, {300, 735.5}));
    run.run();
    for (int tick = 0; tick < 80; ++tick)
        run.tick();
    REQUIRE((run.move_to(0, {1900, 800}) && run.move_to(1, {500, 800})));
    run_until_pair(run);
    const auto formed = *first_event(run, EventKind::passing_formed);
    REQUIRE(formed.movers == std::array<std::size_t, 2>{0, 1});
    REQUIRE(std::abs(formed.exit[0].y - 735.5f) < 2);
    while (!first_event(run, EventKind::passing_ended) && run.ticks() < 3000)
        run.tick();
    const auto end = first_event(run, EventKind::passing_ended);
    REQUIRE(end);
    CHECK_MESSAGE(end->end == PassingEnd::obstructed, "ended as " << name(*end->end));
    CHECK(end->tick - formed.tick < 240);
    for (int tick = 0; tick < 3000; ++tick)
        run.tick();
    CHECK(run.motion().collisions() == 0);
}

TEST_CASE("a completed passing plan lets its movers pass the next oncoming mover at once") {
    auto run = pressure_run("pressure-three-oncoming", {{3300, 800}, {300, 800}, {700, 800}},
                            passing_with_planner_off());
    while (run.event_log().events().size() < 4 && run.ticks() < 6000)
        run.tick();
    const auto events = run.event_log().events();
    REQUIRE(events.size() >= 4);
    CHECK(events[2].kind == EventKind::passing_ended);
    CHECK(events[2].end == PassingEnd::completed);
    CHECK(events[3].kind == EventKind::passing_formed);
    CHECK(events[3].movers == std::array<std::size_t, 2>{0, 2});
    CHECK(events[3].tick - events[2].tick < 120);
}

TEST_CASE("movers of a cancelled passing plan wait before they form a new one") {
    auto pair = passing_pair(passing_with_planner_off());
    run_until_pair(pair);
    pair.toggle_mover(1);
    for (int tick = 0; tick < 100; ++tick)
        pair.tick();
    pair.toggle_mover(1);
    const auto cancelled = pair.event_log().events().back();
    REQUIRE(cancelled.end == PassingEnd::participant_held);
    const auto seen = pair.event_log().events().size();
    while (!first_event(pair, EventKind::passing_formed, seen) && pair.ticks() < cancelled.tick + 1000)
        pair.tick();
    const auto again = first_event(pair, EventKind::passing_formed, seen);
    REQUIRE(again);
    CHECK(again->tick == cancelled.tick + 120);
}

namespace {
Simulation busy_factory(const MotionSettings &motion = {}) {
    Simulation simulation(load_blueprint(default_blueprint_directory() / "3840x2400.json"));
    simulation.configure_motion(motion);
    simulation.run();
    const auto moving = [&] {
        return std::count_if(simulation.fleet().movers.begin(), simulation.fleet().movers.end(),
                             [](const Mover &m) { return m.moving(); });
    };
    while ((simulation.ticks() < 3000 || moving() < 3) && simulation.ticks() < 20000)
        simulation.tick();
    REQUIRE_MESSAGE(moving() >= 3, "Fewer than three movers are moving");
    return simulation;
}

bool same_route(std::span<const Vec2> a, std::span<const Vec2> b) {
    return std::equal(a.begin(), a.end(), b.begin(), b.end(),
                      [](Vec2 p, Vec2 q) { return kinetra::distance(p, q) == 0; });
}
}

TEST_CASE("a motion change that does not shape routes keeps every route and its progress") {
    const auto planned = busy_factory(), plain = busy_factory(i4sim::test::with_plain_reciprocal());
    using Change = void (*)(MotionSettings &);
    const std::array<std::pair<const char *, Change>, 6> changes{{
        {"speed", [](MotionSettings &m) { m.speed *= 1.25; }},
        {"force", [](MotionSettings &m) { m.acceleration_limit /= 1.25; }},
        {"horizon", [](MotionSettings &m) { m.horizon = 0.08; }},
        {"profile", [](MotionSettings &m) { m.profile = SteeringProfile::original; }},
        {"recovery", [](MotionSettings &m) { m.route_recovery = true; }},
        {"junction traffic", [](MotionSettings &m) { m.junction_traffic = true; }},
    }};
    for (const auto &[label, change] : changes) {
        const std::string name = label;
        CAPTURE(name);
        const auto &reference = name == "profile" ? plain : planned;
        auto changed = reference;
        auto settings = changed.motion_settings();
        change(settings);
        changed.configure_motion(settings);
        for (std::size_t i = 0; i < reference.fleet().movers.size(); ++i) {
            CAPTURE(i);
            const auto &before = reference.fleet().movers[i];
            const auto &after = changed.fleet().movers[i];
            CHECK(same_route(after.route.route(), before.route.route()));
            CHECK(after.lifecycle == before.lifecycle);
            CHECK(kinetra::distance(after.destination, before.destination) == 0);
            CHECK(changed.stalled(i) == reference.stalled(i));
        }
    }
}

TEST_CASE("setting the same motion settings again changes nothing") {
    const auto blueprint = load_blueprint(default_blueprint_directory() / "3840x2400.json");
    Simulation plain(blueprint), reconfigured(blueprint);
    plain.run();
    reconfigured.run();
    for (int tick = 1; tick <= 6000; ++tick) {
        if (tick % 250 == 0)
            reconfigured.configure_motion(reconfigured.motion_settings());
        plain.tick();
        reconfigured.tick();
    }
    for (std::size_t i = 0; i < plain.fleet().movers.size(); ++i) {
        CAPTURE(i);
        CHECK(kinetra::distance(reconfigured.fleet().movers[i].body.position,
                                plain.fleet().movers[i].body.position) == 0);
    }
    CHECK(reconfigured.production().completed() == plain.production().completed());
}

TEST_CASE("turning recovery off replans a mover on a recovery detour") {
    Simulation simulation(load_blueprint(default_blueprint_directory() / "3840x2400.json"), 915839214);
    auto settings = i4sim::test::with_original();
    settings.route_recovery = true;
    simulation.configure_motion(settings);
    simulation.run();
    const auto detouring = [&]() -> std::optional<std::size_t> {
        for (std::size_t i = 0; i < simulation.fleet().movers.size(); ++i)
            if (simulation.fleet().movers[i].detour && simulation.fleet().movers[i].moving())
                return i;
        return std::nullopt;
    };
    while (!detouring() && simulation.running() && simulation.ticks() < long_run_ticks)
        simulation.tick();
    const auto mover = detouring();
    REQUIRE_MESSAGE(mover.has_value(), "No mover took a recovery detour");
    settings.route_recovery = false;
    simulation.configure_motion(settings);
    CHECK_FALSE(simulation.fleet().movers[*mover].detour);
}

TEST_CASE("a planner change replans every moving mover") {
    auto simulation = busy_factory();
    auto settings = simulation.motion_settings();
    settings.path_planning = false;
    simulation.configure_motion(settings);
    for (const auto &m : simulation.fleet().movers)
        if (m.moving()) {
            REQUIRE(m.route.route().size() == 1);
            CHECK(kinetra::distance(m.route.route().front(), m.destination) == 0);
        }
}

TEST_CASE("the event log records each contact once with its tick and participants") {
    auto b = fixture();
    b.producers.clear();
    b.movers.push_back({"overlap", Model::apm4220, b.movers[0].position + Vec2{10, 0}});
    Simulation movers(b);
    movers.set_workload(false);
    movers.record_events(true);
    movers.single_step();
    movers.single_step();
    REQUIRE(movers.event_log().events().size() == 1);
    const auto &pair = movers.event_log().events().front();
    CHECK(pair.kind == EventKind::contact);
    CHECK(pair.tick == 1);
    CHECK(pair.movers == std::array<std::size_t, 2>{0, 1});
    CHECK((!pair.border && !pair.passing && pair.plan == 0));
    CHECK(movers.event_log().events().size() == movers.motion().collisions());

    b = fixture();
    b.producers.clear();
    b.movers[0].position = {1100, 650};
    b.zones.push_back({"wall", {1200, 600}, {200, 200}});
    Simulation wall(b);
    wall.set_workload(false);
    wall.record_events(true);
    wall.single_step();
    REQUIRE(wall.event_log().events().size() == 1);
    const auto &border = wall.event_log().events().front();
    CHECK(border.kind == EventKind::contact);
    CHECK(border.border);
    CHECK(border.movers[0] == 0);
    CHECK(border.movers[1] < wall.floor_plan().borders().size());
}

TEST_CASE("motion aids only observe and name what each profile's steering answers") {
    const auto environment = load_blueprint(i4sim::test::fixture_blueprint("test-environment"));
    for (const auto profile : {SteeringProfile::reciprocal, SteeringProfile::original}) {
        CAPTURE(int(profile));
        Simulation plain(environment, 42), aided(environment, 42);
        for (auto *simulation : {&plain, &aided}) {
            auto motion = simulation->motion_settings();
            motion.profile = profile;
            simulation->configure_motion(motion);
            simulation->run();
        }
        aided.record_aids(kinetra::AidedBodies::all);
        const auto &motion = aided.motion_settings();
        const double horizon = motion.horizon * motion.steps_per_second;
        bool same = true;
        int steered = 0, encounters = 0;
        for (int tick = 0; tick < 4000; ++tick) {
            plain.tick();
            aided.tick();
            CHECK(plain.motion().aids(0) == nullptr);
            for (std::size_t i = 0; i < plain.fleet().movers.size(); ++i) {
                const auto &a = plain.fleet().movers[i], &b = aided.fleet().movers[i];
                same = same && a.body.position == b.body.position && a.body.velocity == b.body.velocity;
                const auto *aids = aided.motion().aids(i);
                if (!aids)
                    continue;
                ++steered;
                CHECK(length(aids->wanted) <= float(speed_per_step(motion)) * 1.001f);
                CHECK(aids->range > 0);
                CHECK(aids->border_range > 0);
                CHECK(std::ranges::find(aids->movers, i) == aids->movers.end());
                if (!aids->encounter)
                    continue;
                ++encounters;
                CHECK(std::ranges::find(aids->movers, aids->encounter->neighbor) != aids->movers.end());
                CHECK(aids->encounter->steps >= 0);
                CHECK(aids->encounter->steps <= horizon + 1);
            }
        }
        CHECK(same);
        CHECK(steered > 0);
        CHECK_MESSAGE(encounters > 0, "no mover met another, so the case proves little");
        aided.record_aids(kinetra::AidedBodies::selected, 1);
        aided.tick();
        for (std::size_t i = 0; i < aided.fleet().movers.size(); ++i)
            if (i != 1)
                CHECK(aided.motion().aids(i) == nullptr);
        aided.record_aids(kinetra::AidedBodies::none);
        aided.tick();
        CHECK(aided.motion().aids(1) == nullptr);
    }
}

TEST_CASE("while paused, the aids and forces follow the movers and the layers chosen now") {
    const auto environment = load_blueprint(i4sim::test::fixture_blueprint("test-environment"));
    const auto same_aids = [](const i4sim::MoverAids &a, const i4sim::MoverAids &b) {
        return a.position == b.position && a.wanted == b.wanted && a.range == b.range &&
               a.border_range == b.border_range && a.movers == b.movers && a.borders == b.borders &&
               a.encounter.has_value() == b.encounter.has_value() &&
               (!a.encounter ||
                (a.encounter->neighbor == b.encounter->neighbor && a.encounter->steps == b.encounter->steps &&
                 a.encounter->mover == b.encounter->mover));
    };
    for (const auto profile : {SteeringProfile::reciprocal, SteeringProfile::original}) {
        CAPTURE(int(profile));
        Simulation paused(environment, 42);
        const auto motion = profile == SteeringProfile::original ? i4sim::test::with_original()
                                                                 : i4sim::test::with_plain_reciprocal();
        paused.configure_motion(motion);
        paused.keep_steering(true);
        paused.run();
        const auto moving = [&] {
            return std::ranges::count_if(paused.fleet().movers,
                                         [](const auto &m) { return m.moving() && !m.operator_held; });
        };
        for (int tick = 0; tick < 4000 && (tick < 400 || moving() < 3); ++tick)
            paused.tick();
        REQUIRE(moving() >= 3);
        paused.pause();
        Simulation recorded = paused;
        recorded.record_aids(kinetra::AidedBodies::all);
        recorded.diagnose_forces(true);
        paused.single_step();
        recorded.single_step();
        REQUIRE(paused.state() == RunState::paused);

        std::vector<std::size_t> steered;
        for (std::size_t i = 0; i < recorded.fleet().movers.size(); ++i)
            if (recorded.motion().aids(i))
                steered.push_back(i);
        REQUIRE(steered.size() >= 2);
        const auto aided_count = [&] {
            std::size_t count = 0;
            for (std::size_t i = 0; i < paused.fleet().movers.size(); ++i)
                count += paused.motion().aids(i) != nullptr;
            return count;
        };
        const auto shows_recorded_aids = [&](std::size_t mover) {
            REQUIRE(paused.motion().aids(mover) != nullptr);
            CHECK(same_aids(*paused.motion().aids(mover), *recorded.motion().aids(mover)));
        };
        const auto choose = [&](kinetra::AidedBodies movers, std::optional<std::size_t> selected) {
            paused.record_aids(movers, selected);
            paused.advance(0.02);
        };

        choose(kinetra::AidedBodies::selected, steered[0]);
        CHECK(aided_count() == 1);
        shows_recorded_aids(steered[0]);
        choose(kinetra::AidedBodies::selected, steered[1]);
        CHECK(aided_count() == 1);
        shows_recorded_aids(steered[1]);
        choose(kinetra::AidedBodies::selected, std::nullopt);
        CHECK(aided_count() == 0);
        choose(kinetra::AidedBodies::all, std::nullopt);
        for (const auto mover : steered)
            shows_recorded_aids(mover);
        CHECK(aided_count() == steered.size());
        choose(kinetra::AidedBodies::selected, steered[0]);
        CHECK(aided_count() == 1);

        paused.diagnose_forces(true);
        paused.advance(0.02);
        for (std::size_t i = 0; i < paused.fleet().movers.size(); ++i) {
            const auto &a = paused.fleet().movers[i].forces, &b = recorded.fleet().movers[i].forces;
            CHECK((a.seek == b.seek && a.predictive == b.predictive && a.collision == b.collision &&
                   a.border == b.border && a.acceleration == b.acceleration));
        }
        CHECK(paused.motion().avoidance_limited() == recorded.motion().avoidance_limited());
        paused.run();
        recorded.run();
        for (int tick = 0; tick < 50; ++tick) {
            paused.tick();
            recorded.tick();
        }
        for (std::size_t i = 0; i < paused.fleet().movers.size(); ++i)
            CHECK(paused.fleet().movers[i].body.position == recorded.fleet().movers[i].body.position);
    }
}

TEST_CASE("steering diagnostics only observe, under every steering profile") {
    auto overlap = fixture();
    overlap.producers.clear();
    overlap.movers.push_back({"overlap", Model::apm4220, overlap.movers[0].position + Vec2{10, 0}});
    const auto environment = load_blueprint(i4sim::test::fixture_blueprint("test-environment"));
    for (const auto profile : {SteeringProfile::reciprocal, SteeringProfile::original}) {
        CAPTURE(int(profile));
        bool seek = false, collision = false, same = true;
        for (const bool scene : {false, true}) {
            Simulation plain(scene ? overlap : environment, 42), diagnosed(scene ? overlap : environment, 42);
            for (auto *simulation : {&plain, &diagnosed}) {
                auto motion = simulation->motion_settings();
                motion.profile = profile;
                simulation->configure_motion(motion);
                if (scene) {
                    simulation->set_workload(false);
                    REQUIRE(simulation->move_to(1, overlap.movers[0].position + Vec2{600, 0}));
                }
                simulation->run();
            }
            CHECK_FALSE(plain.motion().diagnosing_forces());
            diagnosed.diagnose_forces(true);
            CHECK(diagnosed.motion().diagnosing_forces());
            for (int tick = 0; tick < (scene ? 200 : 4000); ++tick) {
                plain.tick();
                diagnosed.tick();
                for (std::size_t i = 0; i < plain.fleet().movers.size(); ++i) {
                    const auto &a = plain.fleet().movers[i], &b = diagnosed.fleet().movers[i];
                    same = same && a.body.position == b.body.position && a.body.velocity == b.body.velocity &&
                           a.forces.collision == b.forces.collision && a.forces.border == b.forces.border &&
                           a.forces.acceleration == b.forces.acceleration;
                    seek = seek || b.forces.seek != Vec2{};
                    collision = collision || b.forces.collision != Vec2{};
                }
            }
            CHECK(plain.production().completed() == diagnosed.production().completed());
            CHECK(plain.motion().collisions() == diagnosed.motion().collisions());
            CHECK(plain.motion().contact_ticks() == diagnosed.motion().contact_ticks());
        }
        CHECK(same);
        CHECK(seek);
        CHECK(collision);
    }
}

TEST_CASE("a tick finds its contacts on the bodies as they moved, before it pushes any apart") {
    auto b = fixture();
    b.producers.clear();
    const float width = 2 * Simulation(b).fleet().movers[0].body.half_extents.x;
    const Vec2 parked = b.movers[0].position;
    b.movers.push_back({"moving", Model::apm4220, parked + Vec2{10, 0}});
    b.movers.push_back({"behind", Model::apm4220, parked + Vec2{15 - width, 0}});
    Simulation s(b);
    s.set_workload(false);
    s.record_events(true);
    REQUIRE(s.move_to(1, parked + Vec2{600, 0}));
    s.single_step();
    std::vector<std::array<std::size_t, 2>> pairs;
    for (const auto &event : s.event_log().events())
        if (event.kind == EventKind::contact && !event.border)
            pairs.push_back(event.movers);
    CHECK(pairs == std::vector<std::array<std::size_t, 2>>{{0, 1}, {0, 2}, {1, 2}});
    CHECK(s.fleet().movers[1].body.position.x - parked.x > width - 1);
}

TEST_CASE("contact episodes group the repeated contacts of one pair") {
    const auto contact = [](std::uint64_t tick, std::size_t a, std::size_t b, bool border = false) {
        SimulationEvent event{.tick = tick, .kind = EventKind::contact, .movers = {a, b}};
        event.border = border;
        return event;
    };
    const std::vector<SimulationEvent> events{
        contact(10, 0, 1),
        contact(300, 0, 1),
        contact(799, 0, 1),
        contact(1299, 0, 1),
        contact(310, 0, 2),
        contact(320, 0, 1, true),
        {.tick = 330, .kind = EventKind::passing_formed, .plan = 1, .movers = {0, 1}}};
    CHECK(i4sim::test::contact_episodes(events) == 4);
    CHECK(i4sim::test::contact_episodes(events, 100) == 6);
    CHECK(i4sim::test::contact_episodes({}) == 0);
}

TEST_CASE("recording events is opt-in and does not change the run") {
    auto quiet = passing_pair(passing_with_planner_off(), false);
    auto recorded = quiet;
    recorded.record_events(true);
    CHECK((!quiet.event_log().recording() && recorded.event_log().recording()));
    for (int tick = 0; tick < 5000; ++tick) {
        quiet.tick();
        recorded.tick();
        for (std::size_t i = 0; i < 2; ++i) {
            const auto &a = quiet.fleet().movers[i].body, &b = recorded.fleet().movers[i].body;
            REQUIRE((kinetra::distance(a.position, b.position) == 0 &&
                     kinetra::distance(a.velocity, b.velocity) == 0));
        }
    }
    CHECK(quiet.event_log().events().empty());
    CHECK(!recorded.event_log().events().empty());
}

TEST_CASE("flow metrics count no waiting or stuck mover on a free trip") {
    auto b = fixture();
    b.producers.clear();
    b.movers[0].position = {300, 700};
    Simulation solo(b);
    solo.set_workload(false);
    REQUIRE(solo.move_to(0, {1900, 750}));
    solo.run();
    FlowMetrics flow;
    for (int tick = 0; tick < 5000 && solo.fleet().movers[0].moving(); ++tick) {
        solo.tick();
        flow.observe(solo);
    }
    REQUIRE(!solo.fleet().movers[0].moving());
    CHECK(flow.waiting_by_displacement() == 0);
    CHECK(flow.stuck_movers() == 0);
    CHECK(flow.stuck_now() == 0);
    CHECK(flow.active_goal_ticks() + 1 == solo.ticks());
}

TEST_CASE("corridor snapshots for the inspector trace") {
    const auto path = test::showcase_blueprint("corridor-passing");
    Simulation simulation(load_blueprint(path), 42);
    const auto scenario = load_scenario(path);
    REQUIRE(scenario);
    apply_scenario(*scenario, simulation);
    simulation.updates_per_second(200);
    simulation.run();
    for (int i = 0; i < 3; ++i) {
        simulation.tick();
        const auto snapshot = inspect_mover(simulation, 0);
        std::cout << "TRACE_RECORD ";
        kinetra_lab::write_inspector_tick(std::cout, simulation.ticks(), "APM4220_west", &snapshot);
    }
}

TEST_CASE("flow metrics count a head-on corridor standstill as waiting and stuck") {
    Simulation standstill(corridor_fixture());
    start_corridor(standstill, false, {1900, 700}, {300, 700}, i4sim::test::with_plain_reciprocal());
    FlowMetrics flow;
    for (int tick = 0; tick < 5000; ++tick) {
        standstill.tick();
        flow.observe(standstill);
    }
    REQUIRE((standstill.fleet().movers[0].moving() && standstill.fleet().movers[1].moving()));
    CHECK(flow.active_goal_ticks() == 10000);
    CHECK(flow.waiting_by_displacement() > 0);
    CHECK(flow.waiting_by_displacement() <= 50);
    CHECK(flow.stuck_movers() == 2);
    CHECK(flow.stuck_now() == 2);
    const auto wait = [&](std::size_t i) { return standstill.waiting(i); };
    CHECK(wait(0).total + wait(1).total == doctest::Approx(flow.waiting_by_displacement()));
    for (int tick = 0; tick < 400 && wait(0).current == 0; ++tick) {
        standstill.tick();
        flow.observe(standstill);
    }
    REQUIRE(wait(0).current > 0);
    const auto previous_total = wait(0).total;
    standstill.toggle_mover(0);
    for (int tick = 0; tick < 40; ++tick)
        standstill.tick();
    CHECK(wait(0).current == 0);
    CHECK(wait(0).total == previous_total);
    CHECK(inspection_value(inspect_mover(standstill, 0), "CURRENT WAIT") ==
          kinetra::inspector_number(0.0) + " S");
    standstill.toggle_mover(0);
    for (int tick = 0; tick < 400 && wait(0).current == 0; ++tick)
        standstill.tick();
    CHECK(wait(0).current == doctest::Approx(0.1));
    CHECK(wait(0).total == doctest::Approx(previous_total + 0.1));
    CHECK(inspection_value(inspect_mover(standstill, 0), "CONTACT") ==
          kinetra::inspector_number(double(standstill.fleet().movers[0].collision_ticks) / 200) + " S");
    standstill = Simulation(corridor_fixture());
    CHECK(inspection_value(inspect_mover(standstill, 0), "TOTAL WAIT") ==
          kinetra::inspector_number(0.0) + " S");
    CHECK(inspection_value(inspect_mover(standstill, 0), "CURRENT WAIT") ==
          kinetra::inspector_number(0.0) + " S");
}

TEST_CASE("flow metrics count a head-on standstill in a lane of two cells as waiting and stuck") {
    auto standstill = i4sim::test::swapping_in_a_two_cell_lane(i4sim::test::with_planner_off());
    FlowMetrics flow;
    for (int tick = 0; tick < 5000; ++tick) {
        standstill.tick();
        flow.observe(standstill);
    }
    REQUIRE((standstill.fleet().movers[0].moving() && standstill.fleet().movers[1].moving()));
    CHECK(flow.active_goal_ticks() == 10000);
    CHECK(flow.waiting_by_displacement() > 0);
    CHECK(flow.waiting_by_displacement() <= 50);
    CHECK(flow.stuck_movers() == 2);
    CHECK(flow.stuck_now() == 2);
    const auto wait = [&](std::size_t i) { return standstill.waiting(i); };
    CHECK(wait(0).total + wait(1).total == doctest::Approx(flow.waiting_by_displacement()));
    for (int tick = 0; tick < 400 && wait(0).current == 0; ++tick) {
        standstill.tick();
        flow.observe(standstill);
    }
    REQUIRE(wait(0).current > 0);
    const auto previous_total = wait(0).total;
    standstill.toggle_mover(0);
    for (int tick = 0; tick < 40; ++tick)
        standstill.tick();
    CHECK(wait(0).current == 0);
    CHECK(wait(0).total == previous_total);
    CHECK(inspection_value(inspect_mover(standstill, 0), "CURRENT WAIT") ==
          kinetra::inspector_number(0.0) + " S");
    standstill.toggle_mover(0);
    for (int tick = 0; tick < 400 && wait(0).current == 0; ++tick)
        standstill.tick();
    CHECK(wait(0).current == doctest::Approx(0.1));
    CHECK(wait(0).total == doctest::Approx(previous_total + 0.1));
    CHECK(inspection_value(inspect_mover(standstill, 0), "CONTACT") ==
          kinetra::inspector_number(double(standstill.fleet().movers[0].collision_ticks) / 200) + " S");
    standstill = Simulation(corridor_fixture());
    CHECK(inspection_value(inspect_mover(standstill, 0), "TOTAL WAIT") ==
          kinetra::inspector_number(0.0) + " S");
    CHECK(inspection_value(inspect_mover(standstill, 0), "CURRENT WAIT") ==
          kinetra::inspector_number(0.0) + " S");
}

TEST_CASE("flow metrics ignore a held mover") {
    auto b = fixture();
    b.producers.clear();
    Simulation held(b);
    held.set_workload(false);
    REQUIRE(held.move_to(0, {1900, 750}));
    held.toggle_mover(0);
    held.run();
    FlowMetrics flow({.stuck_seconds = 0.5});
    for (int tick = 0; tick < 1000; ++tick) {
        held.tick();
        flow.observe(held);
    }
    CHECK(flow.waiting_by_displacement() == 0);
    CHECK(flow.active_goal_ticks() == 0);
    CHECK(flow.stuck_movers() == 0);
}

TEST_CASE("flow metrics reject invalid limits and a second simulation") {
    CHECK_THROWS_AS(FlowMetrics({.waiting_window = 0}), std::invalid_argument);
    CHECK_THROWS_AS(FlowMetrics({.waiting_distance = -1}), std::invalid_argument);
    CHECK_THROWS_AS(FlowMetrics({.arrival_distance = -1}), std::invalid_argument);
    CHECK_THROWS_AS(FlowMetrics({.progress_distance = std::nanf("")}), std::invalid_argument);
    CHECK_THROWS_AS(FlowMetrics({.stuck_seconds = 0}), std::invalid_argument);
    FlowMetrics flow;
    flow.observe(Simulation(fixture()));
    CHECK_THROWS_AS(flow.observe(Simulation(corridor_fixture())), std::invalid_argument);
}

TEST_CASE("parking traffic keeps the test environment's workload contact-free and its interlock consistent" *
          doctest::test_suite("long")) {
    const auto blueprint = load_blueprint(i4sim::test::fixture_blueprint("test-environment"));
    Simulation simulation(blueprint, 42), replay(blueprint, 42);
    for (auto *trial : {&simulation, &replay}) {
        auto config = trial->motion_settings();
        config.profile = SteeringProfile::reciprocal;
        config.parking_traffic = true;
        trial->configure_motion(config);
        trial->run();
    }
    bool saw_wait = false, checked_release = false, checked_manual = false;
    bool saw_return = false;
    std::vector<bool> waiting(blueprint.movers.size());
    std::uint64_t completed_at_checkpoint = 0;
    for (int tick = 1; tick <= long_run_ticks; ++tick) {
        simulation.tick();
        replay.tick();
        if (tick == production_checkpoint_ticks) {
            completed_at_checkpoint = simulation.production().completed();
            CHECK(completed_at_checkpoint >= 14);
        }
        for (std::size_t i = 0; i < simulation.fleet().movers.size(); ++i) {
            const auto &m = simulation.fleet().movers[i];
            const auto &copy = replay.fleet().movers[i];
            CHECK_MESSAGE((kinetra::distance(m.body.position, copy.body.position) == 0 &&
                           m.goal_source == copy.goal_source),
                          "Parking traffic replay was nondeterministic");
            CHECK_MESSAGE(kinetra::distance(m.parking, blueprint.movers[i].position + m.body.half_extents) ==
                              0,
                          "Parking traffic changed an owned reservation");
            CHECK_MESSAGE(kinetra::length(m.body.acceleration) <=
                              acceleration_limit_per_step(simulation.motion_settings()) + 0.00001f,
                          "Parking traffic bypassed bounded movement");
            if (waiting[i] && m.goal_source != GoalKind::parking_staging &&
                kinetra::distance(m.destination, m.parking) < 0.05f)
                saw_return = true;
            waiting[i] = m.goal_source == GoalKind::parking_staging;
            if (m.goal_source != GoalKind::parking_staging)
                continue;
            saw_wait = true;
            if (!checked_release) {
                auto disabled = simulation;
                disabled.pause();
                auto config = disabled.motion_settings();
                config.parking_traffic = false;
                disabled.configure_motion(config);
                CHECK_MESSAGE(
                    (disabled.fleet().parking_waiting() == 0 &&
                     kinetra::distance(disabled.fleet().movers[i].destination, m.parking) == 0 &&
                     kinetra::distance(disabled.fleet().movers[i].body.position, m.body.position) == 0),
                    "Disabling parking traffic lost the original goal or teleported a mover");
                auto blocked = simulation;
                blocked.set_workload(false);
                blocked.pause();
                for (std::size_t j = 0; j < blocked.fleet().movers.size(); ++j)
                    if (j != i && !blocked.fleet().movers[j].operator_held)
                        blocked.toggle_mover(j);
                blocked.single_step();
                CHECK_MESSAGE(blocked.fleet().movers[i].goal_source != GoalKind::parking_staging,
                              "A blocked departure retained a stale parking interlock");
                checked_release = true;
            }
            if (!checked_manual && !m.product) {
                auto manual = simulation;
                CHECK_MESSAGE((manual.move_to(i, m.destination) &&
                               manual.fleet().movers[i].goal_source == GoalKind::manual &&
                               manual.fleet().movers[i].goal_source != GoalKind::parking_staging),
                              "Manual command did not replace an automatic parking wait");
                checked_manual = true;
            }
        }
        CHECK_MESSAGE(simulation.fleet().parking_waiting() ==
                          std::count(waiting.begin(), waiting.end(), true),
                      "Parking wait statistics did not match simulation state");
    }
    CHECK(simulation.ticks() == long_run_ticks);
    CHECK(replay.ticks() == long_run_ticks);
    CHECK_MESSAGE((saw_wait && saw_return && checked_release && checked_manual),
                  "Parking traffic lifecycle was not exercised");
    CHECK_MESSAGE((simulation.production().completed() > completed_at_checkpoint &&
                   simulation.motion().collisions() == 0 && simulation.motion().contact_ticks() == 0),
                  "Parking traffic failed the test-environment throughput/contact regression");
}

TEST_CASE("a mover passes a waypoint within reach when the leg beyond it is clear, never its last") {
    Simulation s(load_blueprint(i4sim::test::showcase_blueprint("h-crossing")));
    s.configure_motion(i4sim::test::with_reservations_off());
    s.set_workload(false);
    REQUIRE(s.move_to(3, {1323.75f, 480}));
    s.run();
    for (int tick = 0; tick < 1000 && s.fleet().movers[3].moving(); ++tick)
        s.tick();
    REQUIRE(s.fleet().movers[3].lifecycle == MoverLifecycle::idle);
    s.pause();
    const Vec2 goal{1323.75f, 843.75f};
    REQUIRE(s.move_to(0, goal));
    const auto &mover = s.fleet().movers[0];
    const std::vector<Vec2> planned(mover.route.route().begin(), mover.route.route().end());
    REQUIRE(planned.size() > 2);
    s.run();
    std::size_t passed = 0;
    for (int tick = 0; tick < 20000 && mover.moving(); ++tick) {
        CAPTURE(tick);
        const Vec2 position = mover.body.position;
        const std::vector<Vec2> before(mover.route.route().begin(), mover.route.route().end());
        s.tick();
        if (!mover.moving())
            break;
        REQUIRE(!mover.route.route().empty());
        REQUIRE(mover.route.route().size() <= before.size());
        const std::size_t dropped = before.size() - mover.route.route().size();
        REQUIRE(std::equal(mover.route.route().begin(), mover.route.route().end(),
                           before.begin() + std::ptrdiff_t(dropped)));
        for (std::size_t k = 0; k < dropped; ++k) {
            CHECK(kinetra::distance(position, before[k]) < detail::waypoint_reach_mm);
            CHECK(s.floor_plan().grid().clear(position, before[k + 1], mover.body.half_extents));
        }
        passed += dropped;
    }
    CHECK(mover.lifecycle == MoverLifecycle::idle);
    CHECK(mover.route.route().empty());
    CHECK(kinetra::distance(mover.body.position, goal) == 0);
    CHECK(passed == planned.size() - 1);
}

TEST_CASE("without path planning a mover steers straight at its goal and still needs a route") {
    Simulation s(load_blueprint(i4sim::test::showcase_blueprint("h-crossing")));
    s.set_workload(false);
    REQUIRE(s.move_to(3, {1323.75f, 480}));
    s.run();
    for (int tick = 0; tick < 1000 && s.fleet().movers[3].moving(); ++tick)
        s.tick();
    REQUIRE(s.fleet().movers[3].lifecycle == MoverLifecycle::idle);
    s.pause();
    const Vec2 goal{1323.75f, 843.75f};
    REQUIRE(s.move_to(0, goal));
    CHECK_MESSAGE(s.fleet().movers[0].route.route().size() > 1,
                  "With path planning the route leads round the walls");
    auto motion = s.motion_settings();
    motion.path_planning = false;
    s.configure_motion(motion);
    REQUIRE(s.fleet().movers[0].route.route().size() == 1);
    CHECK(s.fleet().movers[0].route.route().front() == goal);
    CHECK_FALSE(s.move_to(1, {720, 120}));
    CHECK(s.fleet().movers[1].lifecycle == MoverLifecycle::idle);
    s.run();
    for (int tick = 0; tick < 3000 && s.fleet().movers[0].moving(); ++tick)
        s.tick();
    CHECK_MESSAGE(s.fleet().movers[0].lifecycle == MoverLifecycle::idle, "The mover stuck on the way");
    CHECK(s.fleet().movers[0].body.position == goal);
    CHECK(s.motion().collisions() == 0);
}

TEST_CASE("manual goals and single steps work under every profile and invalid motion settings are rejected") {
    Simulation probe(fixture());
    probe.set_workload(false);
    const auto start = probe.fleet().movers[0].body.position;
    REQUIRE_MESSAGE(probe.move_to(0, {1300, 800}), "Manual goal rejected");
    CHECK_MESSAGE(probe.fleet().movers[0].goal_source == GoalKind::manual, "Manual mover not reserved");
    probe.add_product(ProductKind::trimmer);
    probe.single_step();
    CHECK_MESSAGE(!probe.fleet().movers[0].product, "Manual mover allocated by factory");
    CHECK_MESSAGE((probe.state() == RunState::paused && probe.ticks() == 1),
                  "Single step did not retain pause");
    CHECK_MESSAGE(kinetra::distance(start, probe.fleet().movers[0].body.position) > 0,
                  "Single step did not move");
    for (auto profile : {SteeringProfile::reciprocal, SteeringProfile::original}) {
        auto config = probe.motion_settings();
        config.profile = profile;
        config.heatmap = false;
        probe.configure_motion(config);
        probe.single_step();
        CHECK_MESSAGE(kinetra::finite(probe.fleet().movers[0].body.position), "Nonfinite profile motion");
    }
    auto config = probe.motion_settings();
    config.profile = SteeringProfile(99);
    bool invalid_profile = false;
    try {
        probe.configure_motion(config);
    } catch (const std::invalid_argument &) {
        invalid_profile = true;
    }
    CHECK_MESSAGE(invalid_profile, "Unknown steering profile accepted");
    config.profile = SteeringProfile::reciprocal;
    config.horizon = 5.125;
    bool rejected = false;
    try {
        probe.configure_motion(config);
    } catch (const std::invalid_argument &) {
        rejected = true;
    }
    CHECK_MESSAGE(rejected, "Unbounded horizon accepted");
}

TEST_CASE("movers return to their reservations beside walls and in corners and between neighbors") {
    for (auto profile : {SteeringProfile::reciprocal, SteeringProfile::original})
        for (int scenario = 0; scenario < 3; ++scenario) {
            CAPTURE(profile);
            CAPTURE(scenario);
            auto b = fixture();
            b.producers.clear();
            const Vec2 size = mover_spec(Model::apm4220).dimension;
            const Vec2 home = scenario == 0   ? Vec2{0, 500}
                              : scenario == 1 ? Vec2{.25f, .25f}
                                              : Vec2{800, 500};
            b.movers = {{"returning", Model::apm4220, home}};
            if (scenario == 2) {
                b.movers.push_back({"left", Model::apm4220, home - Vec2{size.x + 8, 0}});
                b.movers.push_back({"right", Model::apm4220, home + Vec2{size.x + 8, 0}});
            }
            Simulation parking(b);
            parking.set_workload(false);
            const auto config = profile == SteeringProfile::original ? i4sim::test::with_original()
                                                                     : i4sim::test::with_plain_reciprocal();
            parking.configure_motion(config);
            const auto reserved = parking.fleet().movers[0].parking;
            CHECK_MESSAGE((parking.move_to(0, {size.x / 2 - 1, 700}) &&
                           parking.fleet().movers[0].destination == Vec2{size.x / 2, 700}),
                          "Manual goal kept a footprint outside the world");
            for (const auto goal : {Vec2{800, 950} + size / 2, reserved}) {
                REQUIRE_MESSAGE(parking.move_to(0, goal), "Parking approach rejected");
                parking.run();
                for (int tick = 0; tick < 8000 && parking.fleet().movers[0].moving(); ++tick) {
                    parking.tick();
                    const auto &m = parking.fleet().movers[0];
                    CHECK_MESSAGE(
                        (kinetra::finite(m.forces.border) &&
                         kinetra::length(m.body.acceleration) <= acceleration_limit_per_step(config) + 1e-5f),
                        "Parking produced an invalid acceleration");
                }
                const auto &m = parking.fleet().movers[0];
                INFO("pos=" << m.body.position.x << ',' << m.body.position.y << " goal=" << goal.x << ','
                            << goal.y << " route=" << m.route.route().size()
                            << " velocity=" << m.body.velocity.x << ',' << m.body.velocity.y);
                CHECK_MESSAGE(!parking.fleet().movers[0].moving(), "Parking approach failed to settle");
                CHECK_MESSAGE(parking.motion().collisions() == 0,
                              "Parking approach contacted a wall or neighbor");
            }
            CHECK_MESSAGE((kinetra::distance(parking.fleet().movers[0].body.position, reserved) == 0 &&
                           kinetra::length(parking.fleet().movers[0].body.velocity) == 0),
                          "Mover failed to park at its reservation");
            for (int tick = 0; tick < 200; ++tick)
                parking.tick();
            CHECK_MESSAGE(kinetra::distance(parking.fleet().movers[0].body.position, reserved) == 0,
                          "Parked mover drifted after arrival");
        }
}

TEST_CASE("under the guarantee a mover rests 2 mm off the wall of its reservation, and at one between "
          "neighbors") {
    std::size_t beside_a_wall = 0;
    for (const auto &[home, off] : {std::pair{Vec2{0, 500}, Vec2{2.02f, 0}},
                                    {Vec2{.25f, .25f}, Vec2{1.77f, 1.77f}},
                                    {Vec2{800, 500}, Vec2{0, 0}}}) {
        CAPTURE(home.x);
        auto b = fixture();
        b.producers.clear();
        const Vec2 size = mover_spec(Model::apm4220).dimension;
        b.movers = {{"returning", Model::apm4220, home}};
        if (home.x > 1) {
            b.movers.push_back({"left", Model::apm4220, home - Vec2{size.x + 8, 0}});
            b.movers.push_back({"right", Model::apm4220, home + Vec2{size.x + 8, 0}});
        }
        Simulation parking(b);
        parking.set_workload(false);
        parking.configure_motion(i4sim::test::new_default());
        const auto &mover = parking.fleet().movers[0];
        const auto reserved = mover.parking;
        for (const auto goal : {Vec2{800, 950} + size / 2, reserved}) {
            REQUIRE(parking.move_to(0, goal));
            parking.run();
            for (int tick = 0; tick < 8000 && mover.moving(); ++tick)
                parking.tick();
            CHECK_FALSE(mover.moving());
        }
        const Vec2 rests = mover.body.position - reserved;
        CAPTURE(rests.x);
        CAPTURE(rests.y);
        CHECK(kinetra::distance(rests, off) < 0.05f);
        beside_a_wall += off.x > 0;
        for (int tick = 0; tick < 200; ++tick)
            parking.tick();
        CHECK(mover.body.position - reserved == rests);
        CHECK(parking.motion().collisions() == 0);
        CHECK(parking.motion().border_contact_ticks() == 0);
    }
    CHECK(beside_a_wall == 2);
}

TEST_CASE("allocation skips a mover trapped behind blocked neighbors") {
    auto b = fixture();
    b.producers = {{"Kuka", Model::kuka, {2300, 100}, {300, 250}}};
    b.movers = {{"trapped", Model::apm4220, {5, 5}},
                {"front", Model::apm4220, {5, 123}},
                {"side", Model::apm4220, {123, 5}},
                {"available", Model::apm4220, {800, 500}}};
    Simulation departure(b);
    departure.set_workload(false);
    departure.toggle_mover(1);
    departure.toggle_mover(2);
    departure.add_product(ProductKind::trimmer);
    departure.single_step();
    CHECK_MESSAGE((!departure.fleet().movers[0].product && departure.fleet().movers[3].product.has_value()),
                  "Factory assigned a mover trapped behind parked neighbors");
}

TEST_CASE("allocation takes the nearest mover that can depart, not the first one that can") {
    auto b = fixture();
    b.producers = {{"Kuka", Model::kuka, {2300, 100}, {300, 250}}};
    b.movers = {{"far", Model::apm4220, {2000, 1400}},
                {"trapped", Model::apm4220, {5, 5}},
                {"front", Model::apm4220, {5, 123}},
                {"side", Model::apm4220, {123, 5}},
                {"near", Model::apm4220, {1000, 900}}};
    Simulation allocation(b);
    allocation.set_workload(false);
    allocation.toggle_mover(2);
    allocation.toggle_mover(3);
    allocation.add_product(ProductKind::trimmer);
    allocation.single_step();
    const auto &movers = allocation.fleet().movers;
    CHECK_MESSAGE((!movers[0].product && !movers[1].product && movers[4].product.has_value()),
                  "Factory assigned a mover other than the nearest that can depart");
    CHECK(movers[4].lifecycle == MoverLifecycle::moving);
}

namespace {
Simulation start_sealed_departure(bool departure_check) {
    auto b = fixture();
    b.producers = {{"Kuka", Model::kuka, {2300, 100}, {300, 250}}};
    b.movers = {{"waiting", Model::apm4220, {5, 5}},
                {"first", Model::apm4220, {800, 500}},
                {"front", Model::apm4220, {1200, 900}},
                {"side", Model::apm4220, {1500, 900}}};
    Simulation simulation(b);
    simulation.set_workload(false);
    auto settings = simulation.motion_settings();
    settings.departure_check = departure_check;
    simulation.configure_motion(settings);
    simulation.run();
    simulation.toggle_mover(0);
    simulation.add_product(ProductKind::trimmer);
    simulation.tick();
    simulation.toggle_mover(0);
    simulation.add_product(ProductKind::trimmer);
    simulation.tick();
    REQUIRE(simulation.fleet().movers[0].product == 2u);
    const auto corner = simulation.fleet().movers[0].body.position;
    const auto size = simulation.fleet().movers[0].body.half_extents * 2 + Vec2{6, 6};
    REQUIRE(simulation.move_to(2, {corner.x, corner.y + size.y}));
    REQUIRE(simulation.move_to(3, {corner.x + size.x, corner.y}));
    const auto &queue = simulation.production().producers()[0].queue;
    for (int tick = 0; tick < 6000 && queue.front() != 2u; ++tick)
        simulation.tick();
    REQUIRE(queue.front() == 2u);
    REQUIRE_FALSE(simulation.fleet().movers[2].moving());
    REQUIRE_FALSE(simulation.fleet().movers[3].moving());
    return simulation;
}
}

TEST_CASE("departure check lets a mover leave a processing place at once for its next producer") {
    Simulation simulation(fixture());
    simulation.set_workload(false);
    auto settings = simulation.motion_settings();
    settings.departure_check = true;
    simulation.configure_motion(settings);
    simulation.run();
    simulation.add_product(ProductKind::trimmer);
    const auto &kuka = simulation.production().producers()[0];
    for (int tick = 0; tick < 10000 && !kuka.product; ++tick)
        simulation.tick();
    REQUIRE(kuka.product);
    for (int tick = 0; tick < 10000 && kuka.product; ++tick)
        simulation.tick();
    REQUIRE_FALSE(kuka.product);
    const auto &mover = simulation.fleet().movers[0];
    CHECK(mover.moving());
    CHECK(kinetra::distance(mover.destination, mover.body.position) > 100);
}

TEST_CASE("without departure check a sealed queued mover leaves at once") {
    auto simulation = start_sealed_departure(false);
    CHECK(simulation.fleet().movers[0].moving());
}

TEST_CASE("departure check keeps a sealed queued mover waiting until a checked route opens") {
    auto simulation = start_sealed_departure(true);
    const auto &waiting = simulation.fleet().movers[0];
    const auto parked = waiting.body.position;
    for (int tick = 0; tick < 200; ++tick) {
        simulation.tick();
        REQUIRE_FALSE(waiting.moving());
    }
    CHECK(waiting.body.position == parked);
    CHECK(waiting.product == 2u);
    CHECK_FALSE(simulation.production().producers()[0].product);
    REQUIRE(simulation.move_to(2, {1300, 1000}));
    std::uint64_t opened = simulation.ticks();
    for (int tick = 0; tick < 1000 && !waiting.moving(); ++tick)
        simulation.tick();
    CHECK(waiting.moving());
    CHECK(simulation.ticks() - opened < departure_wait_steps / 2);
    for (int tick = 0; tick < 3000 && waiting.moving(); ++tick)
        simulation.tick();
    CHECK(simulation.production().producers()[0].product == 2u);
    CHECK(simulation.motion().collisions() == 0);
}

TEST_CASE("departure check lets a mover sealed in for good depart after the wait limit") {
    auto simulation = start_sealed_departure(true);
    const auto head = simulation.ticks();
    while (!simulation.fleet().movers[0].moving() && simulation.ticks() < head + 2 * departure_wait_steps) {
        CHECK(simulation.fleet().timers.departures == 0);
        simulation.tick();
    }
    CHECK(simulation.ticks() - head == departure_wait_steps);
    CHECK(simulation.fleet().timers.departures == 1);
    CHECK(simulation.fleet().movers[0].moving());
}

TEST_CASE("a snapshot of a mover waiting on the departure check departs at the same tick") {
    auto simulation = start_sealed_departure(true);
    const auto head = simulation.ticks();
    for (std::uint64_t tick = 0; tick < departure_wait_steps / 2; ++tick)
        simulation.tick();
    REQUIRE_FALSE(simulation.fleet().movers[0].moving());
    std::stringstream stored;
    i4sim::store_snapshot(stored, simulation);
    auto again = i4sim::restored_snapshot(stored);
    while (!again.fleet().movers[0].moving() && again.ticks() < head + 2 * departure_wait_steps)
        again.tick();
    CHECK(again.ticks() - head == departure_wait_steps);
}

TEST_CASE("departure check also holds back a product rescheduled after a blocked producer") {
    auto simulation = start_sealed_departure(true);
    const auto &queue = simulation.production().producers()[0].queue;
    simulation.toggle_producer(0);
    for (int tick = 0; tick < 50; ++tick)
        simulation.tick();
    REQUIRE(queue.empty());
    REQUIRE_FALSE(simulation.fleet().movers[0].moving());
    simulation.toggle_producer(0);
    for (int tick = 0; tick < 200; ++tick) {
        simulation.tick();
        REQUIRE_FALSE(simulation.fleet().movers[0].moving());
    }
    REQUIRE_FALSE(queue.empty());
    CHECK(queue.front() == 2u);
    CHECK(simulation.fleet().movers[0].product == 2u);
}

TEST_CASE("a hold during a departure wait starts the wait again") {
    auto simulation = start_sealed_departure(true);
    for (int tick = 0; tick < 100; ++tick)
        simulation.tick();
    simulation.toggle_mover(0);
    for (std::uint64_t tick = 0; tick < departure_wait_steps; ++tick)
        simulation.tick();
    simulation.toggle_mover(0);
    const auto released = simulation.ticks();
    while (!simulation.fleet().movers[0].moving() && simulation.ticks() < released + 2 * departure_wait_steps)
        simulation.tick();
    CHECK(simulation.ticks() - released >= departure_wait_steps);
}

TEST_CASE("turning departure check off releases a waiting mover") {
    auto simulation = start_sealed_departure(true);
    for (int tick = 0; tick < 100; ++tick)
        simulation.tick();
    REQUIRE_FALSE(simulation.fleet().movers[0].moving());
    auto settings = simulation.motion_settings();
    settings.departure_check = false;
    simulation.configure_motion(settings);
    simulation.tick();
    CHECK(simulation.fleet().movers[0].moving());
}

namespace {
struct FactoryBench {
    detail::FloorPlan floor;
    detail::Traffic traffic;
    detail::PredictivePassing passing;
    detail::EventLog log;
    detail::Fleet fleet;
    detail::Production production;
    detail::PerTickSettings motion;
    detail::MotionPipeline pipeline;
    detail::Shuttle shuttle;
    detail::StallDetector stalls;
    detail::MakeWay make_way;
    std::uint64_t ticks{};

    explicit FactoryBench(const Simulation &scene)
        : floor(scene.floor_plan()), traffic(scene.traffic()), passing(scene.passing()),
          log(scene.event_log()), fleet(scene.fleet()), production(scene.production()),
          motion(per_tick_settings(scene.motion_settings(), scene.blueprint().length_scale)),
          shuttle(scene.shuttle()), stalls(scene.stalls()) {
        REQUIRE(scene.ticks() == 0);
        REQUIRE_FALSE(motion.settings.planning.wait_for_graph);
        REQUIRE_FALSE(motion.settings.planning.demand_parking);
    }
    void tick() {
        ++ticks;
        if ((ticks - 1) % motion.generation == 0)
            production.generate(fleet.movers.size(), ticks);
        if ((ticks - 1) % motion.heatmap_period == 0)
            floor.update_heatmap(fleet.movers, motion.settings.heatmap, detail::route_ties(motion.settings));
        detail::Goals goals{floor, fleet, traffic, passing, log, motion, ticks};
        goals.coordinate_parking();
        detail::MotionTick tick{goals, production};
        pipeline.run(tick);
        production.update(goals);
        stalls.observe(fleet, motion, ticks, log);
        make_way.update(goals, production.products(), shuttle, stalls);
    }
    void run_without_safety_stop() { steps().disable(detail::mover_step::safety_stop); }
    const detail::SafetyStop &safety_stop() { return steps().system<detail::mover_step::safety_stop>(); }
    std::uint64_t collisions() const { return contacts().collisions(); }
    std::uint64_t contact_ticks() const { return contacts().contact_ticks(); }

  private:
    detail::MoverPipeline &steps() { return pipeline.system<detail::motion_system::movers>().steps(); }
    const detail::ContactResolver &contacts() const {
        return pipeline.system<detail::motion_system::contacts>();
    }
};
}

TEST_CASE("a factory bench with every step on gives the run of its simulation" *
          doctest::test_suite("long")) {
    const auto alike = [](const char *floor, std::uint32_t seed, int ticks, const MotionSettings &settings) {
        CAPTURE(floor);
        Simulation simulation(load_blueprint(default_blueprint_directory() / floor), seed);
        simulation.configure_motion(settings);
        simulation.record_events(true);
        FactoryBench bench(simulation);
        simulation.run();
        for (int tick = 0; tick < ticks; ++tick) {
            simulation.tick();
            bench.tick();
            for (std::size_t i = 0; i < bench.fleet.movers.size(); ++i) {
                const auto &a = simulation.fleet().movers[i], &b = bench.fleet.movers[i];
                REQUIRE((a.body.position == b.body.position && a.body.velocity == b.body.velocity &&
                         a.product == b.product && a.goal_source == b.goal_source));
            }
        }
        CHECK(simulation.production().completed() == bench.production.completed());
        CHECK(simulation.motion().safety_cuts() == bench.safety_stop().cuts());
        CHECK(i4sim::test::event_log_fingerprint(simulation.event_log().events()).value() ==
              i4sim::test::event_log_fingerprint(bench.log.events()).value());
    };
    MotionSettings settings;
    for (const bool check : {false, true}) {
        settings.departure_check = check;
        alike("1680x960+.json", 42, 9000, settings);
    }
    settings = {};
    settings.profile = SteeringProfile::reciprocal;
    settings.make_way = settings.right_of_way = true;
    alike("4320x2400.json", 159, 12000, settings);
}

TEST_CASE("a queued departure goes around its parked neighbors with or without departure check") {
    struct Departure {
        std::size_t mover;
        std::optional<std::uint64_t> product;
        Vec2 goal;
        bool arrived{};
    };
    const auto parked = [](const Mover &m) {
        return !m.moving() && kinetra::distance(m.body.position, m.parking) < 1;
    };
    for (const bool safety_stop : {false, true})
        for (const bool check : {false, true}) {
            CAPTURE(safety_stop);
            CAPTURE(check);
            Simulation scene(load_blueprint(default_blueprint_directory() / "1680x960+.json"), 42);
            auto settings = scene.motion_settings();
            settings.departure_check = check;
            scene.configure_motion(settings);
            FactoryBench factory(scene);
            if (!safety_stop)
                factory.run_without_safety_stop();
            const auto &movers = factory.fleet.movers;
            std::vector<std::optional<std::uint64_t>> queued(movers.size());
            std::vector<Departure> departures;
            for (int tick = 0; tick < 9000; ++tick) {
                factory.tick();
                for (std::size_t i = 0; i < movers.size(); ++i) {
                    const auto &m = movers[i];
                    const bool blocked = std::ranges::any_of(movers, [&](const Mover &other) {
                        return &other != &m && parked(other) &&
                               kinetra::swept_box_overlaps(m.body.position, m.destination,
                                                           m.body.half_extents, other.body);
                    });
                    if (m.moving() && m.product && queued[i] == m.product && blocked)
                        departures.push_back({i, m.product, m.destination});
                    queued[i] = parked(m) ? m.product : std::nullopt;
                }
                for (auto &way : departures) {
                    const auto &m = movers[way.mover];
                    way.arrived = way.arrived || (!m.moving() && m.product == way.product &&
                                                  kinetra::distance(m.body.position, way.goal) < 1);
                }
            }
            REQUIRE_MESSAGE(!departures.empty(),
                            "no parked neighbor stands in the way of a queued departure");
            for (const auto &way : departures)
                CHECK_MESSAGE(way.arrived, "mover " << way.mover << " did not arrive");
            CHECK(factory.collisions() == 0);
            CHECK(factory.contact_ticks() == 0);
        }
}

TEST_CASE("SAFETY STOP keeps default motion on 4320x2400 from touching" * doctest::test_suite("long")) {
    std::uint64_t unguarded = 0;
    for (const bool safety_stop : {false, true}) {
        CAPTURE(safety_stop);
        Simulation scene(load_blueprint(default_blueprint_directory() / "4320x2400.json"), 50);
        scene.configure_motion(i4sim::test::with_plain_reciprocal());
        CHECK_MESSAGE(safety_stop_on(scene.motion_settings()), "SAFETY STOP is on by default");
        scene.record_events(true);
        FactoryBench factory(scene);
        if (!safety_stop)
            factory.run_without_safety_stop();
        for (int tick = 0; tick < 20000; ++tick)
            factory.tick();
        const auto &stop = factory.safety_stop();
        const auto events = factory.log.events();
        const auto stops = std::count_if(events.begin(), events.end(), [](const SimulationEvent &event) {
            return event.kind == EventKind::safety_stop;
        });
        CHECK(std::uint64_t(stops) == stop.stops());
        CHECK(stop.stop_ticks() >= stop.stops());
        CHECK(stop.cuts() - stop.negligible_cuts() == stop.stop_ticks());
        if (!safety_stop) {
            unguarded = factory.collisions();
            CHECK(stops == 0);
            CHECK(stop.cuts() == 0);
            continue;
        }
        CHECK(stop.negligible_cuts() > 0);
        CHECK(factory.collisions() == 0);
        CHECK(factory.contact_ticks() == 0);
        CHECK(unguarded > 0);
        for (const auto &event : events)
            if (event.kind == EventKind::safety_stop) {
                CHECK(event.movers[0] < factory.fleet.movers.size());
                CHECK(event.movers[1] <
                      (event.border ? factory.floor.borders().size() : factory.fleet.movers.size()));
            }
    }
}

TEST_CASE("SAFETY STOP stops movers that steering would let touch") {
    auto b = fixture();
    b.producers.clear();
    b.movers = {{"west", Model::apm4220, {600, 700}}, {"east", Model::apm4220, {1600, 700}}};
    Simulation s(b);
    s.set_workload(false);
    auto motion = s.motion_settings();
    motion.profile = SteeringProfile::original;
    motion.speed = 6 * 200;
    motion.acceleration_limit = 6 * 200 * 200;
    motion.horizon = 4.0 / 200;
    s.configure_motion(motion);
    s.record_events(true);
    REQUIRE(s.move_to(0, {1800, 700}));
    REQUIRE(s.move_to(1, {400, 700}));
    s.run();
    float closest = std::numeric_limits<float>::infinity();
    for (int tick = 0; tick < 3000 && (s.fleet().movers[0].moving() || s.fleet().movers[1].moving());
         ++tick) {
        s.tick();
        const auto &a = s.fleet().movers[0].body, &other = s.fleet().movers[1].body;
        const kinetra::Vec2 gap{
            std::abs(a.position.x - other.position.x) - a.half_extents.x - other.half_extents.x,
            std::abs(a.position.y - other.position.y) - a.half_extents.y - other.half_extents.y};
        closest = std::min(closest, std::max(gap.x, gap.y));
    }
    CHECK(s.motion().collisions() == 0);
    CHECK(closest >= 0.049f);
    REQUIRE(s.motion().safety_stops() > 0);
    const auto events = s.event_log().events();
    const auto stop = std::find_if(events.begin(), events.end(), [](const SimulationEvent &event) {
        return event.kind == EventKind::safety_stop;
    });
    REQUIRE(stop != events.end());
    CHECK_FALSE(stop->border);
    CHECK(stop->movers[0] + stop->movers[1] == 1);
}

namespace {
struct PairStopRun {
    std::vector<std::array<kinetra::Vec2, 2>> path;
    float closest{std::numeric_limits<float>::infinity()};
    std::uint64_t collisions{}, stops{};
    std::vector<std::size_t> first_stopped;
};
PairStopRun run_pair_stop(std::array<kinetra::Vec2, 2> from, std::array<kinetra::Vec2, 2> to, bool reversed,
                          unsigned steps_per_second) {
    auto b = fixture();
    b.producers.clear();
    b.movers = {{"first", Model::apm4220, from[0]}, {"second", Model::apm4220, from[1]}};
    if (reversed)
        std::swap(b.movers[0], b.movers[1]);
    Simulation s(b);
    s.set_workload(false);
    auto motion = s.motion_settings();
    motion.profile = SteeringProfile::original;
    motion.steps_per_second = steps_per_second;
    motion.speed = 6 * 200;
    motion.acceleration_limit = 6 * 200 * 200;
    motion.horizon = 4.0 / steps_per_second;
    s.configure_motion(motion);
    s.record_events(true);
    const std::size_t first = reversed ? 1 : 0, second = 1 - first;
    REQUIRE(s.move_to(first, to[0]));
    REQUIRE(s.move_to(second, to[1]));
    s.run();
    PairStopRun run;
    const int ticks = int(15 * steps_per_second);
    for (int tick = 0; tick < ticks && (s.fleet().movers[0].moving() || s.fleet().movers[1].moving());
         ++tick) {
        s.tick();
        const auto &a = s.fleet().movers[first].body, &other = s.fleet().movers[second].body;
        run.path.push_back({a.position, other.position});
        const kinetra::Vec2 gap{
            std::abs(a.position.x - other.position.x) - a.half_extents.x - other.half_extents.x,
            std::abs(a.position.y - other.position.y) - a.half_extents.y - other.half_extents.y};
        run.closest = std::min(run.closest, std::max(gap.x, gap.y));
    }
    run.collisions = s.motion().collisions();
    run.stops = s.motion().safety_stops();
    std::optional<std::uint64_t> first_stop;
    for (const auto &event : s.event_log().events())
        if (event.kind == EventKind::safety_stop && !event.border &&
            first_stop.value_or(event.tick) == event.tick) {
            first_stop = event.tick;
            run.first_stopped.push_back(event.movers[0] == first ? 0 : 1);
        }
    std::sort(run.first_stopped.begin(), run.first_stopped.end());
    return run;
}
}

TEST_CASE(
    "SAFETY STOP at the pair time of impact stops a pair at the gap at every step, in any mover order") {
    struct Scene {
        std::string_view name;
        std::array<kinetra::Vec2, 2> from, to;
    };
    for (const auto &scene : {Scene{"head-on", {{{600, 700}, {1600, 700}}}, {{{1800, 700}, {400, 700}}}},
                              Scene{"crossing", {{{600, 800}, {1200, 200}}}, {{{1800, 800}, {1200, 1400}}}},
                              Scene{"oblique", {{{600, 500}, {1800, 1100}}}, {{{1800, 1100}, {600, 500}}}},
                              Scene{"corner", {{{700, 300}, {1500, 1100}}}, {{{1500, 1100}, {700, 300}}}}})
        for (const unsigned steps_per_second : {200u, 1600u}) {
            CAPTURE(scene.name);
            CAPTURE(steps_per_second);
            const auto run = run_pair_stop(scene.from, scene.to, false, steps_per_second);
            const auto reversed = run_pair_stop(scene.from, scene.to, true, steps_per_second);
            CHECK(run.collisions == 0);
            CHECK(run.stops > 0);
            CHECK(run.closest >= 0.049f);
            CHECK(run.path == reversed.path);
            CHECK(run.closest <= 0.051f);
            if (scene.name == "head-on")
                CHECK(run.first_stopped == std::vector<std::size_t>{0, 1});
            else
                CHECK_FALSE(run.first_stopped.empty());
        }
}

namespace {
struct MotionBench {
    detail::FloorPlan floor;
    detail::Traffic traffic;
    detail::PredictivePassing passing;
    detail::EventLog log;
    detail::Fleet fleet;
    detail::Production production;
    detail::PerTickSettings motion;
    detail::MotionPipeline pipeline;
    std::uint64_t ticks{};

    explicit MotionBench(const Simulation &scene)
        : floor(scene.blueprint()), traffic(floor), fleet(scene.fleet()),
          production(scene.blueprint(), scene.seed()), motion(per_tick_settings(scene.motion_settings())) {
        traffic.configure(floor, motion);
    }
    void tick() {
        detail::Goals goals{floor, fleet, traffic, passing, log, motion, ++ticks};
        detail::MotionTick tick{goals, production};
        pipeline.run(tick);
    }
    detail::MoverPipeline &steps() { return pipeline.system<detail::motion_system::movers>().steps(); }
    std::uint64_t collisions() const {
        return pipeline.system<detail::motion_system::contacts>().collisions();
    }
    std::uint64_t safety_stops() {
        const detail::SafetyStop &stop = steps().system<detail::mover_step::safety_stop>();
        return stop.stops();
    }
};

bool same_movers(const MotionBench &a, const MotionBench &b) {
    const auto bits = [](Vec2 value) {
        return std::pair{std::bit_cast<std::uint32_t>(value.x), std::bit_cast<std::uint32_t>(value.y)};
    };
    if (a.fleet.movers.size() != b.fleet.movers.size())
        return false;
    for (std::size_t i = 0; i < a.fleet.movers.size(); ++i) {
        const auto &m = a.fleet.movers[i], &other = b.fleet.movers[i];
        if (bits(m.body.position) != bits(other.body.position) ||
            bits(m.body.velocity) != bits(other.body.velocity) ||
            bits(m.body.acceleration) != bits(other.body.acceleration) ||
            bits(a.fleet.progress[i].carry) != bits(b.fleet.progress[i].carry) ||
            a.fleet.progress[i].no_progress != b.fleet.progress[i].no_progress ||
            m.lifecycle != other.lifecycle || !std::ranges::equal(m.route.route(), other.route.route()) ||
            m.contacting != other.contacting ||
            m.coordination.right_of_way != other.coordination.right_of_way)
            return false;
    }
    return true;
}
}

namespace {
std::unique_ptr<MotionBench> column_bench(std::span<const float> speeds, bool reversed) {
    const std::size_t count = speeds.size();
    auto b = fixture();
    b.producers.clear();
    b.movers.clear();
    for (std::size_t k = 0; k < count; ++k)
        b.movers.push_back({"m" + std::to_string(k), Model::apm4220, {300 + 200 * float(k), 1300}});
    if (reversed)
        std::reverse(b.movers.begin(), b.movers.end());
    Simulation s(b);
    s.set_workload(false);
    auto motion = s.motion_settings();
    motion.profile = SteeringProfile::original;
    motion.speed = 1600;
    motion.acceleration_limit = 1;
    s.configure_motion(motion);
    for (std::size_t i = 0; i < count; ++i)
        REQUIRE(s.move_to(i, {2200, 300 + 200 * float(i)}));
    auto bench = std::make_unique<MotionBench>(s);
    const float width = 2 * bench->fleet.movers[0].body.half_extents.x;
    for (std::size_t k = 0; k < count; ++k) {
        auto &body = bench->fleet.movers[reversed ? count - 1 - k : k].body;
        body.position = {500 + (width + 1) * float(k), 700};
        body.velocity = {speeds[k], 0};
    }
    return bench;
}

float column_gap(const MotionBench &bench, std::size_t k) {
    const auto &body = bench.fleet.movers[k].body, &ahead = bench.fleet.movers[k + 1].body;
    return ahead.position.x - body.position.x - body.half_extents.x - ahead.half_extents.x;
}
}

TEST_CASE("SAFETY STOP at the pair time of impact cuts a closing column the same in either mover order") {
    const std::array<float, 5> speeds{6, 4.5f, 3, 1.5f, 0};
    const std::size_t count = speeds.size();
    auto forward = column_bench(speeds, false), backward = column_bench(speeds, true);
    for (int tick = 0; tick < 3; ++tick) {
        forward->tick();
        backward->tick();
        for (std::size_t k = 0; k < count; ++k) {
            CAPTURE(k);
            const auto &a = forward->fleet.movers[k].body, &b = backward->fleet.movers[count - 1 - k].body;
            CHECK(std::bit_cast<std::uint64_t>(a.position) == std::bit_cast<std::uint64_t>(b.position));
            if (k + 1 < count)
                CHECK(column_gap(*forward, k) >= 0.049f);
        }
    }
    CHECK(forward->safety_stops() >= count - 1);
    CHECK(forward->collisions() == 0);
}

TEST_CASE(
    "a trip beside a wall ends where the engine's guarantee stops a mover that is driven at that wall") {
    MotionSettings guaranteed;
    guaranteed.profile = SteeringProfile::reciprocal;
    guaranteed.geometry.guaranteed_avoidance = true;
    const Vec2 half = mover_spec(Model::apm4220).dimension / 2, cell{200, 200};
    for (const int column : {1, 40, 390}) {
        Blueprint hall;
        hall.name = "a wall in a long hall";
        hall.cell_size = cell;
        hall.dimension = {cell.x * float(column + 2), cell.y * 3};
        hall.mover_max_extent = 155;
        const Vec2 wall = Vec2{float(column) + 0.5f, 1.5f} * cell.x;
        hall.zones = {{"wall", wall - cell / 2, cell}};
        for (const Vec2 side : {Vec2{-1, 0}, Vec2{1, 0}, Vec2{0, -1}, Vec2{0, 1}}) {
            CAPTURE(column);
            CAPTURE(side.x);
            CAPTURE(side.y);
            const Vec2 flush = wall + side * (cell.x / 2 + half.x);
            hall.movers = {{"mover", Model::apm4220, flush + side * 20 - half}};
            Simulation scene(hall);
            scene.configure_motion(guaranteed);
            MotionBench bench(scene);
            auto &mover = bench.fleet.movers[0];
            mover.lifecycle = MoverLifecycle::moving;
            mover.route.follow({flush});
            bench.fleet.yields.resize(1);
            bench.fleet.yields[0].emplace().route.follow({flush - side * 10});
            for (int tick = 0; tick < 400; ++tick)
                bench.tick();
            const float farthest = std::max(flush.x, flush.y);
            const float float_steps = 4 * (std::nextafter(farthest, 2 * farthest) - farthest);
            const Vec2 end = detail::trip_end(bench.floor, bench.motion, mover.body, flush);
            const float stopped = dot(mover.body.position - flush, side), gap = dot(end - flush, side);
            CHECK(mover.body.velocity == Vec2{});
            CHECK(stopped >= gap - float_steps);
            CHECK(stopped <= gap + float_steps);
        }
    }
}

TEST_CASE("SAFETY STOP keeps a mover a hair inside a neighbor on one axis out of it on the other") {
    {
        auto b = fixture();
        b.producers.clear();
        b.movers = {{"mover", Model::apm4220, {300, 1300}}, {"parked", Model::apm4220, {700, 1300}}};
        Simulation s(b);
        s.set_workload(false);
        auto motion = s.motion_settings();
        motion.profile = SteeringProfile::original;
        motion.speed = 1600;
        motion.acceleration_limit = 1;
        s.configure_motion(motion);
        REQUIRE(s.move_to(0, {2200, 1500}));
        MotionBench bench(s);
        auto &mover = bench.fleet.movers[0].body;
        const auto &parked = bench.fleet.movers[1].body;
        const Vec2 extent = mover.half_extents + parked.half_extents;
        bench.fleet.movers[1].body.position = {1200, 700};
        mover.position = Vec2{1200, 700} + Vec2{-(extent.x + 0.0498f), extent.y - 0.00098f};
        mover.velocity = {0.6f, 0.000342f};
        bench.tick();
        const Vec2 apart{std::abs(mover.position.x - parked.position.x) - extent.x,
                         std::abs(mover.position.y - parked.position.y) - extent.y};
        CAPTURE(apart);
        CHECK_FALSE((apart.x < 0 && apart.y < 0));
    }
}

TEST_CASE("a leader moving away does not brake for a faster follower") {
    const std::array<float, 2> speeds{3, 1};
    {
        auto bench = column_bench(speeds, false);
        const float leader_from = bench->fleet.movers[1].body.position.x,
                    follower_from = bench->fleet.movers[0].body.position.x;
        bench->tick();
        const float leader_moved = bench->fleet.movers[1].body.position.x - leader_from,
                    follower_moved = bench->fleet.movers[0].body.position.x - follower_from;
        CHECK(column_gap(*bench, 0) >= 0.049f);
        CHECK(column_gap(*bench, 0) <= 0.051f);
        CHECK(bench->collisions() == 0);
        CHECK(leader_moved == doctest::Approx(1).epsilon(0.001));
        CHECK(follower_moved == doctest::Approx(1.95).epsilon(0.001));
    }
}

TEST_CASE("a motion tick is a pipeline of six systems and a mover's move one of eight steps, all on") {
    static_assert(detail::MotionPipeline::size == 6);
    static_assert(detail::MoverPipeline::size == 8);
    detail::MotionPipeline pipeline;
    CHECK(pipeline.all_enabled());
    CHECK(pipeline.system<detail::motion_system::movers>().steps().all_enabled());
    Simulation scene(corridor_fixture());
    start_corridor(scene, false, {1900, 700}, {300, 700});
    MotionBench bench(scene), by_step(scene);
    detail::MotionStep step;
    for (int tick = 0; tick < 400; ++tick) {
        bench.tick();
        detail::Goals goals{by_step.floor, by_step.fleet,  by_step.traffic, by_step.passing,
                            by_step.log,   by_step.motion, ++by_step.ticks};
        step.run(goals, by_step.production);
        REQUIRE(same_movers(bench, by_step));
    }
    CHECK(bench.fleet.movers[0].distance > 100);
    CHECK(step.collisions() == bench.collisions());
}

TEST_CASE("Original keeps SAFETY STOP when the guarantee, which it ignores, is switched on") {
    const auto head_on = [](bool asks_guarantee) {
        auto b = fixture();
        b.producers.clear();
        b.movers = {{"west", Model::apm4220, {600, 700}}, {"east", Model::apm4220, {1600, 700}}};
        Simulation s(b);
        s.set_workload(false);
        auto motion = s.motion_settings();
        motion.profile = SteeringProfile::original;
        motion.geometry.guaranteed_avoidance = asks_guarantee;
        motion.speed = 6 * 200;
        motion.acceleration_limit = 6 * 200 * 200;
        motion.horizon = 4.0 / 200;
        s.configure_motion(motion);
        REQUIRE(s.move_to(0, {1800, 700}));
        REQUIRE(s.move_to(1, {400, 700}));
        s.run();
        return s;
    };
    auto asked = head_on(true), plain = head_on(false);
    CHECK(safety_stop_on(asked.motion_settings()));
    for (int tick = 0; tick < 3000; ++tick) {
        asked.tick();
        plain.tick();
        for (std::size_t mover = 0; mover < 2; ++mover)
            REQUIRE(asked.fleet().movers[mover].body.position == plain.fleet().movers[mover].body.position);
    }
    CHECK(asked.motion().safety_stops() > 0);
    CHECK(asked.motion().safety_stops() == plain.motion().safety_stops());
    CHECK(asked.motion().collisions() == 0);
}

TEST_CASE("without its step, SAFETY STOP cuts nothing and two movers touch that it keeps apart") {
    auto b = fixture();
    b.producers.clear();
    b.movers = {{"west", Model::apm4220, {600, 700}}, {"east", Model::apm4220, {1600, 700}}};
    Simulation scene(b);
    scene.set_workload(false);
    auto motion = scene.motion_settings();
    motion.profile = SteeringProfile::original;
    motion.speed = 6 * 200;
    motion.acceleration_limit = 6 * 200 * 200;
    motion.horizon = 4.0 / 200;
    scene.configure_motion(motion);
    REQUIRE(scene.move_to(0, {1800, 700}));
    REQUIRE(scene.move_to(1, {400, 700}));
    MotionBench step_off(scene), guarded(scene);
    step_off.steps().disable(detail::mover_step::safety_stop);
    REQUIRE_FALSE(step_off.steps().all_enabled());
    bool guarded_differs = false;
    for (int tick = 0; tick < 3000; ++tick) {
        step_off.tick();
        guarded.tick();
        guarded_differs = guarded_differs || !same_movers(step_off, guarded);
    }
    CHECK(step_off.collisions() > 0);
    CHECK(step_off.safety_stops() == 0);
    CHECK(guarded.safety_stops() > 0);
    CHECK(guarded.collisions() == 0);
    CHECK(guarded_differs);
    CHECK(i4sim::test::count(step_off.log.events(), EventKind::safety_stop) == 0);
    CHECK(i4sim::test::count(step_off.log.events(), EventKind::contact) == step_off.collisions());
}

TEST_CASE("a mover's arrival checks its neighbors where SAFETY STOP left them") {
    auto b = fixture();
    b.producers.clear();
    b.movers = {{"neighbor", Model::apm4220, {600, 700}}, {"arriving", Model::apm4220, {1000, 700}}};
    Simulation scene(b);
    scene.set_workload(false);
    MotionBench bench(scene);
    auto &arriving = bench.fleet.movers[1];
    const Vec2 place = arriving.body.position;
    arriving.destination = place;
    arriving.route.follow({place});
    arriving.lifecycle = MoverLifecycle::moving;
    arriving.body.position = place + Vec2{0.05f, 0};
    const Vec2 away = bench.fleet.movers[0].body.position;
    const Vec2 near = place + Vec2{bench.fleet.movers[0].body.half_extents.x, 0};

    for (const bool leaves : {true, false}) {
        CAPTURE(leaves);
        auto fleet = bench.fleet;
        kinetra::Body before = fleet.movers[0].body;
        before.position = leaves ? near : away;
        fleet.movers[0].body.position = leaves ? away : near;
        detail::Surroundings around;
        around.neighbors.emplace_back(before);
        around.neighbor_ids.push_back(0);
        detail::Goals goals{bench.floor, fleet, bench.traffic, bench.passing, bench.log, bench.motion, 1};
        detail::MotionTick tick{goals, bench.production};
        detail::MoverStep step{tick, 1};
        step.around = &around;
        detail::Arrive().run(step);
        CHECK(fleet.movers[1].moving() == !leaves);
        CHECK((fleet.movers[1].body.position == place) == leaves);
    }
}

TEST_CASE("an arrival ends its trip's count without progress") {
    auto b = fixture();
    b.producers.clear();
    b.movers = {{"arriving", Model::apm4220, {1000, 700}}};
    Simulation scene(b);
    scene.set_workload(false);
    MotionBench bench(scene);
    auto &arriving = bench.fleet.movers[0];
    const Vec2 place = arriving.body.position;
    arriving.destination = place;
    arriving.route.follow({place});
    arriving.lifecycle = MoverLifecycle::moving;
    arriving.body.position = place + Vec2{0.05f, 0};
    const auto stale = static_cast<unsigned>(bench.motion.stall + 1);
    bench.fleet.progress[0].no_progress = stale;
    bench.fleet.progress[0].best_remaining = 0.05f;
    detail::Surroundings around;

    {
        auto fleet = bench.fleet;
        auto motion = bench.motion;
        detail::Goals goals{bench.floor, fleet, bench.traffic, bench.passing, bench.log, motion, 1};
        detail::MotionTick tick{goals, bench.production};
        detail::MoverStep step{tick, 0};
        step.around = &around;
        detail::TrackProgress().run(step);
        REQUIRE(fleet.progress[0].no_progress == stale);
        detail::Arrive().run(step);
        CHECK_FALSE(fleet.movers[0].moving());
        CHECK(fleet.movers[0].body.position == place);
        CHECK(fleet.progress[0].no_progress == 0u);
    }
}

TEST_CASE("RIGHT OF WAY off and its system switched off give the same run") {
    const auto scene = [](bool right_of_way) {
        Simulation corridor(corridor_fixture());
        corridor.set_workload(false);
        auto config = i4sim::test::with_planner_off();
        config.right_of_way = right_of_way;
        corridor.configure_motion(config);
        REQUIRE((corridor.move_to(0, {1900, 700}) && corridor.move_to(1, {300, 700})));
        return corridor;
    };
    MotionBench setting_off(scene(false)), system_off(scene(true)), granting(scene(true));
    system_off.pipeline.disable(detail::motion_system::right_of_way);
    REQUIRE_FALSE(system_off.pipeline.all_enabled());
    bool granting_differs = false;
    for (int tick = 0; tick < 5000; ++tick) {
        CAPTURE(tick);
        setting_off.tick();
        system_off.tick();
        granting.tick();
        REQUIRE(same_movers(setting_off, system_off));
        granting_differs = granting_differs || !same_movers(setting_off, granting);
    }
    CHECK(i4sim::test::count(granting.log.events(), EventKind::right_of_way_granted) > 0);
    CHECK(granting_differs);
    for (const auto *bench : {&setting_off, &system_off}) {
        CHECK(i4sim::test::count(bench->log.events(), EventKind::right_of_way_granted) == 0);
        CHECK(i4sim::test::count(bench->log.events(), EventKind::right_of_way_ended) == 0);
    }
}

TEST_CASE("the motion systems are listed at their index, with rows only for those that may be off") {
    std::vector<std::string_view> rows;
    for (std::size_t index = 0; index < detail::motion_systems.size(); ++index) {
        CAPTURE(index);
        CHECK(detail::motion_systems[index].index == index);
        if (detail::motion_systems[index].row)
            rows.push_back(detail::motion_systems[index].label);
    }
    CHECK(detail::motion_systems[detail::motion_system::right_of_way].label == "RIGHT OF WAY");
    CHECK(detail::motion_systems[detail::motion_system::contacts].label == "RESOLVE CONTACTS");
    CHECK(rows == std::vector<std::string_view>{"PREPARE ROUTES", "RESOLVE CONTACTS"});
}

TEST_CASE("every motion system runs in a new simulation, and the ones switched off are named in tick order") {
    Simulation s(fixture());
    for (std::size_t system = 0; system < detail::MotionPipeline::size; ++system)
        CHECK(s.system_on(system));
    CHECK(s.systems_off().empty());
    s.switch_system(detail::motion_system::contacts, false);
    s.switch_system(detail::motion_system::prepare_routes, false);
    s.switch_system(detail::motion_system::contacts, false);
    CHECK_FALSE(s.system_on(detail::motion_system::contacts));
    CHECK(s.system_on(detail::motion_system::right_of_way));
    CHECK(s.systems_off() == std::vector<std::string_view>{"PREPARE ROUTES", "RESOLVE CONTACTS"});
    const Simulation copy = s;
    CHECK_MESSAGE(copy.systems_off() == s.systems_off(), "a copy carries the switches");
    s.switch_system(detail::motion_system::prepare_routes, true);
    s.switch_system(detail::motion_system::contacts, true);
    CHECK(s.systems_off().empty());
    CHECK(copy.systems_off().size() == 2);
    CHECK_THROWS_AS(s.switch_system(detail::MotionPipeline::size, false), std::out_of_range);
}

TEST_CASE("RIGHT OF WAY switched off in a run gives the run of its setting turned off then") {
    Simulation corridor(corridor_fixture());
    corridor.set_workload(false);
    corridor.record_events(true);
    auto config = i4sim::test::with_planner_off();
    config.right_of_way = true;
    corridor.configure_motion(config);
    REQUIRE((corridor.move_to(0, {1900, 700}) && corridor.move_to(1, {300, 700})));
    corridor.run();
    i4sim::test::Recorder before;
    while (corridor.ticks() < 5000 &&
           i4sim::test::count(corridor.event_log().events(), EventKind::right_of_way_granted) == 0)
        before.step(corridor);
    REQUIRE(corridor.ticks() < 5000);
    Simulation switched = corridor, set = corridor, granting = corridor;
    switched.switch_system(detail::motion_system::right_of_way, false);
    config.right_of_way = false;
    set.configure_motion(config);
    for (const auto *s : {&switched, &set}) {
        const auto events = s->event_log().events();
        CHECK(i4sim::test::count(events, EventKind::right_of_way_ended) ==
              i4sim::test::count(events, EventKind::right_of_way_granted));
        for (const auto &m : s->fleet().movers)
            CHECK_FALSE(m.coordination.right_of_way);
    }
    i4sim::test::Recorder switched_run = before, set_run = before, granting_run = before;
    switched_run.run(switched, 4000);
    set_run.run(set, 4000);
    granting_run.run(granting, 4000);
    CHECK(switched.systems_off() == std::vector<std::string_view>{"RIGHT OF WAY"});
    CHECK(switched_run.summary(switched) == set_run.summary(set));
    CHECK(i4sim::test::event_log_fingerprint(switched.event_log().events()).value() ==
          i4sim::test::event_log_fingerprint(set.event_log().events()).value());
    CHECK_MESSAGE(granting_run.summary(granting) != set_run.summary(set), "the scene needs RIGHT OF WAY");
}

TEST_CASE("RESOLVE CONTACTS switched off neither counts nor resolves a contact") {
    auto b = fixture();
    b.producers.clear();
    b.movers = {{"west", Model::apm4220, {900, 700}}, {"east", Model::apm4220, {960, 700}}};
    Simulation resolved(b);
    resolved.set_workload(false);
    resolved.record_events(true);
    auto motion = resolved.motion_settings();
    motion.profile = SteeringProfile::original;
    motion.speed = 6 * 200;
    motion.acceleration_limit = 6 * 200 * 200;
    motion.horizon = 4.0 / 200;
    resolved.configure_motion(motion);
    REQUIRE(resolved.move_to(0, {1800, 700}));
    REQUIRE(resolved.move_to(1, {400, 700}));
    resolved.run();
    Simulation unresolved = resolved;
    unresolved.switch_system(detail::motion_system::contacts, false);
    float deepest = 0;
    bool switched_while_touching = false;
    for (int tick = 0; tick < 3000; ++tick) {
        resolved.tick();
        unresolved.tick();
        const auto &movers = unresolved.fleet().movers;
        if (const auto contact = kinetra::collide(movers[0].body, movers[1].body))
            deepest = std::max(deepest, contact->penetration);
        if (!switched_while_touching && resolved.fleet().movers[0].contacting) {
            Simulation switched = resolved;
            switched.switch_system(detail::motion_system::contacts, false);
            for (const auto &m : switched.fleet().movers)
                CHECK_FALSE(m.contacting);
            switched_while_touching = true;
        }
    }
    REQUIRE(resolved.motion().collisions() > 0);
    CHECK(switched_while_touching);
    CHECK(unresolved.motion().collisions() == 0);
    CHECK(unresolved.motion().contact_ticks() == 0);
    CHECK(i4sim::test::count(unresolved.event_log().events(), EventKind::contact) == 0);
    CHECK_MESSAGE(deepest > 1, "unresolved, the movers overlap");
    for (const auto &m : unresolved.fleet().movers) {
        CHECK_FALSE(m.contacting);
        CHECK(m.collision_ticks == 0);
    }
}

TEST_CASE("PREPARE ROUTES switched off follows each route in the mover's own step") {
    for (const auto &motion : {i4sim::test::with_plain_reciprocal(), i4sim::test::with_planner_off()})
        for (const bool coordinated : {false, true}) {
            CAPTURE(motion.path_planning);
            CAPTURE(coordinated);
            Simulation prepared(corridor_fixture()), unprepared(corridor_fixture());
            for (auto *s : {&prepared, &unprepared})
                start_corridor(*s, coordinated, {1900, 700}, {300, 700}, motion);
            unprepared.switch_system(detail::motion_system::prepare_routes, false);
            i4sim::test::Recorder prepared_run, unprepared_run;
            i4sim::test::PolicyWork prepared_work, unprepared_work;
            for (int tick = 0; tick < 6000; ++tick) {
                prepared_run.step(prepared);
                prepared_work.observe(prepared);
                unprepared_run.step(unprepared);
                unprepared_work.observe(unprepared);
            }
            if (!motion.path_planning) {
                CHECK((prepared_work.corridor_stops > 0) == coordinated);
                CHECK((unprepared_work.corridor_stops > 0) == coordinated);
            }
            if (!coordinated)
                CHECK(prepared_run.summary(prepared) == unprepared_run.summary(unprepared));
            for (const auto &m : unprepared.fleet().movers) {
                CHECK(kinetra::finite(m.body.position));
                CHECK(m.distance > 100);
            }
        }
}

TEST_CASE("every catalog floor runs with both switchable systems off" * doctest::test_suite("long")) {
    std::ptrdiff_t granted = 0;
    for (const auto &file : discover_blueprints(default_blueprint_directory())) {
        for (const auto profile : {SteeringProfile::reciprocal, SteeringProfile::original}) {
            CAPTURE(file);
            CAPTURE(profile_name(profile));
            Simulation s(load_blueprint(file));
            auto motion = profile == SteeringProfile::original ? i4sim::test::with_original()
                                                               : i4sim::test::with_plain_reciprocal();
            motion.junction_traffic = motion.corridor_traffic = motion.right_of_way = true;
            s.configure_motion(motion);
            for (const auto &system : detail::motion_systems)
                if (system.row)
                    s.switch_system(system.index, false);
            s.record_events(true);
            s.run();
            for (int tick = 0; tick < 2000 && s.running(); ++tick)
                s.tick();
            for (const auto &m : s.fleet().movers)
                CHECK(kinetra::finite(m.body.position));
            CHECK(s.motion().collisions() == 0);
            granted += std::ranges::count(s.event_log().events(), EventKind::right_of_way_granted,
                                          &SimulationEvent::kind);
        }
    }
    CHECK(granted > 0);
}

TEST_CASE("the inspector trace names the switched-off systems only while one is off") {
    Simulation s(fixture());
    s.run();
    s.tick();
    const auto snapshot = inspect_mover(s, 0);
    const auto record = [&] {
        std::ostringstream trace;
        kinetra_lab::write_inspector_tick(trace, s.ticks(), "APM4220_1", &snapshot, s.systems_off());
        return nlohmann::json::parse(trace.str());
    };
    CHECK_FALSE(record().contains("systems off"));
    s.switch_system(detail::motion_system::contacts, false);
    CHECK(record()["systems off"] == nlohmann::json::array({"RESOLVE CONTACTS"}));
}

TEST_CASE("a stop line never crosses the mover it stops") {
    kinetra::Body body;
    body.shape = kinetra::Shape::box;
    body.half_extents = {50, 50};
    const kinetra::Aabb area{{0, 0}, {200, 100}};
    body.position = {260, 50};
    auto line = detail::stop_before(body, area);
    CHECK(line.start == kinetra::Vec2{200, 0});
    CHECK(line.end == kinetra::Vec2{200, 100});
    body.position = {230, 50};
    line = detail::stop_before(body, area);
    CHECK(line.start.x == 180);
    CHECK(line.end.x == 180);
    body.position = {100, -30};
    line = detail::stop_before(body, area);
    CHECK(line.start.y == 20);
    CHECK(line.end.y == 20);
}

TEST_CASE("assigning a body field by field gives what an assignment gives") {
    kinetra::Body box;
    box.shape = kinetra::Shape::box;
    box.motion = kinetra::Motion::fixed;
    box.position = {1, 2};
    box.velocity = {3, 4};
    box.acceleration = {5, 6};
    box.half_extents = {7, 8};
    box.radius = 9;
    box.angle = 0.5f;
    box.angular_velocity = 0.25f;
    box.mass = 11;
    box.restitution = 0.75f;
    box.friction = 0.125f;
    auto polygon = kinetra::regular_polygon(5, 3);
    polygon.position = {-1, -2};
    const kinetra::Body plain;
    auto same = [](const kinetra::Body &a, const kinetra::Body &b) {
        return a.shape == b.shape && a.motion == b.motion && a.position == b.position &&
               a.velocity == b.velocity && a.acceleration == b.acceleration &&
               a.half_extents == b.half_extents && a.radius == b.radius && a.angle == b.angle &&
               a.angular_velocity == b.angular_velocity && a.mass == b.mass &&
               a.restitution == b.restitution && a.friction == b.friction && a.vertices == b.vertices;
    };
    const std::array<const kinetra::Body *, 3> bodies{&box, &polygon, &plain};
    for (const auto *from : bodies)
        for (const auto *to : bodies) {
            auto assigned = *to, copied = *to;
            assigned = *from;
            detail::assign_body(copied, *from);
            CHECK(same(copied, assigned));
            CHECK(same(copied, *from));
        }
}

TEST_CASE("a valid body takes every field of the body it is given, and rejects an invalid one") {
    kinetra::Body box;
    box.shape = kinetra::Shape::box;
    box.motion = kinetra::Motion::controlled;
    box.half_extents = {7, 8};
    box.angle = 0.5f;
    box.mass = 11;
    auto moved = box;
    moved.position = {1, 2};
    moved.velocity = {3, 4};
    moved.acceleration = {5, 6};
    auto heavier = moved, wider = moved, turned = moved, fixed = moved;
    heavier.mass = 12;
    wider.half_extents.y = 9;
    fixed.motion = kinetra::Motion::fixed;
    turned.angle = -0.f;
    auto upright = turned;
    upright.angle = 0;
    auto polygon = kinetra::regular_polygon(5, 3);
    polygon.position = {-1, -2};
    const kinetra::Body plain;
    const std::array<const kinetra::Body *, 9> bodies{&box,     &moved, &heavier, &wider, &turned,
                                                      &upright, &fixed, &polygon, &plain};
    auto same = [](const kinetra::Body &a, const kinetra::Body &b) {
        auto bits = [](float value) { return std::bit_cast<std::uint32_t>(value); };
        auto bits2 = [&](kinetra::Vec2 v, kinetra::Vec2 w) {
            return bits(v.x) == bits(w.x) && bits(v.y) == bits(w.y);
        };
        return a.shape == b.shape && a.motion == b.motion && bits2(a.position, b.position) &&
               bits2(a.velocity, b.velocity) && bits2(a.acceleration, b.acceleration) &&
               bits2(a.half_extents, b.half_extents) && bits(a.radius) == bits(b.radius) &&
               bits(a.angle) == bits(b.angle) && bits(a.angular_velocity) == bits(b.angular_velocity) &&
               bits(a.mass) == bits(b.mass) && bits(a.restitution) == bits(b.restitution) &&
               bits(a.friction) == bits(b.friction) && a.vertices == b.vertices;
    };
    for (const auto *from : bodies)
        for (const auto *to : bodies) {
            kinetra::ValidBody valid{*to};
            detail::assign_valid(valid, *from);
            CHECK(same(valid.body(), *from));
        }
    auto lost = moved;
    lost.velocity.x = std::numeric_limits<float>::quiet_NaN();
    auto weightless = moved;
    weightless.mass = 0;
    for (const auto *invalid : {&lost, &weightless}) {
        kinetra::ValidBody valid{box};
        CHECK_THROWS_AS(detail::assign_valid(valid, *invalid), std::invalid_argument);
        CHECK(same(valid.body(), box));
    }
}

TEST_CASE("a mover stranded after MAKE WAY returns to the factory" * doctest::test_suite("long")) {
    struct Stranding {
        std::uint32_t seed;
        std::size_t mover;
        bool stands;
    };
    for (const auto &[seed, mover, stands] : {Stranding{850, 4, true}, Stranding{36, 9, false}}) {
        CAPTURE(seed);
        Simulation simulation(load_blueprint(i4sim::test::fixture_blueprint("test-environment")), seed);
        auto settings = simulation.motion_settings();
        settings.profile = SteeringProfile::reciprocal;
        settings.heatmap = false;
        settings.route_recovery = settings.parking_traffic = settings.junction_traffic =
            settings.corridor_traffic = true;
        settings.predictive_passing = settings.make_way = settings.departure_check = settings.right_of_way =
            true;
        simulation.configure_motion(settings);
        simulation.record_events(true);
        simulation.run();
        std::optional<std::uint64_t> ended;
        std::uint64_t longest = 0, no_nearer = 0;
        std::size_t seen = 0;
        for (int tick = 0; tick < 40000; ++tick) {
            simulation.tick();
            const auto events = simulation.event_log().events();
            for (; seen < events.size(); ++seen)
                if (events[seen].kind == EventKind::make_way_ended && events[seen].movers[1] == mover)
                    ended = events[seen].tick;
            const auto &m = simulation.fleet().movers[mover];
            if (m.goal_source != GoalKind::making_way)
                ended.reset();
            else if (ended && (m.moving() || m.operator_held)) {
                ended = simulation.ticks();
                no_nearer =
                    std::max<std::uint64_t>(no_nearer, simulation.fleet().progress[mover].no_progress);
            } else if (ended)
                longest = std::max(longest, simulation.ticks() - *ended);
        }
        if (stands)
            REQUIRE_MESSAGE(longest > 0, "mover " << mover << " never stood stranded");
        else
            REQUIRE_MESSAGE(no_nearer > stall_steps, "mover " << mover << " was never stranded on its way");
        CHECK_MESSAGE(longest <= 2 * stall_steps + 1,
                      "mover " << mover << " stood under MAKE WAY for " << longest);
        CHECK_MESSAGE(no_nearer <= 2 * stall_steps + 1,
                      "mover " << mover << " got no nearer under MAKE WAY for " << no_nearer);
        CHECK(simulation.production().completed() > 6);
    }
}

TEST_CASE("a persistent contact pair counts once and accumulates its duration") {
    auto b = fixture();
    b.producers.clear();
    b.movers.push_back({"overlap", Model::apm4220, b.movers[0].position + Vec2{10, 0}});
    Simulation contacts(b);
    contacts.set_workload(false);
    contacts.single_step();
    CHECK_MESSAGE((contacts.motion().collisions() == 1 && contacts.motion().contact_ticks() == 1),
                  "Contact pair was counted more than once");
    contacts.single_step();
    CHECK_MESSAGE((contacts.motion().collisions() == 1 && contacts.motion().contact_ticks() == 2),
                  "Persistent contact was counted as a new event");
    CHECK_MESSAGE(
        (contacts.fleet().movers[0].collision_ticks == 2 && contacts.fleet().movers[1].collision_ticks == 2),
        "Per-mover contact duration is inconsistent");
}

TEST_CASE("a solo mover ignores its own heatmap footprint and arrives without contact") {
    auto b = fixture();
    b.producers.clear();
    b.movers[0].position = {300, 700};
    Simulation solo(b);
    solo.set_workload(false);
    REQUIRE_MESSAGE(solo.move_to(0, {1900, 750}), "Solo goal rejected");
    solo.run();
    for (int tick = 0; tick < 5000 && solo.fleet().movers[0].moving(); ++tick) {
        solo.tick();
        CHECK_MESSAGE(!solo.stalled(0), "A solo mover stalled on its own heatmap footprint");
    }
    CHECK_MESSAGE((!solo.fleet().movers[0].moving() && solo.motion().collisions() == 0),
                  "Solo route failed to arrive without contact");
}

TEST_CASE("contact does not displace a parked mover") {
    auto b = fixture();
    b.producers.clear();
    b.movers = {{"moving", Model::apm4220, {500, 700}}, {"parked", Model::apm4220, {510, 700}}};
    Simulation parked(b);
    parked.set_workload(false);
    const auto position = parked.fleet().movers[1].body.position;
    REQUIRE_MESSAGE(parked.move_to(0, {1700, 700}), "Departure goal rejected");
    parked.run();
    for (int tick = 0; tick < 1000; ++tick) {
        parked.tick();
        CHECK_MESSAGE((kinetra::distance(parked.fleet().movers[1].body.position, position) == 0 &&
                       kinetra::length(parked.fleet().movers[1].body.velocity) == 0),
                      "Contact displaced a parked mover");
    }
}

TEST_CASE("a valid detour counts as progress and arrives without contact") {
    auto b = fixture();
    b.producers.clear();
    b.movers[0].position = {650, 700};
    b.zones.push_back({"wall", {1000, 400}, {200, 800}});
    Simulation detour(b);
    detour.set_workload(false);
    REQUIRE_MESSAGE(detour.move_to(0, {1300, 750}), "Detour goal rejected");
    detour.run();
    for (int tick = 0; tick < 5000 && detour.fleet().movers[0].moving(); ++tick) {
        detour.tick();
        CHECK_MESSAGE(!detour.stalled(0), "A valid detour was classified as lack of route progress");
    }
    CHECK_MESSAGE((!detour.fleet().movers[0].moving() && detour.motion().collisions() == 0),
                  "Detour failed to reach its goal without contact");
}

TEST_CASE("frontal encounters reach both goals without contacts") {
    check_encounters(false);
}

TEST_CASE("crossing encounters reach both goals without contacts") {
    check_encounters(true);
}

TEST_CASE("a factory stays free of contacts at 200 and 1600 steps per second, with and without SAFETY STOP" *
          doctest::test_suite("long")) {
    const auto blueprint = load_blueprint(default_blueprint_directory() / "4320x2400.json");
    for (const bool safety_stop : {false, true})
        for (const unsigned steps : {200u, 1600u}) {
            CAPTURE(safety_stop);
            CAPTURE(steps);
            Simulation scene(blueprint, 1);
            auto settings = scene.motion_settings();
            settings.steps_per_second = steps;
            scene.configure_motion(settings);
            FactoryBench factory(scene);
            if (!safety_stop)
                factory.run_without_safety_stop();
            for (unsigned tick = 0; tick < 45 * steps; ++tick)
                factory.tick();
            CHECK(factory.collisions() == 0);
            CHECK(factory.production.completed() > 0);
        }
}

TEST_CASE("drawing interpolates between a mover's last two ticks") {
    Simulation simulation(load_blueprint(i4sim::test::showcase_blueprint("predictive-passing")));
    simulation.set_workload(false);
    REQUIRE(simulation.move_to(0, {1900, 800}));
    CHECK_MESSAGE(simulation.interpolation() == 1, "A paused simulation shows its exact state");
    CHECK(distance(simulation.fleet().movers[0].previous_position,
                   simulation.fleet().movers[0].body.position) == 0);
    simulation.run();
    simulation.updates_per_second(4);
    for (int tick = 0; tick < 20; ++tick)
        simulation.advance(0.25);
    const auto before = simulation.fleet().movers[0].body.position;
    simulation.advance(0.375);
    const auto &mover = simulation.fleet().movers[0];
    CHECK_MESSAGE(distance(mover.previous_position, before) == 0,
                  "previous_position is the start of the last tick");
    CHECK(distance(mover.body.position, before) > 0);
    CHECK(simulation.interpolation() == doctest::Approx(0.5));
    simulation.pause();
    CHECK(simulation.interpolation() == 1);
}

TEST_CASE("advance follows a run mode only where the run state allows it, at a speed of at most 1") {
    Simulation simulation(load_blueprint(i4sim::test::showcase_blueprint("predictive-passing")));
    REQUIRE(simulation.move_to(0, {1900, 800}));
    using kinetra::RunMode;
    simulation.advance(1, RunMode::running, 1);
    CHECK_MESSAGE(simulation.ticks() == 0, "running mode does not run a paused simulation");
    simulation.advance(1, RunMode::single_tick, 1);
    CHECK_MESSAGE(simulation.ticks() == 1, "one tick, whatever the frame time");
    CHECK(simulation.state() == i4sim::RunState::paused);
    CHECK(simulation.interpolation() == 1);
    simulation.run();
    simulation.updates_per_second(4);
    simulation.advance(1, RunMode::single_tick, 1);
    CHECK_MESSAGE(simulation.ticks() == 1, "a single tick does not step a running simulation");
    simulation.advance(1, RunMode::running, 0.5);
    CHECK_MESSAGE(simulation.ticks() == 3, "one second at half of 4 UPS");
    CHECK_THROWS_AS(simulation.advance(1, RunMode::running, 0), std::invalid_argument);
    CHECK_THROWS_AS(simulation.advance(1, RunMode::running, 2), std::invalid_argument);
    CHECK_THROWS_AS(simulation.advance(-1, RunMode::running, 1), std::invalid_argument);
    CHECK_MESSAGE(simulation.ticks() == 3, "a rejected call changes nothing");
    CHECK(simulation.updates_per_second() == 4);
}

TEST_CASE("the bundled catalog holds five blueprints that all load") {
    const auto files = discover_blueprints(default_blueprint_directory());
    REQUIRE_MESSAGE(files.size() == 5, "Original blueprint bundle is incomplete");
    for (const auto &file : files)
        load_blueprint(file);
}

TEST_CASE("the bundled showcase holds six scenes whose scenarios load and apply") {
    const auto files = discover_blueprints(default_blueprint_directory() / "showcase");
    REQUIRE_MESSAGE(files.size() == 6, "Showcase bundle is incomplete");
    for (const auto &file : files) {
        CAPTURE(file);
        const auto scenario = load_scenario(file);
        REQUIRE_MESSAGE(scenario, "Showcase blueprint has no scenario");
        CHECK_MESSAGE((!scenario->description.empty() && !scenario->workload && !scenario->goals.empty()),
                      "Showcase scenario lacks a description, disables no workload or misses goals");
        Simulation simulation(load_blueprint(file));
        apply_scenario(*scenario, simulation);
        CHECK_MESSAGE(simulation.state() == RunState::paused,
                      "Applying a scenario must not start the simulation");
        Simulation running(load_blueprint(file));
        running.run();
        apply_scenario(*scenario, running);
        CHECK_MESSAGE(running.running(), "Applying a scenario must keep a running simulation running");
        CHECK_MESSAGE(!simulation.workload(), "Scenario workload not applied");
        const bool shuttles = scenario->repeat == ScenarioRepeat::shuttle;
        std::size_t sent = 0;
        for (std::size_t mover = 0; mover < simulation.fleet().movers.size(); ++mover) {
            CAPTURE(mover);
            const bool has_goal = simulation.fleet().movers[mover].goal_source == GoalKind::manual;
            sent += has_goal;
            CHECK_MESSAGE(simulation.shuttle().contains(mover) == (shuttles && has_goal),
                          "Scenario repeat mode not applied");
        }
        CHECK_MESSAGE(sent == scenario->goals.size(), "Scenario goals were not sent");
    }
}

TEST_CASE("the original blueprints have no scenario") {
    const auto files = discover_blueprints(default_blueprint_directory());
    REQUIRE_FALSE(files.empty());
    for (const auto &file : files) {
        CAPTURE(file);
        CHECK_FALSE(load_scenario(file));
    }
}

TEST_CASE("each showcase scene runs exactly like its hand-configured setup" * doctest::test_suite("long")) {
    struct Scene {
        const char *name;
        SteeringProfile profile;
        void (*enable)(MotionSettings &);
        std::vector<Vec2> goals;
        std::uint64_t i4sim::test::PolicyWork::*shown{};
    };
    using i4sim::test::PolicyWork;
    const auto passing = [](MotionSettings &m) {
        m.path_planning = false;
        m.predictive_passing = true;
        m.heatmap = false;
    };
    const Scene scenes[]{
        {"junction-crossing",
         SteeringProfile::reciprocal,
         [](MotionSettings &m) {
             m.path_planning = false;
             m.junction_traffic = true;
         },
         {{1100, 700}, {700, 1100}},
         &PolicyWork::junction_stops},
        {"corridor-passing",
         SteeringProfile::reciprocal,
         [](MotionSettings &m) {
             m.path_planning = false;
             m.corridor_traffic = true;
         },
         {{1900, 700}, {300, 700}},
         &PolicyWork::corridor_stops},
        {"corridor-recovery",
         SteeringProfile::reciprocal,
         [](MotionSettings &m) {
             m.path_planning = false;
             m.corridor_traffic = true;
         },
         {{1900, 700}, {300, 700}},
         &PolicyWork::corridor_retreats},
        {"predictive-passing",
         SteeringProfile::reciprocal,
         passing,
         {{1900, 800}, {500, 800}},
         &PolicyWork::passing},
        {"h-crossing",
         SteeringProfile::reciprocal,
         [](MotionSettings &m) {
             m.path_planning = false;
             m.heatmap = false;
             m.acceleration_limit = 24000;
             m.horizon = 0.9;
         },
         {{1323.75f, 1083.75f}, {1323.75f, 116.25f}, {116.25f, 1083.75f}, {116.25f, 116.25f}}},
        {"make-way",
         SteeringProfile::reciprocal,
         [](MotionSettings &m) {
             m.make_way = true;
             m.heatmap = false;
         },
         {{1100, 300}}},
    };
    constexpr std::uint64_t ticks = 6000;
    for (const bool planner_off : {false, true})
        for (const auto &scene : scenes) {
            CAPTURE(planner_off);
            CAPTURE(scene.name);
            const auto file = i4sim::test::showcase_blueprint(scene.name);
            auto scenario = load_scenario(file);
            REQUIRE(scenario);
            MotionSettings motion;
            motion.profile = scene.profile;
            scene.enable(motion);
            if (planner_off) {
                motion = i4sim::test::with_planner_off(motion);
                scenario->motion = i4sim::test::with_planner_off(scenario->motion);
            }
            Simulation by_hand(load_blueprint(file));
            by_hand.set_workload(false);
            by_hand.configure_motion(motion);
            const auto send = [&](std::size_t mover, Vec2 goal) {
                return scenario->repeat == ScenarioRepeat::shuttle ? by_hand.shuttle(mover, goal)
                                                                   : by_hand.move_to(mover, goal);
            };
            for (std::size_t mover = 0; mover < scene.goals.size(); ++mover)
                REQUIRE(send(mover, scene.goals[mover]));
            by_hand.run();
            i4sim::test::Recorder hand_recorder;
            hand_recorder.run(by_hand, ticks);

            Simulation from_scenario(load_blueprint(file));
            apply_scenario(*scenario, from_scenario);
            from_scenario.run();
            i4sim::test::Recorder scenario_recorder;
            PolicyWork work;
            for (std::uint64_t tick = 0; tick < ticks; ++tick) {
                scenario_recorder.step(from_scenario);
                work.observe(from_scenario);
            }

            CHECK(scenario_recorder.summary(from_scenario) == hand_recorder.summary(by_hand));
            if (planner_off && scene.shown)
                CHECK_MESSAGE(work.*scene.shown > 0, "The scene's policy never held a mover");
        }
}

TEST_CASE("shuttling movers turn together after the pause") {
    Simulation s(crossing_fixture());
    s.set_workload(false);
    auto config = i4sim::test::with_planner_off();
    config.junction_traffic = true;
    s.configure_motion(config);
    const auto west_start = s.fleet().movers[0].body.position;
    const auto north_start = s.fleet().movers[1].body.position;
    REQUIRE((s.shuttle(0, {1100, 700}) && s.shuttle(1, {700, 1100})));
    CHECK((s.shuttle().contains(0) && s.shuttle().contains(1)));
    s.run();
    const auto both_idle = [&] {
        return s.fleet().movers[0].lifecycle == MoverLifecycle::idle &&
               s.fleet().movers[1].lifecycle == MoverLifecycle::idle;
    };
    const auto drive_leg = [&] {
        bool waited = false;
        for (int tick = 0; tick < 5000 && !both_idle(); ++tick) {
            s.tick();
            waited = waited || s.fleet().junction_waiting() > 0;
        }
        REQUIRE_MESSAGE(both_idle(), "Shuttling movers did not complete their leg");
        return waited;
    };
    std::uint64_t first_arrival = 0;
    while (!both_idle() && s.ticks() < 5000) {
        s.tick();
        if (!first_arrival && (s.fleet().movers[0].lifecycle == MoverLifecycle::idle ||
                               s.fleet().movers[1].lifecycle == MoverLifecycle::idle))
            first_arrival = s.ticks();
    }
    REQUIRE(both_idle());
    const auto last_arrival = s.ticks();
    CHECK_MESSAGE(first_arrival < last_arrival, "The junction should make one mover arrive later");
    for (std::uint64_t tick = 1; tick < shuttle_pause_steps; ++tick) {
        s.tick();
        REQUIRE_MESSAGE(both_idle(),
                        "A shuttling mover turned before the pause after the last arrival ended");
    }
    s.tick();
    CHECK_MESSAGE(s.ticks() == last_arrival + shuttle_pause_steps, "Pause counted from the wrong tick");
    REQUIRE_MESSAGE((s.fleet().movers[0].moving() && s.fleet().movers[1].moving()),
                    "Shuttling movers did not turn together");
    CHECK(s.fleet().movers[0].destination == west_start);
    CHECK(s.fleet().movers[1].destination == north_start);
    CHECK_MESSAGE(drive_leg(), "The return leg did not meet at the junction again");
    CHECK(s.fleet().movers[0].body.position == west_start);
    CHECK(s.fleet().movers[1].body.position == north_start);
    CHECK((s.shuttle().contains(0) && s.shuttle().contains(1)));
    CHECK(s.motion().collisions() == 0);
}

TEST_CASE("a manual goal ends shuttling for that mover only") {
    for (const auto &settings : {i4sim::test::with_plain_reciprocal(), i4sim::test::with_planner_off()}) {
        CAPTURE(settings.path_planning);
        Simulation s(crossing_fixture());
        s.set_workload(false);
        auto motion = settings;
        motion.junction_traffic = true;
        s.configure_motion(motion);
        const auto west_start = s.fleet().movers[0].body.position;
        CHECK_FALSE(s.shuttle(0, {300, 300}));
        CHECK_FALSE(s.shuttle().contains(0));
        CHECK(s.fleet().movers[0].lifecycle == MoverLifecycle::idle);
        CHECK_THROWS_AS(s.shuttle(2, {1100, 700}), std::out_of_range);
        CHECK_FALSE(s.shuttle().contains(2));

        REQUIRE((s.shuttle(0, {1100, 700}) && s.shuttle(1, {700, 1100})));
        CHECK_FALSE(s.move_to(1, {300, 300}));
        CHECK(s.shuttle().contains(1));
        REQUIRE(s.move_to(1, {700, 1100}));
        CHECK_FALSE(s.shuttle().contains(1));
        CHECK(s.shuttle().contains(0));
        s.run();
        bool waited = false;
        const auto run_until_idle = [&](std::size_t mover) {
            for (int tick = 0; tick < 5000 && s.fleet().movers[mover].lifecycle != MoverLifecycle::idle;
                 ++tick) {
                s.tick();
                waited = waited || s.fleet().junction_waiting() > 0;
            }
            REQUIRE(s.fleet().movers[mover].lifecycle == MoverLifecycle::idle);
        };
        run_until_idle(0);
        if (!settings.path_planning)
            CHECK_MESSAGE(waited, "The movers did not meet at the junction");
        for (std::uint64_t tick = 0; tick < shuttle_pause_steps; ++tick)
            s.tick();
        CHECK_MESSAGE(s.fleet().movers[0].moving(), "The remaining shuttling mover did not turn on its own");
        CHECK(s.fleet().movers[0].destination == west_start);
        run_until_idle(1);
        for (std::uint64_t tick = 0; tick <= shuttle_pause_steps; ++tick)
            s.tick();
        CHECK_MESSAGE(s.fleet().movers[1].lifecycle == MoverLifecycle::idle,
                      "A mover with a manual goal kept shuttling");
    }
}

TEST_CASE("every shuttling showcase scene repeats its traffic situation") {
    for (const auto &file : discover_blueprints(default_blueprint_directory() / "showcase")) {
        CAPTURE(file);
        auto scenario = load_scenario(file);
        REQUIRE(scenario);
        if (scenario->repeat != ScenarioRepeat::shuttle)
            continue;
        scenario->motion = i4sim::test::with_planner_off(scenario->motion);
        scenario->motion.make_way = file.stem() == "make-way";
        Simulation s(load_blueprint(file));
        apply_scenario(*scenario, s);
        s.run();
        const auto &motion = scenario->motion;
        const bool coordinates = motion.junction_traffic || motion.corridor_traffic ||
                                 motion.predictive_passing || motion.make_way;
        std::vector<bool> shuttling;
        for (std::size_t mover = 0; mover < s.fleet().movers.size(); ++mover)
            shuttling.push_back(s.shuttle().contains(mover));
        constexpr int wanted_legs = 4;
        int legs = 0, coordinated_legs = 0;
        bool coordinated = false, under_way = true;
        while (legs < wanted_legs && s.ticks() < 40000) {
            s.tick();
            for (const auto &m : s.fleet().movers) {
                const auto &c = m.coordination;
                coordinated = coordinated || c.junction_waiting || c.exit_waiting || c.corridor_waiting ||
                              c.corridor_retreating || c.passing || m.goal_source == GoalKind::making_way;
            }
            const bool idle = std::all_of(s.fleet().movers.begin(), s.fleet().movers.end(),
                                          [](const Mover &m) { return m.lifecycle == MoverLifecycle::idle; });
            if (under_way && idle) {
                ++legs;
                coordinated_legs += coordinated;
                coordinated = false;
            }
            under_way = !idle;
        }
        CHECK_MESSAGE(legs == wanted_legs, "The scene did not complete its legs");
        CHECK_MESSAGE(coordinated_legs == (coordinates ? wanted_legs : 0),
                      "A leg did not show the traffic situation again");
        CHECK(s.motion().collisions() == 0);
        for (std::size_t mover = 0; mover < s.fleet().movers.size(); ++mover)
            CHECK(s.shuttle().contains(mover) == shuttling[mover]);
    }
}

TEST_CASE("each showcase scene shows the traffic situation it is about, with the settings of its own file") {
    struct Scene {
        std::string_view name;
        bool (*shows)(const Mover &);
    };
    const std::vector<Scene> scenes{
        {"corridor-passing", [](const Mover &m) { return m.coordination.corridor_waiting; }},
        {"corridor-recovery", [](const Mover &m) { return m.coordination.corridor_retreating; }},
        {"junction-crossing", [](const Mover &m) { return m.coordination.junction_waiting; }},
        {"make-way", [](const Mover &m) { return m.goal_source == GoalKind::making_way; }},
        {"predictive-passing", [](const Mover &m) { return m.coordination.passing; }},
    };
    for (const auto &scene : scenes) {
        CAPTURE(scene.name);
        const auto file = i4sim::test::showcase_blueprint(scene.name);
        auto scenario = load_scenario(file);
        REQUIRE(scenario);
        CHECK(scenario->motion.path_planning == (scene.name == "make-way"));
        if (!scenario->motion.path_planning)
            scenario->motion = i4sim::test::with_planner_off(scenario->motion);
        Simulation s(load_blueprint(file));
        apply_scenario(*scenario, s);
        s.run();
        bool shown = false, retreated = false, under_way = true;
        while (under_way && s.ticks() < 20000) {
            s.tick();
            const auto &movers = s.fleet().movers;
            shown = shown || std::ranges::any_of(movers, scene.shows);
            retreated = retreated || s.traffic().corridor_recoveries() > 0;
            under_way = std::ranges::any_of(movers, &Mover::moving);
        }
        CHECK_MESSAGE(shown, "The scene did not show its traffic situation");
        CHECK(retreated == (scene.name == "corridor-recovery"));
        CHECK_MESSAGE(!under_way, "The scene did not end its first leg");
        CHECK(s.motion().collisions() == 0);
    }
}

TEST_CASE("the h-crossing scene completes its legs without contacts when a mover starts late" *
          doctest::test_suite("long")) {
    const auto file = i4sim::test::showcase_blueprint("h-crossing");
    const auto scenario = load_scenario(file);
    REQUIRE(scenario);
    REQUIRE_FALSE(scenario->motion.path_planning);
    for (std::size_t late = 0; late < 4; ++late)
        for (const std::uint64_t delay : std::initializer_list<std::uint64_t>{0, 50, 150, 300}) {
            CAPTURE(late);
            CAPTURE(delay);
            Simulation s(load_blueprint(file));
            apply_scenario(*scenario, s);
            if (delay > 0)
                s.toggle_mover(late);
            s.run();
            constexpr int wanted_legs = 2;
            int legs = 0;
            bool under_way = true;
            while (legs < wanted_legs && s.ticks() < 8000) {
                s.tick();
                if (s.ticks() == delay)
                    s.toggle_mover(late);
                const bool idle =
                    std::all_of(s.fleet().movers.begin(), s.fleet().movers.end(),
                                [](const Mover &m) { return m.lifecycle == MoverLifecycle::idle; });
                legs += under_way && idle;
                under_way = !idle;
            }
            CHECK_MESSAGE(legs == wanted_legs, "The movers locked");
            CHECK(s.motion().collisions() == 0);
        }
}

TEST_CASE("the h-crossing scene swaps its corners in mirrored pairs and leaves no mover behind") {
    const auto file = i4sim::test::showcase_blueprint("h-crossing");
    const auto scenario = load_scenario(file);
    REQUIRE(scenario);
    Simulation s(load_blueprint(file));
    apply_scenario(*scenario, s);
    const auto &movers = s.fleet().movers;
    REQUIRE(movers.size() == 4);
    const Vec2 center = (movers[0].body.position + movers[3].body.position) * 0.5f;
    const auto off_mirror = [&](std::size_t mover, std::size_t partner) {
        return kinetra::length(movers[mover].body.position + movers[partner].body.position - center * 2.0f);
    };
    REQUIRE(off_mirror(1, 2) < 0.01f);
    s.run();
    constexpr int wanted_legs = 2;
    int legs = 0;
    bool under_way = true;
    std::uint64_t leg_start = 0;
    std::array<std::uint64_t, 4> arrived{};
    float furthest_off_mirror = 0;
    while (legs < wanted_legs && s.ticks() < 8000) {
        s.tick();
        furthest_off_mirror = std::max({furthest_off_mirror, off_mirror(0, 3), off_mirror(1, 2)});
        for (std::size_t mover = 0; mover < movers.size(); ++mover)
            if (movers[mover].lifecycle != MoverLifecycle::idle)
                arrived[mover] = s.ticks() - leg_start;
        const bool idle = std::all_of(movers.begin(), movers.end(),
                                      [](const Mover &m) { return m.lifecycle == MoverLifecycle::idle; });
        if (under_way && idle) {
            ++legs;
            CAPTURE(legs);
            const auto [first, last] = std::minmax_element(arrived.begin(), arrived.end());
            CHECK_MESSAGE(*last - *first <= steps_in(0.4, scenario->motion), "A leg left movers behind");
        }
        if (!under_way && !idle)
            leg_start = s.ticks();
        under_way = !idle;
    }
    CHECK_MESSAGE(legs == wanted_legs, "The movers locked");
    CHECK_MESSAGE(furthest_off_mirror < 25.0f, "The movers did not swap in mirrored pairs");
    CHECK(s.motion().collisions() == 0);
}

TEST_CASE("the h-crossing scene goes on swapping from starts shifted by a rounding difference" *
          doctest::test_suite("long")) {
    const auto file = i4sim::test::showcase_blueprint("h-crossing");
    const auto scenario = load_scenario(file);
    REQUIRE(scenario);
    for (std::uint32_t seed = 1; seed <= 6; ++seed) {
        CAPTURE(seed);
        auto blueprint = load_blueprint(file);
        std::mt19937 random(seed);
        for (auto &mover : blueprint.movers)
            for (float *place : {&mover.position.x, &mover.position.y})
                *place += 0.02f * (float(random() % 2001) / 1000 - 1);
        Simulation s(blueprint);
        apply_scenario(*scenario, s);
        s.run();
        constexpr int wanted_legs = 6;
        int legs = 0;
        bool under_way = true;
        while (legs < wanted_legs && s.time() < 90) {
            s.tick();
            const bool idle = std::ranges::all_of(
                s.fleet().movers, [](const Mover &m) { return m.lifecycle == MoverLifecycle::idle; });
            legs += under_way && idle;
            under_way = !idle;
        }
        CHECK_MESSAGE(legs == wanted_legs, "The movers locked");
        CHECK(s.motion().collisions() == 0);
        CHECK(s.motion().safety_stops() == 0);
    }
}

namespace {
constexpr std::size_t crossing_legs_wanted = 6;

struct CrossingLeg {
    double between_arrivals{};
    bool pressed{};
};

Simulation h_crossing_on_the_new_default(unsigned steps_per_second) {
    const auto file = i4sim::test::showcase_blueprint("h-crossing");
    auto scenario = load_scenario(file);
    REQUIRE(scenario);
    REQUIRE_FALSE(scenario->motion.path_planning);
    scenario->motion = i4sim::test::with_planner_off(scenario->motion);
    scenario->motion.steps_per_second = steps_per_second;
    Simulation simulation(load_blueprint(file));
    apply_scenario(*scenario, simulation);
    simulation.run();
    return simulation;
}

std::vector<CrossingLeg> crossing_legs(Simulation &s, const std::function<bool(Simulation &)> &press = {}) {
    const auto &movers = s.fleet().movers;
    std::vector<CrossingLeg> legs;
    std::vector<double> arrived(movers.size());
    bool under_way = true, pressed = false;
    while (legs.size() < crossing_legs_wanted && s.time() < 90) {
        if (press && press(s))
            pressed = under_way;
        s.tick();
        const bool idle =
            std::ranges::all_of(movers, [](const Mover &m) { return m.lifecycle == MoverLifecycle::idle; });
        for (std::size_t mover = 0; mover < movers.size(); ++mover)
            if (movers[mover].lifecycle != MoverLifecycle::idle)
                arrived[mover] = s.time();
        if (under_way && idle) {
            const auto [first, last] = std::ranges::minmax(arrived);
            legs.push_back({last - first, pressed});
            pressed = false;
        }
        under_way = !idle;
    }
    return legs;
}

void check_crossing(const Simulation &s, const std::vector<CrossingLeg> &legs, double press_leg) {
    constexpr double apart = 0.4, rounding = 1e-6;
    CHECK_MESSAGE(legs.size() == crossing_legs_wanted, "The movers locked");
    for (const auto &leg : legs) {
        CAPTURE(leg.pressed);
        CHECK_MESSAGE(leg.between_arrivals < (leg.pressed ? press_leg : apart) + rounding,
                      "A leg left movers behind");
    }
    CHECK(s.motion().collisions() == 0);
    CHECK(s.motion().contact_ticks() == 0);
}

void check_crossing_after_presses(unsigned steps_per_second, double press_leg) {
    constexpr std::uint64_t every = 97, last_press = 1600;
    std::ptrdiff_t pressed_under_way = 0;
    for (std::uint64_t at = every; at <= last_press; at += every) {
        CAPTURE(at);
        auto s = h_crossing_on_the_new_default(MotionSettings{}.steps_per_second);
        const auto legs = crossing_legs(s, [&](Simulation &run) {
            if (run.ticks() != at)
                return false;
            auto motion = run.motion_settings();
            motion.steps_per_second = steps_per_second;
            run.configure_motion(motion);
            return true;
        });
        REQUIRE(s.motion_settings().steps_per_second == steps_per_second);
        check_crossing(s, legs, press_leg);
        pressed_under_way += std::ranges::count_if(legs, &CrossingLeg::pressed);
    }
    CHECK(pressed_under_way > 7);
}
}

TEST_CASE("the h-crossing scene swaps its corners at STEP 50 and 25 from the start") {
    for (const unsigned steps_per_second : {50U, 25U}) {
        CAPTURE(steps_per_second);
        auto s = h_crossing_on_the_new_default(steps_per_second);
        const auto legs = crossing_legs(s);
        CHECK(std::ranges::none_of(legs, &CrossingLeg::pressed));
        check_crossing(s, legs, 0);
    }
}

TEST_CASE("the h-crossing scene goes on swapping after a press of STEP 50 under way") {
    check_crossing_after_presses(50, 0.4);
}

TEST_CASE("the h-crossing scene goes on swapping after a press of STEP 25 under way") {
    check_crossing_after_presses(25, 0.65);
}

TEST_CASE("a restarting scene is due once its movers have stood still for the pause") {
    const auto file = i4sim::test::showcase_blueprint("corridor-recovery");
    const auto scenario = load_scenario(file);
    REQUIRE(scenario);
    REQUIRE(scenario->repeat == ScenarioRepeat::restart);
    Simulation s(load_blueprint(file));
    apply_scenario(*scenario, s);
    CHECK_FALSE_MESSAGE((s.shuttle().contains(0) || s.shuttle().contains(1)),
                        "A restarting scene must not shuttle");
    s.run();
    RestartTimer timer;
    const auto settled = [&] {
        return std::all_of(s.fleet().movers.begin(), s.fleet().movers.end(),
                           [](const Mover &m) { return m.lifecycle == MoverLifecycle::idle; });
    };
    bool retreated = false;
    while (!settled() && s.ticks() < 20000) {
        s.tick();
        retreated = retreated || s.traffic().corridor_recoveries() > 0;
        REQUIRE_FALSE_MESSAGE(timer.due(s), "Restart due while a mover is under way");
    }
    REQUIRE_MESSAGE(settled(), "The corridor-recovery scene did not settle");
    CHECK_MESSAGE(retreated, "The scene did not show its corridor retreat");
    const auto arrival = s.ticks();
    CHECK_FALSE(timer.due(s));
    while (s.ticks() < arrival + shuttle_pause_steps - 1) {
        s.tick();
        REQUIRE_FALSE_MESSAGE(timer.due(s), "Restart due before the pause ended");
    }
    s.tick();
    CHECK(timer.due(s));
    CHECK(s.motion().collisions() == 0);
}

TEST_CASE("an invalid scenario is rejected with its cause") {
    const auto dir = std::filesystem::temp_directory_path() / "kinetra-i4sim-regression";
    std::filesystem::create_directories(dir);
    const auto with_scenario = [&](const std::string &scenario) {
        auto text = std::ifstream(i4sim::test::showcase_blueprint("junction-crossing"));
        auto json = std::string(std::istreambuf_iterator<char>(text), {});
        json = json.substr(0, json.find("\"scenario\"")) + "\"scenario\": " + scenario + "}";
        const auto file = dir / "scenario.json";
        std::ofstream(file) << json;
        return file;
    };
    const auto load_error = [](const std::filesystem::path &file) {
        try {
            load_scenario(file);
        } catch (const std::runtime_error &e) {
            return std::string(e.what());
        }
        return std::string();
    };
    const auto apply_error = [](const std::filesystem::path &file) {
        Simulation simulation(load_blueprint(file));
        try {
            apply_scenario(*load_scenario(file), simulation);
        } catch (const std::runtime_error &e) {
            return std::string(e.what());
        }
        return std::string();
    };
    const auto unknown_key = with_scenario(R"({"motion": {"junctionTrafic": true}})");
    CHECK(load_error(unknown_key).find("Unknown property in scenario.motion: junctiontrafic") !=
          std::string::npos);
    CHECK(load_error(unknown_key).find("scenario.json") != std::string::npos);
    CHECK(load_error(with_scenario(R"({"motion": {"profile": "fast"}})")).find("Unknown profile: fast") !=
          std::string::npos);
    CHECK(load_error(with_scenario(R"({"workload": 0})")).find("workload must be true or false") !=
          std::string::npos);
    CHECK(load_error(with_scenario(R"({"repeat": true})")).find("scenario.repeat must be a string") !=
          std::string::npos);
    CHECK(load_error(with_scenario(R"({"repeat": "forever"})")).find("Unknown repeat: forever") !=
          std::string::npos);
    CHECK(load_error(with_scenario(R"({"goals": [{"mover": "west", "position": {"x": 1, "y": 2, "z": 3}}]})"))
              .find("Unknown property in scenario.goals[].position: z") != std::string::npos);
    CHECK(apply_error(with_scenario(R"({"goals": [{"mover": "south", "position": {"x": 700, "y": 700}}]})"))
              .find("names no mover: south") != std::string::npos);
    CHECK(apply_error(with_scenario(R"({"goals": [{"mover": "west", "position": {"x": 300, "y": 300}}]})"))
              .find("rejected for mover west") != std::string::npos);
    const auto loaded = load_scenario(with_scenario(R"({"Motion": {"Profile": "Original"}})"));
    REQUIRE(loaded);
    CHECK(loaded->motion.profile == SteeringProfile::original);
    CHECK(loaded->workload);
    CHECK(loaded->repeat == ScenarioRepeat::none);
    const auto restarting = load_scenario(with_scenario(R"({"Repeat": "Restart"})"));
    REQUIRE(restarting);
    CHECK(restarting->repeat == ScenarioRepeat::restart);
    CHECK(loaded->motion.path_planning);
    CHECK_FALSE(loaded->motion.make_way);
    CHECK_FALSE(loaded->motion.departure_check);
    CHECK_FALSE(loaded->motion.right_of_way);
    CHECK(loaded->motion.speed == MotionSettings{}.speed);
    CHECK(load_error(with_scenario(R"({"motion": {"pathPlanning": "no"}})"))
              .find("pathplanning must be true or false") != std::string::npos);
    CHECK(load_error(with_scenario(R"({"motion": {"speed": 0}})")).find("speed must be a positive number") !=
          std::string::npos);
    CHECK(load_error(with_scenario(R"({"motion": {"force": "soft"}})"))
              .find("force must be a positive number") != std::string::npos);
    CHECK(load_error(with_scenario(R"({"motion": {"horizon": 5.125}})"))
              .find("horizon must be at most 1024 steps") != std::string::npos);
    CHECK(load_error(with_scenario(R"({"motion": {"stepsPerSecond": 1600, "horizon": 0.640625}})"))
              .find("horizon must be at most 1024 steps") != std::string::npos);
    CHECK(load_error(with_scenario(R"({"motion": {"stepsPerSecond": 0}})"))
              .find("stepsPerSecond must be a whole number from 1 to 100000") != std::string::npos);
    CHECK(load_error(with_scenario(R"({"motion": {"stepsPerSecond": 200.5}})"))
              .find("stepsPerSecond must be a whole number") != std::string::npos);
    CHECK(load_error(with_scenario(R"({"motion": {"stepsPerSecond": 100001}})"))
              .find("stepsPerSecond must be a whole number") != std::string::npos);
    const auto tuned = load_scenario(with_scenario(
        R"({"motion": {"PathPlanning": false, "Speed": 500, "Force": 10000, "Horizon": 0.16, "StepsPerSecond": 400,
                       "MakeWay": true, "DepartureCheck": true, "RightOfWay": true}})"));
    REQUIRE(tuned);
    CHECK_FALSE(tuned->motion.path_planning);
    CHECK(tuned->motion.make_way);
    CHECK(tuned->motion.departure_check);
    CHECK(tuned->motion.right_of_way);
    Simulation with_policy(crossing_fixture());
    apply_scenario(*tuned, with_policy);
    CHECK(with_policy.motion_settings().make_way);
    CHECK(with_policy.motion_settings().departure_check);
    CHECK(with_policy.motion_settings().right_of_way);
    CHECK(load_error(with_scenario(R"({"motion": {"makeWay": 1}})")).find("makeway must be true or false") !=
          std::string::npos);
    CHECK(load_error(with_scenario(R"({"motion": {"departureCheck": "yes"}})"))
              .find("departurecheck must be true or false") != std::string::npos);
    CHECK(tuned->motion.speed == 500);
    CHECK(tuned->motion.acceleration_limit == 10000);
    CHECK(tuned->motion.horizon == 0.16);
    CHECK(tuned->motion.steps_per_second == 400);
    CHECK(with_policy.motion_settings().steps_per_second == 400);
}

TEST_CASE("every bundled blueprint expands its groups and starts paused" * doctest::test_suite("long")) {
    for (const auto &file : discover_blueprints(default_blueprint_directory())) {
        CAPTURE(file);
        const auto b = load_blueprint(file);
        Simulation simulation(b);
        CHECK_MESSAGE((!simulation.fleet().movers.empty() && !simulation.production().producers().empty()),
                      "Blueprint groups were not expanded");
        CHECK_MESSAGE(simulation.state() == RunState::paused, "Blueprint must start paused");
        simulation.set_workload(false);
        simulation.run();
        for (int i = 0; i < 20; ++i)
            simulation.tick();
    }
}

TEST_CASE("the test-environment blueprint and mover models keep their original semantics") {
    const auto environment = load_blueprint(i4sim::test::fixture_blueprint("test-environment"));
    CHECK_MESSAGE((environment.movers.size() == 11 && environment.producers.size() == 4 &&
                   environment.cell_size.x == 240),
                  "Original blueprint semantics changed");
    CHECK_MESSAGE((environment.producers[0].id == "Kuka_1" && environment.producers[3].rectangular),
                  "IDs or rectangular producer lost");
    CHECK_MESSAGE(
        (mover_spec(Model::apm4350).dimension.y == 235 && mover_spec(Model::apm4550).payload == 4.5f),
        "Mover models changed");
}

TEST_CASE("both product recipes complete with the original production timing") {
    for (const auto kind : {ProductKind::trimmer, ProductKind::personalized}) {
        CAPTURE(kind);
        Simulation simulation(fixture());
        simulation.set_workload(false);
        simulation.advance(5);
        CHECK_MESSAGE(simulation.ticks() == 0, "Paused simulation advanced");
        simulation.add_product(kind);
        simulation.run();
        for (int i = 0; i < 30000 && !simulation.production().completed(); ++i)
            simulation.tick();
        INFO(recipe_diagnostics(simulation));
        CHECK_MESSAGE(
            (simulation.production().completed() == 1 && simulation.production().products().empty()),
            "Full local product recipe did not complete");
        const auto count = recipe(kind).size();
        CHECK_MESSAGE(
            (simulation.fleet().movers[0].interactions == count && !simulation.fleet().movers[0].product),
            "Mover not released after recipe completion");
        std::uint64_t processing = 0;
        for (const auto &p : simulation.production().producers())
            processing += p.processing_ticks;
        CHECK_MESSAGE(processing == count * 1000,
                      "Production duration differs from original 1000 ticks per interaction");
    }
}

TEST_CASE("the test environment's workload completes recipes within producer queue capacity" *
          doctest::test_suite("long")) {
    const auto environment = load_blueprint(i4sim::test::fixture_blueprint("test-environment"));
    Simulation factory(environment, 42);
    factory.run();
    for (int tick = 0; tick < production_checkpoint_ticks; ++tick)
        factory.tick();
    const auto completed_at_checkpoint = factory.production().completed();
    CHECK(completed_at_checkpoint >= 5);
    for (int tick = production_checkpoint_ticks; tick < long_run_ticks; ++tick)
        factory.tick();
    INFO(workload_diagnostics(factory));
    CHECK(factory.ticks() == long_run_ticks);
    CHECK_MESSAGE(factory.production().completed() > completed_at_checkpoint,
                  "The test environment stopped completing recipes after the production checkpoint");
    for (const auto &producer : factory.production().producers())
        CHECK_MESSAGE(producer.queue.size() <= environment.producer_max_queue,
                      "Producer queue capacity exceeded");
}

TEST_CASE("the 3840x2400 factory exercises route recovery and completes products" *
          doctest::test_suite("long")) {
    check_large_factory_recovery("3840x2400.json");
}

TEST_CASE("the 8640x4800 factory exercises route recovery and completes products" *
          doctest::test_suite("long")) {
    check_large_factory_recovery("8640x4800.json");
}

TEST_CASE("a blocked producer pauses its recipe and resumes it") {
    Simulation blocked(fixture());
    blocked.set_workload(false);
    blocked.add_product(ProductKind::trimmer);
    blocked.run();
    for (int i = 0; i < 5000 && blocked.production().producers()[0].remaining == 0; ++i)
        blocked.tick();
    REQUIRE_MESSAGE(blocked.production().producers()[0].remaining > 0, "Fixture never started production");
    blocked.toggle_producer(0);
    const auto remaining = blocked.production().producers()[0].remaining;
    for (int i = 0; i < 30; ++i)
        blocked.tick();
    CHECK_MESSAGE(blocked.production().producers()[0].remaining == remaining,
                  "Blocked producer kept processing");
    blocked.toggle_producer(0);
    for (int i = 0; i < 30000 && !blocked.production().completed(); ++i)
        blocked.tick();
    CHECK_MESSAGE(blocked.production().completed() == 1, "Blocked producer could not resume its recipe");
}

TEST_CASE("a product that found every producer blocked is scheduled in the tick after one opens") {
    Simulation simulation(fixture());
    simulation.set_workload(false);
    for (std::size_t i = 0; i < simulation.production().producers().size(); ++i)
        simulation.toggle_producer(i);
    simulation.add_product(ProductKind::trimmer);
    simulation.run();
    for (int tick = 0; tick < 20; ++tick)
        simulation.tick();
    REQUIRE(simulation.production().products().size() == 1);
    REQUIRE(simulation.production().products()[0].state == ProductState::waiting);
    REQUIRE_FALSE(simulation.production().products()[0].producer);
    simulation.toggle_producer(1);
    simulation.tick();
    CHECK_FALSE(simulation.production().products()[0].producer);
    simulation.toggle_producer(0);
    simulation.tick();
    CHECK(simulation.production().products()[0].producer == 0u);
    CHECK(simulation.production().products()[0].mover == 0u);
    CHECK(simulation.production().products()[0].state == ProductState::transporting);
}

TEST_CASE("a product that found every queue full takes the place a completed product leaves") {
    auto blueprint = fixture();
    blueprint.producer_max_queue = 1;
    blueprint.movers.push_back({"APM4220_2", Model::apm4220, {300, 900}});
    Simulation simulation(blueprint);
    simulation.set_workload(false);
    simulation.toggle_producer(1);
    const auto first = simulation.add_product(ProductKind::trimmer);
    const auto second = simulation.add_product(ProductKind::trimmer);
    simulation.run();
    const auto &manuel = simulation.production().producers()[3];
    bool waited = false;
    for (int tick = 0; tick < 30000 && simulation.production().completed() == 0; ++tick) {
        simulation.tick();
        for (const auto &product : simulation.production().products())
            waited = waited || (product.id == second && product.step == 2 && !product.producer &&
                                manuel.product == first);
    }
    INFO(recipe_diagnostics(simulation));
    REQUIRE(simulation.production().completed() == 1);
    REQUIRE_MESSAGE(waited, "The second product never waited for the Manuel's full queue");
    REQUIRE(manuel.queue.size() == 1);
    CHECK(manuel.queue.front() == second);
    for (int tick = 0; tick < 30000 && simulation.production().completed() < 2; ++tick)
        simulation.tick();
    CHECK(simulation.production().completed() == 2);
}

TEST_CASE("a search that found a free producer and chose none is repeated in the next tick") {
    const auto blueprint = fixture();
    const Simulation built(blueprint);
    const detail::FloorPlan floor(blueprint);
    detail::Fleet fleet;
    fleet.movers = built.fleet().movers;
    fleet.progress.resize(fleet.movers.size());
    fleet.max_half = fleet.movers[0].body.half_extents;
    detail::Traffic traffic(floor);
    detail::PredictivePassing passing;
    detail::EventLog log;
    const auto step = detail::per_tick_settings(built.motion_settings());
    detail::Goals goals{floor, fleet, traffic, passing, log, step, 0};
    detail::Production production(blueprint, 42);
    production.add_product(ProductKind::trimmer, fleet.movers.size(), 0);
    const auto &product = production.products()[0];
    production.update(goals);
    REQUIRE(product.producer == 0u);
    REQUIRE(product.mover == 0u);
    production.toggle_producer(0);
    production.update(goals);
    REQUIRE(product.state == ProductState::waiting);
    REQUIRE_FALSE(product.producer);
    REQUIRE(product.mover == 0u);
    production.toggle_producer(0);
    const auto home = fleet.movers[0].body.position;
    fleet.movers[0].body.position.x = std::numeric_limits<float>::infinity();
    production.update(goals);
    REQUIRE_FALSE(product.producer);
    fleet.movers[0].body.position = home;
    production.update(goals);
    CHECK(product.producer == 0u);
}

namespace {
detail::Fleet parked_fleet(const Blueprint &blueprint, const detail::FloorPlan &floor) {
    const Simulation built(blueprint);
    detail::Fleet fleet;
    fleet.movers = built.fleet().movers;
    fleet.progress.resize(fleet.movers.size());
    for (const auto &m : fleet.movers) {
        fleet.max_half.x = std::max(fleet.max_half.x, m.body.half_extents.x);
        fleet.max_half.y = std::max(fleet.max_half.y, m.body.half_extents.y);
    }
    std::vector<Vec2> goals;
    for (const auto &p : blueprint.producers)
        goals.push_back(floor.processing_goal(p.processing_position));
    for (std::size_t i = 0; i < fleet.movers.size(); ++i)
        fleet.enclosed.push_back(detail::enclosed(floor, fleet, i, goals));
    return fleet;
}
}

TEST_CASE("the movers test-environment's parking block shuts in have enclosed parking places") {
    const auto blueprint = load_blueprint(i4sim::test::fixture_blueprint("test-environment"));
    const detail::FloorPlan floor(blueprint);
    const auto fleet = parked_fleet(blueprint, floor);
    REQUIRE(fleet.movers.size() == 11);
    for (std::size_t i = 0; i < fleet.movers.size(); ++i) {
        CAPTURE(fleet.movers[i].definition.id);
        CHECK(fleet.enclosed[i] == (i < 3));
    }
    CHECK_FALSE(detail::enclosed(floor, fleet, 0, {}));
}

TEST_CASE("a mover is enclosed when no goal has a route, on floors cut into rooms") {
    int enclosed = 0, open = 0;
    for (const float scale : {1.f, 1e4f, 1e7f})
        for (std::uint32_t seed = 1; seed <= 40; ++seed) {
            CAPTURE(scale);
            CAPTURE(seed);
            auto blueprint = i4sim::test::room_floor(seed, scale);
            const detail::FloorPlan floor(blueprint);
            const Simulation simulation(blueprint);
            CHECK(simulation.fleet().enclosed == parked_fleet(blueprint, floor).enclosed);
            for (const bool flag : simulation.fleet().enclosed)
                ++(flag ? enclosed : open);
            blueprint.producers.clear();
            CHECK(Simulation(blueprint).fleet().enclosed ==
                  std::vector<bool>(blueprint.movers.size(), false));
        }
    CHECK(enclosed > 50);
    CHECK(open > 50);
}

TEST_CASE("a mover too small to matter on its floor still slips between two walls that meet in a corner") {
    const auto enclosed = [](float cell) -> bool {
        Blueprint blueprint;
        blueprint.name = "corner";
        blueprint.time_cap = 18000;
        blueprint.dimension = {4 * cell, 4 * cell};
        blueprint.cell_size = {cell, cell};
        blueprint.mover_max_extent = 235;
        blueprint.producer_max_queue = 2;
        blueprint.zones = {{"right", {cell, 0}, {cell, cell}}, {"above", {0, cell}, {cell, cell}}};
        blueprint.movers = {{"APM4220_1", Model::apm4220,
                             Vec2{cell / 2, cell / 2} - mover_spec(Model::apm4220).dimension / 2}};
        blueprint.producers = {{"KUKA_1",
                                Model::kuka,
                                {3.5f * cell, 3.5f * cell},
                                Vec2{1.5f * cell, 1.5f * cell} - Vec2{117.5f, 117.5f}}};
        const Simulation simulation(blueprint);
        const detail::FloorPlan floor(blueprint);
        CHECK(simulation.fleet().enclosed == parked_fleet(blueprint, floor).enclosed);
        return simulation.fleet().enclosed[0];
    };
    CHECK(enclosed(240));
    CHECK_FALSE(enclosed(240e7f));
}

TEST_CASE("an order takes the cheapest mover with a route, on floors cut into rooms") {
    int taken = 0, waiting = 0;
    for (std::uint32_t seed = 1; seed <= 100; ++seed) {
        CAPTURE(seed);
        const auto blueprint = i4sim::test::room_floor(seed);
        const detail::FloorPlan floor(blueprint);
        auto fleet = parked_fleet(blueprint, floor);
        detail::Traffic traffic(floor);
        detail::PredictivePassing passing;
        detail::EventLog log;
        MotionSettings settings;
        settings.numerics.route_ties_by_travel = seed % 4 < 2;
        const auto step = detail::per_tick_settings(settings);
        detail::Goals goals{floor, fleet, traffic, passing, log, step, 0};
        detail::Production production(blueprint, 42);
        production.add_product(seed % 5 == 0 ? ProductKind::personalized : ProductKind::trimmer,
                               fleet.movers.size(), 0);
        const auto before = fleet;
        production.update(goals);
        const auto &product = production.products()[0];
        REQUIRE(product.producer);
        const auto goal = floor.processing_goal(blueprint.producers[*product.producer].processing_position);
        std::optional<std::pair<float, std::size_t>> cheapest;
        for (std::size_t i = 0; i < before.movers.size(); ++i) {
            const std::pair cost{kinetra::distance(before.movers[i].body.position, goal) +
                                     (before.parks_enclosed(i) ? floor.mover_max_extent() : 0),
                                 i};
            if ((!cheapest || cost < *cheapest) &&
                !detail::plan_route(floor, before, step, i, goal, true).empty())
                cheapest = cost;
        }
        CHECK(product.mover == (cheapest ? std::optional{cheapest->second} : std::nullopt));
        ++(cheapest ? taken : waiting);
    }
    CHECK(taken > 10);
    CHECK(waiting > 10);
}

TEST_CASE("an order that waits behind a wall takes the first mover that comes to its side") {
    const auto blueprint = i4sim::test::walled_floor(12, 9);
    const detail::FloorPlan floor(blueprint);
    auto fleet = parked_fleet(blueprint, floor);
    detail::Traffic traffic(floor);
    detail::PredictivePassing passing;
    detail::EventLog log;
    const auto step = detail::per_tick_settings(MotionSettings{});
    detail::Goals goals{floor, fleet, traffic, passing, log, step, 0};
    detail::Production production(blueprint, 42);
    production.add_product(ProductKind::trimmer, fleet.movers.size(), 0);
    const auto &product = production.products()[0];
    production.update(goals);
    REQUIRE(product.producer);
    REQUIRE_FALSE(product.mover);
    fleet.movers[7].body.position =
        floor.processing_goal(blueprint.producers[*product.producer].processing_position);
    production.update(goals);
    CHECK(product.mover == 7u);
}

namespace {
constexpr float room_cell = 240;
Vec2 room_place(int column, int row) {
    return Vec2{float(column) + 0.5f, float(row) + 0.5f} * room_cell;
}
Blueprint two_rooms(std::optional<int> door = {}) {
    Blueprint floor;
    floor.name = "two rooms";
    floor.time_cap = 18000;
    floor.dimension = {15 * room_cell, 5 * room_cell};
    floor.cell_size = {room_cell, room_cell};
    floor.mover_max_extent = 235;
    floor.producer_max_queue = 2;
    for (int row = 0; row < 5; ++row)
        if (row != door)
            floor.zones.push_back(
                {"wall_" + std::to_string(row), {7 * room_cell, float(row) * room_cell}, floor.cell_size});
    return floor;
}
void add_room_mover(Blueprint &floor, int column, int row) {
    floor.movers.push_back({"mover_" + std::to_string(floor.movers.size()), Model::apm4220,
                            room_place(column, row) - mover_spec(Model::apm4220).dimension / 2});
}
void add_room_station(Blueprint &floor, int column) {
    const Vec2 half_extent{117.5f, 117.5f};
    floor.producers.push_back({"station_" + std::to_string(floor.producers.size()), Model::kuka,
                               room_place(column, 0), room_place(column, 2) - half_extent});
}
Simulation order_run(const Blueprint &floor, int orders) {
    Simulation simulation(floor);
    simulation.set_workload(false);
    for (int order = 0; order < orders; ++order)
        simulation.add_product(ProductKind::trimmer);
    simulation.run();
    return simulation;
}
std::vector<std::optional<std::size_t>> order_movers(const Simulation &simulation) {
    std::vector<std::optional<std::size_t>> movers;
    for (const auto &product : simulation.production().products())
        movers.push_back(product.mover);
    return movers;
}
}

TEST_CASE("the orders of one tick each take the nearest free mover on their station's side of a wall") {
    auto floor = two_rooms();
    add_room_station(floor, 6);
    add_room_station(floor, 8);
    add_room_mover(floor, 14, 4);
    add_room_mover(floor, 0, 4);
    add_room_mover(floor, 10, 2);
    add_room_mover(floor, 4, 2);
    auto simulation = order_run(floor, 4);
    simulation.tick();
    CHECK(order_movers(simulation) == std::vector<std::optional<std::size_t>>{3, 2, 1, 0});
}

TEST_CASE("an order that waits behind a closed aisle takes a mover once the aisle opens") {
    auto floor = two_rooms(2);
    add_room_station(floor, 13);
    add_room_mover(floor, 0, 2);
    auto simulation = order_run(floor, 1);
    const auto door = std::size_t(simulation.floor_plan().grid().cell(room_place(7, 2)));
    REQUIRE(simulation.disrupt({DisruptionKind::aisle_block, door, true}));
    for (int tick = 0; tick < 50; ++tick)
        simulation.tick();
    CHECK(order_movers(simulation) == std::vector<std::optional<std::size_t>>{std::nullopt});
    REQUIRE(simulation.disrupt({DisruptionKind::aisle_block, door, false}));
    simulation.tick();
    CHECK(order_movers(simulation) == std::vector<std::optional<std::size_t>>{0});
}

TEST_CASE("a full floor whose stations no mover reaches starts and runs" * doctest::timeout(20)) {
    Simulation simulation(i4sim::test::walled_floor(500, 337));
    CHECK(simulation.fleet().enclosed == std::vector<bool>(500, true));
    simulation.set_workload(true);
    simulation.run();
    for (int tick = 0; tick < 50; ++tick)
        simulation.tick();
    REQUIRE(simulation.production().products().size() == 50);
    CHECK(std::ranges::none_of(simulation.production().products(),
                               [](const Product &product) { return product.mover.has_value(); }));
}

TEST_CASE("a mover with a product waits clear of an enclosed parking place and of the processing goal") {
    const auto blueprint = load_blueprint(i4sim::test::fixture_blueprint("test-environment"));
    const detail::FloorPlan floor(blueprint);
    auto fleet = parked_fleet(blueprint, floor);
    detail::Traffic traffic(floor);
    detail::PredictivePassing passing;
    detail::EventLog log;
    const auto step = detail::per_tick_settings(MotionSettings{});
    const detail::Goals goals{floor, fleet, traffic, passing, log, step, 0};
    const auto kuka = floor.processing_goal(blueprint.producers[0].processing_position);
    auto &inner = fleet.movers[0];
    auto &outer = fleet.movers[4];
    REQUIRE(fleet.enclosed[0]);
    REQUIRE_FALSE(fleet.enclosed[4]);
    CHECK(goals.holding_position(inner, kuka) == inner.parking);
    CHECK(goals.holding_position(outer, kuka) == outer.parking);
    inner.product = 1;
    outer.product = 2;
    CHECK(goals.holding_position(outer, kuka) == outer.parking);
    const auto hold = goals.holding_position(inner, kuka);
    CHECK(hold != inner.parking);
    CHECK(kinetra::distance(hold, kuka) >=
          kinetra::length(inner.body.half_extents + fleet.max_half) + 2 * floor.mover_max_extent());
    CHECK_FALSE(floor.processing_cell(floor.grid().cell(hold)));
}

TEST_CASE("a mover waits for its producer outside a passage one cell wide") {
    const auto blueprint = load_blueprint(default_blueprint_directory() / "4320x2400.json");
    const detail::FloorPlan floor(blueprint);
    auto fleet = parked_fleet(blueprint, floor);
    const auto enclosed = std::find(fleet.enclosed.begin(), fleet.enclosed.end(), true);
    REQUIRE(enclosed != fleet.enclosed.end());
    auto &mover = fleet.movers[std::size_t(enclosed - fleet.enclosed.begin())];
    mover.product = 1;
    detail::Traffic traffic(floor);
    detail::PredictivePassing passing;
    detail::EventLog log;
    {
        const MotionSettings settings;
        const auto step = detail::per_tick_settings(settings);
        const detail::Goals goals{floor, fleet, traffic, passing, log, step, 0};
        int in_passage = 0;
        for (const auto &producer : blueprint.producers) {
            const auto hold =
                goals.holding_position(mover, floor.processing_goal(producer.processing_position));
            in_passage += floor.passage_cell(floor.grid().cell(hold));
        }
        CHECK(in_passage == 0);
    }
}

TEST_CASE("a passage cell is free and closed on both sides along one axis") {
    const auto blueprint = load_blueprint(default_blueprint_directory() / "4320x2400.json");
    const detail::FloorPlan floor(blueprint);
    CHECK(floor.passage_cell(floor.grid().cell({2280, 1320})));
    CHECK_FALSE(floor.passage_cell(floor.grid().cell({2280, 840})));
    CHECK_FALSE(floor.passage_cell(floor.grid().cell({2040, 1320})));
}

TEST_CASE("a place is behind the stations when every way to it leads over a station's place") {
    const detail::FloorPlan floor(load_blueprint(default_blueprint_directory() / "8640x4800.json"));
    std::vector<Vec2> behind;
    for (int cell = 0; cell < floor.grid().width() * floor.grid().height(); ++cell)
        if (floor.behind_stations(cell))
            behind.push_back(floor.grid().center(cell));
    CHECK(behind == std::vector<Vec2>{{480, 480}, {8160, 480}, {480, 4320}, {8160, 4320}});

    auto split = fixture();
    split.zones = {{"wall", {600, 0}, {100, split.dimension.y}}};
    const detail::FloorPlan parts(split);
    int cells = 0;
    for (int cell = 0; cell < parts.grid().width() * parts.grid().height(); ++cell) {
        cells += !parts.grid().blocked(cell);
        CHECK_FALSE(parts.behind_stations(cell));
    }
    CHECK(cells > 0);
    REQUIRE(kinetra::GridAreas(parts.grid()).count() == 2);
}

TEST_CASE("a mover that drives by its plan waits nowhere behind the stations") {
    const auto blueprint = load_blueprint(default_blueprint_directory() / "8640x4800.json");
    const detail::FloorPlan floor(blueprint);
    detail::Traffic traffic(floor);
    detail::PredictivePassing passing;
    detail::EventLog log;
    const auto parked = parked_fleet(blueprint, floor);
    for (const bool planned : {false, true}) {
        CAPTURE(planned);
        MotionSettings settings;
        settings.planning.reservations = planned;
        const auto step = detail::per_tick_settings(settings);
        auto fleet = parked;
        const detail::Goals goals{floor, fleet, traffic, passing, log, step, 0};
        const Vec2 near_the_corner = floor.grid().center(floor.grid().cell({480, 3360}));
        int behind = 0;
        for (std::size_t index = 0; index < 24; ++index) {
            auto &mover = fleet.movers[index];
            mover.product = std::uint64_t(index + 1);
            fleet.enclosed[index] = true;
            mover.destination = goals.holding_position(mover, near_the_corner);
            mover.body.position = mover.destination;
            behind += floor.behind_stations(floor.grid().cell(mover.destination));
        }
        CHECK(behind == (planned ? 0 : 1));
    }
}

TEST_CASE("a free mover at an enclosed parking place counts one mover length farther") {
    const auto allocated = [](float inner_x, WorkAssignment assignment) {
        auto blueprint = fixture();
        blueprint.movers = {{"outer", Model::apm4220, {1000, 700}},
                            {"inner", Model::apm4220, {inner_x, 700}}};
        const detail::FloorPlan floor(blueprint);
        auto fleet = parked_fleet(blueprint, floor);
        REQUIRE(fleet.enclosed == std::vector<bool>{false, false});
        fleet.enclosed = {false, true};
        detail::Traffic traffic(floor);
        detail::PredictivePassing passing;
        detail::EventLog log;
        MotionSettings motion;
        motion.planning.assignment = assignment;
        const auto step = detail::per_tick_settings(motion);
        detail::Goals goals{floor, fleet, traffic, passing, log, step, 0};
        detail::Production production(blueprint, 42);
        production.add_product(ProductKind::trimmer, fleet.movers.size(), 0);
        production.update(goals);
        const auto &product = production.products()[0];
        REQUIRE(product.producer == 0u);
        REQUIRE(product.mover);
        return *product.mover;
    };
    for (const auto assignment : {WorkAssignment::nearest, WorkAssignment::together}) {
        CAPTURE(int(assignment));
        CHECK(allocated(880, assignment) == 0u);
        CHECK(allocated(700, assignment) == 1u);
    }
}

TEST_CASE("a border contact is counted in a mover's first tick at a place and in every later one") {
    auto blueprint = fixture();
    blueprint.movers[0].position = {-10, 700};
    blueprint.movers.push_back({"APM4220_2", Model::apm4220, {1000, 700}});
    Simulation simulation(blueprint);
    simulation.set_workload(false);
    simulation.toggle_mover(0);
    simulation.run();
    const auto start = simulation.fleet().movers[0].body.position;
    std::uint64_t contact_ticks = 0;
    for (int tick = 0; tick < 4; ++tick) {
        simulation.tick();
        CAPTURE(tick);
        CHECK(simulation.motion().contact_ticks() == ++contact_ticks);
        CHECK(simulation.fleet().movers[0].contacting);
        CHECK(simulation.fleet().movers[0].body.position == start);
    }
    simulation.toggle_mover(0);
    float x = start.x;
    int moved = 0, rested = 0;
    for (int tick = 0; tick < 60; ++tick) {
        simulation.tick();
        CAPTURE(tick);
        CHECK(simulation.motion().contact_ticks() == ++contact_ticks);
        CHECK(simulation.fleet().movers[0].contacting);
        const float now = simulation.fleet().movers[0].body.position.x;
        CHECK(now >= x);
        (now > x ? moved : rested) += 1;
        x = now;
    }
    CHECK(moved > 5);
    CHECK(rested > 5);
    CHECK(x > start.x + 9.99f);
    CHECK(simulation.motion().collisions() == 1);
    CHECK_FALSE(simulation.fleet().movers[1].contacting);
}

TEST_CASE("seeded simulations are deterministic") {
    const auto a = seeded_run(), b = seeded_run();
    CHECK_MESSAGE((a.ticks() == b.ticks() && kinetra::distance(a.fleet().movers[0].body.position,
                                                               b.fleet().movers[0].body.position) == 0),
                  "Seeded simulation is not deterministic");
}

TEST_CASE("a blocked mover stays in place") {
    auto a = seeded_run();
    a.toggle_mover(0);
    const auto p = a.fleet().movers[0].body.position;
    for (int i = 0; i < 100; ++i)
        a.tick();
    CHECK_MESSAGE(kinetra::distance(p, a.fleet().movers[0].body.position) == 0, "Blocked mover still moves");
}

TEST_CASE("the time cap finishes the simulation") {
    auto limited = fixture();
    limited.time_cap = 3.0 / 200;
    Simulation cap(limited);
    cap.run();
    for (int i = 0; i < 10; ++i)
        cap.tick();
    CHECK_MESSAGE((cap.ticks() == 3 && cap.state() == RunState::finished), "Time cap ignored");
}

TEST_CASE("a manual goal stays manual until arrival and then returns the mover to the factory") {
    auto b = fixture();
    b.producers.clear();
    Simulation simulation(b);
    simulation.set_workload(false);
    const auto &mover = simulation.fleet().movers[0];
    CHECK((mover.lifecycle == MoverLifecycle::idle && mover.goal_source == GoalKind::automatic));
    REQUIRE(simulation.move_to(0, {1300, 800}));
    CHECK((mover.lifecycle == MoverLifecycle::moving && mover.goal_source == GoalKind::manual));
    REQUIRE(simulation.move_to(0, {1500, 800}));
    CHECK_MESSAGE(mover.goal_source == GoalKind::manual, "A second manual goal lost its origin");
    simulation.run();
    for (int tick = 0; tick < 5000 && mover.moving(); ++tick)
        simulation.tick();
    CHECK((mover.lifecycle == MoverLifecycle::idle && mover.goal_source == GoalKind::automatic));
}

TEST_CASE("a manual goal names the reason it is refused, held first, and changes nothing") {
    Simulation simulation(fixture());
    simulation.set_workload(false);
    const auto &mover = simulation.fleet().movers[0];
    const auto rejection = [&](Vec2 goal) { return simulation.move_to(0, goal).rejection; };
    CHECK(rejection({100, 100}) == GoalRejection::blocked);
    CHECK(rejection({-10, 800}) == GoalRejection::blocked);
    CHECK(rejection({2500, 800}) == GoalRejection::blocked);
    CHECK(simulation.shuttle(0, {100, 100}).rejection == GoalRejection::blocked);
    CHECK_FALSE(simulation.shuttle().contains(0));
    simulation.add_product(ProductKind::trimmer);
    simulation.single_step();
    REQUIRE(mover.product);
    const auto destination = mover.destination;
    CHECK(rejection({1300, 800}) == GoalRejection::carrying);
    simulation.toggle_mover(0);
    CHECK_MESSAGE(rejection({1300, 800}) == GoalRejection::held, "Held is reported before the product");
    CHECK(mover.destination == destination);
    CHECK(mover.goal_source == GoalKind::automatic);

    auto walled = fixture();
    walled.zones.push_back({"wall", {1400, 0}, {200, 1600}});
    Simulation west(walled);
    west.set_workload(false);
    CHECK(west.move_to(0, {2000, 800}).rejection == GoalRejection::unreachable);
    CHECK(west.fleet().movers[0].lifecycle == MoverLifecycle::idle);

    auto slot = fixture();
    slot.cell_size = {100, 100};
    slot.zones.push_back({"west of the slot", {1300, 0}, {100, 1600}});
    slot.zones.push_back({"east of the slot", {1500, 0}, {100, 1600}});
    Simulation narrow(slot);
    narrow.set_workload(false);
    CHECK(narrow.move_to(0, {1450, 800}).rejection == GoalRejection::no_room);
    CHECK(narrow.fleet().movers[0].lifecycle == MoverLifecycle::idle);
    CHECK(narrow.move_to(0, {1200, 800}));
}

TEST_CASE("a manual goal where the mover does not fit moves to the nearest point of its cell that fits") {
    Simulation simulation(fixture());
    simulation.set_workload(false);
    simulation.configure_motion(i4sim::test::with_plain_reciprocal());
    const auto &mover = simulation.fleet().movers[0];
    const float half = mover.body.half_extents.x;
    REQUIRE(half == doctest::Approx(56.5f));
    REQUIRE(simulation.move_to(0, {1100, 20}));
    CHECK(mover.destination == Vec2{1100, half});
    CHECK(mover.route.route().back() == mover.destination);
    CHECK(mover.goal_source == GoalKind::manual);
    REQUIRE(simulation.move_to(0, {250, 150}));
    CHECK(mover.destination == Vec2{200 + half, 150});
    REQUIRE(simulation.move_to(0, {210, 220}));
    CHECK(mover.destination == Vec2{210, 200 + half});
    const Vec2 far_end{1100, 1600 - half};
    REQUIRE(simulation.shuttle(0, {1100, 1590}));
    CHECK(mover.destination == far_end);
    const auto start = mover.body.position;
    simulation.run();
    for (int tick = 0; tick < 5000 && mover.destination != start; ++tick)
        simulation.tick();
    CHECK_MESSAGE(mover.destination == start, "The shuttle did not turn back");
    for (int tick = 0; tick < 5000 && mover.destination == start; ++tick)
        simulation.tick();
    CHECK_MESSAGE(mover.destination == far_end, "The shuttle's far end is not the fitted goal");
    CHECK(simulation.shuttle().contains(0));
}

TEST_CASE("under the guarantee a manual goal where the mover does not fit keeps 2 mm more from the wall") {
    Simulation simulation(fixture());
    simulation.set_workload(false);
    simulation.configure_motion(i4sim::test::new_default());
    const auto &mover = simulation.fleet().movers[0];
    std::size_t fitted = 0;
    const auto rests_at = [&](Vec2 goal, Vec2 place) {
        CAPTURE(goal.x);
        CAPTURE(goal.y);
        REQUIRE(simulation.move_to(0, goal));
        CAPTURE(mover.destination.x);
        CAPTURE(mover.destination.y);
        CHECK(kinetra::distance(mover.destination, place) < 0.05f);
        CHECK(mover.route.route().back() == mover.destination);
        CHECK(mover.goal_source == GoalKind::manual);
        fitted += mover.destination != goal;
    };
    rests_at({1100, 20}, {1100, 58.53f});
    rests_at({250, 150}, {258.51f, 150});
    rests_at({210, 220}, {210, 258.51f});
    rests_at({1100, 1590}, {1100, 1541.47f});
    CHECK(fitted == 4);
    simulation.run();
    for (int tick = 0; tick < 5000 && mover.moving(); ++tick)
        simulation.tick();
    CHECK(mover.lifecycle == MoverLifecycle::idle);
    CHECK(kinetra::distance(mover.body.position, mover.destination) < 1);
    CHECK(simulation.motion().border_contact_ticks() == 0);
}

TEST_CASE("the mover status follows the HUD priority") {
    auto b = fixture();
    Simulation simulation(b);
    simulation.set_workload(false);
    CHECK(mover_status(simulation.fleet().movers[0]) == MoverStatus::available);
    simulation.add_product(ProductKind::trimmer);
    simulation.single_step();
    REQUIRE(simulation.fleet().movers[0].product);
    CHECK(mover_status(simulation.fleet().movers[0]) == MoverStatus::allocated);
    simulation.toggle_mover(0);
    CHECK(mover_status(simulation.fleet().movers[0]) == MoverStatus::held);

    auto pair = passing_pair(passing_with_planner_off(), false);
    run_until_pair(pair);
    CHECK(mover_status(pair.fleet().movers[0]) == MoverStatus::passing_detour);
    pair.toggle_mover(0);
    CHECK_MESSAGE(mover_status(pair.fleet().movers[0]) == MoverStatus::held, "Held did not take priority");
}

TEST_CASE("run and pause move between the run states and the time cap finishes a run") {
    auto limited = fixture();
    limited.time_cap = 2.0 / 200;
    Simulation simulation(limited);
    simulation.set_workload(false);
    CHECK(simulation.state() == RunState::paused);
    simulation.tick();
    simulation.advance(1);
    CHECK_MESSAGE(simulation.ticks() == 0, "A paused simulation ran a tick");
    simulation.pause();
    CHECK(simulation.state() == RunState::paused);
    simulation.run();
    CHECK(simulation.running());
    simulation.run();
    CHECK(simulation.running());
    simulation.pause();
    CHECK(simulation.state() == RunState::paused);
    simulation.single_step();
    CHECK((simulation.state() == RunState::paused && simulation.ticks() == 1));
    simulation.single_step();
    CHECK_MESSAGE((simulation.state() == RunState::finished && simulation.ticks() == 2),
                  "The tick that reaches the cap did not finish the run");
    for (auto change : {&Simulation::run, &Simulation::pause, &Simulation::single_step}) {
        (simulation.*change)();
        CHECK(simulation.state() == RunState::finished);
    }
    simulation.tick();
    simulation.advance(1);
    CHECK_MESSAGE(simulation.ticks() == 2, "A finished simulation ran another tick");
    CHECK(simulation.interpolation() == 1);
}

TEST_CASE("a scenario that names a removed profile or safetyStop is refused by name") {
    const std::filesystem::path scene = "removed-names.json";
    const auto refused = [&](const std::string &motion) {
        std::ofstream(scene) << R"({"dimension": {"x": 960, "y": 960}, "movers": [], "producers": [],)"
                             << R"("scenario": {"motion": )" << motion << "}}";
        std::string message;
        try {
            (void)load_scenario(scene);
        } catch (const std::runtime_error &error) {
            message = error.what();
        }
        std::filesystem::remove(scene);
        return message;
    };
    for (const std::string profile : {"improved", "experimentalRvo", "experimental_rvo"})
        CHECK(refused(R"({"profile": ")" + profile + R"("})").find("Unknown profile: " + profile) !=
              std::string::npos);
    CHECK(refused(R"({"safetyStop": true})").find("Unknown property in scenario.motion: safetystop") !=
          std::string::npos);
    CHECK(refused(R"({"profile": "reciprocal"})").empty());
}

TEST_CASE("a scenario refuses a removed profile in any case and safetyStop with any value") {
    const std::filesystem::path scene = "removed-names-in-any-case.json";
    const auto refused = [&](const std::string &motion) {
        std::ofstream(scene) << R"({"dimension": {"x": 960, "y": 960}, "movers": [], "producers": [],)"
                             << R"("scenario": {"motion": )" << motion << "}}";
        std::string message;
        try {
            (void)load_scenario(scene);
        } catch (const std::runtime_error &error) {
            message = error.what();
        }
        std::filesystem::remove(scene);
        return message;
    };
    for (const std::string profile : {"Improved", "IMPROVED", "EXPERIMENTALRVO", "Experimental_RVO"}) {
        CAPTURE(profile);
        CHECK(refused(R"({"profile": ")" + profile + R"("})").find(profile) != std::string::npos);
    }
    for (const std::string motion :
         {R"({"safetyStop": false})", R"({"SAFETYSTOP": true})", R"({"safetystop": null})",
          R"({"profile": "original", "safetyStop": false})"}) {
        CAPTURE(motion);
        CHECK(refused(motion).find("safetystop") != std::string::npos);
    }
    for (const std::string profile : {"Original", "ORIGINAL", "Reciprocal", "RECIPROCAL"}) {
        CAPTURE(profile);
        CHECK(refused(R"({"profile": ")" + profile + R"("})").empty());
    }
}

TEST_CASE("changing motion settings while running equals pausing around the change") {
    for (const auto &motion : {plain_passing(), passing_with_planner_off()}) {
        CAPTURE(motion.path_planning);
        auto paused_change = passing_pair(motion, false);
        auto running_change = paused_change;
        for (int tick = 0; tick < 200; ++tick) {
            paused_change.tick();
            running_change.tick();
        }
        if (!motion.path_planning)
            REQUIRE(paused_change.passing().pairs() == 1);
        auto config = paused_change.motion_settings();
        config.profile = SteeringProfile::original;
        paused_change.pause();
        paused_change.configure_motion(config);
        paused_change.run();
        running_change.configure_motion(config);
        CHECK(running_change.running());
        for (int tick = 0; tick < 2000; ++tick) {
            paused_change.tick();
            running_change.tick();
            for (std::size_t i = 0; i < 2; ++i)
                REQUIRE(kinetra::distance(paused_change.fleet().movers[i].body.position,
                                          running_change.fleet().movers[i].body.position) == 0);
        }
    }
}

TEST_CASE("a run exports its summary") {
    auto a = seeded_run();
    a.toggle_mover(0);
    for (int i = 0; i < 100; ++i)
        a.tick();
    const auto text = a.summary();
    CHECK_MESSAGE(text.size() > 100, "Summary export missing");
    CHECK(text.ends_with("}\n"));
    const auto summary = nlohmann::json::parse(text);
    const auto report = i4sim::run_report(a);
    CHECK(summary["completed"] == report.completed);
    CHECK(summary["finished"] == report.finished);
    CHECK(summary["stallCount"] == report.stall_count);
    CHECK(summary["stalls"].size() == report.stalls.size());
    CHECK(summary["waitingShare"].get<double>() == doctest::Approx(report.waiting_share));
    CHECK(summary["throughput"]["binSeconds"] == report.throughput.bin_seconds);
    CHECK(summary["throughput"]["finished"].get<std::vector<std::uint32_t>>() == report.throughput.finished);
    CHECK(summary["presence"]["width"] == report.presence.width);
    CHECK(summary["presence"]["ticks"].get<std::vector<std::uint64_t>>() == report.presence.ticks);
    REQUIRE(summary["movers"].size() == report.movers.size());
    for (std::size_t i = 0; i < report.movers.size(); ++i) {
        CHECK(summary["movers"][i]["id"] == report.movers[i].id);
        CHECK(summary["movers"][i]["waitingSeconds"].get<double>() ==
              doctest::Approx(report.movers[i].waiting_seconds));
        CHECK(summary["movers"][i]["contactTicks"] == report.movers[i].contact_ticks);
    }
}

TEST_CASE("the run report adds up to the run: finished products, mover ticks, waiting and contacts") {
    Simulation run(i4sim::load_blueprint(i4sim::test::blueprint_directory() / "1680x960+.json"), 7);
    run.run();
    while (run.production().completed() < 3 && run.ticks() < 200000)
        run.tick();
    const auto report = i4sim::run_report(run);
    CHECK(report.ticks == run.ticks());
    CHECK(report.completed == run.production().completed());
    CHECK(report.completed >= 3);
    std::uint64_t finished = 0;
    for (const auto count : report.throughput.finished)
        finished += count;
    CHECK(finished == report.completed);
    CHECK(report.throughput.bin_seconds == i4sim::throughput_bin_seconds(run.time()));
    CHECK(report.throughput.finished.size() <= i4sim::most_throughput_bins + 1);
    std::uint64_t present = 0;
    for (const auto ticks : report.presence.ticks)
        present += ticks;
    CHECK(present == run.ticks() * run.fleet().movers.size());
    CHECK(report.presence.ticks.size() ==
          std::size_t(run.floor_plan().grid().width() * run.floor_plan().grid().height()));
    REQUIRE(report.movers.size() == run.fleet().movers.size());
    for (std::size_t i = 0; i < report.movers.size(); ++i) {
        CHECK(report.movers[i].waiting_seconds == run.waiting(i).total);
        CHECK(report.movers[i].contact_ticks == run.fleet().movers[i].collision_ticks);
    }
    CHECK(report.waiting_share >= 0);
    CHECK(report.waiting_share <= 1);
    const auto order = i4sim::most_waiting(report);
    CHECK(order.size() == std::min(i4sim::report_mover_count, report.movers.size()));
    for (std::size_t i = 1; i < order.size(); ++i)
        CHECK(report.movers[order[i - 1]].waiting_seconds >= report.movers[order[i]].waiting_seconds);
}

TEST_CASE("the throughput bin grows with the run so a report has at most its bins") {
    CHECK(i4sim::throughput_bin_seconds(0) == 10);
    CHECK(i4sim::throughput_bin_seconds(480) == 10);
    CHECK(i4sim::throughput_bin_seconds(481) == 30);
    CHECK(i4sim::throughput_bin_seconds(18000) == 900);
    CHECK(i4sim::throughput_bin_seconds(1e9) % 7200 == 0);
    CHECK(1e9 <= double(i4sim::throughput_bin_seconds(1e9)) * double(i4sim::most_throughput_bins));
}

TEST_CASE("the throughput bin is the smallest that fits a run of up to two days in the plot's bins") {
    constexpr std::array<unsigned, 8> choices{10, 30, 60, 300, 900, 1800, 3600, 7200};
    for (double seconds = 1; seconds <= 48.0 * 7200; seconds *= 1.37) {
        CAPTURE(seconds);
        const unsigned bin = i4sim::throughput_bin_seconds(seconds);
        const auto chosen = std::ranges::find(choices, bin);
        REQUIRE(chosen != choices.end());
        CHECK(std::ceil(seconds / bin) <= double(i4sim::most_throughput_bins));
        if (chosen != choices.begin())
            CHECK(std::ceil(seconds / *std::prev(chosen)) > double(i4sim::most_throughput_bins));
    }
}

TEST_CASE("the report of a run that has not ticked is empty and divides by nothing") {
    Simulation run(i4sim::load_blueprint(i4sim::test::blueprint_directory() / "1680x960+.json"), 7);
    const auto report = i4sim::run_report(run);
    CHECK(report.ticks == 0);
    CHECK(report.seconds == 0);
    CHECK_FALSE(report.finished);
    CHECK(report.completed == 0);
    CHECK(report.stall_count == 0);
    CHECK(report.stalls.empty());
    CHECK(report.waiting_share == 0);
    CHECK(report.throughput.bin_seconds == 10);
    CHECK(report.throughput.finished == std::vector<std::uint32_t>{0});
    CHECK(report.presence.ticks.size() ==
          std::size_t(report.presence.width) * std::size_t(report.presence.height));
    CHECK(std::ranges::all_of(report.presence.ticks, [](std::uint64_t ticks) { return ticks == 0; }));
    CHECK(report.movers.size() == run.fleet().movers.size());
}

TEST_CASE("most waiting lists the longest waiters first, ties in mover order, and never more than asked") {
    i4sim::RunReport report;
    for (const double waiting : {2.0, 5.0, 5.0, 1.0, 9.0})
        report.movers.push_back({.id = "m", .waiting_seconds = waiting});
    CHECK(i4sim::most_waiting(report, 3) == std::vector<std::size_t>{4, 1, 2});
    CHECK(i4sim::most_waiting(report, 0).empty());
    CHECK(i4sim::most_waiting(report, 99) == std::vector<std::size_t>{4, 1, 2, 0, 3});
    CHECK(i4sim::most_waiting(i4sim::RunReport{}).empty());
}

TEST_CASE("the throughput bins follow the run's clock when the step rate changes mid-run" *
          doctest::test_suite("long")) {
    Simulation run(i4sim::load_blueprint(i4sim::test::blueprint_directory() / "1680x960+.json"), 7);
    run.run();
    std::vector<double> finished_at;
    auto advance_until = [&](double seconds) {
        while (run.time() < seconds && run.running()) {
            const auto before = run.production().completed();
            run.tick();
            for (auto done = before; done < run.production().completed(); ++done)
                finished_at.push_back(run.time());
        }
    };
    advance_until(200);
    auto motion = run.motion_settings();
    motion.steps_per_second *= 2;
    run.configure_motion(motion);
    advance_until(400);
    REQUIRE(finished_at.size() >= 2);

    const auto report = i4sim::run_report(run);
    const double bin = report.throughput.bin_seconds;
    CHECK(bin == i4sim::throughput_bin_seconds(report.seconds));
    REQUIRE(report.throughput.finished.size() == std::size_t(std::ceil(report.seconds / bin - 1e-9)));
    std::vector<std::uint32_t> expected(report.throughput.finished.size(), 0);
    for (const double seconds : finished_at)
        ++expected[std::min(expected.size() - 1, std::size_t(std::ceil(seconds / bin - 1e-9)) - 1)];
    CHECK(report.throughput.finished == expected);
}

TEST_CASE("each tick keeps the time of the step rate it ran at, across step changes") {
    Simulation run(i4sim::load_blueprint(i4sim::test::blueprint_directory() / "1680x960+.json"), 7);
    run.run();
    auto motion = run.motion_settings();
    const auto rate = [&](unsigned steps) {
        motion.steps_per_second = steps;
        run.configure_motion(motion);
    };
    rate(200);
    for (int i = 0; i < 1000; ++i)
        run.tick();
    rate(400);
    rate(100);
    rate(400);
    for (int i = 0; i < 1000; ++i)
        run.tick();
    rate(100);
    for (int i = 0; i < 500; ++i)
        run.tick();
    CHECK(run.time_at(0) == 0);
    CHECK(run.time_at(500) == doctest::Approx(2.5));
    CHECK(run.time_at(1000) == doctest::Approx(5));
    CHECK(run.time_at(1400) == doctest::Approx(6));
    CHECK(run.time_at(2000) == doctest::Approx(7.5));
    CHECK(run.time_at(2500) == doctest::Approx(12.5));
    CHECK(run.time() == run.time_at(run.ticks()));

    std::stringstream stored;
    run.store(stored);
    const auto restored = Simulation::restored(stored);
    for (const std::uint64_t tick : {0u, 500u, 1000u, 1400u, 2000u, 2500u})
        CHECK(restored.time_at(tick) == run.time_at(tick));
}

TEST_CASE("the shown time is the moment between two ticks, across step changes and a restore") {
    Simulation run(corridor_fixture());
    start_corridor(run, false, {1900, 700}, {300, 700});
    auto motion = run.motion_settings();
    REQUIRE(motion.steps_per_second == 200);
    const auto rate = [&](unsigned steps) {
        motion.steps_per_second = steps;
        run.configure_motion(motion);
    };
    run.updates_per_second(128);
    run.advance(0.5 + 1.0 / 256);
    REQUIRE(run.ticks() == 64);
    REQUIRE(run.interpolation() == 0.5);
    CHECK(run.shown_time() == doctest::Approx(63.5 / 200).epsilon(1e-12));

    rate(100);
    CHECK(run.shown_time() == doctest::Approx(0.32).epsilon(1e-12));
    run.advance(1.0 / 128);
    REQUIRE(run.interpolation() == 0.5);
    CHECK(run.shown_time() == doctest::Approx(0.325).epsilon(1e-12));
    run.advance(1.0 / 128);
    CHECK(run.shown_time() == doctest::Approx(0.335).epsilon(1e-12));

    rate(400);
    rate(50);
    rate(400);
    CHECK(run.shown_time() == doctest::Approx(0.34).epsilon(1e-12));
    run.advance(1.0 / 128);
    REQUIRE(run.ticks() == 67);
    CHECK(run.shown_time() == doctest::Approx(0.34125).epsilon(1e-12));

    std::stringstream stored;
    run.store(stored);
    CHECK(Simulation::restored(stored).shown_time() == run.shown_time());

    run.pause();
    CHECK(run.shown_time() == doctest::Approx(0.3425).epsilon(1e-12));
    CHECK(run.shown_time() == run.time());
}

TEST_CASE("a stall detected after a step change shows its own moment, also after the next change") {
    Simulation standstill(corridor_fixture());
    start_corridor(standstill, false, {1900, 700}, {300, 700}, i4sim::test::with_planner_off());
    const auto rate = [&](unsigned steps) {
        auto motion = standstill.motion_settings();
        motion.steps_per_second = steps;
        standstill.configure_motion(motion);
    };
    REQUIRE(standstill.motion_settings().steps_per_second == 200);
    for (int tick = 0; tick < 100; ++tick)
        standstill.tick();
    rate(400);
    while (!standstill.stalls().details(0) && standstill.ticks() < 6000)
        standstill.tick();
    const auto stall = standstill.stalls().details(0);
    REQUIRE(stall);
    REQUIRE(stall->detected_at > 100);
    const auto detected =
        "AT " + kinetra::inspector_number(0.5 + double(stall->detected_at - 100) / 400) + " S";
    CHECK(inspection_value(inspect_mover(standstill, 0), "STALL DETECTED") == detected);
    rate(100);
    for (int tick = 0; tick < 10; ++tick)
        standstill.tick();
    REQUIRE(standstill.stalls().details(0));
    REQUIRE(standstill.stalls().details(0)->detected_at == stall->detected_at);
    CHECK(inspection_value(inspect_mover(standstill, 0), "STALL DETECTED") == detected);
}

TEST_CASE("a stall's clock time and length follow the step rate it ran at" * doctest::test_suite("long")) {
    Simulation run(i4sim::load_blueprint(i4sim::test::blueprint_directory() / "4320x2400.json"), 3);
    run.run();
    while (run.stalls().stall_count() < 4 && run.ticks() < 60000)
        run.tick();
    REQUIRE(run.stalls().stall_count() >= 4);
    auto motion = run.motion_settings();
    motion.steps_per_second *= 2;
    run.configure_motion(motion);
    const auto changed = run.ticks();
    while (run.stalls().stall_count() < 8 && run.ticks() < changed + 120000)
        run.tick();
    const auto report = i4sim::run_report(run);
    REQUIRE_FALSE(report.stalls.empty());
    bool across = false;
    for (const auto &stall : report.stalls) {
        CHECK(stall.started_seconds == run.time_at(stall.started));
        CHECK(stall.seconds ==
              doctest::Approx(run.time_at(stall.started + stall.ticks) - stall.started_seconds));
        across = across || stall.started + stall.ticks > changed;
    }
    CHECK(across);
}

TEST_CASE("past two days the throughput bin grows in steps of two hours and keeps the plot's bins") {
    const double longest = 7200.0 * double(i4sim::most_throughput_bins);
    CHECK(i4sim::throughput_bin_seconds(longest) == 7200);
    CHECK(i4sim::throughput_bin_seconds(longest + 1) == 14400);
    CHECK(i4sim::throughput_bin_seconds(2 * longest) == 14400);
    CHECK(i4sim::throughput_bin_seconds(2 * longest + 1) == 21600);
    for (const double seconds : {longest + 1, 3.5 * longest, 10 * longest})
        CHECK(seconds <=
              double(i4sim::throughput_bin_seconds(seconds)) * double(i4sim::most_throughput_bins));
}

TEST_CASE("the report's longest stalls are the run's longest, also after more stalls than it keeps" *
          doctest::test_suite("long")) {
    Simulation run(i4sim::load_blueprint(i4sim::test::blueprint_directory() / "4320x2400.json"), 3);
    run.configure_motion(i4sim::test::with_planner_off());
    run.record_events(true);
    run.run();
    while (run.stalls().stall_count() <= i4sim::detail::kept_stall_records + 16 && run.ticks() < 120000)
        run.tick();
    REQUIRE(run.stalls().stall_count() > i4sim::detail::kept_stall_records);

    std::vector<std::uint64_t> lengths;
    std::vector<std::optional<std::uint64_t>> open(run.fleet().movers.size());
    for (const auto &event : run.event_log().events()) {
        auto &started = open.at(event.movers[0]);
        if (event.kind == i4sim::EventKind::stall_started)
            started = event.tick;
        else if (event.kind == i4sim::EventKind::stall_ended && started) {
            lengths.push_back(event.tick - *started);
            started.reset();
        }
    }
    for (const auto &started : open)
        if (started)
            lengths.push_back(run.ticks() - *started);
    REQUIRE(lengths.size() == run.stalls().stall_count());
    std::ranges::sort(lengths, std::greater{});

    const auto report = i4sim::run_report(run);
    CHECK(report.stall_count == lengths.size());
    CHECK(report.stalls.size() == i4sim::detail::kept_stall_records);
    REQUIRE(report.stalls.size() >= i4sim::report_stall_count);
    for (std::size_t i = 0; i < i4sim::report_stall_count; ++i) {
        CAPTURE(i);
        CHECK(report.stalls[i].ticks == lengths[i]);
    }
    for (std::size_t i = 1; i < report.stalls.size(); ++i)
        CHECK(report.stalls[i - 1].ticks >= report.stalls[i].ticks);
}

TEST_CASE("an invalid blueprint is rejected with its file name") {
    const auto dir = std::filesystem::temp_directory_path() / "kinetra-i4sim-regression";
    std::filesystem::create_directories(dir);
    const auto invalid = dir / "invalid.json";
    {
        std::ofstream f(invalid);
        f << "{\"name\":\"bad\",\"dimension\":{\"X\":100,\"Y\":100},\"cellSize\":{\"X\":0,\"Y\":10}}";
    }
    bool rejected = false;
    try {
        load_blueprint(invalid);
    } catch (const std::runtime_error &e) {
        rejected = std::string(e.what()).find("invalid.json") != std::string::npos;
    }
    CHECK_MESSAGE(rejected, "Invalid blueprint was accepted or error lacks file context");
}

TEST_CASE("deeply nested JSON is an error, or an ignored field, and never overflows the stack" *
          doctest::test_suite("long")) {
    constexpr std::size_t depth = 1000000;
    const std::string deep = std::string(depth, '[') + std::string(depth, ']');
    const auto dir = std::filesystem::temp_directory_path() / "kinetra-i4sim-regression";
    std::filesystem::create_directories(dir);
    const auto nested = dir / "deeply-nested.json";
    std::ofstream(nested, std::ios::binary) << deep;
    CHECK_THROWS_AS(load_blueprint(nested), std::runtime_error);
    CHECK_FALSE(load_scenario(nested).has_value());
    CHECK_THROWS_AS(parse_motion_settings(deep, "nested"), std::runtime_error);

    const auto original = default_blueprint_directory() / "1680x960+.json";
    std::stringstream text;
    text << std::ifstream(original).rdbuf();
    const auto with_field = dir / "deep-field.json";
    std::ofstream(with_field, std::ios::binary) << "{\"unknown\": " << deep << "," << text.str().substr(1);
    const auto loaded = load_blueprint(with_field), expected = load_blueprint(original);
    CHECK(loaded.name == expected.name);
    CHECK(loaded.movers.size() == expected.movers.size());
    CHECK(loaded.producers.size() == expected.producers.size());
    CHECK_FALSE(load_scenario(with_field).has_value());
}

TEST_CASE("a station may stand outside the floor up to twice its size, with its processing place inside") {
    const auto dir = std::filesystem::temp_directory_path() / "kinetra-i4sim-regression";
    std::filesystem::create_directories(dir);
    const auto with_station = [&](const std::string &name, float y) {
        const auto file = dir / (name + ".json");
        std::ofstream(file) << R"({"name": "station", "dimension": {"X": 1440, "Y": 960},
            "cellsize": {"X": 240, "Y": 240}, "moverMaxExtent": 155, "producerMaxQueue": 1,
            "producers": [{"id": "1", "model": "Kuka", "position": {"X": 120, "Y": )"
                            << y << R"(}, "processingPos": {"X": 38.75, "Y": 38.75}}],
            "movers": [{"id": 1, "model": "APM4220", "position": {"X": 659.75, "Y": 459.75}}]})";
        return file;
    };
    const auto below = load_blueprint(with_station("below", 1080));
    REQUIRE(below.producers.size() == 1);
    CHECK(below.producers.front().position.y == 1080);
    CHECK_THROWS_AS(load_blueprint(with_station("beyond", 1921)), std::runtime_error);
}

namespace {
Blueprint parked_blocker_fixture(bool refuge) {
    Blueprint blueprint = fixture();
    blueprint.dimension = {1400, 600};
    blueprint.producers.clear();
    blueprint.zones = {{"north", {0, 0}, {1400, 200}},
                       {"southwest", {0, 400}, {600, 200}},
                       {"southeast", {800, 400}, {600, 200}}};
    if (!refuge)
        blueprint.zones.push_back({"closed refuge", {600, 400}, {200, 200}});
    blueprint.movers = {{"through", Model::apm4220, {243.5f, 243.5f}},
                        {"parked", Model::apm4220, {643.5f, 243.5f}}};
    return blueprint;
}

Simulation start_parked_blocker(bool refuge, bool make_way) {
    Simulation simulation(parked_blocker_fixture(refuge));
    simulation.set_workload(false);
    simulation.record_events(true);
    auto settings = simulation.motion_settings();
    settings.heatmap = false;
    settings.profile = SteeringProfile::reciprocal;
    settings.make_way = make_way;
    simulation.configure_motion(settings);
    REQUIRE(simulation.move_to(0, {1100, 300}));
    simulation.run();
    return simulation;
}
}

TEST_CASE("make way uses a checked refuge and returns the parked mover without contact") {
    auto simulation = start_parked_blocker(true, true);
    const auto parking = simulation.fleet().movers[1].parking;
    for (int tick = 0; tick < 2000; ++tick)
        simulation.tick();
    CHECK(i4sim::test::count(simulation.event_log().events(), EventKind::make_way_started) == 1);
    CHECK(i4sim::test::count(simulation.event_log().events(), EventKind::make_way_ended) == 1);
    CHECK(simulation.motion().collisions() == 0);
    CHECK(kinetra::distance(simulation.fleet().movers[0].body.position, {1100, 300}) == doctest::Approx(0));
    CHECK(kinetra::distance(simulation.fleet().movers[1].body.position, parking) == doctest::Approx(0));
    CHECK(simulation.fleet().movers[1].goal_source == GoalKind::automatic);
    CHECK_FALSE(simulation.stalls().details(0));
}

TEST_CASE("make way keeps observing a stall when no refuge can open a route") {
    auto simulation = start_parked_blocker(false, true);
    for (int tick = 0; tick < 1300; ++tick)
        simulation.tick();
    CHECK(simulation.stalls().details(0));
    CHECK(i4sim::test::count(simulation.event_log().events(), EventKind::stall_started) == 1);
    std::vector<std::uint64_t> attempts;
    for (const auto &event : simulation.event_log().events())
        if (event.kind == EventKind::make_way_unavailable)
            attempts.push_back(event.tick);
    REQUIRE(attempts.size() == 2);
    CHECK(attempts[1] - attempts[0] == 30);
    CHECK(i4sim::test::count(simulation.event_log().events(), EventKind::make_way_started) == 0);
    CHECK(simulation.motion().collisions() == 0);
}

TEST_CASE("turning make way off returns a yielding mover once its parking route is clear") {
    auto simulation = start_parked_blocker(true, true);
    const auto parking = simulation.fleet().movers[1].parking;
    for (int tick = 0; tick < 1000 && simulation.fleet().movers[1].goal_source != GoalKind::making_way;
         ++tick)
        simulation.tick();
    REQUIRE(simulation.fleet().movers[1].goal_source == GoalKind::making_way);
    for (int tick = 0; tick < 30; ++tick)
        simulation.tick();
    auto settings = simulation.motion_settings();
    settings.make_way = false;
    simulation.configure_motion(settings);
    for (int tick = 0; tick < 700 && simulation.fleet().movers[1].goal_source == GoalKind::making_way; ++tick)
        simulation.tick();
    CHECK(simulation.motion().collisions() == 0);
    CHECK(simulation.fleet().movers[1].goal_source == GoalKind::automatic);
    CHECK(kinetra::distance(simulation.fleet().movers[1].body.position, parking) == doctest::Approx(0));
    CHECK(std::any_of(simulation.event_log().events().begin(), simulation.event_log().events().end(),
                      [](const auto &event) { return event.make_way_end == MakeWayEnd::cancelled; }));
}

TEST_CASE("make way times out and returns even while the beneficiary needs the parking space") {
    auto simulation = start_parked_blocker(true, true);
    for (int tick = 0; tick < 1000 && simulation.fleet().movers[1].goal_source != GoalKind::making_way;
         ++tick)
        simulation.tick();
    REQUIRE(simulation.fleet().movers[1].goal_source == GoalKind::making_way);
    const auto start = simulation.ticks();

    auto settings = simulation.motion_settings();
    settings.speed = 0.000025 * 200;
    simulation.configure_motion(settings);
    for (int tick = 0; tick < 1200; ++tick)
        simulation.tick();

    CHECK(simulation.fleet().movers[0].moving());
    CHECK(simulation.fleet().movers[0].destination.x == 1100);
    CHECK(simulation.fleet().movers[1].destination == simulation.fleet().movers[1].parking);
    CHECK(simulation.motion().collisions() == 0);
    CHECK(std::any_of(simulation.event_log().events().begin(), simulation.event_log().events().end(),
                      [start](const auto &event) {
                          return event.make_way_end == MakeWayEnd::timed_out && event.tick == start + 1200;
                      }));
}

TEST_CASE("a persistent traffic wait cannot veto an expired make way return") {
    const auto scenario = start_parked_blocker(true, false);
    const detail::FloorPlan floor(scenario.blueprint());
    detail::Fleet fleet;
    fleet.movers = scenario.fleet().movers;
    fleet.movers[0].body.position = {580, 300};
    fleet.progress.resize(fleet.movers.size());
    fleet.max_half = fleet.movers[0].body.half_extents;
    detail::Traffic traffic(floor);
    detail::PredictivePassing passing;
    detail::StallDetector stalls(fleet.movers.size());
    detail::Shuttle shuttle;
    detail::MakeWay make_way;
    detail::EventLog log;
    auto step = detail::per_tick_settings(scenario.motion_settings());
    step.settings.make_way = true;
    detail::Goals goals{floor, fleet, traffic, passing, log, step, 0};

    for (unsigned tick = 1; tick <= 120; ++tick) {
        fleet.progress[0].no_progress = tick;
        stalls.observe(fleet, step, tick, log);
    }
    REQUIRE(stalls.details(0));
    goals.tick = 120;
    make_way.update(goals, {}, shuttle, stalls);
    auto &yielding = fleet.movers[1];
    REQUIRE(yielding.goal_source == GoalKind::making_way);
    REQUIRE(yielding.destination != yielding.parking);
    yielding.body.position.y += 24;
    yielding.coordination.exit_waiting = true;
    goals.tick += 1200;
    make_way.update(goals, {}, shuttle, stalls);

    CHECK(yielding.goal_source == GoalKind::making_way);
    CHECK(yielding.destination == yielding.parking);
    CHECK(fleet.movers[0].moving());
    CHECK(std::any_of(log.events().begin(), log.events().end(),
                      [](const auto &event) { return event.make_way_end == MakeWayEnd::timed_out; }));
}

TEST_CASE("a yielding mover that gets no nearer after its trip ended goes back to the factory") {
    const auto scenario = start_parked_blocker(true, false);
    const detail::FloorPlan floor(scenario.blueprint());
    detail::Fleet fleet;
    fleet.movers = scenario.fleet().movers;
    fleet.movers[0].body.position = {580, 300};
    fleet.progress.resize(fleet.movers.size());
    fleet.max_half = fleet.movers[0].body.half_extents;
    detail::Traffic traffic(floor);
    detail::PredictivePassing passing;
    detail::StallDetector stalls(fleet.movers.size());
    detail::Shuttle shuttle;
    detail::MakeWay make_way;
    detail::EventLog log;
    auto step = detail::per_tick_settings(scenario.motion_settings());
    step.settings.make_way = true;
    detail::Goals goals{floor, fleet, traffic, passing, log, step, 0};
    for (unsigned tick = 1; tick <= step.stall; ++tick) {
        fleet.progress[0].no_progress = tick;
        stalls.observe(fleet, step, tick, log);
    }
    goals.tick = step.stall;
    make_way.update(goals, {}, shuttle, stalls);
    auto &yielding = fleet.movers[1];
    REQUIRE(yielding.goal_source == GoalKind::making_way);
    yielding.body.position.y += 24;
    const auto advance = [&](std::uint64_t no_progress) {
        ++goals.tick;
        fleet.progress[1].no_progress = static_cast<unsigned>(no_progress);
        make_way.update(goals, {}, shuttle, stalls);
    };

    SUBCASE("not while its trip lasts") {
        for (std::uint64_t tick = 0; tick < 2 * step.stranded; ++tick)
            advance(step.stranded + tick);
        CHECK(yielding.goal_source == GoalKind::making_way);
        CHECK(i4sim::test::count(log.events(), EventKind::make_way_ended) == 0);
    }
    SUBCASE("after it ended") {
        goals.tick += step.make_way_timeout;
        make_way.update(goals, {}, shuttle, stalls);
        REQUIRE(i4sim::test::count(log.events(), EventKind::make_way_ended) == 1);
        REQUIRE(yielding.goal_source == GoalKind::making_way);
        REQUIRE(yielding.moving());
        REQUIRE(yielding.destination == yielding.parking);

        for (std::uint64_t tick = 0; tick < 2 * step.stranded; ++tick)
            advance(step.stranded - 1);
        CHECK(yielding.goal_source == GoalKind::making_way);

        SUBCASE("unless the operator holds it") {
            yielding.operator_held = true;
            for (std::uint64_t tick = 0; tick < 2 * step.stranded; ++tick)
                advance(step.stranded + tick);
            CHECK(yielding.goal_source == GoalKind::making_way);
        }
        SUBCASE("at once when its route brings it no nearer") {
            CHECK(fleet.timers.stranded == 0);
            advance(step.stranded);
            CHECK(fleet.timers.stranded == 1);
            CHECK(yielding.goal_source == GoalKind::automatic);
            CHECK(yielding.moving());
            CHECK(yielding.destination == yielding.parking);
            advance(0);
            CHECK(yielding.goal_source == GoalKind::automatic);
            CHECK(i4sim::test::count(log.events(), EventKind::make_way_ended) == 1);
        }
    }
}

TEST_CASE("a make way refuge near a processing place checks the full footprint") {
    auto layout = fixture();
    layout.cell_size = {100, 100};
    layout.producers = {{"producer", Model::kuka, {150, 150}, {400, 400}}};
    const detail::FloorPlan floor(layout);
    const auto center = floor.grid().center(floor.grid().cell({650, 450}));
    REQUIRE_FALSE(floor.processing_cell(floor.grid().cell(center)));
    CHECK_FALSE(floor.processing_clear({center - Vec2{100, 50}, center + Vec2{100, 50}}));
    CHECK(floor.processing_clear({center - Vec2{70, 50}, center + Vec2{70, 50}}));
}

TEST_CASE("make way shortcuts keep clear of footprints and freshly enabled traffic zones") {
    auto scenario = Simulation(corridor_fixture());
    const detail::FloorPlan floor(scenario.blueprint());
    detail::Fleet fleet;
    fleet.movers = scenario.fleet().movers;
    REQUIRE(fleet.movers.size() == 2);
    auto &mover = fleet.movers[0];
    mover.body.position = {300, 700};
    fleet.movers[1].body.position = {1000, 700};
    const std::array route{Vec2{1300, 700}};
    REQUIRE(floor.grid().clear(mover.body.position, route.front(), mover.body.half_extents));
    detail::Traffic traffic(floor);
    detail::PredictivePassing passing;
    detail::EventLog log;
    auto step = detail::per_tick_settings(scenario.motion_settings());
    detail::Goals goals{floor, fleet, traffic, passing, log, step, 1};

    CHECK_FALSE(detail::MakeWay::shortcut_clear(goals, mover, route));
    fleet.movers[1].body.position = {1900, 1000};
    CHECK(detail::MakeWay::shortcut_clear(goals, mover, route));

    REQUIRE(floor.corridor_count() > 0);
    step.settings.corridor_traffic = true;
    traffic.configure(floor, step);
    CHECK_FALSE(detail::MakeWay::shortcut_clear(goals, mover, route));
}

TEST_CASE("make way can withdraw from a traffic zone enabled around the mover") {
    const Simulation scenario(corridor_fixture());
    const detail::FloorPlan floor(scenario.blueprint());
    detail::Fleet fleet;
    fleet.movers = scenario.fleet().movers;
    auto &mover = fleet.movers[0];
    mover.body.position = {800, 700};
    const std::array withdrawal{Vec2{700, 700}, Vec2{300, 700}};
    const std::array deeper{Vec2{1000, 700}, Vec2{300, 700}};
    const std::array reentry{Vec2{300, 700}, Vec2{800, 700}};
    detail::Traffic traffic(floor);
    detail::PredictivePassing passing;
    detail::EventLog log;
    auto step = detail::per_tick_settings(scenario.motion_settings());
    detail::Goals goals{floor, fleet, traffic, passing, log, step, 1};

    CHECK(detail::MakeWay::traffic_clear(goals, mover, deeper));
    step.settings.corridor_traffic = true;
    traffic.configure(floor, step);
    CHECK(detail::MakeWay::traffic_clear(goals, mover, withdrawal));
    fleet.movers[1].body.position = {1900, 1000};
    CHECK(detail::MakeWay::shortcut_clear(goals, mover, withdrawal));
    CHECK_FALSE(detail::MakeWay::traffic_clear(goals, mover, deeper));
    CHECK_FALSE(detail::MakeWay::traffic_clear(goals, mover, reentry));

    mover.goal_source = GoalKind::making_way;
    mover.lifecycle = MoverLifecycle::moving;
    mover.route.follow(std::vector<Vec2>(withdrawal.begin(), withdrawal.end()));
    mover.destination = withdrawal.back();
    fleet.progress.resize(fleet.movers.size());
    fleet.max_half = mover.body.half_extents;
    detail::Production production(scenario.blueprint(), 42);
    detail::MotionStep motion;
    motion.run(goals, production);
    CHECK(mover.body.position.x < 800);
    CHECK_FALSE(traffic.exit_reservation(floor.junction_count()));
}

TEST_CASE("make way can help a beneficiary whose route crosses an enabled corridor") {
    Simulation scenario(corridor_fixture());
    REQUIRE(scenario.move_to(0, {1900, 700}));
    const detail::FloorPlan floor(scenario.blueprint());
    detail::Fleet fleet;
    fleet.movers = scenario.fleet().movers;
    fleet.progress.resize(fleet.movers.size());
    auto &beneficiary = fleet.movers[0];
    auto &yielding = fleet.movers[1];
    beneficiary.body.position = {330, 700};
    beneficiary.route.follow({beneficiary.destination});
    yielding.parking = yielding.body.position = {460, 700};
    fleet.max_half = yielding.body.half_extents;
    detail::Traffic traffic(floor);
    detail::PredictivePassing passing;
    detail::StallDetector stalls(fleet.movers.size());
    detail::Shuttle shuttle;
    detail::MakeWay make_way;
    detail::EventLog log;
    auto step = detail::per_tick_settings(scenario.motion_settings());
    step.settings.make_way = true;
    step.settings.path_planning = false;
    step.settings.corridor_traffic = true;
    traffic.configure(floor, step);
    detail::Goals goals{floor, fleet, traffic, passing, log, step, 120};

    for (unsigned tick = 1; tick <= 120; ++tick) {
        fleet.progress[0].no_progress = tick;
        stalls.observe(fleet, step, tick, log);
    }
    REQUIRE(stalls.details(0));
    REQUIRE_FALSE(detail::MakeWay::traffic_clear(goals, beneficiary, beneficiary.route.route()));
    make_way.update(goals, {}, shuttle, stalls);
    REQUIRE(yielding.goal_source == GoalKind::making_way);
    CHECK(detail::MakeWay::traffic_clear(goals, yielding, yielding.route.route()));
}

TEST_CASE("a braking make way trip retries its checked return when an obstruction clears") {
    auto layout = corridor_fixture();
    layout.movers.push_back({"return obstruction", Model::apm4220, {1843.5f, 943.5f}});
    Simulation scenario(layout);
    REQUIRE(scenario.move_to(0, {1900, 700}));
    const detail::FloorPlan floor(layout);
    REQUIRE(floor.corridor_count() == 1);
    detail::Fleet fleet;
    fleet.movers = scenario.fleet().movers;
    auto &beneficiary = fleet.movers[0];
    auto &yielding = fleet.movers[1];
    auto &obstruction = fleet.movers[2];
    beneficiary.body.position = {330, 700};
    beneficiary.route.follow({beneficiary.destination});
    yielding.parking = yielding.body.position = {460, 700};
    fleet.progress.resize(fleet.movers.size());
    fleet.max_half = yielding.body.half_extents;
    detail::Traffic traffic(floor);
    detail::PredictivePassing passing;
    detail::StallDetector stalls(fleet.movers.size());
    detail::Shuttle shuttle;
    detail::MakeWay make_way;
    detail::EventLog log;
    auto step = detail::per_tick_settings(scenario.motion_settings());
    step.settings.make_way = true;
    step.settings.path_planning = false;
    detail::Goals goals{floor, fleet, traffic, passing, log, step, 120};

    for (unsigned tick = 1; tick <= 120; ++tick) {
        fleet.progress[0].no_progress = tick;
        stalls.observe(fleet, step, tick, log);
    }
    REQUIRE(stalls.details(0));
    make_way.update(goals, {}, shuttle, stalls);
    REQUIRE(yielding.goal_source == GoalKind::making_way);
    REQUIRE(yielding.destination != yielding.parking);

    yielding.body.position = {800, 700};
    yielding.destination = {1000, 700};
    yielding.route.follow({yielding.destination});
    obstruction.body.position = {625, 700};
    step.settings.corridor_traffic = true;
    traffic.configure(floor, step);
    REQUIRE_FALSE(detail::MakeWay::traffic_clear(goals, yielding, yielding.route.route()));
    ++goals.tick;
    make_way.update(goals, {}, shuttle, stalls);
    REQUIRE(yielding.destination == yielding.body.position);
    REQUIRE(yielding.moving());
    CHECK(std::any_of(log.events().begin(), log.events().end(),
                      [](const auto &event) { return event.make_way_end == MakeWayEnd::obstructed; }));

    SUBCASE("the enabled corridor keeps the brake target inside a zone") {
        CHECK_FALSE(detail::MakeWay::traffic_clear(goals, yielding, yielding.route.route()));
        detail::Production production(layout, 42);
        detail::MotionStep motion;
        const auto stopped_at = yielding.body.position;
        motion.run(goals, production);
        CHECK_FALSE(yielding.moving());
        CHECK(yielding.body.position == stopped_at);
    }
    SUBCASE("disabling the corridor leaves the outbound claim released") {
        step.settings.corridor_traffic = false;
        traffic.configure(floor, step);
        CHECK(detail::MakeWay::traffic_clear(goals, yielding, yielding.route.route()));
    }

    obstruction.body.position = {450, 1000};
    ++goals.tick;
    make_way.update(goals, {}, shuttle, stalls);
    CHECK(yielding.destination == yielding.parking);
    CHECK(detail::MakeWay::traffic_clear(goals, yielding, yielding.route.route()));
}

TEST_CASE("a newly admitted exit can invalidate a make way leg outside the junction") {
    Simulation scenario(opposing_fixture());
    REQUIRE(scenario.move_to(0, {1100, 700}));
    const detail::FloorPlan floor(scenario.blueprint());
    detail::Fleet fleet;
    fleet.movers = scenario.fleet().movers;
    fleet.progress.resize(fleet.movers.size());
    std::vector<kinetra::Aabb> boxes;
    for (const auto &mover : fleet.movers) {
        fleet.max_half = {std::max(fleet.max_half.x, mover.body.half_extents.x),
                          std::max(fleet.max_half.y, mover.body.half_extents.y)};
        boxes.push_back(kinetra::bounds(mover.body));
    }
    kinetra::SpatialGrid index(floor.cell_size().x);
    index.rebuild(boxes);
    detail::Traffic traffic(floor);
    detail::Traffic::begin_tick(fleet);
    detail::PredictivePassing passing;
    detail::EventLog log;
    auto step = detail::per_tick_settings(scenario.motion_settings());
    step.settings.junction_traffic = true;
    traffic.configure(floor, step);
    detail::Goals goals{floor, fleet, traffic, passing, log, step, 1};

    auto probe = fleet.movers[1];
    probe.body.position = {875, 900};
    const std::array leg{Vec2{875, 700}};
    CHECK(detail::MakeWay::traffic_clear(goals, probe, leg));
    traffic.admit(floor, fleet, step, index, boxes);
    REQUIRE(traffic.exit_reservation(0));
    CHECK_FALSE(detail::MakeWay::traffic_clear(goals, probe, leg));
}

namespace {
struct PassingBench {
    Simulation scenario = passing_pair(passing_with_planner_off());
    std::optional<detail::FloorPlan> floor;
    detail::Fleet fleet;
    detail::EventLog log;
    detail::PredictivePassing passing;

    PassingBench() {
        run_until_pair(scenario);
        floor.emplace(scenario.blueprint());
        fleet.movers = scenario.fleet().movers;
        for (const auto &mover : fleet.movers)
            fleet.max_half = {std::max(fleet.max_half.x, mover.body.half_extents.x),
                              std::max(fleet.max_half.y, mover.body.half_extents.y)};
        fleet.progress.resize(fleet.movers.size());
    }
    void coordinate(std::uint64_t tick) {
        detail::Traffic::begin_tick(fleet);
        passing.coordinate(*floor, fleet, detail::per_tick_settings(scenario.motion_settings()), tick, log);
    }
    void cancel(std::size_t mover, std::uint64_t tick) {
        passing.cancel(*floor, fleet, detail::per_tick_settings(scenario.motion_settings()), mover, tick,
                       log);
    }
    std::optional<PassingEnd> last_end() const {
        std::optional<PassingEnd> end;
        for (const auto &event : log.events())
            if (event.kind == EventKind::passing_ended)
                end = event.end;
        return end;
    }
};
}

TEST_CASE("a mover that yields stops for an exit on the way it drives, not for one on the way it left") {
    Simulation scenario(opposing_fixture());
    REQUIRE(scenario.move_to(0, {1100, 700}));
    REQUIRE(scenario.move_to(1, {700, 1100}));
    const detail::FloorPlan floor(scenario.blueprint());
    const Vec2 stands{875, 830}, through_the_exit{875, 700}, away{875, 1100};
    for (const bool yields_through : {false, true}) {
        CAPTURE(yields_through);
        detail::Fleet fleet;
        fleet.movers = scenario.fleet().movers;
        fleet.progress.resize(fleet.movers.size());
        fleet.yields.resize(fleet.movers.size());
        fleet.movers[1].body.position = stands;
        fleet.movers[1].route.follow({yields_through ? away : through_the_exit});
        auto &yield = fleet.yields[1].emplace();
        yield.origin = stands;
        yield.route.follow({yields_through ? through_the_exit : away});
        std::vector<kinetra::Aabb> boxes;
        for (const auto &mover : fleet.movers) {
            fleet.max_half = {std::max(fleet.max_half.x, mover.body.half_extents.x),
                              std::max(fleet.max_half.y, mover.body.half_extents.y)};
            boxes.push_back(kinetra::bounds(mover.body));
        }
        kinetra::SpatialGrid index(floor.cell_size().x);
        index.rebuild(boxes);
        detail::Traffic traffic(floor);
        auto step = detail::per_tick_settings(scenario.motion_settings());
        step.settings.junction_traffic = true;
        traffic.configure(floor, step);
        detail::Traffic::begin_tick(fleet);
        traffic.admit(floor, fleet, step, index, boxes);
        REQUIRE(traffic.exit_reservation(0));
        CHECK(fleet.movers[1].coordination.exit_waiting == yields_through);
        CHECK(fleet.stops[1].empty() != yields_through);
    }
}

TEST_CASE("a new way for one of a passing pair leaves the timers of both, and a new goal does not") {
    for (const bool same_goal : {true, false}) {
        CAPTURE(same_goal);
        PassingBench bench;
        bench.coordinate(1);
        bench.coordinate(2);
        REQUIRE(bench.passing.pairs() == 1);
        for (auto &progress : bench.fleet.progress) {
            progress.no_progress = 70;
            progress.route_recovery_attempts = 3;
        }
        auto step = detail::per_tick_settings(bench.scenario.motion_settings());
        detail::Traffic traffic(*bench.floor);
        detail::Goals goals{*bench.floor, bench.fleet, traffic, bench.passing, bench.log, step, 3};
        auto &mover = bench.fleet.movers[0];
        if (same_goal)
            goals.redirect(0, {mover.destination});
        else
            goals.set(mover, mover.destination, {mover.destination});
        REQUIRE(bench.passing.pairs() == 0);
        for (const auto &progress : bench.fleet.progress)
            CHECK(progress.no_progress == (same_goal ? 70 : 0));
        CHECK(bench.fleet.progress[0].route_recovery_attempts == (same_goal ? 3 : 0));
        CHECK(bench.fleet.progress[1].route_recovery_attempts == 3);
    }
}

TEST_CASE("a participant that stops, is held or comes under traffic control ends its plan, in "
          "participant order") {
    struct Case {
        const char *name;
        std::function<void(detail::Fleet &)> change;
        PassingEnd expected;
    };
    const auto control = [](detail::Fleet &fleet, std::size_t id) {
        fleet.controls[id] = detail::TrafficControl{0, fleet.movers[id].body.position, true};
    };
    const std::vector<Case> cases{
        {"stopped", [](detail::Fleet &f) { f.movers[0].lifecycle = MoverLifecycle::idle; },
         PassingEnd::participant_stopped},
        {"held", [](detail::Fleet &f) { f.movers[1].operator_held = true; }, PassingEnd::participant_held},
        {"control", [&](detail::Fleet &f) { control(f, 1); }, PassingEnd::traffic_control},
        {"retreating", [](detail::Fleet &f) { f.movers[1].coordination.corridor_retreating = true; },
         PassingEnd::traffic_control},
        {"control first",
         [&](detail::Fleet &f) {
             control(f, 0);
             f.movers[1].lifecycle = MoverLifecycle::idle;
         },
         PassingEnd::traffic_control},
        {"stopped first",
         [&](detail::Fleet &f) {
             f.movers[0].lifecycle = MoverLifecycle::idle;
             control(f, 1);
         },
         PassingEnd::participant_stopped},
        {"stopped and controlled",
         [&](detail::Fleet &f) {
             f.movers[0].lifecycle = MoverLifecycle::idle;
             control(f, 0);
         },
         PassingEnd::participant_stopped},
        {"held and controlled",
         [&](detail::Fleet &f) {
             f.movers[0].operator_held = true;
             control(f, 0);
         },
         PassingEnd::participant_held},
    };
    for (const auto &c : cases) {
        CAPTURE(c.name);
        PassingBench bench;
        const auto tick = bench.scenario.ticks();
        bench.coordinate(tick);
        REQUIRE(bench.passing.pairs() == 1);
        detail::Traffic::begin_tick(bench.fleet);
        c.change(bench.fleet);
        bench.passing.coordinate(*bench.floor, bench.fleet,
                                 detail::per_tick_settings(bench.scenario.motion_settings()), tick + 1,
                                 bench.log);
        CHECK(bench.passing.pairs() == 0);
        CHECK(bench.last_end() == c.expected);
    }
}

TEST_CASE("a new goal outside a plan keeps a failed pair's retry wait, one inside a plan imposes none") {
    SUBCASE("outside a plan") {
        PassingBench bench;
        const auto tick = bench.scenario.ticks();
        bench.coordinate(tick);
        REQUIRE(bench.passing.pairs() == 1);
        bench.fleet.movers[1].operator_held = true;
        bench.coordinate(tick + 1);
        REQUIRE(bench.last_end() == PassingEnd::participant_held);
        bench.fleet.movers[1].operator_held = false;
        bench.cancel(0, tick + 2);
        bench.cancel(1, tick + 2);
        std::uint64_t now = tick + 2;
        for (; now < tick + 1 + passing_retry_steps; ++now) {
            bench.coordinate(now);
            REQUIRE(bench.passing.pairs() == 0);
        }
        bench.coordinate(now);
        CHECK(bench.passing.pairs() == 1);
    }
    SUBCASE("inside a plan") {
        PassingBench bench;
        const auto tick = bench.scenario.ticks();
        bench.coordinate(tick);
        REQUIRE(bench.passing.pairs() == 1);
        bench.cancel(0, tick + 1);
        REQUIRE(bench.last_end() == PassingEnd::goal_changed);
        bench.coordinate(tick + 2);
        CHECK(bench.passing.pairs() == 1);
    }
}

TEST_CASE("predictive passing leaves a checked make way route under its existing policy") {
    auto scenario = passing_pair(passing_with_planner_off());
    run_until_pair(scenario);
    const detail::FloorPlan floor(scenario.blueprint());
    detail::Fleet fleet;
    fleet.movers = scenario.fleet().movers;
    for (const auto &mover : fleet.movers)
        fleet.max_half = {std::max(fleet.max_half.x, mover.body.half_extents.x),
                          std::max(fleet.max_half.y, mover.body.half_extents.y)};
    fleet.progress.resize(fleet.movers.size());
    detail::Traffic::begin_tick(fleet);
    detail::EventLog events;
    detail::PredictivePassing ordinary;
    ordinary.coordinate(floor, fleet, detail::per_tick_settings(scenario.motion_settings()), scenario.ticks(),
                        events);
    REQUIRE(ordinary.pairs() == 1);

    detail::Traffic::begin_tick(fleet);
    fleet.movers[0].goal_source = GoalKind::making_way;
    detail::PredictivePassing during_make_way;
    during_make_way.coordinate(floor, fleet, detail::per_tick_settings(scenario.motion_settings()),
                               scenario.ticks(), events);
    CHECK(during_make_way.pairs() == 0);
    CHECK_FALSE(fleet.movers[0].coordination.passing);
}

TEST_CASE("a force so small that braking never ends still lets stalls be observed") {
    Simulation simulation(fixture());
    simulation.set_workload(false);
    auto settings = simulation.motion_settings();
    settings.acceleration_limit = double(std::numeric_limits<float>::min()) * 200 * 200;
    REQUIRE_NOTHROW(simulation.configure_motion(settings));
    REQUIRE(simulation.move_to(0, {1900, 750}));
    simulation.run();
    for (int tick = 0; tick < 200; ++tick)
        REQUIRE_NOTHROW(simulation.tick());
    CHECK(simulation.stalls().details(0));
}

TEST_CASE("the recorded 4320x2400 stall of a mover pushed from its goal is diagnosed as pushed back") {
    Simulation simulation(load_blueprint(default_blueprint_directory() / "4320x2400.json"), 159);
    auto settings = i4sim::test::with_plain_reciprocal();
    settings.make_way = true;
    simulation.configure_motion(settings);
    simulation.run();
    while (simulation.ticks() < 8380)
        simulation.tick();
    const auto stall = simulation.stalls().details(4);
    REQUIRE(stall);
    CHECK(stall->detected_at == 8372);
    CHECK(stall->reason == StallReason::pushed_back);
    CHECK(stall->blocker == 21u);
}

namespace {
Simulation right_of_way_run() {
    Simulation simulation(load_blueprint(default_blueprint_directory() / "4320x2400.json"), 159);
    auto settings = i4sim::test::with_planner_off();
    settings.right_of_way = true;
    simulation.configure_motion(settings);
    simulation.record_events(true);
    simulation.run();
    for (int tick = 0; tick < 12000; ++tick)
        simulation.tick();
    return simulation;
}

std::pair<std::uint64_t, FactoryBench> pushed_mover_run(bool right_of_way) {
    Simulation scene(load_blueprint(default_blueprint_directory() / "4320x2400.json"), 159);
    auto settings = scene.motion_settings();
    settings.profile = SteeringProfile::reciprocal;
    settings.make_way = true;
    settings.right_of_way = right_of_way;
    scene.configure_motion(settings);
    scene.record_events(true);
    FactoryBench factory(scene);
    factory.run_without_safety_stop();
    for (int tick = 0; tick < 12000; ++tick)
        factory.tick();
    std::uint64_t longest = 0;
    for (const auto &event : factory.log.events())
        if (event.kind == EventKind::stall_ended && event.movers[0] == 4)
            longest = std::max(longest, event.tick - event.stall->detected_at);
    return {longest, std::move(factory)};
}
}

TEST_CASE("right of way ends the recorded stall of a mover pushed from its goal" *
          doctest::test_suite("long")) {
    CHECK(pushed_mover_run(false).first > 1000);
    const auto [longest, factory] = pushed_mover_run(true);
    CHECK(longest > 0);
    CHECK(longest < 480);
    CHECK(factory.collisions() == 0);
    const auto events = factory.log.events();
    CHECK(std::any_of(events.begin(), events.end(), [&](const SimulationEvent &event) {
        return event.kind == EventKind::right_of_way_granted && event.movers[0] == 4 && event.movers[1] == 2;
    }));
    REQUIRE(i4sim::test::count(events, EventKind::right_of_way_ended) > 0);
    for (const auto &event : events)
        if (event.kind == EventKind::right_of_way_ended)
            CHECK(std::any_of(events.begin(), events.end(), [&](const SimulationEvent &granted) {
                return granted.kind == EventKind::right_of_way_granted &&
                       granted.movers[0] == event.movers[0] && granted.tick < event.tick &&
                       event.tick - granted.tick <= 4 * stall_steps;
            }));
}

TEST_CASE("a mover with the right of way is marked, and turning the policy off ends it" *
          doctest::test_suite("long")) {
    auto simulation = right_of_way_run();
    std::optional<std::size_t> holder;
    for (int tick = 0; tick < 20000 && !holder; ++tick) {
        simulation.tick();
        for (std::size_t i = 0; i < simulation.fleet().movers.size(); ++i)
            if (simulation.fleet().movers[i].coordination.right_of_way)
                holder = i;
    }
    REQUIRE(holder);
    const auto snapshot = i4sim::inspect_mover(simulation, *holder);
    CHECK(inspection_value(snapshot, "COORDINATION") == "RIGHT OF WAY");
    auto settings = simulation.motion_settings();
    settings.right_of_way = false;
    const auto before = simulation.event_log().events().size();
    simulation.configure_motion(settings);
    CHECK_FALSE(simulation.fleet().movers[*holder].coordination.right_of_way);
    const auto events = simulation.event_log().events().subspan(before);
    CHECK(std::any_of(events.begin(), events.end(), [&](const SimulationEvent &event) {
        return event.kind == EventKind::right_of_way_ended && event.movers[0] == *holder;
    }));
}

TEST_CASE("a mover with the right of way loses it when it gets a new goal") {
    Simulation simulation(corridor_fixture());
    simulation.set_workload(false);
    simulation.record_events(true);
    auto settings = i4sim::test::with_planner_off();
    settings.right_of_way = true;
    simulation.configure_motion(settings);
    const std::array<Vec2, 2> goals{Vec2{1900, 700}, Vec2{300, 700}};
    REQUIRE((simulation.move_to(0, goals[0]) && simulation.move_to(1, goals[1])));
    simulation.run();
    std::optional<std::size_t> holder;
    for (int tick = 0; tick < 5000 && !holder; ++tick) {
        simulation.tick();
        for (std::size_t i = 0; i < simulation.fleet().movers.size(); ++i)
            if (simulation.fleet().movers[i].coordination.right_of_way)
                holder = i;
    }
    REQUIRE(holder);
    REQUIRE(simulation.move_to(*holder, goals[1 - *holder]));
    const auto before = simulation.event_log().events().size();
    simulation.tick();
    CHECK_FALSE(simulation.fleet().movers[*holder].coordination.right_of_way);
    const auto events = simulation.event_log().events().subspan(before);
    CHECK(std::any_of(events.begin(), events.end(), [&](const SimulationEvent &event) {
        return event.kind == EventKind::right_of_way_ended && event.movers[0] == *holder;
    }));
}

namespace {
std::optional<std::size_t> first_holder(Simulation &simulation) {
    for (int tick = 0; tick < 20000; ++tick) {
        simulation.tick();
        for (std::size_t i = 0; i < simulation.fleet().movers.size(); ++i)
            if (simulation.fleet().movers[i].coordination.right_of_way)
                return i;
    }
    return std::nullopt;
}
}

TEST_CASE("a held mover loses the right of way in the next tick" * doctest::test_suite("long")) {
    auto simulation = right_of_way_run();
    const auto holder = first_holder(simulation);
    REQUIRE(holder);
    simulation.toggle_mover(*holder);
    REQUIRE(simulation.fleet().movers[*holder].operator_held);
    const auto before = simulation.event_log().events().size();
    simulation.tick();
    CHECK_FALSE(simulation.fleet().movers[*holder].coordination.right_of_way);
    const auto events = simulation.event_log().events().subspan(before);
    CHECK(std::any_of(events.begin(), events.end(), [&](const SimulationEvent &event) {
        return event.kind == EventKind::right_of_way_ended && event.movers[0] == *holder;
    }));
}

TEST_CASE("a profile that ignores the right of way ends every right of way and grants none" *
          doctest::test_suite("long")) {
    auto simulation = right_of_way_run();
    const auto holder = first_holder(simulation);
    REQUIRE(holder);
    const auto settings = i4sim::test::with_original(simulation.motion_settings());
    REQUIRE(settings.right_of_way);
    const auto before = simulation.event_log().events().size();
    simulation.configure_motion(settings);
    CHECK_FALSE(simulation.fleet().movers[*holder].coordination.right_of_way);
    for (int tick = 0; tick < 2000; ++tick)
        simulation.tick();
    const auto events = simulation.event_log().events().subspan(before);
    CHECK(std::any_of(events.begin(), events.end(), [&](const SimulationEvent &event) {
        return event.kind == EventKind::right_of_way_ended && event.movers[0] == *holder;
    }));
    CHECK(std::none_of(events.begin(), events.end(), [](const SimulationEvent &event) {
        return event.kind == EventKind::right_of_way_granted;
    }));
    CHECK(std::none_of(simulation.fleet().movers.begin(), simulation.fleet().movers.end(),
                       [](const Mover &mover) { return mover.coordination.right_of_way; }));
}

TEST_CASE("right of way runs from the first tick of a scene whose movers already have goals") {
    for (const bool planner_off : {false, true}) {
        CAPTURE(planner_off);
        const auto file = i4sim::test::showcase_blueprint("corridor-passing");
        auto scenario = load_scenario(file);
        REQUIRE(scenario);
        scenario->motion = planner_off ? i4sim::test::with_planner_off(scenario->motion)
                                       : i4sim::test::with_plain_reciprocal(scenario->motion);
        scenario->motion.right_of_way = true;
        Simulation simulation(load_blueprint(file));
        apply_scenario(*scenario, simulation);
        REQUIRE(simulation.motion_settings().right_of_way);
        REQUIRE(std::any_of(simulation.fleet().movers.begin(), simulation.fleet().movers.end(),
                            [](const Mover &mover) { return mover.moving(); }));
        if (planner_off)
            REQUIRE(detail::policies_in_force(simulation.motion_settings()).right_of_way);
        simulation.run();
        std::size_t waited = 0;
        for (int tick = 0; tick < 50; ++tick) {
            REQUIRE_NOTHROW(simulation.tick());
            waited += simulation.fleet().corridor_waiting();
        }
        if (planner_off)
            CHECK(waited > 0);
    }
}

TEST_CASE("make way clears the recorded 4320x2400 departure" * doctest::test_suite("long")) {
    Simulation simulation(load_blueprint(default_blueprint_directory() / "4320x2400.json"), 16);
    auto settings = simulation.motion_settings();
    settings.profile = SteeringProfile::reciprocal;
    settings.make_way = true;
    simulation.configure_motion(settings);
    simulation.record_events(true);
    simulation.run();
    for (int tick = 0; tick < 16000; ++tick)
        simulation.tick();
    CHECK(std::any_of(simulation.event_log().events().begin(), simulation.event_log().events().end(),
                      [](const auto &event) {
                          return event.kind == EventKind::make_way_ended && event.movers[0] == 11 &&
                                 event.movers[1] == 10 && event.make_way_end == MakeWayEnd::cleared;
                      }));
    CHECK_FALSE(simulation.stalls().details(11));
    CHECK_FALSE(simulation.stalls().details(10));
    CHECK(simulation.motion().collisions() == 0);
}

TEST_CASE("make way preserves a parked product and lets the recorded test-environment recipe resume" *
          doctest::test_suite("long")) {
    const std::size_t yielding = 7, beneficiary = 4;
    Simulation simulation(load_blueprint(i4sim::test::fixture_blueprint("test-environment")), 2);
    auto settings = simulation.motion_settings();
    settings.profile = SteeringProfile::reciprocal;
    settings.make_way = true;
    simulation.configure_motion(settings);
    simulation.record_events(true);
    simulation.run();

    const auto &blocker = simulation.fleet().movers[yielding];
    for (int tick = 0; tick < 40000 && blocker.goal_source != GoalKind::making_way; ++tick)
        simulation.tick();
    REQUIRE(blocker.goal_source == GoalKind::making_way);
    REQUIRE(blocker.product);
    const auto product = *blocker.product;
    const auto carries_product = [&](const Product &p) { return p.id == product; };
    const auto initial = std::find_if(simulation.production().products().begin(),
                                      simulation.production().products().end(), carries_product);
    REQUIRE(initial != simulation.production().products().end());
    const auto step = initial->step;
    const auto producer = initial->producer;
    REQUIRE(producer);
    const auto starting_queue = simulation.production().producers()[*producer].queue;
    const auto starting_slot = std::find(starting_queue.begin(), starting_queue.end(), product);
    REQUIRE(starting_slot != starting_queue.end());
    const auto parking = blocker.parking;
    const auto product_distance = initial->distance;
    const auto mover_distance = blocker.distance;
    const auto mover_transport_ticks = blocker.transport_ticks;
    std::uint64_t carrying_movement_ticks = 0;

    auto queue_head = simulation;
    for (int tick = 0; tick < 1200 && queue_head.fleet().movers[yielding].moving(); ++tick)
        queue_head.tick();
    REQUIRE(queue_head.fleet().movers[yielding].goal_source == GoalKind::making_way);
    REQUIRE_FALSE(queue_head.fleet().movers[yielding].moving());
    queue_head.toggle_mover(yielding);
    const auto is_front = [&] {
        const auto &queue = queue_head.production().producers()[*producer].queue;
        return !queue.empty() && queue.front() == product;
    };
    for (int tick = 0; tick < 5000 && !is_front(); ++tick)
        queue_head.tick();
    REQUIRE(is_front());
    queue_head.toggle_mover(yielding);
    queue_head.tick();
    CHECK(is_front());
    CHECK(queue_head.fleet().movers[yielding].goal_source == GoalKind::making_way);
    CHECK(queue_head.production().producers()[*producer].product != product);

    for (int tick = 0; tick < 6000 && blocker.goal_source == GoalKind::making_way; ++tick) {
        CHECK(blocker.product == product);
        const auto current = std::find_if(simulation.production().products().begin(),
                                          simulation.production().products().end(), carries_product);
        REQUIRE(current != simulation.production().products().end());
        CHECK((current->step == step && current->producer == producer && current->mover == yielding));
        const auto &queue = simulation.production().producers()[*producer].queue;
        const auto slot = std::find(queue.begin(), queue.end(), product);
        REQUIRE(std::count(queue.begin(), queue.end(), product) == 1);
        if (blocker.moving())
            ++carrying_movement_ticks;
        for (auto previous = starting_queue.begin(); previous != starting_queue.end(); ++previous) {
            const auto position = std::find(queue.begin(), queue.end(), *previous);
            if (position != queue.end())
                CHECK((previous < starting_slot) == (position < slot));
        }
        CHECK(kinetra::distance(blocker.parking, parking) == 0);
        simulation.tick();
    }
    CHECK(blocker.goal_source == GoalKind::automatic);
    const auto after = std::find_if(simulation.production().products().begin(),
                                    simulation.production().products().end(), carries_product);
    REQUIRE(after != simulation.production().products().end());
    REQUIRE(blocker.distance > mover_distance);
    CHECK(carrying_movement_ticks > 0);
    CHECK(blocker.transport_ticks - mover_transport_ticks == carrying_movement_ticks);
    CHECK(after->distance - product_distance == doctest::Approx(blocker.distance - mover_distance));
    bool processed_after_return = false;
    while (simulation.running() && simulation.ticks() < production_checkpoint_ticks) {
        simulation.tick();
        if (!processed_after_return) {
            const auto carried = std::find_if(simulation.production().products().begin(),
                                              simulation.production().products().end(), carries_product);
            processed_after_return = carried != simulation.production().products().end() &&
                                     (carried->state == ProductState::processing || carried->step > step);
        }
    }
    CHECK(processed_after_return);
    CHECK(std::any_of(simulation.event_log().events().begin(), simulation.event_log().events().end(),
                      [&](const auto &event) {
                          return event.movers[0] == beneficiary && event.movers[1] == yielding &&
                                 event.make_way_end == MakeWayEnd::cleared;
                      }));
    const auto completed_at_checkpoint = simulation.production().completed();
    CHECK(completed_at_checkpoint >= 15);
    while (simulation.running() && simulation.ticks() < long_run_ticks)
        simulation.tick();
    CHECK(simulation.ticks() == long_run_ticks);
    CHECK(simulation.production().completed() > completed_at_checkpoint);
    CHECK(simulation.motion().collisions() == 0);
}

TEST_CASE("the default step converts every setting and rule to the counts of 200 ticks per second exactly") {
    const MotionSettings defaults;
    CHECK(defaults.steps_per_second == 200);
    const auto step = per_tick_settings(defaults);
    CHECK(step.speed == 2.0f);
    CHECK(step.acceleration_limit == 0.6f);
    CHECK(step.horizon == 32.0f);
    CHECK(step.stop_speed == 0.05f);
    CHECK(step.response_time == 1.0f);
    CHECK(step.border_lookahead == 2.0f);
    CHECK(step.obstruction == 100);
    CHECK(step.replan == 100);
    CHECK(step.stall == 120);
    CHECK(step.route_recovery_backoff == 30);
    CHECK(step.departure_wait == 1200);
    CHECK(step.corridor_retry == 120);
    CHECK(step.passing_retry == 120);
    CHECK(step.passing_timeout == 240);
    CHECK(step.passing_resume == 20);
    CHECK(step.passing_sample == 4);
    CHECK(step.processing == 1000);
    CHECK(step.heatmap_period == 10);
    CHECK(step.right_of_way == 480);
    CHECK(step.stranded == 240);
    CHECK(step.make_way_timeout == 1200);
    CHECK(step.make_way_retry == 30);
    CHECK(step.reaction == 1.0f);
    CHECK(step.generation == 1);
    CHECK(step.push_acceleration == 1.0f);
    CHECK(step.border_strength == 10.0f);
    CHECK(step.negligible_cut == 0.01f);
    CHECK(step.passing_progress == step.speed * 0.05f);
    CHECK(step.passing_bias == 0.05f);
    CHECK(steps_in(shuttle_pause_seconds, defaults) == 400);
    MotionSettings h_crossing;
    h_crossing.acceleration_limit = 40000;
    h_crossing.horizon = 0.12;
    CHECK(acceleration_limit_per_step(h_crossing) == 1.0f);
    CHECK(horizon_steps(h_crossing) == 24.0f);
}

namespace {
Blueprint far_corner_fixture() {
    auto b = fixture();
    b.dimension = {8800, 4800};
    b.producers.clear();
    b.movers = {{"far", Model::apm4220, {8000, 4200}}};
    return b;
}
}

TEST_CASE("a mover reaches a goal far from the origin at every step, in the same time") {
    const Vec2 goal{8500, 4500};
    std::vector<double> arrival;
    for (const unsigned rate : {200u, 800u, 1600u, 3200u}) {
        CAPTURE(rate);
        Simulation simulation(far_corner_fixture());
        simulation.set_workload(false);
        auto settings = simulation.motion_settings();
        settings.steps_per_second = rate;
        simulation.configure_motion(settings);
        REQUIRE(simulation.move_to(0, goal));
        simulation.run();
        const auto &mover = simulation.fleet().movers[0];
        for (unsigned tick = 0; tick < 10 * rate && mover.moving(); ++tick)
            simulation.tick();
        REQUIRE_FALSE(mover.moving());
        CHECK(mover.body.position == goal);
        arrival.push_back(simulation.time());
    }
    for (const double seconds : arrival)
        CHECK(seconds == doctest::Approx(arrival.front()).epsilon(0.01));
}

TEST_CASE("Original closes the gap to its wanted speed in 0.005 seconds at 200 and 1600 steps per second") {
    for (const unsigned rate : {200u, 1600u}) {
        CAPTURE(rate);
        auto b = fixture();
        b.producers.clear();
        Simulation simulation(b);
        simulation.set_workload(false);
        auto settings = simulation.motion_settings();
        settings.profile = SteeringProfile::original;
        settings.steps_per_second = rate;
        settings.acceleration_limit = 100 * settings.acceleration_limit;
        simulation.configure_motion(settings);
        REQUIRE(simulation.move_to(0, {1900, 750}));
        simulation.run();
        simulation.tick();
        const float speed = kinetra::length(simulation.fleet().movers[0].body.velocity);
        CHECK(speed == doctest::Approx(speed_per_step(settings) * 200.f / float(rate)).epsilon(0.001));
    }
}

TEST_CASE("the workload opens a product every 0.005 seconds at every step") {
    for (const unsigned rate : {200u, 1600u}) {
        CAPTURE(rate);
        Simulation simulation(load_blueprint(i4sim::test::fixture_blueprint("test-environment")), 42);
        REQUIRE(simulation.fleet().movers.size() > 8);
        auto settings = simulation.motion_settings();
        settings.steps_per_second = rate;
        simulation.configure_motion(settings);
        simulation.run();
        for (unsigned tick = 0; tick < rate / 25; ++tick)
            simulation.tick();
        CHECK(simulation.production().products().size() == 8);
        for (unsigned tick = 0; tick < rate / 200; ++tick)
            simulation.tick();
        CHECK(simulation.production().products().size() == 9);
    }
}

TEST_CASE("a finer step keeps every setting and rule in seconds") {
    MotionSettings fine;
    fine.steps_per_second = 400;
    const auto step = per_tick_settings(fine);
    CHECK(step.speed == 1.0f);
    CHECK(step.acceleration_limit == 0.15f);
    CHECK(step.horizon == 64.0f);
    CHECK(step.stop_speed == 0.025f);
    CHECK(step.stall == 240);
    CHECK(step.processing == 2000);
    CHECK(step.right_of_way == 960);
    CHECK(step.passing_sample == 8);
    CHECK(step.response_time == 2.0f);
    CHECK(step.reaction == 2.0f);
    CHECK(step.generation == 2);
    CHECK(step.push_acceleration == 0.25f);
    CHECK(step.border_strength == 5.0f);
    CHECK(step.negligible_cut == 0.005f);
    CHECK(step.passing_bias == 0.025f);
    CHECK(step.passing_progress == per_tick_settings(MotionSettings{}).passing_progress);
    MotionSettings fifty;
    fifty.steps_per_second = 50;
    fifty.horizon = 15.0 / 50;
    CHECK(horizon_steps(fifty) == 15.0f);
    CHECK(per_tick_settings(fifty).horizon == 15.0f);
    MotionSettings coarse;
    coarse.steps_per_second = 1;
    CHECK_MESSAGE(steps_in(0.05, coarse) == 1, "no rule shrinks to zero steps");
    CHECK(steps_in(2, coarse) == 2);
    CHECK(steps_in(1e300, coarse) == std::numeric_limits<std::uint64_t>::max());
}

TEST_CASE("a mover crosses the floor in about the same simulated time at twice the steps") {
    const auto cross = [](unsigned steps_per_second) {
        auto b = fixture();
        b.producers.clear();
        Simulation s(b);
        s.set_workload(false);
        auto motion = s.motion_settings();
        motion.steps_per_second = steps_per_second;
        motion.horizon = 0.1;
        s.configure_motion(motion);
        REQUIRE(s.move_to(0, {2000, 1300}));
        s.run();
        float fastest = 0;
        while (s.fleet().movers[0].moving() && s.time() < 60) {
            s.tick();
            fastest = std::max(fastest, kinetra::length(s.fleet().movers[0].body.velocity));
        }
        REQUIRE_FALSE(s.fleet().movers[0].moving());
        CHECK(kinetra::distance(s.fleet().movers[0].body.position, {2000, 1300}) < 0.1f);
        return std::pair{s.time(), fastest * float(steps_per_second)};
    };
    const auto [coarse_time, coarse_speed] = cross(200);
    const auto [fine_time, fine_speed] = cross(400);
    CAPTURE(coarse_time);
    CAPTURE(fine_time);
    CHECK(coarse_speed == doctest::Approx(400).epsilon(0.001));
    CHECK(fine_speed == doctest::Approx(400).epsilon(0.001));
    CHECK(fine_time == doctest::Approx(coarse_time).epsilon(0.05));
}

TEST_CASE("a linear relaxation lasts its response time, and at least one step") {
    for (const unsigned rate : {200U, 400U, 3200U}) {
        CAPTURE(rate);
        MotionSettings motion;
        motion.steps_per_second = rate;
        const auto step = per_tick_settings(motion);
        CHECK(step.linear_response_time() == step.response_time);
    }
    for (const unsigned rate : {25U, 50U, 100U, 150U}) {
        CAPTURE(rate);
        MotionSettings motion;
        motion.steps_per_second = rate;
        const auto step = per_tick_settings(motion);
        CHECK(step.response_time < 1.0f);
        CHECK(step.linear_response_time() == 1.0f);
    }
}

namespace {
MotionSettings profile_defaults(SteeringProfile profile) {
    MotionSettings motion;
    motion.profile = profile;
    return motion;
}

MotionSettings guaranteed_reciprocal() {
    auto motion = profile_defaults(SteeringProfile::reciprocal);
    motion.geometry.guaranteed_avoidance = true;
    return motion;
}

MotionSettings guaranteed_and_planned() {
    auto motion = guaranteed_reciprocal();
    motion.heatmap = false;
    motion.parking_traffic = motion.make_way = motion.departure_check = true;
    motion.numerics.route_ties_by_travel = true;
    motion.planning.wait_for_graph = motion.planning.detour_clearance = true;
    motion.planning.assignment = WorkAssignment::together;
    motion.planning.reservations = motion.planning.demand_parking = true;
    return motion;
}

double lone_trip_seconds(MotionSettings motion, unsigned steps_per_second) {
    constexpr double given_up = 40;
    constexpr Vec2 goal{1500, 900};
    auto floor = fixture();
    floor.producers.clear();
    Simulation simulation(floor);
    simulation.set_workload(false);
    motion.steps_per_second = steps_per_second;
    simulation.configure_motion(motion);
    REQUIRE(simulation.move_to(0, goal));
    simulation.run();
    while (simulation.fleet().movers[0].moving() && simulation.time() < given_up)
        simulation.tick();
    CHECK_FALSE(simulation.fleet().movers[0].moving());
    CHECK(simulation.fleet().movers[0].body.position == goal);
    CHECK(simulation.fleet().movers[0].body.velocity == Vec2{});
    return simulation.time();
}

std::uint64_t products_of_a_factory(MotionSettings motion, unsigned steps_per_second) {
    constexpr unsigned seconds = 120;
    Simulation simulation(load_blueprint(default_blueprint_directory() / "1680x960+.json"), 1);
    motion.steps_per_second = steps_per_second;
    simulation.configure_motion(motion);
    simulation.run();
    for (unsigned tick = 0; tick < seconds * steps_per_second; ++tick)
        simulation.tick();
    CHECK(simulation.motion().collisions() == 0);
    return simulation.production().completed();
}

struct CoarseStep {
    unsigned rate;
    std::uint64_t exact_trip_ticks, exact_products;
};
constexpr CoarseStep coarse_steps[] = {{25, 67, 7}, {50, 108, 8}, {100, 219, 8}};

void check_factory_at_coarse_steps(const MotionSettings &motion) {
    for (const auto &[rate, exact_trip_ticks, exact_products] : coarse_steps) {
        CAPTURE(rate);
        const auto products = products_of_a_factory(motion, rate);
        CAPTURE(exact_products);
        CHECK(products > 0);
        CHECK(2 * products >= exact_products);
    }
}
}

TEST_CASE(
    "a lone mover comes to rest in the middle of a cell at coarse steps, as soon as one relaxed exactly") {
    const std::pair<std::string, MotionSettings> motions[] = {
        {"reciprocal", profile_defaults(SteeringProfile::reciprocal)},
        {"original", profile_defaults(SteeringProfile::original)},
        {"reciprocal with the guarantee", guaranteed_reciprocal()},
        {"reciprocal with the guarantee and planning", guaranteed_and_planned()}};
    for (const auto &[rate, exact_trip_ticks, exact_products] : coarse_steps) {
        CAPTURE(rate);
        const double exact = double(exact_trip_ticks) / rate;
        for (const auto &[name, motion] : motions) {
            CAPTURE(name);
            CHECK(lone_trip_seconds(motion, rate) == doctest::Approx(exact).epsilon(0.05));
        }
    }
}

TEST_CASE("a factory makes products at 25, 50 and 100 steps per second under Reciprocal") {
    check_factory_at_coarse_steps(profile_defaults(SteeringProfile::reciprocal));
}

TEST_CASE("a factory makes products at 25, 50 and 100 steps per second under Original") {
    check_factory_at_coarse_steps(profile_defaults(SteeringProfile::original));
}

TEST_CASE("a factory makes products at 25, 50 and 100 steps per second under the guarantee with planning") {
    check_factory_at_coarse_steps(guaranteed_and_planned());
}

TEST_CASE("at a coarse step a mover takes the speed it wants in its first step") {
    for (const auto profile : {SteeringProfile::reciprocal, SteeringProfile::original}) {
        for (const unsigned rate : {25U, 50U, 100U, 120U, 150U}) {
            CAPTURE(std::string(profile_name(profile)));
            CAPTURE(rate);
            auto floor = fixture();
            floor.producers.clear();
            Simulation simulation(floor);
            simulation.set_workload(false);
            auto motion = profile_defaults(profile);
            motion.steps_per_second = rate;
            motion.acceleration_limit *= 100;
            simulation.configure_motion(motion);
            REQUIRE(simulation.move_to(0, {1900, 750}));
            simulation.run();
            simulation.tick();
            const float speed = kinetra::length(simulation.fleet().movers[0].body.velocity);
            CHECK(speed == doctest::Approx(speed_per_step(motion)).epsilon(0.001));
        }
    }
}

TEST_CASE("a mover under way when STEP goes down comes to rest on its goal, as soon as one relaxed exactly") {
    constexpr Vec2 goal{1900, 750};
    const auto arrival = [&](MotionSettings motion, unsigned coarse) {
        auto floor = fixture();
        floor.producers.clear();
        Simulation simulation(floor);
        simulation.set_workload(false);
        simulation.configure_motion(motion);
        REQUIRE(simulation.move_to(0, goal));
        simulation.run();
        const auto &mover = simulation.fleet().movers[0];
        while (simulation.time() < 1)
            simulation.tick();
        REQUIRE(kinetra::length(mover.body.velocity) > 1);
        motion.steps_per_second = coarse;
        simulation.configure_motion(motion);
        while (mover.moving() && simulation.time() < 20)
            simulation.tick();
        CHECK_FALSE(mover.moving());
        CHECK(mover.body.position == goal);
        CHECK(mover.body.velocity == Vec2{});
        return simulation.time();
    };
    constexpr std::pair<unsigned, std::uint64_t> exact_ticks_after_a_second[] = {
        {25, 77}, {50, 107}, {100, 213}};
    for (const auto &[coarse, exact_ticks] : exact_ticks_after_a_second) {
        CAPTURE(coarse);
        const double exact = 1 + double(exact_ticks) / coarse;
        for (const auto &motion : {profile_defaults(SteeringProfile::reciprocal),
                                   profile_defaults(SteeringProfile::original), guaranteed_reciprocal()}) {
            CAPTURE(std::string(profile_name(motion.profile)));
            CAPTURE(motion.geometry.guaranteed_avoidance);
            CHECK(arrival(motion, coarse) == doctest::Approx(exact).epsilon(0.05));
        }
    }
}

TEST_CASE(
    "a lone mover ends its trip at a coarse step at every SPEED from a quarter to four times the default") {
    for (const auto profile : {SteeringProfile::reciprocal, SteeringProfile::original}) {
        for (const unsigned rate : {25U, 50U, 100U}) {
            for (const double share : {0.25, 0.5, 2.0, 4.0}) {
                CAPTURE(std::string(profile_name(profile)));
                CAPTURE(rate);
                CAPTURE(share);
                auto motion = profile_defaults(profile);
                motion.speed *= share;
                lone_trip_seconds(motion, rate);
            }
        }
    }
}

TEST_CASE("recording every mover's forces and aids changes no run at a coarse step") {
    const auto environment = load_blueprint(i4sim::test::fixture_blueprint("test-environment"));
    for (const auto profile : {SteeringProfile::reciprocal, SteeringProfile::original}) {
        for (const unsigned rate : {25U, 100U}) {
            CAPTURE(std::string(profile_name(profile)));
            CAPTURE(rate);
            Simulation plain(environment, 42), watched(environment, 42);
            for (auto *simulation : {&plain, &watched}) {
                auto motion = profile_defaults(profile);
                motion.steps_per_second = rate;
                simulation->configure_motion(motion);
                simulation->run();
            }
            watched.diagnose_forces(true);
            watched.record_aids(kinetra::AidedBodies::all);
            bool same = true;
            for (unsigned tick = 0; tick < 90 * rate; ++tick) {
                plain.tick();
                watched.tick();
                for (std::size_t i = 0; i < plain.fleet().movers.size(); ++i) {
                    const auto &a = plain.fleet().movers[i].body, &b = watched.fleet().movers[i].body;
                    same = same && a.position == b.position && a.velocity == b.velocity;
                }
            }
            CHECK(same);
            CHECK(plain.production().completed() > 0);
            CHECK(plain.production().completed() == watched.production().completed());
        }
    }
}

TEST_CASE("a change of step while running keeps each mover's speed and adds up the time") {
    auto b = fixture();
    b.producers.clear();
    Simulation s(b);
    s.set_workload(false);
    REQUIRE(s.move_to(0, {2000, 1300}));
    s.run();
    for (int i = 0; i < 100; ++i)
        s.tick();
    const auto before = s.fleet().movers[0].body;
    REQUIRE(kinetra::length(before.velocity) > 1);
    auto motion = s.motion_settings();
    motion.steps_per_second = 100;
    s.configure_motion(motion);
    const auto coarse = s.fleet().movers[0].body;
    CHECK(coarse.velocity.x == doctest::Approx(before.velocity.x * 2));
    CHECK(coarse.velocity.y == doctest::Approx(before.velocity.y * 2));
    CHECK(coarse.acceleration.x == doctest::Approx(before.acceleration.x * 4));
    CHECK(coarse.acceleration.y == doctest::Approx(before.acceleration.y * 4));
    CHECK(kinetra::distance(coarse.position, before.position) == 0);
    CHECK(s.time() == doctest::Approx(0.5));
    for (int i = 0; i < 50; ++i)
        s.tick();
    CHECK(s.time() == doctest::Approx(1.0));
    const auto middle = s.fleet().movers[0].body;
    REQUIRE(kinetra::length(middle.velocity) > 1);
    motion.steps_per_second = 400;
    s.configure_motion(motion);
    const auto &fine = s.fleet().movers[0].body;
    CHECK(fine.velocity.x == doctest::Approx(middle.velocity.x / 4));
    CHECK(fine.velocity.y == doctest::Approx(middle.velocity.y / 4));
    CHECK(fine.acceleration.x == doctest::Approx(middle.acceleration.x / 16));
    CHECK(fine.acceleration.y == doctest::Approx(middle.acceleration.y / 16));
    for (int i = 0; i < 100; ++i)
        s.tick();
    CHECK(s.ticks() == 250);
    CHECK(s.time() == doctest::Approx(1.25));
    CHECK_MESSAGE(kinetra::length(s.fleet().movers[0].body.velocity) <= 1.0f + 1e-6f,
                  "the top speed per step is 1 mm");
}

TEST_CASE("the time cap holds at every step and across a change of step") {
    auto limited = fixture();
    limited.time_cap = 0.5;
    const auto finish = [&](unsigned steps_per_second) {
        Simulation s(limited);
        auto motion = s.motion_settings();
        motion.steps_per_second = steps_per_second;
        s.configure_motion(motion);
        s.run();
        while (s.running())
            s.tick();
        CHECK(s.state() == RunState::finished);
        CHECK(s.time() >= 0.5 - 1e-12);
        CHECK(s.time() < 0.5 + 1.0 / steps_per_second);
        return s.ticks();
    };
    CHECK(finish(200) == 100);
    CHECK(finish(400) == 200);
    CHECK(finish(3) == 2);
    Simulation changed(limited);
    changed.run();
    for (int i = 0; i < 50; ++i)
        changed.tick();
    auto motion = changed.motion_settings();
    motion.steps_per_second = 400;
    changed.configure_motion(motion);
    while (changed.running())
        changed.tick();
    CHECK_MESSAGE(changed.ticks() == 150, "a quarter second at 200, then a quarter second at 400");
    CHECK(changed.time() == doctest::Approx(0.5));
}

TEST_CASE("the step and the horizon in steps are checked") {
    Simulation s(fixture());
    const auto rejected = [&](auto change) {
        auto motion = s.motion_settings();
        change(motion);
        const auto before = s.motion_settings();
        bool threw = false;
        try {
            s.configure_motion(motion);
        } catch (const std::invalid_argument &) {
            threw = true;
        }
        if (threw) {
            CHECK(s.motion_settings().steps_per_second == before.steps_per_second);
            CHECK(s.motion_settings().horizon == before.horizon);
        }
        return threw;
    };
    CHECK(rejected([](MotionSettings &m) { m.steps_per_second = 0; }));
    CHECK(rejected([](MotionSettings &m) { m.steps_per_second = most_steps_per_second + 1; }));
    CHECK(rejected([](MotionSettings &m) { m.steps_per_second = 6401; }));
    CHECK(rejected([](MotionSettings &m) { m.horizon = 5.125; }));
    CHECK(rejected([](MotionSettings &m) { m.speed = std::numeric_limits<double>::infinity(); }));
    CHECK(rejected([](MotionSettings &m) { m.acceleration_limit = 1e300; }));
    CHECK_FALSE(rejected([](MotionSettings &m) { m.steps_per_second = 1600; }));
    CHECK_FALSE(rejected([](MotionSettings &m) { m.steps_per_second = 6400; }));
    CHECK_FALSE(rejected([](MotionSettings &m) {
        m.steps_per_second = 200;
        m.horizon = 5.12;
    }));
}

TEST_CASE("a blueprint caps a run in seconds and refuses the old tick cap") {
    const auto dir = std::filesystem::temp_directory_path() / "kinetra-i4sim-regression";
    std::filesystem::create_directories(dir);
    const auto with_cap = [&](const std::string &name, const std::string &cap) {
        const auto file = dir / (name + ".json");
        std::ofstream(file)
            << R"({"name": "cap", "dimension": {"X": 1440, "Y": 960}, )" << cap
            << R"("cellsize": {"X": 240, "Y": 240}, "moverMaxExtent": 155, "producerMaxQueue": 1,
            "movers": [{"id": 1, "model": "APM4220", "position": {"X": 659.75, "Y": 459.75}}]})";
        return file;
    };
    CHECK(load_blueprint(with_cap("seconds", R"("timeCap": 2.5,)")).time_cap == 2.5);
    CHECK(std::isinf(load_blueprint(with_cap("none", "")).time_cap));
    const auto error = [&](const std::string &name, const std::string &cap) {
        try {
            load_blueprint(with_cap(name, cap));
        } catch (const std::runtime_error &e) {
            return std::string(e.what());
        }
        return std::string();
    };
    CHECK(error("ticks", R"("tickCap": 10000,)").find("give timeCap in seconds") != std::string::npos);
    CHECK(error("zero", R"("timeCap": 0,)").find("timeCap must be a positive number") != std::string::npos);
    CHECK(error("text", R"("timeCap": "1",)").find("timeCap must be a positive number") != std::string::npos);
}

TEST_CASE(
    "a disruption takes effect at the next tick boundary and is kept with the first tick that runs it") {
    Simulation s(load_blueprint(i4sim::test::fixture_blueprint("test-environment")), 3);
    s.run();
    for (int i = 0; i < 10; ++i)
        s.tick();
    CHECK(s.disrupt({DisruptionKind::mover_failure, 2, true}));
    CHECK(s.disrupted(DisruptionKind::mover_failure, 2));
    CHECK(s.fleet().movers[2].operator_held);
    CHECK(s.fleet().movers[2].body.velocity == Vec2{});
    CHECK_FALSE(s.disrupt({DisruptionKind::mover_failure, 2, true}));
    REQUIRE(s.disruptions().size() == 1);
    CHECK(s.disruptions()[0].disruption == Disruption{DisruptionKind::mover_failure, 2, true});
    CHECK(s.disruptions()[0].tick == 11);
    s.tick();
    CHECK(s.disrupt({DisruptionKind::producer_stop, 1, true}));
    CHECK(s.production().producers()[1].blocked);
    CHECK(s.disrupt({DisruptionKind::mover_failure, 2, false}));
    CHECK_FALSE(s.fleet().movers[2].operator_held);
    REQUIRE(s.disruptions().size() == 3);
    CHECK(s.disruptions()[1].tick == 12);
    CHECK(s.disruptions()[2].tick == 12);
    CHECK_THROWS_AS(s.disrupt({DisruptionKind::mover_failure, 11, true}), std::out_of_range);
    CHECK_THROWS_AS(s.disrupt({DisruptionKind::producer_stop, 4, true}), std::out_of_range);
    CHECK(s.disruptions().size() == 3);
}

TEST_CASE("the right-click hold and the producer toggle are recorded disruptions") {
    Simulation s(load_blueprint(i4sim::test::fixture_blueprint("test-environment")), 3);
    s.toggle_mover(0);
    s.toggle_producer(0);
    s.toggle_mover(0);
    REQUIRE(s.disruptions().size() == 3);
    CHECK(s.disruptions()[0].disruption == Disruption{DisruptionKind::mover_failure, 0, true});
    CHECK(s.disruptions()[1].disruption == Disruption{DisruptionKind::producer_stop, 0, true});
    CHECK(s.disruptions()[2].disruption == Disruption{DisruptionKind::mover_failure, 0, false});
}

TEST_CASE("the same disruption at the same tick repeats to the same fingerprint, and changes the run") {
    const auto blueprint = load_blueprint(i4sim::test::fixture_blueprint("test-environment"));
    const auto run = [&blueprint](bool disrupted) {
        Simulation s(blueprint, 5);
        s.run();
        for (int i = 0; i < 2000; ++i) {
            if (disrupted && s.ticks() == 300)
                s.disrupt({DisruptionKind::mover_failure, 1, true});
            if (disrupted && s.ticks() == 900)
                s.disrupt({DisruptionKind::mover_failure, 1, false});
            s.tick();
        }
        return s.fingerprint();
    };
    CHECK(run(true) == run(true));
    CHECK(run(true) != run(false));
    CHECK(run(false) == run(false));
}

TEST_CASE("a failed mover stands still and takes no work until it is repaired") {
    Simulation s(load_blueprint(i4sim::test::fixture_blueprint("test-environment")), 5);
    s.run();
    s.disrupt({DisruptionKind::mover_failure, 0, true});
    const auto where = s.fleet().movers[0].body.position;
    for (int i = 0; i < 3000; ++i) {
        s.tick();
        REQUIRE(s.fleet().movers[0].body.position == where);
    }
    CHECK_FALSE(s.fleet().movers[0].product.has_value());
    const auto elsewhere = s.fleet().movers[5].body.position;
    const auto refused = s.move_to(0, elsewhere);
    REQUIRE_FALSE(refused);
    CHECK(refused.rejection == std::optional{GoalRejection::held});
    s.disrupt({DisruptionKind::mover_failure, 0, false});
    const auto after = s.move_to(0, elsewhere);
    CHECK(after.rejection != std::optional{GoalRejection::held});
}

TEST_CASE("a scheduled disruption applies at the first tick boundary at or after its time") {
    Simulation s(load_blueprint(i4sim::test::fixture_blueprint("test-environment")), 5);
    s.schedule(
        {{{DisruptionKind::mover_failure, 3, true}, 1.0}, {{DisruptionKind::producer_stop, 2, true}, 0.5}});
    s.run();
    while (s.time() < 1.5)
        s.tick();
    REQUIRE(s.disruptions().size() == 2);
    CHECK(s.disruptions()[0].disruption.kind == DisruptionKind::producer_stop);
    const auto &failure = s.disruptions()[1];
    CHECK(failure.disruption == Disruption{DisruptionKind::mover_failure, 3, true});
    CHECK(s.time_at(failure.tick - 1) >= 1.0);
    CHECK(s.time_at(failure.tick - 2) < 1.0);
    CHECK_THROWS_AS(s.schedule({{{DisruptionKind::mover_failure, 99, true}, 1.0}}), std::out_of_range);
    CHECK_THROWS_AS(s.schedule({{{DisruptionKind::mover_failure, 0, true}, -1.0}}), std::invalid_argument);
}

TEST_CASE("a scenario's disruptions are read, named by ID or index, and refused when they name nothing") {
    const auto scenario = load_scenario(i4sim::test::fixture_blueprint("disruption-environment"));
    REQUIRE(scenario);
    REQUIRE(scenario->disruptions.size() == 4);
    CHECK(scenario->disruptions[0].seconds == 20);
    CHECK(scenario->disruptions[0].kind == DisruptionKind::mover_failure);
    CHECK(scenario->disruptions[0].target == "APM4220_1");
    CHECK(scenario->disruptions[2].repair);
    Simulation s(load_blueprint(i4sim::test::fixture_blueprint("disruption-environment")), 1);
    apply_scenario(*scenario, s);
    CHECK(s.scheduled().size() == 4);
    CHECK(resolve_disruption(s, DisruptionKind::mover_failure, "3", true) ==
          Disruption{DisruptionKind::mover_failure, 3, false});
    CHECK_THROWS_WITH_AS(resolve_disruption(s, DisruptionKind::producer_stop, "Crane_1", false),
                         doctest::Contains("names no producer: Crane_1"), std::runtime_error);

    const auto dir = std::filesystem::temp_directory_path() / "kinetra-i4sim-disruptions";
    std::filesystem::create_directories(dir);
    const auto refused = [&dir](const std::string &entry) {
        auto root = nlohmann::json::parse(std::ifstream(i4sim::test::fixture_blueprint("test-environment")));
        root["scenario"] = nlohmann::json::parse(R"({"disruptions": [)" + entry + "]}");
        const auto file = dir / "scenario.json";
        std::ofstream(file) << root.dump();
        try {
            (void)load_scenario(file);
        } catch (const std::runtime_error &e) {
            return std::string(e.what());
        }
        return std::string();
    };
    CHECK(refused(R"({"seconds": 1})").find("one of a mover, a producer, an aisle or a product") !=
          std::string::npos);
    CHECK(refused(R"({"seconds": 1, "mover": "1", "producer": "1"})").find("one of") != std::string::npos);
    CHECK(refused(R"({"mover": "1"})").find("seconds of zero or more") != std::string::npos);
    CHECK(refused(R"({"seconds": -2, "mover": "1"})").find("seconds of zero or more") != std::string::npos);
    CHECK(refused(R"({"seconds": 1, "mover": ""})").find("must be an ID") != std::string::npos);
    CHECK(refused(R"({"seconds": 1, "mover": "1", "when": 3})").find("when") != std::string::npos);
    std::filesystem::remove_all(dir);
}

TEST_CASE("recovery compares the throughput after a disruption with the minute before it" *
          doctest::test_suite("long")) {
    Simulation s(load_blueprint(i4sim::test::fixture_blueprint("disruption-environment")), 1);
    apply_scenario(*load_scenario(i4sim::test::fixture_blueprint("disruption-environment")), s);
    s.run();
    while (s.time() < 130)
        s.tick();
    const auto recoveries = i4sim::recoveries(s);
    REQUIRE(recoveries.size() == 2);
    const auto &mover = recoveries[0];
    CHECK(mover.start.disruption == Disruption{DisruptionKind::mover_failure, 0, true});
    CHECK(mover.start_seconds == doctest::Approx(20).epsilon(0.01));
    REQUIRE(mover.ended_seconds);
    CHECK(*mover.ended_seconds == doctest::Approx(50).epsilon(0.01));
    CHECK(mover.window_seconds == doctest::Approx(mover.start_seconds));
    REQUIRE(mover.before_per_minute);
    REQUIRE(mover.now_per_minute);
    CHECK(*mover.before_per_minute == 0);
    CHECK_FALSE(mover.back_after);
    const auto &producer = recoveries[1];
    CHECK(producer.start.disruption.kind == DisruptionKind::producer_stop);
    REQUIRE(producer.ended_seconds);
    CHECK(*producer.ended_seconds == doctest::Approx(40).epsilon(0.01));
    REQUIRE(producer.before_per_minute);
    CHECK(*producer.before_per_minute > 0);
    REQUIRE(producer.back_after);
    CHECK(*producer.back_after == doctest::Approx(producer.window_seconds));
    const auto report = run_report(s);
    REQUIRE(report.disruptions.size() == 2);
    CHECK(report.disruptions[0].before_per_minute == mover.before_per_minute);
    CHECK(report.disruptions[0].back_after == mover.back_after);
    CHECK(target_id(s, mover.start.disruption) == "APM4220_1");

    const auto summary = nlohmann::json::parse(s.summary());
    REQUIRE(summary["disruptions"].size() == 2);
    const auto &written = summary["disruptions"][0];
    CHECK(written["kind"] == "mover_failure");
    CHECK(written["target"] == "APM4220_1");
    CHECK(written["tick"] == mover.start.tick);
    CHECK(written["seconds"].get<double>() == doctest::Approx(mover.start_seconds));
    CHECK(written["endedSeconds"].get<double>() == doctest::Approx(*mover.ended_seconds));
    CHECK(written["delayed"] == mover.start.delayed);
    CHECK(written["beforePerMinute"].get<double>() == doctest::Approx(*mover.before_per_minute));
    CHECK(written["nowPerMinute"].get<double>() == doctest::Approx(*mover.now_per_minute));
    CHECK(written["backAfterSeconds"].is_null());
    CHECK(summary["disruptions"][1]["kind"] == "producer_stop");
    CHECK(summary["disruptions"][1]["backAfterSeconds"].get<double>() ==
          doctest::Approx(*producer.back_after));
}

TEST_CASE("a run without disruptions writes none to its summary") {
    auto s = seeded_run();
    for (int i = 0; i < 100; ++i)
        s.tick();
    CHECK_FALSE(nlohmann::json::parse(s.summary()).contains("disruptions"));
}

TEST_CASE("a disruption too early for a window before it has no throughput to compare") {
    Simulation s(load_blueprint(i4sim::test::fixture_blueprint("test-environment")), 1);
    s.run();
    s.tick();
    s.disrupt({DisruptionKind::mover_failure, 0, true});
    while (s.time() < 30)
        s.tick();
    const auto recoveries = i4sim::recoveries(s);
    REQUIRE(recoveries.size() == 1);
    CHECK_FALSE(recoveries[0].before_per_minute);
    CHECK_FALSE(recoveries[0].back_after);
    CHECK_FALSE(recoveries[0].ended);
}

TEST_CASE("scheduled disruptions apply in time order, ties in their written order, and a no-op is not kept") {
    Simulation s(load_blueprint(i4sim::test::fixture_blueprint("test-environment")), 5);
    s.schedule({{{DisruptionKind::mover_failure, 2, true}, 1.0},
                {{DisruptionKind::mover_failure, 2, false}, 1.0},
                {{DisruptionKind::mover_failure, 3, true}, 0.5},
                {{DisruptionKind::mover_failure, 3, true}, 0.7}});
    s.run();
    while (s.time() < 1.5)
        s.tick();
    REQUIRE(s.disruptions().size() == 3);
    CHECK(s.disruptions()[0].disruption == Disruption{DisruptionKind::mover_failure, 3, true});
    CHECK(s.disruptions()[1].disruption == Disruption{DisruptionKind::mover_failure, 2, true});
    CHECK(s.disruptions()[2].disruption == Disruption{DisruptionKind::mover_failure, 2, false});
    CHECK(s.disruptions()[1].tick == s.disruptions()[2].tick);
    CHECK(s.time_at(s.disruptions()[0].tick - 1) < 0.7);
    CHECK_FALSE(s.disrupted(DisruptionKind::mover_failure, 2));
    CHECK(s.disrupted(DisruptionKind::mover_failure, 3));
}

TEST_CASE("a disruption scheduled exactly on a tick boundary is applied at that boundary") {
    Simulation s(load_blueprint(i4sim::test::fixture_blueprint("test-environment")), 5);
    s.schedule({{{DisruptionKind::producer_stop, 0, true}, s.time_at(120)}});
    s.run();
    while (s.ticks() < 130)
        s.tick();
    REQUIRE(s.disruptions().size() == 1);
    CHECK(s.disruptions()[0].tick == 121);
}

TEST_CASE("recovery's rates and back-after follow the trailing-window definition on the run's own finishes" *
          doctest::test_suite("long")) {
    Simulation s(load_blueprint(i4sim::test::blueprint_directory() / "3840x2400.json"), 5);
    std::vector<ScheduledDisruption> schedule{{{DisruptionKind::mover_failure, 0, true}, 100}};
    for (std::size_t p = 0; p < s.production().producers().size(); ++p) {
        schedule.push_back({{DisruptionKind::producer_stop, p, true}, 90});
        schedule.push_back({{DisruptionKind::producer_stop, p, false}, 150});
    }
    s.schedule(schedule);
    s.run();
    while (s.time() < 330)
        s.tick();
    std::vector<double> finished;
    for (const auto &product : s.production().completed_products())
        finished.push_back(s.time_at(product.finished));
    std::ranges::sort(finished);
    const auto in = [&finished](double from, double to) {
        return double(std::ranges::count_if(finished, [&](double t) { return t > from && t <= to; }));
    };
    const double now = s.time();
    const auto recoveries = i4sim::recoveries(s);
    REQUIRE(recoveries.size() == s.production().producers().size() + 1);
    bool some_back = false;
    for (const auto &recovery : recoveries) {
        const double start = recovery.start_seconds;
        const double window = std::min(60.0, start);
        CHECK(recovery.window_seconds == doctest::Approx(window));
        const double before = in(start - window, start);
        REQUIRE(before >= 5);
        REQUIRE(recovery.before_per_minute);
        CHECK(*recovery.before_per_minute == doctest::Approx(before * 60 / window));
        REQUIRE(recovery.now_per_minute);
        CHECK(*recovery.now_per_minute == doctest::Approx(in(now - window, now) * 60 / window));
        std::vector<double> candidates{start + window};
        for (const double t : finished)
            if (t > start + window && t <= now)
                candidates.push_back(t);
        std::optional<double> expected;
        for (const double t : candidates)
            if (before > 0 && t <= now && in(t - window, t) >= 0.9 * before) {
                expected = t - start;
                break;
            }
        REQUIRE(recovery.back_after.has_value() == expected.has_value());
        if (expected) {
            some_back = true;
            CHECK(*recovery.back_after == doctest::Approx(*expected));
        }
    }
    CHECK(some_back);
}

TEST_CASE("a failure counts the product it strands and the product still finishes after the repair") {
    Simulation s(load_blueprint(i4sim::test::fixture_blueprint("test-environment")), 5);
    s.run();
    std::optional<std::size_t> carrier;
    while (!carrier && s.ticks() < 5000) {
        s.tick();
        for (std::size_t i = 0; i < s.fleet().movers.size(); ++i)
            if (s.fleet().movers[i].product)
                carrier = i;
    }
    REQUIRE(carrier);
    const auto product = *s.fleet().movers[*carrier].product;
    REQUIRE(s.disrupt({DisruptionKind::mover_failure, *carrier, true}));
    CHECK(s.disruptions().back().delayed == 1);
    for (int i = 0; i < 600; ++i)
        s.tick();
    CHECK(s.fleet().movers[*carrier].product == std::optional{product});
    s.disrupt({DisruptionKind::mover_failure, *carrier, false});
    const auto done = [&] {
        return std::ranges::any_of(s.production().completed_products(),
                                   [&](const auto &p) { return p.id == product; });
    };
    for (int i = 0; i < 60000 && !done(); ++i)
        s.tick();
    CHECK(done());

    std::optional<std::size_t> busy;
    for (int i = 0; i < 20000 && !busy; ++i) {
        s.tick();
        for (std::size_t p = 0; p < s.production().producers().size(); ++p)
            if (s.production().producers()[p].queue.size() >= 2)
                busy = p;
    }
    REQUIRE(busy);
    const auto queued = s.production().producers()[*busy].queue.size();
    REQUIRE(s.disrupt({DisruptionKind::producer_stop, *busy, true}));
    CHECK(s.disruptions().back().delayed == queued);
}
