#include "i4sim/blueprint/blueprint.h"
#include "i4sim/simulation/detail/planning.h"
#include "i4sim/simulation/detail/simulation_constants.h"
#include "i4sim/simulation/simulation.h"
#include "i4sim/simulation/snapshot.h"
#include "i4sim/testing/showcase.h"
#include "i4sim/testing/standing.h"

#include <doctest/doctest.h>
#include <kinetra/simulation/exact_text.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <iterator>
#include <limits>
#include <optional>
#include <random>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

using namespace i4sim;
using kinetra::Vec2;

namespace {
MotionSettings driving() {
    MotionSettings settings;
    settings.profile = SteeringProfile::reciprocal;
    settings.heatmap = false;
    settings.route_recovery = settings.parking_traffic = settings.junction_traffic =
        settings.corridor_traffic = settings.predictive_passing = settings.make_way =
            settings.departure_check = settings.right_of_way = true;
    settings.geometry.guaranteed_avoidance = true;
    settings.planning = {.wait_for_graph = true,
                         .detour_clearance = true,
                         .assignment = WorkAssignment::together,
                         .reservations = true};
    return settings;
}

MotionSettings new_default() {
    MotionSettings settings;
    settings.profile = SteeringProfile::reciprocal;
    settings.heatmap = false;
    settings.parking_traffic = settings.make_way = settings.departure_check = true;
    settings.numerics.route_ties_by_travel = true;
    settings.geometry.guaranteed_avoidance = true;
    settings.planning = {.wait_for_graph = true,
                         .detour_clearance = true,
                         .assignment = WorkAssignment::together,
                         .reservations = true,
                         .demand_parking = true};
    return settings;
}

Simulation on_floor(std::string_view floor, const MotionSettings &settings = driving(),
                    std::uint32_t seed = 1) {
    const auto file = floor == "test-environment"
                          ? i4sim::test::fixture_blueprint(floor)
                          : i4sim::test::blueprint_directory() / (std::string(floor) + ".json");
    Simulation simulation(load_blueprint(file), seed);
    simulation.configure_motion(settings);
    simulation.record_events(true);
    simulation.run();
    return simulation;
}

Simulation crossing() {
    constexpr float lane = 200, side = 13 * lane;
    const Vec2 half = mover_spec(Model::apm4220).dimension / 2;
    Blueprint floor;
    floor.name = "crossing";
    floor.dimension = {side, side};
    floor.cell_size = {lane, lane};
    floor.mover_max_extent = 155;
    floor.producer_max_queue = 2;
    for (const Vec2 corner : {Vec2{0, 0}, Vec2{7 * lane, 0}, Vec2{0, 7 * lane}, Vec2{7 * lane, 7 * lane}})
        floor.zones.push_back({"wall", corner, {6 * lane, 6 * lane}});
    floor.movers = {{"0", Model::apm4220, Vec2{100, 6.5f * lane} - half},
                    {"1", Model::apm4220, Vec2{6.5f * lane, 300} - half}};
    Simulation simulation(floor);
    simulation.set_workload(false);
    simulation.configure_motion(driving());
    REQUIRE(simulation.move_to(0, {side - 100, 6.5f * lane}));
    REQUIRE(simulation.move_to(1, {6.5f * lane, side - 100}));
    simulation.run();
    return simulation;
}

Simulation three_in_a_lane_with_two_bays() {
    const Vec2 half = mover_spec(Model::apm4220).dimension / 2;
    Blueprint floor;
    floor.name = "a lane with two bays";
    floor.dimension = {1000, 400};
    floor.cell_size = {200, 200};
    floor.mover_max_extent = 155;
    floor.producer_max_queue = 2;
    for (const float x : {0.f, 400.f, 800.f})
        floor.zones.push_back({"wall", {x, 0}, {200, 200}});
    floor.movers = {{"0", Model::apm4220, Vec2{900, 300} - half},
                    {"1", Model::apm4220, Vec2{300, 300} - half},
                    {"2", Model::apm4220, Vec2{500, 300} - half}};
    Simulation simulation(floor);
    simulation.set_workload(false);
    simulation.configure_motion(driving());
    REQUIRE(simulation.move_to(0, {300, 300}));
    REQUIRE(simulation.move_to(1, {700, 300}));
    REQUIRE(simulation.move_to(2, {700, 100}));
    simulation.run();
    return simulation;
}

Simulation meeting_in_a_hall() {
    const Vec2 half = mover_spec(Model::apm4220).dimension / 2;
    const Vec2 left{100, 100}, right{2500, 700};
    Blueprint floor;
    floor.name = "hall";
    floor.dimension = {2600, 800};
    floor.cell_size = {200, 200};
    floor.mover_max_extent = 155;
    floor.producer_max_queue = 2;
    floor.movers = {{"0", Model::apm4220, left - half}, {"1", Model::apm4220, right - half}};
    Simulation simulation(floor);
    simulation.set_workload(false);
    simulation.configure_motion(driving());
    REQUIRE(simulation.move_to(0, right));
    REQUIRE(simulation.move_to(1, left));
    simulation.run();
    return simulation;
}

bool on_the_way_of(const detail::MoverPlan &plan, std::span<const Vec2> route) {
    std::vector<Vec2> places{plan.position};
    for (const auto &segment : plan.segments)
        if (segment.from != segment.to)
            places.push_back(segment.to);
    std::size_t shared = 0;
    while (shared < route.size() && shared + 1 < places.size() &&
           route[route.size() - 1 - shared] == places[places.size() - 1 - shared])
        ++shared;
    const std::size_t next = places.size() - shared;
    const Vec2 from = next == 0 ? places[0] : places[next - 1],
               to = places[std::min(next, places.size() - 1)];
    return (shared > 0 || places.size() == 1) &&
           std::ranges::all_of(route.first(route.size() - shared), [&](Vec2 place) {
               return kinetra::distance_to_segment(place, from, to) <= plan.shape.margin;
           });
}

std::vector<std::string> words_of(const std::string &text, const std::string &tag) {
    std::istringstream line(text.substr(text.find('\n' + tag + ' ') + 1));
    std::string words;
    std::getline(line, words);
    std::istringstream split(words);
    return {std::istream_iterator<std::string>(split), {}};
}
}

TEST_CASE("driving by plans needs path planning, the wait-for graph and the guarantee") {
    auto simulation = on_floor("test-environment", MotionSettings{});
    auto without_routes = driving(), without_graph = driving(), without_guarantee = driving(),
         other_profile = driving();
    without_routes.path_planning = false;
    without_graph.planning.wait_for_graph = false;
    without_guarantee.geometry.guaranteed_avoidance = false;
    other_profile.profile = SteeringProfile::original;
    for (const auto &settings : {without_routes, without_graph, without_guarantee, other_profile})
        CHECK_THROWS_AS(simulation.configure_motion(settings), std::invalid_argument);
    CHECK_FALSE(simulation.motion_settings().planning.reservations);
    CHECK_NOTHROW(simulation.configure_motion(driving()));
    auto fault_alone = driving();
    fault_alone.planning.reservations = false;
    fault_alone.planning.reservation_mutation = ReservationMutation::ignore_others;
    CHECK_THROWS_AS(simulation.configure_motion(fault_alone), std::invalid_argument);
}

TEST_CASE("what gives movers other targets rests while they drive by plans, and comes back after it") {
    auto simulation = on_floor("8640x4800");
    const auto remedies = [&] {
        const auto &timers = simulation.fleet().timers;
        const auto events = simulation.event_log().events();
        return timers.replans + timers.route_recoveries + timers.corridor_recoveries +
               std::uint64_t(std::ranges::count_if(events, [](const SimulationEvent &event) {
                   return event.kind == EventKind::right_of_way_granted ||
                          event.kind == EventKind::passing_formed;
               }));
    };
    for (int tick = 0; tick < 4000; ++tick) {
        simulation.tick();
        REQUIRE(simulation.fleet().junction_waiting() == 0);
        REQUIRE(simulation.fleet().corridor_waiting() == 0);
    }
    CHECK(remedies() == 0);
    CHECK(simulation.motion_settings().junction_traffic);

    auto off = driving();
    off.planning.reservations = false;
    simulation.configure_motion(off);
    for (int tick = 0; tick < 4000; ++tick)
        simulation.tick();
    CHECK(remedies() > 0);
}

TEST_CASE("a mover's route leads over the places of its plan") {
    auto simulation = on_floor("4320x2400");
    std::size_t seen = 0;
    for (int tick = 0; tick < 6000; ++tick) {
        simulation.tick();
        const double now = simulation.time_at(simulation.ticks() - 1);
        for (std::size_t i = 0; i < simulation.fleet().movers.size(); ++i) {
            const auto &plan = simulation.planning().plans()[i];
            const auto &mover = simulation.fleet().movers[i];
            if (!plan.planned || plan.tried != now || !mover.moving() || simulation.fleet().yields[i] ||
                mover.destination != plan.destination)
                continue;
            ++seen;
            REQUIRE(mover.route.route().back() == mover.destination);
            for (const Vec2 place : mover.route.route())
                REQUIRE(std::ranges::any_of(plan.segments, [&](const kinetra::TrajectorySegment &segment) {
                    return segment.to == place;
                }));
        }
    }
    CHECK(seen > 50);
}

TEST_CASE("a mover stops where its plan stops, within the braking distance, and leaves at its departure") {
    auto simulation = crossing();
    simulation.tick();
    const auto &body = simulation.fleet().movers[1].body;
    const auto braking = detail::braking_distance(float(simulation.motion_settings().speed),
                                                  float(simulation.motion_settings().acceleration_limit));
    int stood = 0;
    double left = 0, departure = 0;
    Vec2 stop;
    while (simulation.fleet().movers[1].moving() && simulation.ticks() < 6000) {
        const double now = simulation.time_at(simulation.ticks() - 1);
        const auto &segments = simulation.planning().plans()[1].segments;
        const auto here = std::ranges::find_if(
            segments, [&](const kinetra::TrajectorySegment &segment) { return segment.end > now; });
        if (here != segments.end() && here->from == here->to && here->end < 1e6 && now > here->start + 0.05) {
            ++stood;
            stop = here->to;
            departure = here->end;
            REQUIRE(kinetra::distance(body.position, stop) < braking);
        }
        simulation.tick();
        if (departure > 0 && left == 0 && kinetra::distance(body.position, stop) > braking)
            left = simulation.time();
    }
    CHECK(stood > 20);
    CHECK(left > departure);
    CHECK(left < departure + 0.05);
    CHECK_FALSE(simulation.fleet().movers[1].moving());
    CHECK(simulation.motion().collisions() == 0);
}

TEST_CASE("a mover is told to stop only once the stop is the next place on its route") {
    auto simulation = on_floor("4320x2400");
    std::size_t told = 0;
    for (int tick = 0; tick < 8000; ++tick) {
        simulation.tick();
        for (std::size_t i = 0; i < simulation.fleet().movers.size(); ++i) {
            const auto &control = simulation.fleet().controls[i];
            const auto &mover = simulation.fleet().movers[i];
            const auto route = mover.route.route();
            if (!control || control->zone != detail::plan_control || route.empty())
                continue;
            ++told;
            const bool passed = std::ranges::find(route, control->target) == route.end();
            REQUIRE((passed || route.front() == control->target || test::is_on(mover, control->target)));
        }
    }
    CHECK(told > 100);
}

TEST_CASE("a mover whose plan comes back over the stop it stands on is told of that stop again only as its "
          "next place") {
    auto simulation = three_in_a_lane_with_two_bays();
    const auto &mover = simulation.fleet().movers[2];
    const Vec2 stop{500, 300};
    int stood = 0, left = 0, again = 0;
    while (again == 0) {
        REQUIRE(simulation.ticks() < 2000);
        simulation.tick();
        const auto route = mover.route.route();
        const auto &control = simulation.fleet().controls[2];
        const bool told = control && control->zone == detail::plan_control && control->target == stop;
        const bool later =
            !route.empty() && route.front() != stop && std::ranges::find(route, stop) != route.end();
        if (!test::is_on(mover, stop)) {
            left += later;
            REQUIRE_FALSE((told && later));
        } else if (left == 0) {
            stood += told && later;
        }
        again += left > 0 && told && !route.empty() && route.front() == stop;
    }
    CHECK(stood > 0);
    CHECK(left > 0);
}

TEST_CASE("a mover drives to a stop at full speed and stands on it when the plan does") {
    auto simulation = on_floor("4320x2400");
    const auto braking = detail::braking_distance(float(simulation.motion_settings().speed),
                                                  float(simulation.motion_settings().acceleration_limit));
    std::vector<double> driven_to(simulation.fleet().movers.size());
    int stops = 0, late = 0;
    for (int tick = 0; tick < 16000; ++tick) {
        simulation.tick();
        const double now = simulation.time_at(simulation.ticks());
        for (std::size_t i = 0; i < driven_to.size(); ++i) {
            const auto &plan = simulation.planning().plans()[i];
            if (!plan.planned || !simulation.fleet().movers[i].moving())
                continue;
            for (std::size_t part = 1; part + 1 < plan.claimed.size(); ++part) {
                const auto &stop = plan.claimed[part];
                if (stop.from != stop.to || stop.start == driven_to[i] || now < stop.start + 0.02 ||
                    now > stop.start + 0.03 || stop.end < now + 0.02)
                    continue;
                driven_to[i] = stop.start;
                ++stops;
                late += kinetra::distance(simulation.fleet().movers[i].body.position, stop.to) > braking;
            }
        }
    }
    CHECK(stops > 10);
    CHECK(late * 10 <= stops);
}

TEST_CASE("on a factory floor a mover that waits for its departure has no edge, one at its claim's end has") {
    auto simulation = on_floor("8640x4800");
    int timed = 0, for_others = 0;
    for (int tick = 0; tick < 16000; ++tick) {
        simulation.tick();
        const auto &planning = simulation.planning();
        const auto graph = simulation.wait_graph();
        for (std::size_t i = 0; i < simulation.fleet().movers.size(); ++i) {
            const auto holders = graph.holders(i);
            if (planning.waits_until_departure(i)) {
                ++timed;
                REQUIRE(holders.empty());
            } else if (!holders.empty() && planning.plans()[i].planned) {
                for (const std::size_t owner : planning.waits_for(simulation.fleet(), i))
                    REQUIRE(std::ranges::find(holders, owner) != holders.end());
                for_others += !planning.waits_for(simulation.fleet(), i).empty();
            }
        }
    }
    CHECK(timed > 1000);
    CHECK(for_others > 100);
}

TEST_CASE("a route on which its mover can wait nowhere is no plan") {
    auto simulation = on_floor("8640x4800");
    while (simulation.planning().counts().no_place_to_wait == 0) {
        REQUIRE(simulation.time() < 30);
        simulation.tick();
        REQUIRE(simulation.planning().check(simulation.fleet()).conflicts == 0);
    }
}

TEST_CASE("plans are made before the movers move, at the time of the places they stand on") {
    auto simulation = on_floor("3840x2400");
    simulation.add_product(ProductKind::trimmer);
    simulation.tick();
    simulation.tick();
    const auto plans = simulation.planning().plans();
    REQUIRE(std::ranges::any_of(plans, &detail::MoverPlan::planned));
    for (const auto &plan : plans)
        if (plan.planned)
            CHECK(plan.given < simulation.time());
    for (std::size_t i = 0; i < plans.size(); ++i)
        if (plans[i].planned && plans[i].tried == simulation.time_at(1))
            CHECK(plans[i].position == simulation.fleet().movers[i].previous_position);
}

TEST_CASE("plans made for another speed are dropped, others stay") {
    auto simulation = on_floor("3840x2400");
    for (int tick = 0; tick < 400; ++tick)
        simulation.tick();
    REQUIRE(simulation.planning().counts().plans > 0);
    auto settings = driving();
    settings.horizon = 0.2;
    simulation.configure_motion(settings);
    CHECK(simulation.planning().counts().plans > 0);
    settings.speed = 300;
    simulation.configure_motion(settings);
    CHECK(simulation.planning().plans().empty());
    CHECK(simulation.planning().counts().plans == 0);
}

namespace {
std::string snapshot_of(const Simulation &simulation) {
    std::ostringstream out;
    store_snapshot(out, simulation);
    return out.str();
}

Simulation restored(const std::string &text) {
    std::istringstream in(text);
    return restored_snapshot(in);
}

Simulation crossing_with_a_stop() {
    auto simulation = crossing();
    do {
        REQUIRE(simulation.ticks() < 6000);
        simulation.tick();
    } while (!simulation.planning().waits_until_departure(1) ||
             length(simulation.fleet().movers[1].body.velocity) > 0.01f * speed_per_step(driving()));
    return simulation;
}

void check_same_segments(std::span<const kinetra::TrajectorySegment> one,
                         std::span<const kinetra::TrajectorySegment> other) {
    const auto parts = [](const kinetra::TrajectorySegment &s) {
        return std::tuple(s.from.x, s.from.y, s.to.x, s.to.y, s.start, s.end);
    };
    REQUIRE(std::ranges::equal(one, other, {}, parts, parts));
}

void check_same_plans(const detail::Planning &one, const detail::Planning &other) {
    REQUIRE(one.plans().size() == other.plans().size());
    for (std::size_t i = 0; i < one.plans().size(); ++i) {
        CAPTURE(i);
        const auto &a = one.plans()[i], &b = other.plans()[i];
        const auto parts = [](const detail::MoverPlan &plan) {
            return std::tuple(plan.moving, plan.planned, plan.blocked, plan.freed, plan.start_tight,
                              plan.goal_tight, plan.given, plan.tried, plan.asked, plan.free_at,
                              plan.promised, plan.shape.margin);
        };
        REQUIRE(parts(a) == parts(b));
        REQUIRE(a.position == b.position);
        REQUIRE(a.destination == b.destination);
        REQUIRE(a.half_extents == b.half_extents);
        REQUIRE(a.awaited == b.awaited);
        REQUIRE(std::ranges::equal(a.shape.shape.core(), b.shape.shape.core()));
        check_same_segments(a.segments, b.segments);
        check_same_segments(a.claimed, b.claimed);
    }
    const auto held = one.reservations().reservations(), kept = other.reservations().reservations();
    REQUIRE(held.size() == kept.size());
    for (std::size_t i = 0; i < held.size(); ++i) {
        REQUIRE(held[i].owner == kept[i].owner);
        check_same_segments({&held[i].segment, 1}, {&kept[i].segment, 1});
        REQUIRE(one.reservations().shape(i).margin == other.reservations().shape(i).margin);
    }
}

void check_goes_on(Simulation going, int ticks) {
    const auto text = snapshot_of(going);
    auto back = restored(text);
    REQUIRE(snapshot_of(back) == text);
    check_same_plans(going.planning(), back.planning());
    for (int tick = 0; tick < ticks; ++tick) {
        going.tick();
        back.tick();
        REQUIRE(going.fingerprint() == back.fingerprint());
    }
    check_same_plans(going.planning(), back.planning());
    REQUIRE(snapshot_of(back) == snapshot_of(going));
}

bool any_mover(const Simulation &simulation, const auto &fits) {
    for (std::size_t i = 0; i < simulation.fleet().movers.size(); ++i)
        if (fits(i))
            return true;
    return false;
}
}

TEST_CASE("a stored run that drives by plans goes on as the run does, whenever it is stored") {
    int at_a_stop = 0, blocked = 0;
    for (const std::string_view floor : {"test-environment", "4320x2400"}) {
        CAPTURE(floor);
        auto simulation = on_floor(floor);
        const auto &planning = simulation.planning();
        for (int tick = 0; tick < 6000; ++tick) {
            simulation.tick();
            const bool stops =
                any_mover(simulation, [&](std::size_t i) { return planning.waits_until_departure(i); });
            const bool blocks =
                any_mover(simulation, [&](std::size_t i) { return planning.plans()[i].blocked; });
            if (tick % (stops || blocks ? 50 : 400) != 0)
                continue;
            CAPTURE(tick);
            at_a_stop += stops;
            blocked += blocks;
            check_goes_on(simulation, 150);
        }
        const auto text = snapshot_of(simulation);
        CHECK(text.find("\ni4sim-state 14\n") != std::string::npos);
        CHECK(words_of(text, "plans")[1] == std::to_string(simulation.fleet().movers.size()));
    }
    CHECK(at_a_stop > 10);
    CHECK(blocked > 1);
}

namespace {
Simulation driven_off_before_a_corner(unsigned steps_per_second = 200) {
    const Vec2 half = mover_spec(Model::apm4220).dimension / 2;
    Blueprint floor;
    floor.name = "a corner between two stops";
    floor.dimension = {2600, 2600};
    floor.cell_size = {200, 200};
    floor.mover_max_extent = 155;
    floor.producer_max_queue = 2;
    floor.zones = {{"wall", {200, 2000}, {200, 200}}};
    floor.movers = {{"0", Model::apm4220, Vec2{100, 1700} - half},
                    {"1", Model::apm4220, Vec2{1500, 2500} - half},
                    {"2", Model::apm4220, Vec2{300, 1700} - half}};
    Simulation simulation(floor);
    simulation.set_workload(false);
    auto motion = new_default();
    motion.steps_per_second = steps_per_second;
    simulation.configure_motion(motion);
    simulation.run();
    REQUIRE(simulation.move_to(2, {100, 1900}));
    REQUIRE(simulation.move_to(1, {300, 2500}));
    const auto &mover = simulation.fleet().movers[2];
    while (distance(mover.body.position, mover.destination) > 10) {
        REQUIRE(simulation.time() < 3);
        simulation.tick();
    }
    REQUIRE(mover.moving());
    REQUIRE(simulation.move_to(0, {100, 2300}));
    return simulation;
}

Simulation ring_road(Vec2 dimension, const std::vector<Vec2> &places) {
    const Vec2 half = mover_spec(Model::apm4220).dimension / 2;
    Blueprint floor;
    floor.name = "a ring road";
    floor.dimension = dimension;
    floor.cell_size = {200, 200};
    floor.mover_max_extent = 155;
    floor.producer_max_queue = 2;
    floor.zones = {{"wall", {200, 200}, dimension - Vec2{400, 400}}};
    for (const Vec2 place : places)
        floor.movers.push_back({std::to_string(floor.movers.size()), Model::apm4220, place - half});
    Simulation simulation(floor);
    simulation.set_workload(false);
    simulation.configure_motion(new_default());
    simulation.run();
    return simulation;
}
}

TEST_CASE("a mover driven off just before its stop stays out of the corner behind it, and both arrive") {
    auto simulation = driven_off_before_a_corner();
    const auto &movers = simulation.fleet().movers;
    const double sent = simulation.time();
    while (movers[2].moving() && simulation.time() < sent + 3) {
        simulation.tick();
        REQUIRE(movers[2].body.position.y < 2000);
    }
    CHECK_FALSE(movers[2].moving());
    while (movers[0].moving() && simulation.time() < sent + 10)
        simulation.tick();
    CHECK_FALSE(movers[0].moving());
    CHECK(simulation.motion().contact_ticks() == 0);
}

TEST_CASE("a run stored while a mover stays out of a corner goes on as the run does") {
    constexpr std::size_t stays = 1;
    auto simulation = ring_road({1000, 1400}, {{500, 100}, {100, 500}, {300, 1300}});
    const auto run_until = [&](double time) {
        while (simulation.time() < time)
            simulation.tick();
    };
    run_until(0.45);
    REQUIRE(simulation.move_to(0, {300, 1300}));
    run_until(1.21);
    REQUIRE(simulation.move_to(stays, {900, 1300}));
    run_until(2.16);
    REQUIRE(simulation.move_to(2, {100, 500}));
    run_until(4.5);
    const auto no_place = [&] { return simulation.planning().counts().no_place_to_wait; };
    const auto before = no_place();
    int waits = 0, stored = 0;
    while (simulation.time() < 5.5) {
        simulation.tick();
        const auto &plan = simulation.planning().plans()[stays];
        if (no_place() == before || !plan.moving || plan.planned)
            continue;
        if (waits++ % 10 < 2) {
            check_goes_on(simulation, 200);
            ++stored;
        }
    }
    CHECK(waits > 50);
    CHECK(stored > 10);
    while (simulation.time() < 15)
        simulation.tick();
    for (const auto &mover : simulation.fleet().movers)
        CHECK_FALSE(mover.moving());
}

TEST_CASE("a mover stays out of a corner at every step rate") {
    for (const unsigned steps : {800u, 1600u}) {
        CAPTURE(steps);
        auto simulation = driven_off_before_a_corner(steps);
        const auto &movers = simulation.fleet().movers;
        const double sent = simulation.time();
        while ((movers[0].moving() || movers[2].moving()) && simulation.time() < sent + 10) {
            simulation.tick();
            REQUIRE(movers[2].body.position.y < 2000);
        }
        CHECK(movers[0].body.position.y > 2299);
        CHECK_FALSE(movers[0].moving());
        CHECK_FALSE(movers[2].moving());
        CHECK(simulation.motion().contact_ticks() == 0);
    }
}

TEST_CASE(
    "a mover that stays out of a corner asks again after half a second, also after a pause or a store") {
    const Vec2 half = mover_spec(Model::apm4220).dimension / 2, cell{200, 200};
    Blueprint floor;
    floor.name = "a small floor with corners";
    floor.dimension = {1200, 1600};
    floor.cell_size = cell;
    floor.mover_max_extent = 155;
    floor.producer_max_queue = 2;
    for (const Vec2 wall :
         {Vec2{600, 1000}, {0, 1400}, {800, 1000}, {1000, 800}, {600, 600}, {400, 600}, {0, 600}})
        floor.zones.push_back({"wall " + std::to_string(floor.zones.size()), wall, cell});
    for (const Vec2 place : {Vec2{500, 900}, {700, 1500}, {500, 100}, {100, 900}, {896, 1292}})
        floor.movers.push_back({std::to_string(floor.movers.size()), Model::apm4220, place - half});
    struct Goal {
        std::size_t mover;
        double time;
        Vec2 place;
    };
    const std::vector<Goal> goals{{3, 0.30, {1100, 1100}},
                                  {4, 0.32, {100, 1300}},
                                  {0, 0.71, {900, 900}},
                                  {1, 1.98, {1092, 1304}},
                                  {2, 2.85, {300, 300}}};
    constexpr std::size_t asks = 4, passes = 1;
    for (const unsigned steps : {200u, 800u, 1600u})
        for (const bool held : {false, true}) {
            CAPTURE(steps);
            CAPTURE(held);
            Simulation simulation(floor);
            simulation.set_workload(false);
            auto motion = new_default();
            motion.steps_per_second = steps;
            simulation.configure_motion(motion);
            simulation.run();
            std::size_t given = 0;
            int waits = 0;
            double first = 0, last = 0;
            while (simulation.time() < 15) {
                for (; given < goals.size() && simulation.time() >= goals[given].time; ++given)
                    REQUIRE(simulation.move_to(goals[given].mover, goals[given].place));
                simulation.tick();
                const auto &plan = simulation.planning().plans()[asks];
                if (given < 4 || simulation.time() > goals[3].time + 1 || !plan.moving || plan.planned ||
                    (waits > 0 && plan.tried > first))
                    continue;
                if (++waits == 1) {
                    first = plan.tried;
                    if (held)
                        simulation.toggle_mover(passes);
                }
                last = simulation.time();
                if (waits == 1 || waits == int(steps / 4)) {
                    check_goes_on(simulation, int(steps / 2));
                    const auto before = simulation.fingerprint();
                    simulation.pause();
                    simulation.advance(3);
                    simulation.run();
                    REQUIRE(simulation.fingerprint() == before);
                }
            }
            CHECK(waits > 0);
            CHECK(last - first > 0.5 - 2.0 / steps);
            CHECK(last - first < 0.5 + 2.0 / steps);
            const auto &movers = simulation.fleet().movers;
            REQUIRE(movers[passes].operator_held == held);
            CHECK_FALSE(movers[asks].moving());
            if (held) {
                simulation.toggle_mover(passes);
                while (movers[passes].moving() && simulation.time() < 30)
                    simulation.tick();
            }
            for (std::size_t mover = 0; mover < movers.size(); ++mover) {
                CAPTURE(mover);
                CHECK_FALSE(movers[mover].moving());
            }
            CHECK(simulation.motion().contact_ticks() == 0);
        }
}

TEST_CASE("a mover makes way when the only other way ends at a place where a third comes to rest") {
    const Vec2 half = mover_spec(Model::apm4220).dimension / 2;
    const Vec2 goal{500, 1100}, one_side{100, 900}, other_side{1500, 1100};
    Blueprint floor;
    floor.name = "a ring road";
    floor.dimension = {1600, 1200};
    floor.cell_size = {200, 200};
    floor.mover_max_extent = 155;
    floor.producer_max_queue = 2;
    floor.zones = {{"wall", {200, 200}, {1200, 800}}};
    floor.movers = {{"0", Model::apm4220, Vec2{100, 900} - half},
                    {"1", Model::apm4220, Vec2{500, 100} - half},
                    {"2", Model::apm4220, Vec2{100, 500} - half}};
    for (const double after : {1.7, 1.8, 1.9}) {
        CAPTURE(after);
        Simulation simulation(floor);
        simulation.set_workload(false);
        simulation.configure_motion(new_default());
        simulation.run();
        const auto run_until = [&](double time) {
            while (simulation.time() < time)
                simulation.tick();
        };
        REQUIRE(simulation.move_to(0, other_side));
        run_until(1.1);
        REQUIRE(simulation.move_to(2, one_side));
        run_until(after);
        const auto &movers = simulation.fleet().movers;
        REQUIRE(movers[0].moving());
        REQUIRE(movers[2].moving());
        const auto displaced = [&] {
            return simulation.planning().counts().by_cause[std::size_t(detail::PlanCause::displaced)];
        };
        const auto before = displaced();
        REQUIRE(simulation.move_to(1, goal));
        bool at_goal = false;
        while (simulation.time() < after + 30) {
            simulation.tick();
            at_goal = at_goal || distance(movers[1].body.position, goal) < 1;
        }
        CHECK(displaced() > before);
        CHECK(at_goal);
        for (std::size_t mover = 0; mover < movers.size(); ++mover) {
            CAPTURE(mover);
            CHECK_FALSE(movers[mover].moving());
        }
    }
}

TEST_CASE("a mover makes way when the other's only way past drives a third off its own") {
    for (const double after : {3.1, 3.11, 3.12}) {
        CAPTURE(after);
        auto simulation = ring_road({1200, 1200}, {{100, 300}, {708, 104}, {1100, 500}});
        const auto run_until = [&](double time) {
            while (simulation.time() < time)
                simulation.tick();
        };
        run_until(1.02);
        REQUIRE(simulation.move_to(2, {100, 700}));
        run_until(3.02);
        REQUIRE(simulation.move_to(1, {500, 100}));
        run_until(after);
        const auto &movers = simulation.fleet().movers;
        REQUIRE(movers[1].moving());
        REQUIRE(simulation.planning().plans()[2].planned);
        const auto displaced = [&] {
            return simulation.planning().counts().by_cause[std::size_t(detail::PlanCause::displaced)];
        };
        const auto before = displaced();
        REQUIRE(simulation.move_to(0, {1100, 100}));
        simulation.tick();
        CHECK(displaced() > before);
        run_until(after + 20);
        for (std::size_t mover = 0; mover < movers.size(); ++mover) {
            CAPTURE(mover);
            CHECK_FALSE(movers[mover].moving());
        }
        CHECK(simulation.motion().contact_ticks() == 0);
    }
}

namespace {
struct HandGoal {
    std::size_t mover;
    double time;
    Vec2 place;
};

void check_all_arrive_by(Simulation &simulation, double end, const std::vector<HandGoal> &goals) {
    const auto &movers = simulation.fleet().movers;
    const auto displaced = [&] {
        return simulation.planning().counts().by_cause[std::size_t(detail::PlanCause::displaced)];
    };
    for (const auto &goal : goals) {
        while (simulation.time() < goal.time)
            simulation.tick();
        REQUIRE(simulation.move_to(goal.mover, goal.place));
    }
    const auto before = displaced();
    std::vector<std::uint8_t> arrived(movers.size());
    while (simulation.time() < end) {
        simulation.tick();
        for (const auto &goal : goals)
            arrived[goal.mover] |= distance(movers[goal.mover].body.position, goal.place) < 1;
    }
    CHECK(displaced() > before);
    for (const auto &goal : goals) {
        CAPTURE(goal.mover);
        CHECK(arrived[goal.mover] == 1);
        CHECK_FALSE(movers[goal.mover].moving());
    }
    CHECK(simulation.motion().contact_ticks() == 0);
}
}

TEST_CASE("a mover makes way when the other's only way past leads through an aisle that is closed") {
    for (const double after : {2.0, 2.05, 2.1}) {
        CAPTURE(after);
        auto simulation = ring_road({1000, 1200}, {{300, 100}, {900, 500}, {500, 1100}});
        const auto side = simulation.floor_plan().grid().cell({100, 900});
        REQUIRE(simulation.disrupt({DisruptionKind::aisle_block, std::size_t(side)}));
        check_all_arrive_by(simulation, after + 30,
                            {{0, 1.11, {900, 700}}, {1, 1.67, {300, 100}}, {2, after, {900, 500}}});
    }
}

TEST_CASE("a mover makes way when a mover that is held stands in the other's only way past") {
    for (const double after : {2.7, 2.75, 2.8}) {
        CAPTURE(after);
        auto simulation = ring_road({1400, 1400}, {{500, 100}, {1300, 500}, {100, 500}, {100, 1300}});
        constexpr std::size_t held = 3;
        simulation.toggle_mover(held);
        check_all_arrive_by(simulation, after + 30,
                            {{2, 0.84, {100, 700}}, {1, 1.4, {900, 100}}, {0, after, {1300, 900}}});
        CHECK(simulation.fleet().movers[held].operator_held);
    }
}

TEST_CASE("movers still arrive when an aisle closes while one of them stays out of a corner") {
    constexpr std::size_t stays = 1;
    for (const Vec2 closed : {Vec2{300, 100}, {100, 700}, {700, 1300}})
        for (const int later : {10, 80}) {
            CAPTURE(closed.x);
            CAPTURE(closed.y);
            CAPTURE(later);
            auto simulation = ring_road({1000, 1400}, {{500, 100}, {100, 500}, {300, 1300}});
            const auto run_until = [&](double time) {
                while (simulation.time() < time)
                    simulation.tick();
            };
            run_until(0.45);
            REQUIRE(simulation.move_to(0, {300, 1300}));
            run_until(1.21);
            REQUIRE(simulation.move_to(stays, {900, 1300}));
            run_until(2.16);
            REQUIRE(simulation.move_to(2, {100, 500}));
            run_until(4.5);
            const auto &plan = simulation.planning().plans()[stays];
            while (plan.planned && simulation.time() < 5.5)
                simulation.tick();
            for (int tick = 0; tick < later; ++tick)
                simulation.tick();
            REQUIRE(plan.moving);
            REQUIRE_FALSE(plan.planned);
            const auto cell = simulation.floor_plan().grid().cell(closed);
            REQUIRE(simulation.disrupt({DisruptionKind::aisle_block, std::size_t(cell)}));
            run_until(40);
            const auto &movers = simulation.fleet().movers;
            for (std::size_t mover = 0; mover < movers.size(); ++mover) {
                CAPTURE(mover);
                CHECK_FALSE(movers[mover].moving());
            }
            CHECK(simulation.motion().contact_ticks() == 0);
        }
}

TEST_CASE("a run stored while a mover stands at a planned stop leaves at the same departure") {
    const auto simulation = crossing_with_a_stop();
    const auto &control = simulation.fleet().controls[1];
    REQUIRE(control);
    CHECK(control->zone == detail::plan_control);
    check_goes_on(simulation, 3000);
}

TEST_CASE("a run that starts to drive by plans while a mover yields is stored with both") {
    Simulation simulation(load_blueprint(i4sim::test::showcase_blueprint("corridor-passing")));
    simulation.set_workload(false);
    auto settings = driving();
    settings.planning.reservations = false;
    settings.corridor_traffic = settings.predictive_passing = settings.right_of_way = false;
    simulation.configure_motion(settings);
    REQUIRE(simulation.move_to(0, {1900, 700}));
    REQUIRE(simulation.move_to(1, {300, 700}));
    simulation.run();
    const auto yields = [&] {
        return any_mover(simulation, [&](std::size_t i) { return simulation.fleet().yields_to_cycle(i); });
    };
    while (!yields()) {
        REQUIRE(simulation.ticks() < 4000);
        simulation.tick();
    }
    simulation.configure_motion(driving());
    int yielding = 0;
    for (int taken = 0; taken < 40; ++taken) {
        CAPTURE(taken);
        yielding += yields();
        check_goes_on(simulation, 100);
        for (int tick = 0; tick < 25; ++tick)
            simulation.tick();
    }
    CHECK(yielding > 1);
    CHECK(simulation.motion().collisions() == 0);
}

TEST_CASE("a run whose aisles change after its last tick is stored with the aisles its plans know") {
    auto simulation = on_floor("4320x2400");
    for (int tick = 0; tick < 2400; ++tick)
        simulation.tick();
    const auto &grid = simulation.floor_plan().grid();
    std::vector<std::size_t> aisles;
    for (int cell = 0; cell < grid.width() * grid.height(); ++cell)
        if (simulation.floor_plan().aisle_origin(cell))
            aisles.push_back(std::size_t(cell));
    std::uint64_t displaced = 0;
    for (std::size_t at = 0; at < aisles.size(); at += 17) {
        CAPTURE(at);
        for (const bool closed : {true, false}) {
            const auto before =
                simulation.planning().counts().by_cause[std::size_t(detail::PlanCause::displaced)];
            REQUIRE(simulation.disrupt({DisruptionKind::aisle_block, aisles[at], closed}));
            check_goes_on(simulation, 60);
            for (int tick = 0; tick < 60; ++tick)
                simulation.tick();
            displaced +=
                simulation.planning().counts().by_cause[std::size_t(detail::PlanCause::displaced)] - before;
            check_goes_on(simulation, 60);
        }
    }
    CHECK(displaced > 0);
}

TEST_CASE("driving by plans can be stored before its first plan and right after it ends") {
    auto simulation = on_floor("4320x2400");
    const auto unplanned = snapshot_of(simulation);
    CHECK(unplanned.find("\nplans 0\n") != std::string::npos);
    CHECK(simulation.wait_graph().holders(0).empty());
    check_goes_on(simulation, 400);
    const auto told_to_stop = [&] {
        return any_mover(simulation, [&](std::size_t i) {
            const auto &controls = simulation.fleet().controls;
            return i < controls.size() && controls[i] && controls[i]->zone == detail::plan_control;
        });
    };
    while (!told_to_stop()) {
        REQUIRE(simulation.time() < 60);
        simulation.tick();
    }
    auto settings = driving();
    settings.speed = 300;
    auto slower = simulation;
    slower.configure_motion(settings);
    CHECK(slower.wait_graph().holders(0).empty());
    check_goes_on(slower, 400);
    settings = driving();
    settings.planning.reservations = false;
    simulation.configure_motion(settings);
    CHECK_FALSE(told_to_stop());
    const auto off = snapshot_of(simulation);
    CHECK(off.find("\ni4sim-state 13\n") != std::string::npos);
    CHECK(off.find("\nplans ") == std::string::npos);
    check_goes_on(simulation, 400);
}

TEST_CASE("a snapshot refuses plans that no run can hold") {
    const auto simulation = crossing_with_a_stop();
    const auto text = snapshot_of(simulation);
    REQUIRE_NOTHROW(restored(text));
    const auto changed = [&](const std::string &tag, std::size_t word, const std::string &value) {
        auto start = text.find('\n' + tag + ' ', text.find("\nplans ") - 1) + 1;
        REQUIRE(start != 0);
        for (; word > 0; --word)
            start = text.find(' ', start) + 1;
        auto other = text;
        other.replace(start, text.find_first_of(" \n", start) - start, value);
        REQUIRE(other != text);
        return other;
    };
    const auto time = [](double value) { return kinetra::double_text(value); };
    const auto place = [](float value) { return kinetra::float_text(value); };
    constexpr double infinity = std::numeric_limits<double>::infinity();
    const double nan = std::numeric_limits<double>::quiet_NaN(), later = simulation.time() + 1;
    auto one_claim = text;
    const auto claims = text.find("claimed_in_turn 2 ");
    one_claim.replace(claims, text.find('\n', claims) - claims, "claimed_in_turn 1 0");
    struct Fault {
        std::string what;
        const char *why;
        std::string text;
    };
    const char *time_fault = "impossible time", *place_fault = "leaves the floor",
               *aisle_fault = "aisle that cannot be closed";
    const Fault faults[]{
        {"one plan", "plan count 1 does not fit", changed("plans", 1, "1")},
        {"no plan", "Expected state line 'end'", changed("plans", 1, "0")},
        {"three plans", "Too many 'plans'", changed("plans", 1, "3")},
        {"an aisle in a wall", aisle_fault, changed("planned_around", 1, "1 0")},
        {"an aisle beyond the floor", aisle_fault, changed("planned_around", 1, "1 169")},
        {"an aisle twice", aisle_fault, changed("planned_around", 1, "2 84 84")},
        {"a goal beyond the floor", place_fault, changed("plan", 7, place(-1))},
        {"a goal that is no place", place_fault,
         changed("plan", 8, place(std::numeric_limits<float>::quiet_NaN()))},
        {"another goal than its way's", "standing at its goal", changed("plan", 7, place(100))},
        {"given later", time_fault, changed("plan", 9, time(later))},
        {"tried later", time_fault, changed("plan", 10, time(later))},
        {"asked before the run", time_fault, changed("plan", 11, time(-1))},
        {"free at no time", time_fault, changed("plan", 12, time(nan))},
        {"promised for ever", time_fault, changed("plan", 14, time(infinity))},
        {"a way from beyond the floor", place_fault, changed("way", 1, place(1e30f))},
        {"a way that starts later", time_fault, changed("way", 3, time(later))},
        {"a way without parts", "a plan of 0 parts", changed("way", 4, "0")},
        {"a part for ever before the last", time_fault, changed("way", 4, "100000000")},
        {"a part that ends before it starts", time_fault, changed("way", 7, time(0))},
        {"a part without an end", time_fault, changed("way", 7, time(infinity))},
        {"a claim of more parts than the way has", "claimed part 9", changed("claim", 1, "9")},
        {"a claim that has ended", time_fault, changed("claim", 2, time(0.001))},
        {"a planned claim for ever", time_fault, changed("claim", 2, time(infinity))},
        {"a claim until no time", time_fault, changed("claim", 2, time(nan))},
        {"one claim", "claim count 1 does not fit", one_claim},
        {"a claim twice", "claims twice",
         changed("claimed_in_turn", 3, words_of(text, "claimed_in_turn")[2])},
        {"a claim beyond the fleet", "claim's mover 2", changed("claimed_in_turn", 3, "2")},
    };
    for (const auto &[what, why, other] : faults) {
        CAPTURE(what);
        CHECK_THROWS_WITH_AS(restored(other), doctest::Contains(why), std::runtime_error);
    }
    auto early = snapshot_of(crossing());
    early.replace(early.find("\nplans 0\n"), 9,
                  text.substr(text.find("\nplans "), text.find("\nend") - text.find("\nplans ")));
    CHECK_THROWS_WITH_AS(restored(early), doctest::Contains("impossible time"), std::runtime_error);

    for (std::size_t start = text.find("\nplans ") + 1; start < text.size();) {
        const auto end = text.find('\n', start);
        CAPTURE(text.substr(start, end - start));
        auto longer = text, shorter = text;
        longer.insert(end, " 0");
        CHECK_THROWS_AS(restored(longer), std::runtime_error);
        const auto space = std::max(start, text.rfind(' ', end));
        shorter.erase(space, end - space);
        CHECK_THROWS_AS(restored(shorter), std::runtime_error);
        CHECK_THROWS_AS(restored(text.substr(0, start)), std::runtime_error);
        start = end + 1;
    }
}

TEST_CASE("a stop of a plan stands only in a snapshot of a run that drives by plans") {
    const auto simulation = crossing_with_a_stop();
    auto text = snapshot_of(simulation);
    const auto plans = text.find("\nplans ");
    text.erase(plans, text.find("\nend\n") - plans);
    text.replace(text.find("i4sim-state 14"), 14, "i4sim-state 13");
    const std::string with_a_fault_word = "\nplanning 1 1 1 0\n";
    REQUIRE(text.find(with_a_fault_word) != std::string::npos);
    text.replace(text.find(with_a_fault_word), with_a_fault_word.size(), "\nplanning 1 1 1\n");
    std::istringstream state(text.substr(text.find('\n') + 1));
    CHECK_THROWS_WITH_AS(Simulation::restored(state), doctest::Contains("control's zone"),
                         std::runtime_error);
}

TEST_CASE("movers that drive by plans finish work without a contact, and no two plans meet") {
    for (const std::string_view floor : {"1680x960+", "3840x2400", "4320x2400"}) {
        CAPTURE(floor);
        auto simulation = on_floor(floor);
        for (int tick = 0; tick < 8000; ++tick) {
            simulation.tick();
            if (tick % 100 == 0)
                REQUIRE(simulation.planning().check(simulation.fleet()).conflicts == 0);
        }
        CHECK(simulation.motion().collisions() == 0);
        CHECK(simulation.production().completed() > 0);
    }
}

TEST_CASE("two plans that cross never meet, and do when the planner ignores the others' reservations") {
    for (const bool ignores : {false, true}) {
        CAPTURE(ignores);
        auto simulation = crossing();
        auto settings = driving();
        if (ignores)
            settings.planning.reservation_mutation = ReservationMutation::ignore_others;
        simulation.configure_motion(settings);
        std::size_t meetings = 0;
        while ((simulation.fleet().movers[0].moving() || simulation.fleet().movers[1].moving()) &&
               simulation.time() < 60) {
            simulation.tick();
            meetings += simulation.planning().check(simulation.fleet()).conflicts;
        }
        CHECK((meetings > 0) == ignores);
        CHECK(simulation.motion().collisions() == 0);
        check_goes_on(simulation, 200);
    }
}

TEST_CASE(
    "a fault in the reservations is stored with the run, and plans made with it are dropped without it") {
    auto simulation = crossing();
    simulation.tick();
    CHECK(words_of(snapshot_of(simulation), "planning") ==
          std::vector<std::string>{"planning", "1", "1", "1", "0"});
    auto settings = driving();
    settings.planning.reservation_mutation = ReservationMutation::ignore_others;
    simulation.configure_motion(settings);
    CHECK(simulation.planning().plans().empty());
    simulation.tick();
    REQUIRE(simulation.planning().check(simulation.fleet()).conflicts > 0);
    const auto text = snapshot_of(simulation);
    CHECK(words_of(text, "planning") == std::vector<std::string>{"planning", "1", "1", "1", "1"});
    CHECK(restored(text).motion_settings().planning.reservation_mutation ==
          ReservationMutation::ignore_others);
    check_goes_on(simulation, 400);
    auto unknown = text;
    unknown.replace(unknown.find("\nplanning 1 1 1 1\n"), 18, "\nplanning 1 1 1 2\n");
    CHECK_THROWS_AS(restored(unknown), std::runtime_error);
    simulation.configure_motion(driving());
    simulation.tick();
    CHECK(simulation.planning().check(simulation.fleet()).conflicts == 0);
}

TEST_CASE("a mover alone on its way reaches its goal by its plan at every speed") {
    const auto floor = crossing().blueprint();
    const Vec2 goal = floor.movers[0].position + mover_spec(Model::apm4220).dimension / 2 + Vec2{800, 0};
    for (const double speed : {1600., 400., 100., 40.}) {
        CAPTURE(speed);
        Simulation simulation(floor);
        simulation.set_workload(false);
        auto settings = driving();
        settings.speed = speed;
        simulation.configure_motion(settings);
        const auto &mover = simulation.fleet().movers[0];
        const double way = kinetra::distance(mover.body.position, goal);
        REQUIRE(simulation.move_to(0, goal));
        simulation.run();
        while (mover.moving() && simulation.time() < 2 * way / speed + 2)
            simulation.tick();
        CHECK(!mover.moving());
        CHECK(kinetra::distance(mover.body.position, goal) < 1);
        CHECK(simulation.planning().counts().no_route == 0);
    }
}

TEST_CASE("a mover alone on its way reaches its goal by its plan over roads of any length") {
    const Vec2 half = mover_spec(Model::apm4220).dimension / 2;
    for (const float cell : {240.f, 800.f, 2400.f}) {
        CAPTURE(cell);
        Blueprint floor;
        floor.name = "long roads";
        floor.dimension = {4 * cell, cell};
        floor.cell_size = {cell, cell};
        floor.mover_max_extent = 155;
        floor.producer_max_queue = 2;
        const Vec2 place = Vec2{cell, cell} / 2;
        floor.movers = {{"0", Model::apm4220, place - half}};
        Simulation simulation(floor);
        simulation.set_workload(false);
        simulation.configure_motion(driving());
        REQUIRE(simulation.move_to(0, place + Vec2{3 * cell, 0}));
        simulation.run();
        const auto &mover = simulation.fleet().movers[0];
        while (mover.moving() && simulation.time() < 1.1 * 3 * cell / driving().speed + 2)
            simulation.tick();
        CHECK(!mover.moving());
    }
}

TEST_CASE("a plan looks ahead further than the longest road of its floor takes, at every speed") {
    for (const std::string_view name :
         {"test-environment", "1680x960+", "3840x2400", "4320x2400", "8640x4800"}) {
        CAPTURE(name);
        const auto simulation = on_floor(name);
        const auto &floor = simulation.floor_plan();
        std::vector<Vec2> places = floor.processing_goals();
        for (const auto &mover : simulation.fleet().movers)
            places.push_back(mover.parking);
        const auto roads =
            kinetra::grid_roadmap(floor.grid(), simulation.fleet().movers[0].body.half_extents, places);
        float longest = 0;
        for (std::size_t node = 0; node < roads.node_count(); ++node)
            for (const std::size_t next : roads.neighbors(node))
                longest = std::max(longest, kinetra::distance(roads.position(node), roads.position(next)));
        REQUIRE(longest > 0);
        for (const double speed : {1600., 400., 200., 100., 40., 1.}) {
            CAPTURE(speed);
            const auto times = detail::planning_times(floor.cell_size(), speed);
            CHECK(times.horizon >= longest / speed);
            CHECK(times.horizon >= detail::planning_horizon_seconds);
            CHECK(times.wait > times.interval);
            CHECK(times.horizon / 2 > times.interval);
        }
        const auto standard = detail::planning_times(floor.cell_size(), driving().speed);
        CHECK(standard.horizon == detail::planning_horizon_seconds);
        CHECK(standard.wait == detail::plan_wait_seconds);
        CHECK(standard.interval == detail::plan_interval_seconds);
    }
}

TEST_CASE("movers at a low speed drive for most of the time they are under way") {
    auto settings = driving();
    settings.speed = 40;
    auto simulation = on_floor("1680x960+", settings);
    double under_way = 0, driven = 0;
    while (simulation.time() < 60) {
        simulation.tick();
        for (const auto &mover : simulation.fleet().movers)
            if (mover.moving()) {
                under_way += speed_per_step(settings);
                driven += kinetra::distance(mover.previous_position, mover.body.position);
            }
        REQUIRE(simulation.planning().check(simulation.fleet()).conflicts == 0);
    }
    CHECK(driven > 0.5 * under_way);
    CHECK(simulation.motion().collisions() == 0);
}

TEST_CASE("a stored run of slow movers that drive by plans goes on as the run does") {
    auto settings = driving();
    settings.speed = 40;
    auto simulation = on_floor("1680x960+", settings);
    for (int tick = 0; tick < 6000; ++tick) {
        simulation.tick();
        if (tick % 1000 == 500)
            check_goes_on(simulation, 1000);
    }
}

TEST_CASE("the rules that rest make no difference to movers that drive by plans, set or not") {
    auto rested = driving();
    rested.route_recovery = rested.junction_traffic = rested.corridor_traffic = rested.predictive_passing =
        rested.right_of_way = false;
    const auto same_run = [&](Simulation set, int ticks) {
        auto unset = set;
        unset.configure_motion(rested);
        for (int tick = 0; tick < ticks; ++tick) {
            CAPTURE(tick);
            set.tick();
            unset.tick();
            for (std::size_t i = 0; i < set.fleet().movers.size(); ++i) {
                CAPTURE(i);
                REQUIRE(set.fleet().movers[i].body.position == unset.fleet().movers[i].body.position);
            }
        }
    };
    same_run(crossing(), 800);
    same_run(on_floor("4320x2400"), 400);
    same_run(meeting_in_a_hall(), 800);
}

TEST_CASE("the bodies of two movers never overlap anywhere on their claims, while a run is disturbed") {
    auto simulation = on_floor("4320x2400");
    const auto &movers = simulation.fleet().movers;
    const auto stations = simulation.floor_plan().processing_goals();
    std::vector<std::size_t> aisles;
    const auto &grid = simulation.floor_plan().grid();
    for (int cell = 0; cell < grid.width() * grid.height(); ++cell)
        if (simulation.floor_plan().aisle_origin(cell))
            aisles.push_back(std::size_t(cell));
    REQUIRE(!aisles.empty());
    std::size_t compared = 0;
    for (std::size_t round = 0; round < 12; ++round) {
        CAPTURE(round);
        const std::size_t one = round * 7 % movers.size(), other = round * 11 % movers.size();
        simulation.toggle_mover(one);
        simulation.move_to(other, stations[round * 5 % stations.size()]);
        simulation.disrupt(
            {DisruptionKind::aisle_block, aisles[round / 2 * 13 % aisles.size()], round % 2 == 0});
        for (int tick = 0; tick < 100; ++tick)
            simulation.tick();
        const auto plans = simulation.planning().plans();
        const double now = simulation.time_at(simulation.ticks() - 1);
        for (std::size_t a = 0; a < plans.size(); ++a)
            for (std::size_t b = a + 1; b < plans.size(); ++b) {
                if (!plans[a].planned && !plans[b].planned)
                    continue;
                const double end =
                    std::min({detail::claimed_until(plans[a]), detail::claimed_until(plans[b]), now + 10});
                const Vec2 reach = plans[a].half_extents + plans[b].half_extents;
                for (double time = now; time < end; time += 0.1) {
                    const Vec2 apart =
                        detail::planned_position(plans[a], time) - detail::planned_position(plans[b], time);
                    ++compared;
                    if (std::abs(apart.x) < reach.x && std::abs(apart.y) < reach.y) {
                        CAPTURE(a);
                        CAPTURE(b);
                        CAPTURE(time - now);
                        FAIL("two claims overlap");
                    }
                }
            }
    }
    CHECK(compared > 5000);
}

TEST_CASE(
    "a mover never drives another route than its plan's for more than a tick, whatever gave it the route") {
    std::uint64_t rerouted = 0;
    for (const auto &[floor, seed] :
         {std::pair{"1680x960+", 52u}, {"3840x2400", 5u}, {"4320x2400", 1u}, {"4320x2400", 3u}}) {
        CAPTURE(floor);
        auto settings = driving();
        auto simulation = on_floor(floor, settings, seed);
        const auto &grid = simulation.floor_plan().grid();
        const auto &fleet = simulation.fleet();
        const auto cells = std::size_t(grid.width()) * std::size_t(grid.height());
        std::mt19937 random(seed);
        std::vector<std::optional<double>> parted(fleet.movers.size());
        for (int tick = 1; tick <= 6000; ++tick) {
            CAPTURE(tick);
            if (tick % 600 == 0) {
                const auto kind = random() % 5;
                const auto cell = random() % cells, mover = random() % fleet.movers.size();
                if (kind == 0 && simulation.floor_plan().aisle_origin(int(cell)))
                    simulation.disrupt({DisruptionKind::aisle_block, cell,
                                        !simulation.floor_plan().aisle_closed(int(cell))});
                else if (kind == 1)
                    simulation.toggle_mover(mover);
                else if (kind == 2)
                    simulation.move_to(mover, grid.center(int(cell)));
                else if (kind >= 3) {
                    settings.heatmap = !settings.heatmap;
                    simulation.configure_motion(settings);
                }
            }
            simulation.tick();
            for (std::size_t i = 0; i < fleet.movers.size(); ++i) {
                CAPTURE(i);
                const auto &plan = simulation.planning().plans()[i];
                const auto &mover = fleet.movers[i];
                const auto &way = fleet.yields_to_cycle(i) ? fleet.yields[i]->route : mover.route;
                const bool drives = plan.planned && mover.moving() && !mover.operator_held;
                if (!drives || on_the_way_of(plan, way.route())) {
                    parted[i].reset();
                    continue;
                }
                const double made = plan.segments.front().start;
                REQUIRE(parted[i] != made);
                parted[i] = made;
            }
        }
        rerouted += simulation.planning().counts().by_cause[std::size_t(detail::PlanCause::rerouted)];
        CHECK(simulation.motion().collisions() == 0);
    }
    CHECK(rerouted > 10);
}

TEST_CASE("a run stored right after a mover got another route goes on as the run does") {
    auto simulation = on_floor("4320x2400");
    auto settings = driving();
    for (int round = 0; round < 6; ++round) {
        for (int tick = 0; tick < 500; ++tick)
            simulation.tick();
        settings.heatmap = !settings.heatmap;
        simulation.configure_motion(settings);
        check_goes_on(simulation, 200);
    }
    CHECK(simulation.planning().counts().by_cause[std::size_t(detail::PlanCause::rerouted)] > 0);
}

TEST_CASE("a mover whose goal changes every tick still drives by its plans to where it is sent") {
    auto simulation = crossing();
    const auto &movers = simulation.fleet().movers;
    const Vec2 goal = movers[0].destination;
    const double way = kinetra::distance(movers[0].body.position, goal);
    while (kinetra::distance(movers[0].body.position, goal) > 5) {
        REQUIRE(simulation.time() < 2 * way / driving().speed + 2);
        REQUIRE(simulation.move_to(0, goal - Vec2{float(simulation.ticks() % 2) * 3, 0}));
        simulation.tick();
        const auto &plan = simulation.planning().plans()[0];
        REQUIRE(plan.planned);
        REQUIRE(plan.segments.back().to == movers[0].destination);
        REQUIRE(simulation.planning().check(simulation.fleet()).conflicts == 0);
    }
    CHECK(simulation.motion().collisions() == 0);
}

TEST_CASE("movers whose braking never ends stay in place under plans, and drive once they can brake") {
    for (const double force : {double(std::numeric_limits<float>::min()) * 200 * 200, 1e-40}) {
        CAPTURE(force);
        auto simulation = meeting_in_a_hall();
        const auto &movers = simulation.fleet().movers;
        auto settings = new_default();
        settings.acceleration_limit = force;
        REQUIRE_NOTHROW(simulation.configure_motion(settings));
        const std::vector<Vec2> places{movers[0].body.position, movers[1].body.position};
        for (int tick = 0; tick < 400; ++tick) {
            REQUIRE_NOTHROW(simulation.tick());
            for (std::size_t i = 0; i < places.size(); ++i) {
                REQUIRE(movers[i].moving());
                REQUIRE(movers[i].body.position == places[i]);
            }
            REQUIRE(simulation.planning().check(simulation.fleet()).conflicts == 0);
        }
        auto back = restored(snapshot_of(simulation));
        for (int tick = 0; tick < 200; ++tick) {
            simulation.tick();
            REQUIRE_NOTHROW(back.tick());
        }
        CHECK(snapshot_of(back) == snapshot_of(simulation));

        simulation.configure_motion(new_default());
        for (int tick = 0; tick < 4000 && (movers[0].moving() || movers[1].moving()); ++tick)
            simulation.tick();
        CHECK(kinetra::distance(movers[0].body.position, places[1]) < 1);
        CHECK(kinetra::distance(movers[1].body.position, places[0]) < 1);
        CHECK(simulation.motion().collisions() == 0);
    }
}

TEST_CASE("movers under way run on in their own lanes when FORCE falls, and never touch") {
    const Vec2 half = mover_spec(Model::apm4220).dimension / 2;
    auto floor = meeting_in_a_hall().blueprint();
    floor.movers = {{"0", Model::apm4220, Vec2{1100, 100} - half},
                    {"1", Model::apm4220, Vec2{1500, 700} - half}};
    for (const bool plans : {true, false})
        for (const double force : {1., 4.7e-34, 1e-40}) {
            CAPTURE(plans);
            CAPTURE(force);
            Simulation simulation(floor);
            simulation.set_workload(false);
            auto settings = plans ? new_default() : MotionSettings{};
            settings.profile = SteeringProfile::reciprocal;
            settings.geometry.guaranteed_avoidance = true;
            simulation.configure_motion(settings);
            REQUIRE(simulation.move_to(0, {2500, 100}));
            REQUIRE(simulation.move_to(1, {100, 700}));
            simulation.run();
            for (int tick = 0; tick < 25; ++tick)
                simulation.tick();
            const auto &movers = simulation.fleet().movers;
            REQUIRE(std::abs(movers[0].body.velocity.x) > 1);
            REQUIRE(std::abs(movers[1].body.velocity.x) > 1);
            settings.acceleration_limit = force;
            REQUIRE_NOTHROW(simulation.configure_motion(settings));
            for (int tick = 0; tick < 200; ++tick)
                REQUIRE_NOTHROW(simulation.tick());
            CHECK(movers[0].body.position.x > movers[1].body.position.x + 200);
            CHECK(simulation.motion().contact_ticks() == 0);
        }
}

TEST_CASE("a driving factory runs on when FORCE falls to 1") {
    auto simulation = on_floor("1680x960-", new_default());
    for (int tick = 0; tick < 60; ++tick)
        simulation.tick();
    const auto &movers = simulation.fleet().movers;
    const auto driving_movers = std::count_if(movers.begin(), movers.end(), [](const auto &mover) {
        return kinetra::length(mover.body.velocity) > 1;
    });
    REQUIRE(driving_movers > 1);
    auto settings = new_default();
    settings.acceleration_limit = 1;
    REQUIRE_NOTHROW(simulation.configure_motion(settings));
    for (int tick = 0; tick < 200; ++tick)
        REQUIRE_NOTHROW(simulation.tick());
}

TEST_CASE("movers that meet at a low FORCE or a high SPEED stay on the floor, and arrive once it is back") {
    const float floor_length = 2600, floor_width = 800;
    for (const auto &[speed, force, ticks] : {std::tuple{400., 1., 1100}, {1e6, 24000., 200}}) {
        CAPTURE(speed);
        CAPTURE(force);
        auto simulation = meeting_in_a_hall();
        simulation.configure_motion(new_default());
        const auto &movers = simulation.fleet().movers;
        const std::vector<Vec2> goals{movers[0].destination, movers[1].destination};
        for (int tick = 0; tick < 100; ++tick)
            simulation.tick();
        REQUIRE(kinetra::length(movers[0].body.velocity) > 1);
        REQUIRE(kinetra::length(movers[1].body.velocity) > 1);
        auto settings = new_default();
        settings.speed = speed;
        settings.acceleration_limit = force;
        REQUIRE_NOTHROW(simulation.configure_motion(settings));
        float outside = 0;
        for (int tick = 0; tick < ticks; ++tick) {
            REQUIRE_NOTHROW(simulation.tick());
            for (const auto &mover : movers) {
                const Vec2 low = mover.body.position - mover.body.half_extents,
                           high = mover.body.position + mover.body.half_extents;
                outside = std::max({outside, -low.x, -low.y, high.x - floor_length, high.y - floor_width});
            }
        }
        CHECK(outside < 1);
        simulation.configure_motion(new_default());
        for (int tick = 0; tick < 4000 && (movers[0].moving() || movers[1].moving()); ++tick)
            simulation.tick();
        CHECK(kinetra::distance(movers[0].body.position, goals[0]) < 1);
        CHECK(kinetra::distance(movers[1].body.position, goals[1]) < 1);
    }
}

TEST_CASE("movers head-on in one lane that cannot brake any more touch, and never drive through each other") {
    const Vec2 half = mover_spec(Model::apm4220).dimension / 2;
    auto floor = meeting_in_a_hall().blueprint();
    floor.movers = {{"0", Model::apm4220, Vec2{700, 300} - half},
                    {"1", Model::apm4220, Vec2{1900, 300} - half}};
    for (const double force : {1., 1e-40}) {
        CAPTURE(force);
        Simulation simulation(floor);
        simulation.set_workload(false);
        auto settings = new_default();
        settings.planning.reservations = false;
        simulation.configure_motion(settings);
        REQUIRE(simulation.move_to(0, {2500, 300}));
        REQUIRE(simulation.move_to(1, {100, 300}));
        simulation.run();
        for (int tick = 0; tick < 25; ++tick)
            simulation.tick();
        const float closing_in_one_tick = float(2 * settings.speed / settings.steps_per_second);
        settings.acceleration_limit = force;
        simulation.configure_motion(settings);
        const auto &one = simulation.fleet().movers[0].body, &other = simulation.fleet().movers[1].body;
        const Vec2 room = one.half_extents + other.half_extents;
        float deepest = 0;
        for (int tick = 0; tick < 400; ++tick) {
            REQUIRE_NOTHROW(simulation.tick());
            const Vec2 apart = one.position - other.position;
            deepest = std::max(deepest, std::min(room.x - std::abs(apart.x), room.y - std::abs(apart.y)));
        }
        CHECK(simulation.motion().contact_ticks() > 0);
        CHECK(deepest < closing_in_one_tick);
    }
}

TEST_CASE("a run stored while its movers drive on at a low FORCE goes on as the run does") {
    for (const double force : {1., 1e-40}) {
        CAPTURE(force);
        auto simulation = on_floor("1680x960-", new_default());
        for (int tick = 0; tick < 60; ++tick)
            simulation.tick();
        auto settings = new_default();
        settings.acceleration_limit = force;
        simulation.configure_motion(settings);
        for (int tick = 0; tick < 50; ++tick)
            simulation.tick();
        check_goes_on(simulation, 150);
    }
}

TEST_CASE("a driving factory runs on when FORCE falls to 1, whichever traffic rule is on") {
    for (const bool guaranteed : {true, false})
        for (const auto rule : {&MotionSettings::junction_traffic, &MotionSettings::corridor_traffic}) {
            CAPTURE(guaranteed);
            CAPTURE((rule == &MotionSettings::junction_traffic));
            MotionSettings settings;
            settings.profile = SteeringProfile::reciprocal;
            settings.geometry.guaranteed_avoidance = guaranteed;
            settings.*rule = true;
            auto simulation = on_floor("1680x960-", settings);
            for (int tick = 0; tick < 60; ++tick)
                simulation.tick();
            settings.acceleration_limit = 1;
            simulation.configure_motion(settings);
            for (int tick = 0; tick < 200; ++tick) {
                CAPTURE(tick);
                REQUIRE_NOTHROW(simulation.tick());
            }
        }
}

TEST_CASE("a mover alone whose braking never ends still lets its stall be observed while it has a plan") {
    auto floor = meeting_in_a_hall().blueprint();
    floor.movers.pop_back();
    Simulation simulation(floor);
    simulation.set_workload(false);
    auto settings = new_default();
    settings.acceleration_limit = double(std::numeric_limits<float>::min()) * 200 * 200;
    simulation.configure_motion(settings);
    REQUIRE(simulation.move_to(0, {2500, 700}));
    simulation.run();
    for (int tick = 0; tick < 200; ++tick)
        REQUIRE_NOTHROW(simulation.tick());
    CHECK(simulation.planning().plans()[0].planned);
    CHECK(simulation.stalls().details(0));
}

TEST_CASE("a plan keeps the way its mover needs to brake free, and never more than the floor is long") {
    for (const float scale : {1.f, 8.f})
        for (const unsigned step : {100u, 200u, 1000u})
            for (const double share : {0.01, 0.99, 1.01, 1e6, 1e36}) {
                CAPTURE(scale);
                CAPTURE(step);
                CAPTURE(share);
                auto floor = meeting_in_a_hall().blueprint();
                floor.movers.pop_back();
                floor.dimension = floor.dimension * scale;
                floor.cell_size = floor.cell_size * scale;
                floor.mover_max_extent *= scale;
                floor.length_scale = scale;
                floor.movers[0].position = floor.movers[0].position * scale;
                const double diagonal = std::hypot(2600., 800.) * scale;
                auto settings = new_default();
                settings.speed *= scale;
                settings.steps_per_second = step;
                settings.acceleration_limit = settings.speed * settings.speed / (diagonal * share);
                Simulation simulation(floor);
                simulation.set_workload(false);
                simulation.configure_motion(settings);
                REQUIRE(simulation.move_to(0, Vec2{2500, 700} * scale));
                simulation.run();
                simulation.tick();
                const auto &plan = simulation.planning().plans()[0];
                REQUIRE(plan.planned);
                CHECK(plan.shape.margin == doctest::Approx(diagonal * std::min(share, 1.)).epsilon(1e-5));
            }
}

TEST_CASE(
    "a factory whose movers cannot brake holds its plans through every disturbance, and works after it") {
    for (const auto &usual : {driving(), new_default()}) {
        CAPTURE(usual.planning.demand_parking);
        auto settings = usual;
        settings.acceleration_limit = double(std::numeric_limits<float>::min()) * 200 * 200;
        auto simulation = on_floor("1680x960+", settings);
        const auto &grid = simulation.floor_plan().grid();
        std::vector<std::size_t> aisles;
        for (int cell = 0; cell < grid.width() * grid.height(); ++cell)
            if (simulation.floor_plan().aisle_origin(cell))
                aisles.push_back(std::size_t(cell));
        REQUIRE(!aisles.empty());
        const auto run = [&](int ticks) {
            for (int tick = 0; tick < ticks; ++tick) {
                REQUIRE_NOTHROW(simulation.tick());
                REQUIRE(simulation.planning().check(simulation.fleet()).conflicts == 0);
            }
        };
        run(150);
        for (const bool closed : {true, false}) {
            CAPTURE(closed);
            REQUIRE(simulation.disrupt({DisruptionKind::aisle_block, aisles[aisles.size() / 2], closed}));
            run(60);
            simulation.toggle_mover(0);
            run(60);
            settings.speed *= closed ? 2 : 0.5;
            settings.steps_per_second = closed ? 100 : 200;
            simulation.configure_motion(settings);
            run(60);
            check_goes_on(simulation, 60);
        }
        CHECK(simulation.production().completed() == 0);
        simulation.configure_motion(usual);
        while (simulation.production().completed() == 0) {
            REQUIRE(simulation.ticks() < 20000);
            simulation.tick();
        }
        CHECK(simulation.motion().collisions() == 0);
    }
}

TEST_CASE("a snapshot with any word of a plan replaced is refused or runs on") {
    const auto text = snapshot_of(crossing_with_a_stop());
    std::vector<std::string> lines;
    std::istringstream whole(text);
    for (std::string line; std::getline(whole, line);)
        lines.push_back(line);
    const std::string not_a_number = kinetra::double_text(std::numeric_limits<double>::quiet_NaN()),
                      never = kinetra::double_text(std::numeric_limits<double>::infinity()),
                      late = kinetra::double_text(1e300), before = kinetra::double_text(-1.),
                      nowhere = kinetra::float_text(std::numeric_limits<float>::quiet_NaN()),
                      outside = kinetra::float_text(1e30f);
    int refused = 0, tried = 0;
    for (std::size_t at = 0; at < lines.size(); ++at) {
        const auto tag = lines[at].substr(0, lines[at].find(' '));
        if (tag != "plan" && tag != "way" && tag != "claim" && tag != "claimed_in_turn")
            continue;
        std::istringstream split(lines[at]);
        const std::vector<std::string> words{std::istream_iterator<std::string>(split), {}};
        for (std::size_t word = 1; word < words.size(); ++word)
            for (const std::string &other :
                 {std::string("0"), std::string("1"), std::string("7"), std::string("-1"),
                  std::string("18446744073709551615"), not_a_number, never, late, before, nowhere, outside}) {
                if (words[word] == other)
                    continue;
                std::string damaged;
                for (std::size_t line = 0; line < lines.size(); ++line) {
                    if (line != at) {
                        damaged += lines[line] + '\n';
                        continue;
                    }
                    for (std::size_t part = 0; part < words.size(); ++part)
                        damaged += (part ? " " : "") + (part == word ? other : words[part]);
                    damaged += '\n';
                }
                CAPTURE(lines[at]);
                CAPTURE(word);
                CAPTURE(other);
                ++tried;
                std::optional<Simulation> back;
                try {
                    back = restored(damaged);
                } catch (const std::runtime_error &) {
                    ++refused;
                }
                if (!back)
                    continue;
                for (int tick = 0; tick < 20; ++tick)
                    REQUIRE_NOTHROW(back->tick());
                for (const auto &mover : back->fleet().movers)
                    REQUIRE(kinetra::finite(mover.body.position));
            }
    }
    CHECK(tried > 100);
    CHECK(refused > tried / 2);
}
