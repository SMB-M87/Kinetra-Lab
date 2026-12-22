#include "ride_helpers.h"

#include "skatepark/control.h"

#include "kinetra_lab/record.h"

#include <kinetra/control/interpreter.h>
#include <kinetra/control/record.h>
#include <kinetra/simulation/random.h>

#include <doctest/doctest.h>

#include <cmath>
#include <optional>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using namespace skatepark;
using namespace skatepark::testing;
using doctest::Approx;
using kinetra::Vec2;
using kinetra::Vec3;

namespace {

constexpr float rail_height = 0.4f, half_board = 0.225f;

struct Heard {
    int pops{}, landings{}, starts{}, tricks{}, grinds{}, ends{}, falls{};
    float hardest{};
};

Heard listen(Ride &ride, float seconds, const RideControls &controls = {}) {
    Heard heard;
    const long steps = std::lround(seconds * static_cast<float>(feel::ticks_per_second));
    for (long i = 0; i < steps; ++i) {
        const auto events = ride.rider.step(ride.place.scene, controls);
        heard.pops += events.popped;
        heard.landings += events.landing_speed.has_value();
        heard.hardest = std::max(heard.hardest, events.landing_speed.value_or(0));
        heard.starts += events.trick_started;
        heard.tricks += events.trick_landed;
        heard.grinds += events.grind_started;
        heard.ends += events.grind_ended;
        heard.falls += events.fell;
    }
    return heard;
}

bool jumped(const Rider &rider) {
    return rider.airborne() && rider.state().stance == Stance::riding && rider.height() > 0.05f;
}

void jump(Ride &ride) {
    const auto pops = ride.rider.state().pops;
    ride.go(feel::tick_seconds, {.pop = true});
    for (int i = 0; i < 120 && !(ride.rider.state().pops > pops && jumped(ride.rider)); ++i)
        ride.go(feel::tick_seconds);
    REQUIRE(ride.rider.state().pops == pops + 1);
    REQUIRE(jumped(ride.rider));
}

Part rail(PartKind kind) {
    return {.kind = kind, .sizes = {{Size::length, 4}, {Size::width, 0.06f}, {Size::height, rail_height}}};
}
Part low_ledge() {
    return {.kind = PartKind::ledge,
            .sizes = {{Size::length, 4}, {Size::width, 1}, {Size::height, rail_height}}};
}
Part coping() {
    return {.kind = PartKind::quarter,
            .sizes = {{Size::width, 4}, {Size::height, 1.5f}, {Size::radius, 1.8f}, {Size::deck, 1.4f}}};
}

void fly_at(Ride &ride, Vec3 place, Vec2 heading, float speed) {
    auto state = ride.rider.state();
    const Vec3 ahead = kinetra::at_height(heading, 0);
    state.board =
        kinetra::rolling_state_at({place, kinetra::rotation_between({1, 0, 0}, ahead)}, {0, 0, feel::stand});
    state.board.velocity = ahead * speed;
    state.air_seconds = 0.2f;
    state.travel = speed < 0 ? -1.f : 1.f;
    ride.rider.state(state);
}

struct Edge {
    const char *what;
    Part part;
    Vec3 middle;
    Vec2 along;
};

std::vector<Edge> edges() {
    const auto quarter = coping();
    const float lip = extent(quarter).min.x + quarter.sizes[Size::deck];
    return {{"square rail", rail(PartKind::square_rail), {0, 0, rail_height}, {1, 0}},
            {"round rail", rail(PartKind::round_rail), {0, 0, rail_height}, {1, 0}},
            {"ledge", low_ledge(), {0, 0.5f, rail_height}, {1, 0}},
            {"coping", quarter, {lip, 0, 1.5f}, {0, 1}}};
}

const std::vector<std::pair<Vec2, Trick>> air_tricks{
    {{-1, 0}, Trick::kickflip}, {{1, 0}, Trick::heelflip}, {{0, -1}, Trick::shove_it}, {{0, 1}, Trick::grab}};

}

TEST_CASE("TRICK with each direction lands its trick, rolling forward and backwards") {
    for (const auto &[direction, kind] : air_tricks)
        for (const float speed : {4.f, -4.f}) {
            CAPTURE(static_cast<int>(kind));
            CAPTURE(speed);
            Ride ride({ground()});
            ride.roll(speed);
            jump(ride);
            const auto heard = listen(ride, 1.2f, {.direction = direction, .trick = true});
            const auto &tricks = ride.rider.state().tricks;
            CHECK(tricks.last == LandedTrick{kind, speed < 0});
            CHECK(tricks.landed == 1);
            CHECK(tricks.now.kind == Trick::none);
            CHECK(heard.starts == 1);
            CHECK(heard.tricks == 1);
            CHECK(heard.landings == 1);
            CHECK(heard.hardest > 1);
            CHECK(heard.falls == 0);
        }
}

TEST_CASE("A trick has a name, and one done backwards says so") {
    CHECK(name(LandedTrick{}) == "");
    CHECK(name({Trick::none, true}) == "");
    CHECK(name({Trick::kickflip, false}) == "kickflip");
    CHECK(name({Trick::heelflip, true}) == "fakie heelflip");
    CHECK(name({Trick::shove_it, false}) == "shove-it");
    CHECK(name({Trick::grab, true}) == "fakie grab");
    CHECK(name({Trick::grind, false}) == "50-50 grind");
}

TEST_CASE("TRICK without a direction, a direction without TRICK, and TRICK on the ground do no trick") {
    for (const RideControls controls : {RideControls{.trick = true}, RideControls{.direction = {-1, 0}},
                                        RideControls{.direction = {-0.3f, 0.3f}, .trick = true}}) {
        Ride ride({ground()});
        ride.roll(4);
        jump(ride);
        const auto heard = listen(ride, 1, controls);
        CHECK(heard.landings == 1);
        CHECK(heard.starts == 0);
        CHECK(ride.rider.state().tricks.landed == 0);
    }
    Ride ride({ground()});
    ride.roll(3);
    CHECK(listen(ride, 1, {.direction = {0, 1}, .trick = true}).starts == 0);
}

TEST_CASE("One press does one trick, and a new press does the next") {
    const RideControls flip{.direction = {-1, 0}, .trick = true};
    Ride ride({ground()});
    jump(ride);
    CHECK(listen(ride, 1, flip).tricks == 1);
    jump(ride);
    CHECK(listen(ride, 1, flip).tricks == 1);
    CHECK(ride.rider.state().tricks.landed == 2);
    ride.go(feel::tick_seconds, {.direction = flip.direction, .pop = true, .trick = true});
    const auto held = listen(ride, 1.2f, flip);
    CHECK(held.pops == 1);
    CHECK(held.landings == 1);
    CHECK(held.starts == 0);
}

TEST_CASE("The board turns once around in a flip, half around in a shove-it, and not in a grab") {
    TrickState state;
    CHECK(state.board_turn() == kinetra::Quaternion{});
    const auto side_up = [&](Trick kind, float share, Vec3 side) {
        state.now.kind = kind;
        state.seconds = share * feel::flip_seconds;
        return kinetra::rotated(side, state.board_turn());
    };
    CHECK(side_up(Trick::kickflip, 0.25f, {0, -1, 0}).z == Approx(1));
    CHECK(side_up(Trick::heelflip, 0.25f, {0, 1, 0}).z == Approx(1));
    for (const auto kind : {Trick::kickflip, Trick::heelflip}) {
        CHECK(side_up(kind, 0.5f, {0, 0, 1}).z == Approx(-1));
        CHECK(side_up(kind, 1, {0, 0, 1}).z == Approx(1));
        CHECK(side_up(kind, 3, {0, 0, 1}).z == Approx(1));
    }
    CHECK(side_up(Trick::shove_it, 1, {1, 0, 0}).x == Approx(-1));
    CHECK(side_up(Trick::shove_it, 0.5f, {0, 0, 1}).z == Approx(1));
    CHECK(side_up(Trick::grab, 1, {1, 0, 0}) == Vec3{1, 0, 0});
}

TEST_CASE("Landing early in a flip drops it, halfway falls, and nearly done is caught with help only") {
    struct Case {
        float share, help;
        TrickEnd end;
    };
    for (const auto &[share, help, end] :
         {Case{0.1f, 1, TrickEnd::nothing}, Case{0.5f, 1, TrickEnd::missed}, Case{0.8f, 1, TrickEnd::landed},
          Case{0.8f, 0, TrickEnd::missed}, Case{1, 0, TrickEnd::landed}}) {
        CAPTURE(share);
        CAPTURE(help);
        TrickState state;
        state.now = {Trick::kickflip, false};
        state.seconds = share * feel::flip_seconds;
        CHECK(state.touch_down(help, true) == end);
        CHECK(state.landed == (end == TrickEnd::landed ? 1 : 0));
    }
    Ride ride({ground()});
    jump(ride);
    ride.go(0.55f);
    REQUIRE(ride.rider.airborne());
    const auto heard = listen(ride, 0.5f, {.direction = {1, 0}, .trick = true});
    CHECK(heard.starts == 1);
    CHECK(heard.falls == 1);
    CHECK(ride.rider.state().stance == Stance::fallen);
    CHECK(ride.rider.state().tricks == TrickState{.same_press = true});
}

TEST_CASE("A finished trick counts once the wheels are down, and a short grab does not") {
    TrickState state;
    state.now = {Trick::shove_it, false};
    state.seconds = feel::flip_seconds;
    CHECK(state.touch_down(1, false) == TrickEnd::nothing);
    CHECK(state.now.kind == Trick::shove_it);
    CHECK(state.touch_down(1, true) == TrickEnd::landed);

    Ride ride({ground()});
    jump(ride);
    ride.go(feel::grab_seconds / 2, {.direction = {0, 1}, .trick = true});
    REQUIRE(ride.rider.state().tricks.holds_the_board());
    CHECK(listen(ride, 1).falls == 0);
    CHECK(ride.rider.state().tricks.landed == 0);
}

TEST_CASE("Left and right turn the rider while grabbing, and not while flipping") {
    const auto turned = [](Vec2 first) {
        Ride ride({ground()});
        jump(ride);
        ride.go(0.1f, {.direction = first, .trick = true});
        REQUIRE(ride.rider.state().tricks.now.kind != Trick::none);
        ride.go(0.25f, {.direction = {-1, 0}, .trick = true});
        REQUIRE(ride.rider.airborne());
        return ride.rider.state().board.forward().y;
    };
    CHECK(turned({0, 1}) > 0.3f);
    CHECK(std::abs(turned({-1, 0})) < 0.05f);
}

TEST_CASE("A grind starts by itself on each kind of edge and ends at the edge's end") {
    for (const auto &[what, part, middle, along] : edges())
        for (const float speed : {5.f, -5.f}) {
            CAPTURE(std::string(what));
            CAPTURE(speed);
            Ride ride({ground(), part});
            const float way = speed < 0 ? -1.f : 1.f;
            const Vec3 ahead = kinetra::at_height(along, 0) * way;
            fly_at(ride, middle - ahead * 1.5f + Vec3{0, 0, 0.15f}, along, speed);
            Heard heard;
            for (int i = 0; i < 60 && !ride.rider.grinding(); ++i)
                heard.grinds += listen(ride, feel::tick_seconds).grinds;
            REQUIRE(ride.rider.grinding());
            CHECK(heard.grinds == 1);
            CHECK_FALSE(ride.rider.airborne());
            const auto from_the_middle = [&] {
                return kinetra::dot(ride.at() - Vec2{middle.x, middle.y}, along) * way;
            };
            float furthest = from_the_middle();
            CHECK(furthest < 0);
            for (int i = 0; i < 240 && ride.rider.grinding(); ++i) {
                furthest = from_the_middle();
                heard.ends += listen(ride, feel::tick_seconds).ends;
            }
            CHECK(heard.ends == 1);
            CHECK(furthest == Approx(2 - half_board).epsilon(0.05));
        }
}

TEST_CASE("A grind that rolls away gets its name, also backwards") {
    for (const float speed : {5.f, -5.f}) {
        Ride ride({ground(), rail(PartKind::square_rail)});
        fly_at(ride, {speed < 0 ? 1.5f : -1.5f, 0, rail_height + 0.15f}, {1, 0}, speed);
        const auto heard = listen(ride, 1.5f);
        CHECK(heard.grinds == 1);
        CHECK(heard.tricks == 1);
        CHECK(heard.falls == 0);
        CHECK(ride.rider.state().tricks.last == LandedTrick{Trick::grind, speed < 0});
        CHECK(ride.rider.state().tricks.grind_seconds == 0);
    }
}

TEST_CASE("No grind starts across an edge, far beside it, on the way up or while rolling") {
    const auto grinds = [](Vec3 place, Vec2 heading, float rise = 0) {
        Ride ride({ground(), rail(PartKind::square_rail)});
        fly_at(ride, place, heading, 3);
        auto state = ride.rider.state();
        state.board.velocity.z = rise;
        ride.rider.state(state);
        return listen(ride, 0.15f).grinds;
    };
    CHECK(grinds({-1, 0, rail_height + 0.05f}, {1, 0}) == 1);
    CHECK(grinds({0, -0.3f, rail_height + 0.05f}, {0, 1}) == 0);
    CHECK(grinds({-1, 0.3f, rail_height + 0.05f}, {1, 0}) == 0);
    CHECK(grinds({-1, 0, rail_height + 0.05f}, {1, 0}, 2) == 0);

    Ride ride({ground(), low_ledge()});
    fly_at(ride, {-1.5f, 0.35f, rail_height + kinetra::RollingSettings{}.wheel_radius}, {1, 0}, 2);
    ride.go(0.3f);
    REQUIRE(ride.rider.state().board.wheels_touching() == kinetra::RollingState::wheel_count);
    CHECK(listen(ride, 0.5f).grinds == 0);
}

TEST_CASE("A pop ends a grind, and left or right takes the rider off that side of the edge") {
    for (const float aside : {-1.f, 1.f})
        for (const float speed : {4.f, -4.f}) {
            CAPTURE(aside);
            CAPTURE(speed);
            auto lasting = rail(PartKind::square_rail);
            lasting.sizes[Size::length] = 12;
            Ride ride({ground(), lasting});
            fly_at(ride, {speed < 0 ? 5.f : -5.f, 0, rail_height + 0.1f}, {1, 0}, speed);
            ride.go(0.4f);
            REQUIRE(ride.rider.grinding());
            ride.go(0.3f, {.pop = true});
            REQUIRE(ride.rider.grinding());
            const auto heard = listen(ride, 1.2f, {.direction = {aside, 0}});
            CHECK(heard.pops == 1);
            CHECK(heard.ends == 1);
            CHECK(heard.grinds == 0);
            CHECK(ride.at().y * aside * speed < -0.2f);
        }
}

TEST_CASE("A rider who stops on an edge lets go of it, and one who falls or restarts has no trick") {
    Ride ride({ground(), rail(PartKind::square_rail)});
    fly_at(ride, {-1, 0, rail_height + 0.05f}, {1, 0}, 1.5f);
    const auto heard = listen(ride, 3);
    CHECK(heard.grinds == 1);
    CHECK(heard.ends == heard.grinds);
    CHECK_FALSE(ride.rider.grinding());

    fly_at(ride, {-1, 0, rail_height + 0.05f}, {1, 0}, 4);
    ride.go(0.2f);
    REQUIRE(ride.rider.state().tricks.grind_seconds > 0);
    ride.go(feel::tick_seconds, {.restart = true});
    CHECK(ride.rider.state().tricks.grind_seconds == 0);
    CHECK_FALSE(ride.rider.grinding());
}

TEST_CASE("A trick caught on an edge lands there, and one half done falls") {
    for (const float share : {1.f, 0.5f}) {
        Ride ride({ground(), rail(PartKind::square_rail)});
        fly_at(ride, {-1.5f, 0, rail_height + 0.05f}, {1, 0}, 4);
        auto state = ride.rider.state();
        state.tricks.now = {Trick::heelflip, false};
        state.tricks.seconds = share * feel::flip_seconds - 0.1f * share;
        state.air_seconds = 0.3f;
        ride.rider.state(state);
        const auto heard = listen(ride, 0.2f);
        CHECK(heard.grinds == 1);
        CHECK(heard.falls == (share < 1 ? 1 : 0));
        CHECK(ride.rider.state().tricks.last.kind == (share < 1 ? Trick::none : Trick::heelflip));
    }
}

TEST_CASE("A ride stored during a trick or a grind goes on exactly the same") {
    const auto same_after = [](Ride &ride, const RideControls &controls) {
        std::stringstream text;
        ride.rider.state().store(text);
        auto other = ride.rider;
        other.state(RiderState::restored(text));
        REQUIRE(other.state() == ride.rider.state());
        for (int i = 0; i < 240; ++i) {
            other.step(ride.place.scene, controls);
            ride.rider.step(ride.place.scene, controls);
        }
        CHECK(other.state() == ride.rider.state());
        CHECK(other.state().fingerprint() == ride.rider.state().fingerprint());
    };
    for (const auto &[direction, kind] : air_tricks) {
        const RideControls controls{.direction = direction, .trick = true};
        Ride ride({ground()});
        jump(ride);
        ride.go(0.15f, controls);
        REQUIRE(ride.rider.state().tricks.now.kind == kind);
        same_after(ride, controls);
    }
    Ride ride({ground(), rail(PartKind::round_rail)});
    fly_at(ride, {-1.5f, 0, rail_height + 0.05f}, {1, 0}, 4);
    ride.go(0.3f);
    REQUIRE(ride.rider.grinding());
    same_after(ride, {});
}

TEST_CASE("A stored trick that is unknown or has a time below 0 or not finite is refused") {
    const auto refused = [](auto change) {
        auto state = Ride({ground()}).rider.state();
        change(state.tricks);
        std::stringstream text;
        state.store(text);
        CHECK_THROWS_AS(RiderState::restored(text), std::runtime_error);
    };
    refused([](TrickState &tricks) { tricks.now.kind = Trick::grind; });
    refused([](TrickState &tricks) { tricks.now.kind = Trick::count; });
    refused([](TrickState &tricks) { tricks.last.kind = Trick::count; });
    refused([](TrickState &tricks) { tricks.seconds = -1; });
    refused([](TrickState &tricks) { tricks.grind_seconds = std::nanf(""); });
}

TEST_CASE("Each trick is recognized in a recorded ride, and the record replays") {
    for (const auto &[go, trick] : {std::pair{"go -1 0", "kickflip"}, std::pair{"go 1 0", "heelflip"},
                                    std::pair{"go 0 -1", "shove-it"}, std::pair{"go 0 1", "grab"}}) {
        CAPTURE(std::string(trick));
        const Park park{ground()};
        std::stringstream file;
        {
            ControlledRun run(park, {});
            run.time().set_paused(true);
            kinetra::RunRecorder recorder(
                file, kinetra_lab::record_header(run, record_kind, record_version, 0, {}));
            kinetra::ControlInterpreter interpreter(kinetra_lab::recorded_target(run, &recorder));
            for (const auto &[line, frames] : {std::pair<std::string, int>{"resume", 1},
                                               {"go 0 1", 60},
                                               {"go 0 0", 10},
                                               {"hold pop", 20},
                                               {"release pop", 30},
                                               {go, 0},
                                               {"hold trick", 100},
                                               {"release trick", 1}}) {
                interpreter.execute(line);
                for (int i = 0; i < frames; ++i)
                    kinetra_lab::recorded_frame(run, &recorder);
            }
            recorder.end();
            const auto seen = interpreter.execute("observe").value_or("");
            CHECK(seen.find("\"trick\":\"" + std::string(trick) + "\"") != std::string::npos);
            CHECK(seen.find("\"tricks\":1") != std::string::npos);
        }
        const auto record = kinetra::read_run_record(file, record_kind);
        ControlledRun again(park, {});
        CHECK(kinetra_lab::replay_run(again, record, std::nullopt, nullptr).passed());
        CHECK(name(again.rider().state().tricks.last) == trick);
    }
}

TEST_CASE(
    "A flip that lands just before or after a quarter, or three quarters, of its turn ends differently") {
    struct Case {
        float share, help;
        TrickEnd end;
        bool kept;
    };
    for (const auto kind : {Trick::kickflip, Trick::heelflip, Trick::shove_it})
        for (const auto &[share, help, end, kept] :
             {Case{0.24f, 1, TrickEnd::nothing, false}, Case{0.26f, 1, TrickEnd::missed, true},
              Case{0.74f, 1, TrickEnd::missed, true}, Case{0.76f, 1, TrickEnd::landed, false},
              Case{0.24f, 0, TrickEnd::nothing, false}, Case{0.26f, 0, TrickEnd::missed, true},
              Case{0.99f, 0, TrickEnd::missed, true}}) {
            CAPTURE(static_cast<int>(kind));
            CAPTURE(share);
            CAPTURE(help);
            TrickState state;
            state.now = {kind, true};
            state.seconds = share * feel::flip_seconds;
            CHECK(state.touch_down(help, true) == end);
            CHECK((state.now.kind != Trick::none) == kept);
            CHECK(state.last == (end == TrickEnd::landed ? LandedTrick{kind, true} : LandedTrick{}));
        }
}

TEST_CASE("The stick has to be pushed past its dead zone, and its larger part chooses the trick") {
    const auto asked = [](Vec2 direction) { return asked_trick({.direction = direction, .trick = true}); };
    CHECK(asked({-0.34f, 0}) == Trick::none);
    CHECK(asked({-0.36f, 0}) == Trick::kickflip);
    CHECK(asked({0, 0.34f}) == Trick::none);
    CHECK(asked({0, 0.36f}) == Trick::grab);
    CHECK(asked({-0.8f, 0.6f}) == Trick::kickflip);
    CHECK(asked({0.8f, -0.6f}) == Trick::heelflip);
    CHECK(asked({0.6f, -0.8f}) == Trick::shove_it);
    CHECK(asked({-0.6f, 0.8f}) == Trick::grab);
    CHECK(asked_trick({.direction = {-1, 0}, .pop = true}) == Trick::none);
}

TEST_CASE("A grind has a name from 0.15 seconds, counted once") {
    const auto after = [](int ticks) {
        TrickState state;
        for (int i = 0; i < ticks; ++i)
            state.grind(1);
        const bool named = state.leave_the_edge();
        CHECK(state.landed == (named ? 1 : 0));
        CHECK_FALSE(state.leave_the_edge());
        CHECK(state.landed == (named ? 1 : 0));
        return named;
    };
    CHECK_FALSE(after(0));
    CHECK_FALSE(after(17));
    CHECK(after(19));
}

TEST_CASE("TRICK held over small hops starts one trick, not one on every hop") {
    for (const auto &[direction, kind] : air_tricks) {
        CAPTURE(static_cast<int>(kind));
        const RideControls held{.direction = direction, .trick = true};
        const float standing = kinetra::RollingSettings{}.wheel_radius;
        Ride ride({ground()});
        int starts = 0;
        for (int hop = 0; hop < 3; ++hop) {
            fly_at(ride, {0, 0, standing + 0.02f}, {1, 0}, 3);
            starts += listen(ride, 0.25f, held).starts;
            REQUIRE_FALSE(ride.rider.airborne());
            REQUIRE(ride.rider.state().stance == Stance::riding);
        }
        CHECK(starts == 1);
        CHECK(ride.rider.state().tricks.landed == 0);
        ride.go(feel::tick_seconds);
        fly_at(ride, {0, 0, standing + 0.02f}, {1, 0}, 3);
        CHECK(listen(ride, 0.25f, held).starts == 1);
    }
}

TEST_CASE("TRICK held from before the pop does its trick once in that jump") {
    for (const auto &[direction, kind] : air_tricks) {
        CAPTURE(static_cast<int>(kind));
        Ride ride({ground()});
        ride.roll(3);
        auto heard = listen(ride, 0.3f, {.direction = direction, .pop = true, .trick = true});
        REQUIRE(ride.rider.state().stance == Stance::crouching);
        CHECK(heard.starts == 0);
        heard = listen(ride, 1.2f, {.direction = direction, .trick = true});
        REQUIRE(heard.pops == 1);
        CHECK(heard.starts == 1);
        CHECK(heard.tricks == 1);
        CHECK(ride.rider.state().tricks.last == LandedTrick{kind, false});
    }
}

TEST_CASE("A direction does not steer during the pop while TRICK is held") {
    const auto after_the_pop = [](const RideControls &controls) {
        Ride ride({ground()});
        ride.roll(4);
        ride.go(0.3f, {.pop = true});
        REQUIRE(ride.rider.state().stance == Stance::crouching);
        int popping = 0;
        ride.go(feel::tick_seconds, controls);
        for (; ride.rider.state().stance == Stance::popping && !ride.rider.airborne() && popping < 60;
             ++popping)
            ride.go(feel::tick_seconds, controls);
        REQUIRE(popping > 2);
        return ride.rider.state().board;
    };
    const auto straight = after_the_pop({.trick = true});
    CHECK(after_the_pop({.direction = {-1, 0}, .trick = true}) == straight);
    CHECK_FALSE(after_the_pop({.direction = {-1, 0}}) == straight);
}

TEST_CASE("TRICK held while rolling changes nothing in the ride") {
    Ride with({ground()}), without({ground()});
    for (const Vec2 direction : {Vec2{0, 1}, Vec2{-1, 0}, Vec2{0.7f, 0.7f}, Vec2{0, -1}}) {
        with.go(0.5f, {.direction = direction, .trick = true});
        without.go(0.5f, {.direction = direction});
        REQUIRE_FALSE(with.rider.airborne());
        CHECK(with.rider.state() == without.rider.state());
        CHECK(with.rider.state().fingerprint() == without.rider.state().fingerprint());
    }
}

TEST_CASE("A grind is caught above 1 m/s only, and let go below 0.4 m/s") {
    auto lasting = rail(PartKind::square_rail);
    lasting.sizes[Size::length] = 12;
    const auto grinds = [&](float speed) {
        Ride ride({ground(), lasting});
        fly_at(ride, {0, 0, rail_height + 0.05f}, {1, 0}, speed);
        return listen(ride, 0.15f).grinds;
    };
    for (const float way : {1.f, -1.f}) {
        CHECK(grinds(0.9f * way) == 0);
        CHECK(grinds(1.3f * way) == 1);
    }
    Ride ride({ground(), lasting});
    fly_at(ride, {-4, 0, rail_height + 0.05f}, {1, 0}, 1.5f);
    ride.go(0.15f);
    REQUIRE(ride.rider.grinding());
    float slowest = ride.rider.speed();
    for (int i = 0; i < 600 && ride.rider.grinding(); ++i) {
        slowest = std::abs(ride.rider.state().board.forward_speed());
        ride.go(feel::tick_seconds);
    }
    REQUIRE_FALSE(ride.rider.grinding());
    REQUIRE(ride.at().x < 5);
    CHECK(slowest <= feel::grind_slowest);
    CHECK(slowest > feel::grind_slowest - 0.1f);
}

TEST_CASE("A grind does not count when the flip off its edge ends in a fall") {
    Ride ride({ground()});
    fly_at(ride, {0, 0, kinetra::RollingSettings{}.wheel_radius + 0.02f}, {1, 0}, 3);
    auto state = ride.rider.state();
    state.tricks.grind_seconds = 2 * feel::grind_seconds;
    state.tricks.now = {Trick::kickflip, false};
    state.tricks.seconds = 0.4f * feel::flip_seconds;
    ride.rider.state(state);
    RideEvents events;
    for (int i = 0; i < 30 && !events.fell; ++i)
        events = ride.rider.step(ride.place.scene, {});
    REQUIRE(events.fell);
    REQUIRE(ride.rider.state().board.wheels_touching() == kinetra::RollingState::wheel_count);
    CHECK_FALSE(events.trick_landed);
    CHECK(ride.rider.state().tricks.landed == 0);
    CHECK(ride.rider.state().tricks.last == LandedTrick{});
}

TEST_CASE("Whatever the rider does around an edge, the events tell exactly what changed" *
          doctest::test_suite("long")) {
    std::mt19937 random(262);
    const auto draw = [&random](float low, float high) {
        return kinetra::uniform_between(random, low, high);
    };
    Heard heard;
    for (const auto &[what, part, middle, along] : edges()) {
        CAPTURE(std::string(what));
        for (int flight = 0; flight < 12; ++flight) {
            CAPTURE(flight);
            Ride ride({ground(), part});
            const float before = draw(-1.8f, 1.5f), aside = draw(-0.1f, 0.1f), above = draw(0.02f, 0.4f);
            const float speed = draw(-6, 6);
            const Vec2 across{-along.y, along.x};
            fly_at(ride, middle + kinetra::at_height(along * before + across * aside, above), along, speed);
            RideControls controls;
            for (int tick = 0; tick < 360; ++tick) {
                if (tick % 20 == 0) {
                    controls.direction.x = std::round(draw(-1, 1));
                    controls.direction.y = std::round(draw(-1, 1));
                    controls.pop = draw(0, 1) < 0.4f;
                    controls.trick = draw(0, 1) < 0.6f;
                }
                const auto was = ride.rider.state();
                const auto events = ride.rider.step(ride.place.scene, controls);
                const auto &is = ride.rider.state();
                REQUIRE(is.pops - was.pops == (events.popped ? 1 : 0));
                REQUIRE(is.falls - was.falls == (events.fell ? 1 : 0));
                REQUIRE((is.tricks.landed > was.tricks.landed) == events.trick_landed);
                REQUIRE(events.grind_started == (is.board.sliding() && !was.board.sliding()));
                REQUIRE(events.grind_ended == (!is.board.sliding() && was.board.sliding()));
                REQUIRE(
                    (!events.trick_started || (was.air_seconds > 0 && was.tricks.now.kind == Trick::none)));
                REQUIRE((!events.landing_speed ||
                         (*events.landing_speed >= 0 && was.air_seconds > 0 && !ride.rider.airborne())));
                if (is.stance == Stance::fallen) {
                    REQUIRE(is.tricks.now == LandedTrick{});
                    REQUIRE(is.tricks.grind_seconds == 0);
                }
                heard.starts += events.trick_started;
                heard.tricks += events.trick_landed;
                heard.grinds += events.grind_started;
                heard.ends += events.grind_ended;
                heard.falls += events.fell;
                heard.pops += events.popped;
            }
        }
    }
    CHECK(heard.starts > 0);
    CHECK(heard.tricks > 0);
    CHECK(heard.grinds > 0);
    CHECK(heard.ends > 0);
    CHECK(heard.falls > 0);
    CHECK(heard.pops > 0);
}

TEST_CASE("A grind and the flip off its edge that land in one step are both told") {
    Ride ride({ground()});
    fly_at(ride, {0, 0, kinetra::RollingSettings{}.wheel_radius + 0.02f}, {1, 0}, -3);
    auto state = ride.rider.state();
    state.tricks.grind_seconds = 2 * feel::grind_seconds;
    state.tricks.grind_backwards = true;
    state.tricks.now = {Trick::kickflip, true};
    state.tricks.seconds = feel::flip_seconds;
    ride.rider.state(state);
    RideEvents events;
    for (int i = 0; i < 30 && !events.trick_landed; ++i)
        events = ride.rider.step(ride.place.scene, {});
    REQUIRE(events.trick_landed);
    CHECK(events.grind_landed == LandedTrick{Trick::grind, true});
    CHECK(ride.rider.state().tricks.last == LandedTrick{Trick::kickflip, true});
    CHECK(ride.rider.state().tricks.landed == 2);
}

TEST_CASE("TRICK still held in the next jump, or pressed again after a grab, lets left and right turn") {
    Ride ride({ground()});
    jump(ride);
    REQUIRE(listen(ride, 1.2f, {.direction = {-1, 0}, .trick = true}).tricks == 1);
    ride.go(feel::tick_seconds, {.pop = true, .trick = true});
    for (int i = 0; i < 120 && !jumped(ride.rider); ++i)
        ride.go(feel::tick_seconds, {.trick = true});
    REQUIRE(jumped(ride.rider));
    const auto turn = [](Ride &turning) {
        const auto before = turning.rider.state().board.forward();
        const auto heard = listen(turning, 0.25f, {.direction = {-1, 0}, .trick = true});
        REQUIRE(turning.rider.airborne());
        CHECK(heard.starts == 0);
        return kinetra::cross(before, turning.rider.state().board.forward()).z;
    };
    CHECK(turn(ride) > 0.3f);

    Ride grabbing({ground()});
    jump(grabbing);
    grabbing.go(0.1f, {.direction = {0, 1}, .trick = true});
    REQUIRE(grabbing.rider.state().tricks.holds_the_board());
    grabbing.go(feel::tick_seconds);
    CHECK(turn(grabbing) > 0.3f);
}

TEST_CASE("A grind caught at a slant with POP held starts once") {
    auto lasting = rail(PartKind::square_rail);
    lasting.sizes[Size::length] = 12;
    int slanted = 0;
    for (const float side : {-1.f, 1.f})
        for (int i = 0; i < 10; ++i) {
            CAPTURE(side);
            CAPTURE(i);
            const auto heading = kinetra::rotated(Vec2{1, 0}, side * 0.48f);
            Ride ride({ground(), lasting});
            fly_at(ride, {-3, -side * 0.01f * static_cast<float>(i), rail_height + 0.05f}, heading, 4);
            auto heard = listen(ride, 0.1f);
            slanted += heard.grinds;
            heard.grinds += listen(ride, 1.5f, {.pop = true}).grinds;
            CHECK(heard.grinds <= 1);
        }
    CHECK(slanted > 5);
}

TEST_CASE("Each grind of a flight has its own time and direction, and its own name") {
    struct Case {
        float seconds, air;
        bool named;
        float longest;
    };
    for (const auto &[seconds, air, named, longest] :
         {Case{0.3f, 0.3f, true, 0.1f}, Case{0.1f, 0.3f, false, 0.1f}, Case{0.3f, 0.11f, false, 0.45f}}) {
        CAPTURE(seconds);
        CAPTURE(air);
        Ride ride({ground(), rail(PartKind::square_rail)});
        fly_at(ride, {-1.5f, 0, rail_height + 0.03f}, {1, 0}, 4);
        auto state = ride.rider.state();
        state.air_seconds = air;
        state.tricks.grind_seconds = seconds;
        state.tricks.grind_backwards = true;
        ride.rider.state(state);
        RideEvents events;
        for (int i = 0; i < 12 && !events.grind_started; ++i)
            events = ride.rider.step(ride.place.scene, {});
        REQUIRE(events.grind_started);
        CHECK(events.grind_landed.has_value() == named);
        CHECK(events.trick_landed == named);
        if (named)
            CHECK(events.grind_landed == LandedTrick{Trick::grind, true});
        const auto &tricks = ride.rider.state().tricks;
        CHECK(tricks.landed == (named ? 1 : 0));
        CHECK(tricks.grind_seconds < longest);
        CHECK(tricks.grind_backwards == (tricks.grind_seconds > seconds));
    }
}

TEST_CASE("A pop from one rail to the next counts two grinds") {
    auto first = rail(PartKind::square_rail), second = first;
    second.place = {6.5f, 0};
    second.sizes[Size::length] = 7;
    Ride ride({ground(), first, second});
    fly_at(ride, {-1.8f, 0, rail_height + 0.05f}, {1, 0}, 5);
    int landed = 0, grinds = 0;
    for (int i = 0; i < 720; ++i) {
        const float x = ride.at().x;
        const auto events = ride.rider.step(ride.place.scene, {.pop = x > 0.4f && x < 1});
        grinds += events.grind_started;
        landed += events.grind_landed.has_value();
        if (grinds == 1 && ride.rider.grinding())
            REQUIRE(ride.at().x < 2);
    }
    REQUIRE(ride.rider.state().pops == 1);
    REQUIRE(ride.rider.state().falls == 0);
    CHECK(grinds == 2);
    CHECK(landed == 2);
    CHECK(ride.rider.state().tricks.landed == 2);
}
