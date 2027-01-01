#include "i4sim/blueprint/blueprint.h"
#include "i4sim/simulation/detail/parking.h"
#include "i4sim/simulation/detail/planning.h"
#include "i4sim/simulation/detail/production.h"
#include "i4sim/simulation/detail/routing.h"
#include "i4sim/simulation/floor_change.h"
#include "i4sim/simulation/simulation.h"
#include "i4sim/simulation/snapshot.h"
#include "i4sim/testing/floor_changes.h"
#include "i4sim/testing/showcase.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

using namespace i4sim;

namespace {
MotionSettings by_demand(bool reservations = true, WorkAssignment assignment = WorkAssignment::together) {
    MotionSettings settings;
    settings.profile = SteeringProfile::reciprocal;
    settings.heatmap = false;
    settings.parking_traffic = settings.make_way = settings.departure_check = true;
    settings.geometry.guaranteed_avoidance = true;
    settings.planning = {.wait_for_graph = true,
                         .detour_clearance = true,
                         .assignment = assignment,
                         .reservations = reservations,
                         .demand_parking = true};
    return settings;
}

Blueprint hall(const std::vector<Vec2> &places, const std::vector<Vec2> &walls = {},
               Model model = Model::apm4220) {
    Blueprint floor;
    floor.name = "hall";
    floor.dimension = {2400, 1000};
    floor.cell_size = {200, 200};
    floor.mover_max_extent = 155;
    floor.producer_max_queue = 2;
    for (const Vec2 place : places)
        floor.movers.push_back(
            {std::to_string(floor.movers.size()), model, place - mover_spec(model).dimension / 2});
    for (const Vec2 cell : walls)
        floor.zones.push_back({"wall", cell * 200, {200, 200}});
    return floor;
}

struct Parked {
    explicit Parked(const Blueprint &blueprint, const MotionSettings &settings = by_demand())
        : floor(blueprint), fleet(Simulation(blueprint).fleet()), traffic(floor),
          motion(detail::per_tick_settings(settings)) {
        fleet.enclosed.assign(fleet.movers.size(), false);
    }
    detail::Goals goals() { return {floor, fleet, traffic, passing, log, motion, 0}; }
    void away(std::size_t mover, Vec2 position, bool with_product = true) {
        auto &m = fleet.movers[mover];
        m.body.position = m.destination = position;
        if (with_product)
            m.product = mover + 1;
    }
    void drives(std::size_t mover, Vec2 from, Vec2 to) {
        auto &m = fleet.movers[mover];
        m.body.position = from;
        m.destination = to;
        m.lifecycle = MoverLifecycle::moving;
    }
    void cut_off(std::size_t mover, Vec2 position) {
        auto &m = fleet.movers[mover];
        m.body.position = position;
        m.lifecycle = MoverLifecycle::unreachable;
    }
    void take(std::size_t mover, std::vector<Vec2> next_work = {}) {
        auto now = goals();
        detail::take_parking(now, mover, next_work);
    }
    Vec2 place(std::size_t mover) const { return fleet.movers[mover].parking; }

    detail::FloorPlan floor;
    detail::Fleet fleet;
    detail::Traffic traffic;
    detail::PredictivePassing passing;
    detail::EventLog log;
    detail::PerTickSettings motion;
};

const Vec2 west{100, 100}, middle{1100, 100}, east{2300, 100};
const std::vector<Vec2> wall_with_a_gap{{8, 0}, {8, 1}, {8, 3}, {8, 4}};
constexpr int gap = 2 * 12 + 8;

std::vector<Vec2> places_of(const Simulation &run, bool at_the_start) {
    std::vector<Vec2> places;
    for (const auto &mover : run.fleet().movers)
        places.push_back(at_the_start ? detail::start_place(mover) : mover.parking);
    std::ranges::sort(places, {}, [](Vec2 place) { return std::pair{place.x, place.y}; });
    return places;
}

std::size_t parked_elsewhere(const Simulation &run) {
    return std::size_t(std::ranges::count_if(
        run.fleet().movers, [](const Mover &mover) { return mover.parking != detail::start_place(mover); }));
}

std::string snapshot_of(const Simulation &run) {
    std::ostringstream out;
    store_snapshot(out, run);
    return out.str();
}
Simulation restored(const std::string &text) {
    std::istringstream in(text);
    return restored_snapshot(in);
}
Simulation restored_state(const std::string &text) {
    std::istringstream in(text.substr(text.find('\n') + 1));
    return Simulation::restored(in);
}

std::pair<std::size_t, std::size_t> place_in(const std::string &text, std::size_t mover) {
    auto at = text.find("\nfleet ");
    for (std::size_t i = 0; i <= mover; ++i)
        at = text.find("\nmover ", at + 1);
    REQUIRE(at != std::string::npos);
    at += std::string_view("\nmover ").size();
    for (int word = 0; word < 2; ++word)
        at = text.find(' ', at) + 1;
    return {at, text.find(' ', text.find(' ', at) + 1) - at};
}
std::string stored_place(const std::string &text, std::size_t mover) {
    const auto [at, size] = place_in(text, mover);
    return text.substr(at, size);
}
std::string with_place(std::string text, std::size_t mover, const std::string &place) {
    const auto [at, size] = place_in(text, mover);
    return text.replace(at, size, place);
}

Simulation on_floor(std::string_view name, const MotionSettings &settings, std::uint32_t seed = 1) {
    Simulation run(load_blueprint(i4sim::test::blueprint_directory() / (std::string(name) + ".json")), seed);
    run.configure_motion(settings);
    run.run();
    return run;
}

void ticks(Simulation &run, int count) {
    for (int tick = 0; tick < count; ++tick)
        run.tick();
}
}

TEST_CASE("a mover takes the place on its way of one that is out, which gets the mover's own") {
    Parked hall_of_three(hall({west, middle, east}));
    hall_of_three.away(0, {1300, 500}, false);
    hall_of_three.away(1, {300, 900});
    hall_of_three.take(0);
    CHECK(hall_of_three.place(0) == middle);
    CHECK(hall_of_three.place(1) == west);
    CHECK(hall_of_three.place(2) == east);
}

TEST_CASE("the place of a mover that stands on it, drives to it or comes back to it is not taken") {
    for (const int owner : {0, 1, 2, 3, 4}) {
        CAPTURE(owner);
        Parked parked(hall({west, middle}));
        parked.away(0, {1300, 500}, false);
        if (owner > 0)
            parked.drives(1, {300, 900}, owner == 1 || owner == 4 ? middle : Vec2{500, 900});
        if (owner == 2)
            parked.fleet.movers[1].goal_source = GoalKind::making_way;
        if (owner == 3)
            parked.fleet.movers[1].goal_source = GoalKind::parking_staging;
        if (owner == 4)
            parked.fleet.movers[1].lifecycle = MoverLifecycle::unreachable;
        parked.take(0);
        CHECK(parked.place(0) == west);
        CHECK(parked.place(1) == middle);
    }
}

TEST_CASE("the drive to the next work counts beside the drive to the place") {
    for (const bool work_in_the_east : {false, true}) {
        CAPTURE(work_in_the_east);
        Parked parked(hall({west, middle, east}));
        parked.away(0, {1600, 100}, false);
        parked.away(1, {300, 900});
        parked.away(2, {500, 900});
        parked.take(0, work_in_the_east ? std::vector{Vec2{2300, 900}} : std::vector<Vec2>{});
        CHECK(parked.place(0) == (work_in_the_east ? east : middle));
    }
}

TEST_CASE("an enclosed place comes last, never serves a mover with work, and stays enclosed") {
    for (const bool loaded : {false, true}) {
        CAPTURE(loaded);
        Parked parked(hall({west, middle, east}));
        parked.fleet.enclosed[1] = true;
        parked.away(0, {1100, 500}, loaded);
        parked.away(1, {300, 900});
        parked.take(0);
        CHECK(parked.place(0) == west);
        parked.fleet.movers[2].body.position = parked.fleet.movers[2].destination = west;
        parked.fleet.movers[2].parking = west;
        parked.fleet.movers[0].parking = east;
        parked.fleet.movers[1].body.position = parked.fleet.movers[1].destination = east;
        parked.take(0);
        CHECK(parked.place(0) == (loaded ? east : middle));
        CHECK(parked.fleet.enclosed == std::vector<bool>{!loaded, loaded, false});
    }
}

TEST_CASE("a place beside a mover that stands there costs more than a longer drive") {
    const Vec2 beside{1218, 100};
    for (const bool neighbour_at_home : {false, true}) {
        CAPTURE(neighbour_at_home);
        Parked parked(hall({west, middle, beside, east}));
        parked.away(0, {1100, 500}, false);
        parked.away(1, {300, 900});
        parked.away(3, {500, 900});
        if (!neighbour_at_home)
            parked.away(2, {700, 900});
        parked.fleet.movers[0].parking = {1500, 100};
        parked.take(0);
        CHECK(parked.place(0) == (neighbour_at_home ? Vec2{1500, 100} : middle));
    }
}

TEST_CASE("a mover that stands on its way home counts at the place it will take") {
    const Vec2 behind{1100, 100}, before{1100, 300}, beside{1218, 700};
    const auto niche = hall({west, behind, before}, {{4, 0}, {6, 0}, {4, 1}, {6, 1}});
    const auto row = hall({{900, 700}, {1100, 700}, beside});
    for (const auto &floor : {niche, row})
        for (const auto kind : {GoalKind::automatic, GoalKind::parking_staging}) {
            CAPTURE(int(kind));
            Parked parked(floor);
            parked.away(0, {1100, 900}, false);
            parked.away(1, {300, 900});
            parked.away(2, {1700, 900}, false);
            parked.fleet.movers[2].goal_source = kind;
            const bool comes_home = kind == GoalKind::parking_staging;
            if (!comes_home)
                parked.fleet.movers[2].product = 3;
            parked.take(0);
            CHECK((parked.place(0) == detail::start_place(parked.fleet.movers[0])) == comes_home);
        }
}

TEST_CASE("a place with a mover on it or shut in by standing movers is not taken") {
    const std::vector<Vec2> walls{{4, 0}, {6, 0}};
    for (const int standing : {0, 1, 2}) {
        CAPTURE(standing);
        Parked parked(hall({west, middle, east}, walls));
        parked.away(0, {1100, 700}, false);
        parked.away(1, {300, 900});
        if (standing > 0)
            parked.away(2, standing == 1 ? middle : Vec2{1100, 300});
        if (standing == 2)
            parked.floor = detail::FloorPlan(hall({west, middle, east}, {{4, 0}, {6, 0}, {4, 1}, {6, 1}}));
        parked.take(0);
        CHECK(parked.place(0) == (standing == 0 ? middle : west));
    }
}

TEST_CASE("places are exchanged between movers of one size only") {
    auto floor = hall({west, middle});
    floor.movers[1] = {"wide", Model::apm4330, middle - mover_spec(Model::apm4330).dimension / 2};
    Parked parked(floor);
    parked.away(0, {1100, 500}, false);
    parked.away(1, {300, 900});
    parked.take(0);
    CHECK(parked.place(0) == west);
    CHECK(parked.place(1) == middle);
}

TEST_CASE("a mover with work waits its turn at the open place nearest to its station") {
    for (const bool demand : {false, true}) {
        CAPTURE(demand);
        auto settings = by_demand();
        settings.planning.demand_parking = demand;
        Parked parked(hall({west, middle, east}), settings);
        parked.away(0, {1100, 900});
        parked.away(2, {300, 900});
        auto goals = parked.goals();
        const Vec2 place = detail::waiting_place(goals, 0, {2300, 700});
        CHECK(place == (demand ? east : west));
        CHECK(parked.place(0) == place);
        CHECK(parked.place(2) == (demand ? west : east));
    }
}

TEST_CASE(
    "a mover without work whose place is shut on its way home takes another, one with an open way not") {
    for (const bool shut : {false, true}) {
        CAPTURE(shut);
        const auto floor = hall({west, middle, east, {1100, 300}}, {{4, 0}, {6, 0}, {4, 1}, {6, 1}});
        Parked parked(floor);
        parked.fleet.movers[1].parking = west;
        parked.fleet.movers[0].parking = middle;
        parked.drives(0, {1100, 900}, middle);
        parked.away(1, {300, 900});
        if (!shut)
            parked.away(3, {700, 900});
        auto goals = parked.goals();
        detail::leave_shut_parking(goals, detail::Production(floor, 1));
        CHECK(parked.place(0) == (shut ? west : middle));
        CHECK(parked.fleet.movers[0].destination == parked.place(0));
        CHECK(parked.fleet.movers[0].moving());
    }
}

TEST_CASE("a parked mover without work moves up into a shut place and leaves its own to the one shut out") {
    const Vec2 inner{1100, 100}, outer{1100, 300};
    const auto floor = hall({inner, outer}, {{4, 0}, {6, 0}, {4, 1}, {6, 1}});
    for (const int neighbour : {0, 1, 2, 3}) {
        CAPTURE(neighbour);
        Parked parked(floor);
        parked.drives(0, {1100, 900}, inner);
        parked.fleet.enclosed[0] = true;
        if (neighbour == 1)
            parked.fleet.movers[1].product = 1;
        if (neighbour == 2)
            parked.fleet.movers[1].operator_held = true;
        if (neighbour == 3)
            parked.fleet.movers[1].destination = {300, 900};
        auto goals = parked.goals();
        detail::leave_shut_parking(goals, detail::Production(floor, 1));
        const bool moves_up = neighbour == 0;
        CHECK(parked.place(0) == (moves_up ? outer : inner));
        CHECK(parked.place(1) == (moves_up ? inner : outer));
        CHECK(parked.fleet.movers[0].destination == parked.place(0));
        CHECK(parked.fleet.movers[1].moving() == moves_up);
        CHECK(parked.fleet.enclosed == std::vector<bool>{!moves_up, moves_up});
        if (moves_up)
            CHECK(parked.fleet.movers[1].destination == inner);
    }
}

TEST_CASE(
    "a mover of a shuttle whose place is shut on its way home keeps it, and a parked one never moves up") {
    const Vec2 shut{1100, 100}, before{1100, 300};
    const auto floor = hall({shut, before, west}, {{4, 0}, {6, 0}, {4, 1}, {6, 1}});
    for (const std::size_t member : {0U, 1U}) {
        CAPTURE(member);
        Parked parked(floor);
        parked.drives(0, {1100, 900}, shut);
        if (member == 0)
            parked.away(2, {300, 900});
        detail::Shuttle shuttle;
        shuttle.join(member, parked.place(member), {1500, 900});
        auto goals = parked.goals();
        detail::leave_shut_parking(goals, detail::Production(floor, 1), shuttle);
        CHECK(parked.place(0) == shut);
        CHECK(parked.place(1) == before);
        CHECK(parked.place(2) == west);
        CHECK_FALSE(parked.fleet.movers[1].moving());
        detail::leave_shut_parking(goals, detail::Production(floor, 1));
        CHECK(parked.place(0) == (member == 0 ? west : before));
    }
}

TEST_CASE("of the parked movers around a shut place the nearest moves up") {
    const Vec2 shut{1100, 100};
    const auto floor = hall({shut, {1250, 100}, {968, 100}, {1100, 268}});
    Parked parked(floor);
    parked.drives(0, {1100, 900}, shut);
    auto goals = parked.goals();
    detail::leave_shut_parking(goals, detail::Production(floor, 1));
    CHECK(parked.place(0) == Vec2{968, 100});
    CHECK(parked.place(2) == shut);
    CHECK_FALSE(parked.fleet.movers[1].moving());
    CHECK_FALSE(parked.fleet.movers[3].moving());
}

TEST_CASE("only a parked mover whose place the one shut out reaches moves up") {
    const Vec2 shut{1100, 300}, behind{1100, 100}, before{1100, 500};
    const auto floor = hall({shut, behind, before}, {{4, 0}, {6, 0}, {4, 1}, {6, 1}, {4, 2}, {6, 2}});
    Parked parked(floor);
    parked.drives(0, {1100, 900}, shut);
    auto goals = parked.goals();
    detail::leave_shut_parking(goals, detail::Production(floor, 1));
    CHECK(parked.place(0) == before);
    CHECK(parked.place(1) == behind);
    CHECK(parked.place(2) == shut);
    CHECK_FALSE(parked.fleet.movers[1].moving());
}

TEST_CASE(
    "a cut-off mover takes a place it can reach or goes on to its own, one broken or sent by hand not") {
    const Vec2 near{700, 100};
    auto floor = hall({east, near, west}, wall_with_a_gap);
    floor.producers = {{"first", Model::kuka, {-200, -200}, {22.5f, 822.5f}}};
    for (const bool closed : {false, true})
        for (const int kind : {0, 1, 2, 3}) {
            CAPTURE(closed);
            CAPTURE(kind);
            Parked parked(floor);
            parked.floor.close_aisle(gap, closed);
            parked.cut_off(0, {500, 700});
            parked.away(1, {1300, 900});
            parked.away(2, {1500, 900});
            auto &mover = parked.fleet.movers[0];
            if (kind == 1)
                mover.product = 1;
            mover.operator_held = kind == 2;
            if (kind == 3)
                mover.goal_source = GoalKind::manual;
            auto goals = parked.goals();
            detail::leave_shut_parking(goals, detail::Production(floor, 1));
            const Vec2 reached = kind == 1 ? near : west;
            CHECK(parked.place(0) == (closed && kind < 2 ? reached : east));
            CHECK(mover.destination == parked.place(0));
            CHECK(mover.moving() == (kind < 2));
        }
}

TEST_CASE(
    "two movers that an aisle cuts off from places on each other's side exchange them, one with work not") {
    const auto floor = hall({east, west}, wall_with_a_gap);
    for (const int kind : {0, 1, 2}) {
        CAPTURE(kind);
        Parked parked(floor);
        parked.floor.close_aisle(gap, true);
        parked.cut_off(0, {300, 700});
        parked.cut_off(1, {2100, 300});
        if (kind == 1)
            parked.fleet.movers[1].goal_source = GoalKind::manual;
        if (kind == 2)
            parked.fleet.movers[0].product = 1;
        auto goals = parked.goals();
        detail::leave_shut_parking(goals, detail::Production(floor, 1));
        for (const std::size_t mover : {0U, 1U}) {
            CAPTURE(mover);
            CHECK(parked.place(mover) == ((mover == 0) == (kind > 0) ? east : west));
            CHECK(parked.fleet.movers[mover].destination == parked.place(mover));
            CHECK(parked.fleet.movers[mover].moving() == (kind == 0));
        }
    }
}

TEST_CASE("a mover that waits parked with work claims its place for good once it outlasts its first claim") {
    for (const bool demand : {false, true})
        for (const bool at_its_place : {false, true}) {
            CAPTURE(demand);
            CAPTURE(at_its_place);
            auto settings = by_demand();
            settings.planning.demand_parking = demand;
            Parked parked(hall({west, middle}), settings);
            parked.away(0, at_its_place ? west : Vec2{500, 500});
            detail::Planning planning;
            constexpr double forever = std::numeric_limits<double>::infinity();
            double first = 0;
            for (double now = 30; now < 50; now += 0.05) {
                CAPTURE(now);
                planning.update(parked.floor, parked.fleet, parked.motion, now);
                const double until = claimed_until(planning.plans()[0]);
                if (now == 30)
                    first = until;
                REQUIRE((until == forever) == (demand && at_its_place && now >= first));
            }
            CHECK(first < 40);
        }
}

TEST_CASE("movers share the floor's places in every mode and at every speed, and touch nothing") {
    std::size_t elsewhere = 0;
    const auto run_with = [&](std::string_view name, const MotionSettings &settings, int count) {
        CAPTURE(name);
        CAPTURE(settings.speed);
        auto run = on_floor(name, settings);
        const auto places = places_of(run, true);
        for (int part = 0; part < 10; ++part) {
            ticks(run, count / 10);
            REQUIRE(places_of(run, false) == places);
            if (plans_drive(settings))
                REQUIRE(run.planning().check(run.fleet()).conflicts == 0);
        }
        elsewhere += parked_elsewhere(run);
        CHECK(run.motion().collisions() == 0);
        return run.production().completed();
    };
    for (const bool reservations : {false, true})
        for (const auto assignment : {WorkAssignment::nearest, WorkAssignment::together}) {
            CAPTURE(reservations);
            CHECK(run_with("1680x960+", by_demand(reservations, assignment), 8000) > 0);
        }
    for (const double speed : {40., 100., 800.}) {
        auto settings = by_demand();
        settings.speed = speed;
        run_with("1680x960+", settings, 2500);
    }
    CHECK(run_with("4320x2400", by_demand(), 7000) > 0);
    CHECK(elsewhere > 10);
}

TEST_CASE("switching parking by demand off sends every mover back to its start place") {
    auto run = on_floor("4320x2400", by_demand());
    ticks(run, 8000);
    REQUIRE(parked_elsewhere(run) > 0);
    const auto enclosed = Simulation(run.blueprint()).fleet().enclosed;
    CHECK(run.fleet().enclosed != enclosed);
    auto settings = by_demand();
    settings.planning.demand_parking = false;
    run.configure_motion(settings);
    CHECK(parked_elsewhere(run) == 0);
    CHECK(run.fleet().enclosed == enclosed);
    for (const auto &mover : run.fleet().movers)
        if (mover.lifecycle == MoverLifecycle::idle && !mover.product && !mover.operator_held)
            CHECK(kinetra::distance(mover.body.position, mover.parking) < 1);
    ticks(run, 2000);
    CHECK(parked_elsewhere(run) == 0);
    CHECK(run.motion().collisions() == 0);
}

TEST_CASE("a stored run goes on with the places its movers have") {
    for (const bool reservations : {false, true}) {
        CAPTURE(reservations);
        auto run = on_floor("4320x2400", by_demand(reservations));
        ticks(run, 2000);
        for (int part = 0; part < 5; ++part) {
            ticks(run, 300);
            const auto text = snapshot_of(run);
            CHECK(text.find("\ni4sim-state 15\n") != std::string::npos);
            auto again = restored(text);
            REQUIRE(snapshot_of(again) == text);
            CHECK(again.fleet().enclosed == run.fleet().enclosed);
            auto original = run;
            ticks(original, 200);
            ticks(again, 200);
            REQUIRE(again.fingerprint() == original.fingerprint());
            REQUIRE(snapshot_of(again) == snapshot_of(original));
        }
        CHECK(parked_elsewhere(run) > 0);
    }
}

TEST_CASE("a planned route does not depend on which mover owns which place") {
    const auto blueprint = load_blueprint(i4sim::test::blueprint_directory() / "3840x2400.json");
    for (std::size_t mover = 0; mover < blueprint.movers.size(); ++mover) {
        CAPTURE(mover);
        std::vector<std::vector<Vec2>> ways;
        for (const bool exchanged : {false, true}) {
            Parked parked(blueprint);
            auto &movers = parked.fleet.movers;
            if (exchanged)
                for (std::size_t place = 0; place < movers.size() / 2; ++place)
                    std::swap(movers[place].parking, movers[movers.size() - 1 - place].parking);
            const auto stops = parked.floor.processing_goals();
            parked.drives(mover, stops[mover % stops.size()], stops[(mover + 2) % stops.size()]);
            detail::Planning planning;
            planning.update(parked.floor, parked.fleet, parked.motion, 0);
            REQUIRE(planning.plans()[mover].planned);
            auto &way = ways.emplace_back();
            for (const auto &segment : planning.plans()[mover].segments)
                way.push_back(segment.to);
        }
        CHECK(ways[0] == ways[1]);
    }
}

TEST_CASE("a stored run whose movers do not share out the places is refused") {
    const auto text = snapshot_of(on_floor("1680x960+", by_demand()));
    const auto own = stored_place(text, 0), next = stored_place(text, 1),
               of_another_size = stored_place(text, 8);
    const auto beside = own.substr(0, own.find(' ') + 1) + next.substr(0, next.find(' '));
    REQUIRE_NOTHROW(static_cast<void>(restored_state(with_place(text, 0, own))));
    REQUIRE_NOTHROW(static_cast<void>(restored_state(with_place(with_place(text, 0, next), 1, own))));
    for (const auto &wrong : {next, of_another_size, beside})
        CHECK_THROWS_WITH_AS(restored_state(with_place(text, 0, wrong)), doctest::Contains("parking places"),
                             std::runtime_error);
}

TEST_CASE("after a floor change movers keep the places that are left and share the rest") {
    auto run = on_floor("4320x2400", by_demand());
    ticks(run, 4000);
    REQUIRE(parked_elsewhere(run) > 2);
    const auto before = run.fleet().movers;
    const auto gone = std::ranges::find_if(
        before, [](const Mover &mover) { return mover.parking != detail::start_place(mover); });
    const Vec2 lost = detail::start_place(*gone);
    auto floor = run.blueprint();
    floor.movers.erase(floor.movers.begin() + (gone - before.begin()));
    const auto changed = changed_floor(run, floor);
    CHECK(test::faults_of_change(run, changed).empty());
    CHECK(places_of(changed, false) == places_of(changed, true));
    const auto &after = changed.fleet().movers;
    REQUIRE(after.size() + 1 == before.size());
    std::size_t kept = 0;
    for (const auto &mover : after) {
        const auto was = std::ranges::find(before, mover.definition, &Mover::definition);
        REQUIRE(was != before.end());
        CHECK((mover.parking == was->parking) == (was->parking != lost));
        kept += mover.parking == was->parking;
    }
    CHECK(kept + 2 == before.size());
    auto on = changed;
    ticks(on, 1000);
    CHECK(places_of(on, false) == places_of(on, true));
    CHECK(on.motion().collisions() == 0);
}

TEST_CASE("a mover parked on a place that a floor change takes away drives to the one it gets") {
    Simulation run(hall({west, middle, east}));
    run.configure_motion(by_demand());
    run.set_workload(false);
    REQUIRE(run.move_to(1, {1500, 900}));
    run.run();
    ticks(run, 2000);
    REQUIRE(run.move_to(0, middle));
    ticks(run, 2000);
    const auto text = snapshot_of(run);
    run = restored_state(with_place(with_place(text, 0, stored_place(text, 1)), 1, stored_place(text, 0)));
    const auto &parked = run.fleet().movers[0];
    REQUIRE(parked.parking == middle);
    REQUIRE(kinetra::distance(parked.body.position, middle) < 1);
    REQUIRE_FALSE(parked.moving());
    auto floor = run.blueprint();
    floor.movers.erase(floor.movers.begin() + 1);
    const auto changed = changed_floor(run, floor);
    CHECK(changed.fleet().movers[0].parking == west);
    CHECK(changed.fleet().movers[0].moving());
    CHECK(changed.fleet().movers[0].destination == west);
    CHECK_FALSE(changed.fleet().movers[1].moving());
}

TEST_CASE("a wall is refused on a mover's start place, also when the one that parks there goes") {
    Simulation run(hall({west, middle, east}));
    run.configure_motion(by_demand());
    run.set_workload(false);
    REQUIRE(run.move_to(0, {1500, 900}));
    run.run();
    ticks(run, 2000);
    REQUIRE_FALSE(run.fleet().movers[0].moving());
    const auto text = snapshot_of(run);
    run = restored_state(with_place(with_place(text, 0, stored_place(text, 1)), 1, stored_place(text, 0)));
    REQUIRE(run.fleet().movers[0].parking == middle);
    auto floor = run.blueprint();
    floor.movers.erase(floor.movers.begin() + 1);
    CHECK_FALSE(change_refusal(run, floor));
    floor.zones.push_back({"new wall", {0, 0}, {200, 200}});
    const auto refusal = change_refusal(run, floor);
    REQUIRE(refusal);
    CHECK(refusal->conflict == FloorConflict::mover_parks);
    CHECK(refusal->mover == "0");
}

namespace {
MotionSettings new_default() {
    auto settings = by_demand();
    settings.numerics.route_ties_by_travel = true;
    return settings;
}
Simulation parked_in_each_others_place(std::size_t other = 1) {
    Simulation run(hall({west, middle, east}));
    run.configure_motion(new_default());
    run.set_workload(false);
    REQUIRE(run.move_to(0, {1500, 900}));
    run.run();
    ticks(run, 2000);
    REQUIRE_FALSE(run.fleet().movers[0].moving());
    const auto text = snapshot_of(run);
    run = restored_state(
        with_place(with_place(text, 0, stored_place(text, other)), other, stored_place(text, 0)));
    REQUIRE(run.fleet().movers[0].parking == detail::start_place(run.fleet().movers[other]));
    REQUIRE(run.fleet().movers[other].parking == west);
    return run;
}
Blueprint walled(Blueprint floor, Vec2 center) {
    floor.zones.push_back({"new wall", center - Vec2{100, 100}, {200, 200}});
    return floor;
}
Blueprint without_mover(const Simulation &run, std::size_t mover) {
    auto floor = run.blueprint();
    floor.movers.erase(floor.movers.begin() + std::ptrdiff_t(mover));
    return floor;
}
}

TEST_CASE("a wall goes on the place a deleted mover started from, though another mover parks there") {
    const auto run = parked_in_each_others_place();
    const auto wanted = walled(without_mover(run, 1), middle);
    CHECK_FALSE(change_refusal(run, wanted));
    auto changed = changed_floor(run, wanted);
    CHECK(test::faults_of_change(run, changed).empty());
    const auto &movers = changed.fleet().movers;
    REQUIRE(movers.size() == 2);
    CHECK(movers[0].parking == west);
    CHECK(movers[1].parking == east);
    REQUIRE(changed.move_to(0, west));
    ticks(changed, 2000);
    CHECK(kinetra::distance(movers[0].body.position, west) < 1);
    CHECK(changed.motion().collisions() == 0);
}

TEST_CASE("a wall is refused on the place a mover parks at or started from while that place stays") {
    const auto run = parked_in_each_others_place();
    const auto refused = [&run](const Blueprint &wanted, FloorConflict conflict, std::string_view mover) {
        const auto refusal = change_refusal(run, wanted);
        REQUIRE(refusal);
        CHECK(refusal->conflict == conflict);
        CHECK(refusal->mover == mover);
    };
    refused(walled(run.blueprint(), middle), FloorConflict::mover_there, "1");
    refused(walled(run.blueprint(), west), FloorConflict::mover_parks, "0");
    refused(walled(without_mover(run, 1), west), FloorConflict::mover_parks, "0");
    refused(walled(without_mover(run, 0), middle), FloorConflict::mover_there, "1");
    CHECK_FALSE(change_refusal(run, walled(without_mover(run, 0), west)));
}

TEST_CASE("a mover moved off its start place frees it for a wall, though another mover parks there") {
    const auto run = parked_in_each_others_place();
    auto wanted = run.blueprint();
    wanted.movers[1].position += Vec2{600, 400};
    const auto refusal = change_refusal(run, walled(wanted, west));
    REQUIRE(refusal);
    CHECK(*refusal == ChangeRefusal{FloorConflict::mover_parks, "0"});
    wanted = walled(wanted, middle);
    REQUIRE_FALSE(change_refusal(run, wanted));
    const auto changed = changed_floor(run, wanted);
    CHECK(test::faults_of_change(run, changed).empty());
    CHECK(changed.fleet().movers[0].parking == west);
    CHECK(changed.fleet().movers[1].parking == middle + Vec2{600, 400});
    CHECK(changed.fleet().movers[2].parking == east);
}

TEST_CASE(
    "a new mover of any size takes the start place of a deleted one, though another mover parks there") {
    const auto run = parked_in_each_others_place();
    for (const auto model : {Model::apm4220, Model::apm4330}) {
        CAPTURE(int(model));
        auto wanted = without_mover(run, 1);
        wanted.movers.push_back({"new", model, middle - mover_spec(model).dimension / 2});
        REQUIRE_FALSE(change_refusal(run, wanted));
        const auto changed = changed_floor(run, wanted);
        CHECK(test::faults_of_change(run, changed).empty());
        REQUIRE(changed.fleet().movers.size() == 3);
        CHECK(changed.fleet().movers[0].parking == west);
        CHECK(changed.fleet().movers[1].parking == east);
        CHECK(changed.fleet().movers[2].definition.id == "new");
        CHECK(changed.fleet().movers[2].parking == middle);
    }
}

TEST_CASE("a floor gets smaller by the start place of a deleted mover, though another mover parks there") {
    const auto run = parked_in_each_others_place(2);
    auto smaller = run.blueprint();
    smaller.dimension.x -= 200;
    CHECK(change_refusal(run, smaller) == ChangeRefusal{FloorConflict::mover_outside, "2"});
    smaller.movers.pop_back();
    CHECK_FALSE(change_refusal(run, smaller));
    CHECK_FALSE(step_refusal(run, without_mover(run, 2), smaller));
    const auto changed = changed_floor(run, smaller);
    CHECK(test::faults_of_change(run, changed).empty());
    CHECK(changed.fleet().movers[0].parking == west);
    CHECK(changed.fleet().movers[1].parking == middle);
}

TEST_CASE("a mover on its way to a place that a wall takes turns to its new one and parks there") {
    for (const bool shuttles : {false, true}) {
        CAPTURE(shuttles);
        auto run = parked_in_each_others_place();
        REQUIRE((shuttles ? run.shuttle(0, middle) : run.move_to(0, middle)));
        ticks(run, 20);
        REQUIRE(run.fleet().movers[0].moving());
        REQUIRE(run.fleet().movers[0].destination == middle);
        auto changed = changed_floor(run, walled(without_mover(run, 1), middle));
        CHECK(test::faults_of_change(run, changed).empty());
        const auto &mover = changed.fleet().movers[0];
        CHECK(mover.destination == west);
        auto stored = restored(snapshot_of(changed));
        int turns = 0;
        for (int tick = 0; tick < 4000; ++tick) {
            changed.tick();
            stored.tick();
            turns += kinetra::distance(mover.body.position, west) < 1 && !mover.moving();
        }
        CHECK(turns > 0);
        CHECK(kinetra::distance(mover.body.position, west) < 1);
        CHECK(changed.motion().collisions() == 0);
        CHECK(snapshot_of(changed) == snapshot_of(stored));
    }
}

TEST_CASE("a cell whose movers go from a running floor takes a wall as it does without parking by demand") {
    Simulation run(load_blueprint(test::blueprint_directory() / "1680x960+.json"), 1);
    run.configure_motion(new_default());
    run.run();
    std::size_t taken_over = 0;
    for (int moment = 0; moment < 12; ++moment) {
        ticks(run, 1000);
        auto at_home = run;
        auto settings = new_default();
        settings.planning.demand_parking = false;
        at_home.configure_motion(settings);
        const auto &grid = run.floor_plan().grid();
        const auto cell_of = [&grid](const Mover &mover) { return grid.cell(detail::start_place(mover)); };
        std::set<int> cells;
        for (const auto &mover : run.fleet().movers)
            cells.insert(cell_of(mover));
        for (const int cell : cells) {
            CAPTURE(run.ticks());
            CAPTURE(cell);
            auto wanted = run.blueprint();
            wanted.movers.clear();
            bool parked = false;
            for (const auto &mover : run.fleet().movers) {
                if (cell_of(mover) != cell)
                    wanted.movers.push_back(mover.definition);
                parked |= cell_of(mover) != cell && grid.cell(mover.parking) == cell;
            }
            wanted.zones.push_back({"new wall", grid.center(cell) - grid.cell_size() / 2, grid.cell_size()});
            const auto refusal = change_refusal(run, wanted);
            REQUIRE(refusal.has_value() == change_refusal(at_home, wanted).has_value());
            if (refusal || !parked)
                continue;
            ++taken_over;
            const auto changed = changed_floor(run, wanted);
            CHECK(test::faults_of_change(run, changed).empty());
            CHECK(places_of(changed, false) == places_of(changed, true));
        }
    }
    CHECK(taken_over > 0);
}

namespace {
struct RandomRun {
    std::string_view floor;
    std::uint32_t seed;
    WorkAssignment assignment;
};
void check_random_edits(const std::vector<RandomRun> &runs, bool reservations) {
    std::size_t changes = 0, closed = 0, failed = 0;
    for (const auto &[floor, seed, assignment] : runs) {
        CAPTURE(floor);
        CAPTURE(seed);
        const auto outcome = test::run_random_edits({.floor = test::blueprint_directory() / floor,
                                                     .seed = seed,
                                                     .motion = by_demand(reservations, assignment),
                                                     .ticks = reservations ? 900U : 2000U,
                                                     .longest_pause = 100,
                                                     .disturb = true});
        changes += outcome.changes;
        closed += outcome.with_closed;
        failed += outcome.with_failed;
        CHECK_MESSAGE(outcome.faults.empty(), (outcome.faults.empty() ? "" : outcome.faults.front()));
    }
    CHECK(changes > 10);
    CHECK(closed > 0);
    CHECK(failed > 0);
}
}

TEST_CASE("random edits and breakdowns keep every rule while movers park by demand") {
    check_random_edits(
        {{"1680x960-.json", 6, WorkAssignment::nearest}, {"3840x2400.json", 7, WorkAssignment::together}},
        false);
}

TEST_CASE("random edits and breakdowns keep every rule while movers park by demand on a crowded floor") {
    check_random_edits({{"4320x2400.json", 1, WorkAssignment::together}}, false);
}

TEST_CASE("random edits and breakdowns keep every rule while movers park by demand and drive by plans") {
    check_random_edits(
        {{"1680x960+.json", 4, WorkAssignment::nearest}, {"1680x960-.json", 5, WorkAssignment::nearest}},
        true);
}

TEST_CASE("random edits and breakdowns keep every rule while movers drive by plans on a crowded floor") {
    check_random_edits({{"4320x2400.json", 3, WorkAssignment::together}}, true);
}
