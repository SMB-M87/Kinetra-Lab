#include "ride_helpers.h"

#include <kinetra/simulation/random.h>
#include <kinetra/simulation/snapshot.h>
#include <kinetra/view/synthetic_input.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <numbers>
#include <random>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using namespace skatepark;
using namespace skatepark::testing;
using doctest::Approx;
using kinetra::Key;

static_assert(kinetra::Snapshot<RiderState>);

namespace {

constexpr float km_per_hour = 3.6f;
constexpr RideControls up{.direction = {0, 1}}, down{.direction = {0, -1}}, left{.direction = {-1, 0}},
    right{.direction = {1, 0}}, popping{.pop = true};

Part ledge(float height) {
    return {.kind = PartKind::ledge,
            .sizes = {{Size::length, 6}, {Size::width, 1.5f}, {Size::height, height}}};
}
Part bank(float height, float length) {
    return {.kind = PartKind::bank,
            .turn = 4,
            .sizes = {{Size::length, length}, {Size::width, 6}, {Size::height, height}, {Size::deck, 2}}};
}
bool around_a_wall(const kinetra::RollingState &board) {
    return std::ranges::any_of(board.wheels, [&board](const auto &wheel) {
        return wheel && std::ranges::any_of(board.wheels, [&wheel](const auto &other) {
                   return other && dot(wheel->normal, other->normal) < 0 &&
                          std::min(wheel->normal.x, other->normal.x) < -0.1f &&
                          std::max(wheel->normal.x, other->normal.x) > 0.1f;
               });
    });
}
bool hangs_on_a_lip(const kinetra::RollingState &board) {
    return around_a_wall(board) || (board.wheels_touching() == 0 && board.board_contact);
}
Part wall() {
    return {.kind = PartKind::platform,
            .place = {6, 0},
            .sizes = {{Size::length, 2}, {Size::width, 10}, {Size::height, 2}}};
}

Spot in_the_bowl() {
    return {.place = {-5, 1.8f}};
}

constexpr float bowl_coping = 1.8f;

Park half_pipe() {
    const Part near{
        .kind = PartKind::quarter,
        .place = {-6, 0},
        .sizes = {{Size::width, 6}, {Size::height, bowl_coping}, {Size::radius, 2.2f}, {Size::deck, 1.4f}}};
    auto far = near;
    far.place = {6, 0};
    far.turn = 4;
    return {ground(), near, far};
}

int rides_with_a_fall(const Part &quarter, std::initializer_list<float> reaches,
                      std::initializer_list<float> speeds, float seconds) {
    int fell = 0;
    for (const float reach : reaches) {
        Part west = quarter, east = quarter;
        west.place = {-reach, 0};
        east.place = {reach, 0};
        east.turn = 4;
        const Park park{ground(), west, east};
        REQUIRE(park_problems(park).empty());
        for (const float speed : speeds) {
            Ride ride(park);
            ride.roll(speed);
            ride.go(seconds, up);
            fell += ride.rider.state().falls > 0;
        }
    }
    return fell;
}

int falls_at_a_back_edge(const RideControls &controls, float way = 1, float aside = 0) {
    constexpr float length = 4, above = 0.1f, falling = 4;
    const kinetra::Vec2 course{std::cos(aside), std::sin(aside)};
    int fell = 0;
    for (const float height : {0.4f, 0.5f, 0.6f})
        for (const float speed : {2.f, 3.f})
            for (const float past : {0.05f, 0.1f, 0.15f, 0.2f, 0.25f, 0.3f}) {
                Ride ride({ground(),
                           {.kind = PartKind::platform,
                            .sizes = {{Size::length, length}, {Size::width, 8}, {Size::height, height}}}});
                fly_at(ride,
                       {length / 2 + past - course.x * speed * above / falling, 0,
                        height + kinetra::RollingSettings{}.wheel_radius + above},
                       course * way, speed * way);
                auto state = ride.rider.state();
                state.board.velocity.z = -falling;
                ride.rider.state(state);
                ride.go(2, controls);
                CHECK(ride.at().x > length / 2);
                fell += ride.rider.state().falls > 0;
            }
    return fell;
}

float turned(const RideControls &controls, float speed, float help = feel::help) {
    Ride ride({ground()}, {}, help);
    ride.roll(speed);
    ride.go(0.5f, controls);
    return ride.at().y;
}

}

TEST_CASE("One push gives about 15 km/h, and holding up keeps pushing to a top speed") {
    Ride ride({ground()}, {.place = {-20, 0}});
    ride.push_once();
    CHECK(ride.rider.speed() * km_per_hour == Approx(15).epsilon(0.07));
    CHECK(ride.at().x > -20);
    ride.go(4, up);
    CHECK(ride.fastest > feel::push_top_speed - 0.2f);
    CHECK(ride.fastest < feel::push_top_speed + 0.2f);
    CHECK(ride.rider.state().falls == 0);
}

TEST_CASE("A pop lifts the board about 0.7 m from a tap and from a crouch, standing and rolling") {
    for (const float speed : {0.f, 4.f})
        for (const float held : {feel::tick_seconds, 0.6f}) {
            CAPTURE(speed);
            CAPTURE(held);
            Ride ride({ground()}, {.place = {-10, 0}});
            ride.roll(speed);
            ride.go(0.25f);
            ride.go(held, popping);
            CHECK(ride.highest < 0.02f);
            ride.go(1.5f);
            CHECK(ride.highest == Approx(0.72f).epsilon(0.12));
            CHECK(ride.rider.state().pops == 1);
            CHECK(ride.rider.state().falls == 0);
            CHECK(ride.rider.state().stance == Stance::riding);
            CHECK_FALSE(ride.rider.airborne());
        }
}

TEST_CASE("Holding POP crouches and does not jump before it is released") {
    Ride ride({ground()});
    ride.go(2, popping);
    CHECK(ride.rider.state().stance == Stance::crouching);
    CHECK(ride.rider.state().board.weight.z == Approx(feel::crouch).epsilon(0.02));
    CHECK(ride.rider.state().pops == 0);
    CHECK(ride.highest < 0.02f);
}

TEST_CASE("Down brakes to a stop, and held on it rolls slowly back") {
    Ride ride({ground()}, {.place = {-5, 0}});
    ride.roll(4);
    ride.go(1.6f, down);
    CHECK(ride.rider.speed() < feel::back_off_speed);
    const float stopped = ride.at().x;
    CHECK(stopped < 0);
    ride.go(2, down);
    CHECK(ride.at().x < stopped - 0.5f);
    CHECK(ride.fastest < feel::back_off_top_speed + 0.1f);
}

TEST_CASE("Left and right steer to the rider's left and right, forward and backwards") {
    for (const float speed : {3.f, 5.f}) {
        CAPTURE(speed);
        CHECK(turned(left, speed) > 0.1f);
        CHECK(turned(right, speed) < -0.1f);
        CHECK(turned(right, -speed) > 0.1f);
        CHECK(turned(left, -speed) < -0.1f);
        CHECK(turned({}, speed) == Approx(0).scale(1).epsilon(0.01));
    }
}

TEST_CASE("The faster the board rolls, the less a rider leans into a turn") {
    const auto lean = [](float speed) {
        Ride ride({ground()});
        ride.roll(speed);
        ride.go(0.3f, left);
        return std::abs(ride.rider.state().board.axle_lean.front());
    };
    const float slow = lean(feel::turn_speed_slow);
    const float between = lean((feel::turn_speed_slow + feel::turn_speed_fast) / 2);
    const float fast = lean(feel::turn_speed_fast);
    CHECK(slow > between + 0.05f);
    CHECK(between > fast + 0.05f);
    CHECK(fast > 0.05f);
}

TEST_CASE("Riding backwards, up pushes on in the way the rider goes") {
    Ride ride({ground()}, {.place = {10, 0}});
    ride.roll(-2);
    ride.go(0.6f, up);
    CHECK(ride.rider.state().travel < 0);
    CHECK(ride.rider.state().board.forward_speed() < -3);
}

TEST_CASE("In the air left and right turn the board") {
    for (const auto &[controls, sign] : {std::pair{left, 1.f}, std::pair{right, -1.f}}) {
        Ride ride({ground()});
        ride.go(0.1f);
        ride.go(feel::tick_seconds, popping);
        ride.go(0.45f);
        REQUIRE(ride.rider.airborne());
        ride.go(0.25f, controls);
        CHECK(ride.rider.state().board.forward().y * sign > 0.3f);
    }
}

namespace {

float flat_speed_across(const kinetra::RollingState &board) {
    const auto ahead = board.forward();
    return std::abs(board.velocity.x * ahead.y - board.velocity.y * ahead.x) / std::hypot(ahead.x, ahead.y);
}

float land(Ride &ride, const RideControls &controls = {}) {
    float across = 0;
    while (ride.rider.airborne()) {
        across = flat_speed_across(ride.rider.state().board);
        ride.go(feel::tick_seconds, controls);
    }
    return across;
}

void check_that_a_crosswise_landing_throws_nobody(const RideControls &controls, int least_slides) {
    Ride ride({ground()});
    const auto start = ride.rider.state();
    int landings = 0, falls = 0, slides = 0;
    for (const float speed : {3.f, 4.f, 5.f})
        for (const float falling : {1.f, 3.f})
            for (const float degrees : {-90.f, 45.f, 75.f, 105.f, 135.f}) {
                CAPTURE(speed);
                CAPTURE(falling);
                CAPTURE(degrees);
                const float turn = degrees * std::numbers::pi_v<float> / 180;
                ride.rider.state(start);
                fly_at(ride, {0, 0, kinetra::RollingSettings{}.wheel_radius + 0.02f * falling},
                       {std::cos(turn), std::sin(turn)}, std::abs(degrees) > 90 ? -speed : speed);
                auto state = ride.rider.state();
                state.board.velocity = {speed, 0, -falling};
                ride.rider.state(state);
                const float across = land(ride, controls);
                CAPTURE(across);
                bool slid = ride.rider.state().slips;
                for (int tick = 0; tick < 3 * feel::ticks_per_second / 2; ++tick) {
                    ride.go(feel::tick_seconds, controls);
                    slid |= ride.rider.state().slips;
                }
                ++landings;
                slides += slid;
                falls += ride.rider.state().falls > 0;
                CHECK(ride.rider.state().stance == Stance::riding);
                CHECK_FALSE(ride.rider.state().slips);
                CHECK(slid == (across > 2));
            }
    CHECK(landings == 30);
    CHECK(slides >= least_slides);
    CHECK(falls == 0);
}

}

TEST_CASE("A rider who lands with the board across the way they fly stays on the board") {
    check_that_a_crosswise_landing_throws_nobody({}, 12);
}

TEST_CASE("Still turning, a rider who lands with the board across the way they fly stays on the board") {
    for (const auto &controls : {left, right})
        check_that_a_crosswise_landing_throws_nobody(controls, 15);
}

TEST_CASE("Braking, a rider who lands with the board across the way they fly stays on the board") {
    check_that_a_crosswise_landing_throws_nobody(down, 12);
}

TEST_CASE("Holding up, a rider who lands with the board across the way they fly stops sliding first") {
    check_that_a_crosswise_landing_throws_nobody(up, 12);
}

TEST_CASE("A slow or slightly crosswise landing does not slide, and throws nobody either") {
    struct Landing {
        float speed, degrees;
    };
    Ride ride({ground()});
    const auto start = ride.rider.state();
    for (const auto &[speed, degrees] : {Landing{1.8f, 90}, Landing{2.5f, 45}, Landing{5, 20}})
        for (const float falling : {1.f, 3.f}) {
            CAPTURE(speed);
            CAPTURE(degrees);
            CAPTURE(falling);
            const float turn = degrees * std::numbers::pi_v<float> / 180;
            ride.rider.state(start);
            fly_at(ride, {0, 0, kinetra::RollingSettings{}.wheel_radius + 0.02f * falling},
                   {std::cos(turn), std::sin(turn)}, speed);
            auto state = ride.rider.state();
            state.board.velocity = {speed, 0, -falling};
            ride.rider.state(state);
            for (int tick = 0; tick < feel::ticks_per_second; ++tick) {
                ride.go(feel::tick_seconds);
                REQUIRE_FALSE(ride.rider.state().slips);
            }
            CHECK(ride.rider.state().falls == 0);
        }
}

TEST_CASE("A rider who steers on the ground does not slide, also while pushing or swaying") {
    for (const float speed : {2.f, 4.f, 5.f, 6.f, -4.f, -8.f})
        for (const float ahead : {0.f, 0.5f, 1.f})
            for (const float sway : {3.f, 0.4f}) {
                CAPTURE(speed);
                CAPTURE(ahead);
                CAPTURE(sway);
                Ride ride({ground()});
                ride.roll(speed);
                int slid = 0;
                float side = 1;
                for (float seconds = 0; seconds < 2; seconds += sway, side = -side)
                    for (float rest = std::min(sway, 2.f); rest > 0; rest -= feel::tick_seconds) {
                        ride.go(feel::tick_seconds, {.direction = {side, ahead}});
                        slid += ride.rider.state().slips;
                    }
                CHECK(slid == 0);
                CHECK(ride.rider.state().falls == 0);
            }
}

TEST_CASE(
    "A rider who lands straight does not slide, and a ride stored in a slide goes on exactly the same") {
    Ride ride({ground()});
    const auto start = ride.rider.state();
    fly_at(ride, {0, 0, 0.1f}, {1, 0}, 4);
    ride.go(1);
    REQUIRE(!ride.rider.airborne());
    CHECK_FALSE(ride.rider.state().slips);

    ride.rider.state(start);
    fly_at(ride, {0, 0, 0.05f}, {0, 1}, 0);
    auto state = ride.rider.state();
    state.board.velocity = {4, 0, -2};
    ride.rider.state(state);
    for (int tick = 0; tick < feel::ticks_per_second && !ride.rider.state().slips; ++tick)
        ride.go(feel::tick_seconds, left);
    REQUIRE(ride.rider.state().slips);
    std::stringstream text;
    ride.rider.state().store(text);
    Ride other({ground()});
    other.rider.state(RiderState::restored(text));
    for (int tick = 0; tick < feel::ticks_per_second; ++tick) {
        ride.go(feel::tick_seconds, left);
        other.go(feel::tick_seconds, left);
        REQUIRE(ride.rider.state() == other.rider.state());
    }
    CHECK_FALSE(ride.rider.state().slips);
}

namespace {

struct Descent {
    float speed, degrees, falling{2}, above{0.05f};
};

void come_down(Ride &ride, const Descent &descent, float ground_height = 0) {
    const float turn = descent.degrees * std::numbers::pi_v<float> / 180;
    fly_at(ride, {0, 0, ground_height + kinetra::RollingSettings{}.wheel_radius + descent.above},
           {std::cos(turn), std::sin(turn)}, std::abs(descent.degrees) > 90 ? -descent.speed : descent.speed);
    auto state = ride.rider.state();
    state.board.velocity = {descent.speed, 0, -descent.falling};
    ride.rider.state(state);
}

void slide_for(Ride &ride, int ticks) {
    while (ride.rider.airborne())
        ride.go(feel::tick_seconds);
    ride.go(static_cast<float>(ticks) * feel::tick_seconds);
    REQUIRE_FALSE(ride.rider.airborne());
    REQUIRE(ride.rider.state().slips);
}

}

TEST_CASE("A crosswise landing slides from 2 m/s across the board") {
    for (const float degrees : {-90.f, 90.f})
        for (const auto &[speed, touchdown] : {std::pair{2.2f, 1.91f}, std::pair{2.4f, 2.09f}}) {
            CAPTURE(degrees);
            CAPTURE(speed);
            Ride ride({ground()});
            come_down(ride, {.speed = speed, .degrees = degrees});
            CHECK(land(ride) == Approx(touchdown).epsilon(0.005));
            bool slid = ride.rider.state().slips;
            for (int tick = 0; tick < feel::ticks_per_second; ++tick) {
                ride.go(feel::tick_seconds);
                slid |= ride.rider.state().slips;
            }
            CHECK(slid == (touchdown > 2));
        }
}

TEST_CASE("Who was crosswise in the air but turned on and lands nearly straight does not slide") {
    constexpr float clear_of_the_ground = 0.03f;
    Ride ride({ground()});
    const auto start = ride.rider.state();
    int nearly_straight = 0;
    for (const auto &controls : {left, right})
        for (const float speed : {4.f, 5.f})
            for (const float above : {0.44f, 0.46f, 0.48f, 0.5f, 0.52f, 0.54f}) {
                CAPTURE(controls.direction.x);
                CAPTURE(speed);
                CAPTURE(above);
                ride.rider.state(start);
                come_down(ride, {.speed = speed,
                                 .degrees = controls.direction.x > 0 ? 90.f : -90.f,
                                 .falling = 0,
                                 .above = above});
                float across = 0;
                while (ride.rider.airborne()) {
                    if (ride.rider.height() > clear_of_the_ground)
                        across = flat_speed_across(ride.rider.state().board);
                    ride.go(feel::tick_seconds, controls);
                }
                if (across < 1.4f || across > 1.85f)
                    continue;
                ++nearly_straight;
                CAPTURE(across);
                bool slid = false;
                for (int tick = 0; tick < feel::ticks_per_second / 4; ++tick) {
                    slid |= ride.rider.state().slips;
                    ride.go(feel::tick_seconds);
                }
                CHECK_FALSE(slid);
                CHECK(ride.rider.state().falls == 0);
            }
    CHECK(nearly_straight >= 4);
}

TEST_CASE("A hop of less than 0.08 s does not start a slide, however fast the board goes sideways") {
    for (const float speed : {3.f, 5.f}) {
        CAPTURE(speed);
        Ride ride({ground()});
        come_down(ride, {.speed = speed, .degrees = 90, .falling = 1, .above = 0.02f});
        auto state = ride.rider.state();
        state.air_seconds = 0;
        ride.rider.state(state);
        float longest = 0;
        for (int tick = 0; tick < feel::ticks_per_second / 4; ++tick) {
            ride.go(feel::tick_seconds);
            longest = std::max(longest, ride.rider.state().air_seconds);
            REQUIRE_FALSE(ride.rider.state().slips);
        }
        CHECK(longest < feel::landing_air_seconds);
    }
}

TEST_CASE("A slide after a landing at 3 to 5 m/s ends within a second and 3 m") {
    int slides = 0;
    for (const float speed : {3.25f, 4.25f, 4.75f})
        for (const float degrees : {-125.f, -65.f, 55.f, 95.f}) {
            CAPTURE(speed);
            CAPTURE(degrees);
            Ride ride({ground()});
            come_down(ride, {.speed = speed, .degrees = degrees});
            const float across = land(ride);
            CAPTURE(across);
            CHECK(ride.rider.state().slips == (across > 2));
            slides += ride.rider.state().slips;
            const auto from = ride.at();
            int ticks = 0;
            for (; ride.rider.state().slips && ticks < 2 * feel::ticks_per_second; ++ticks)
                ride.go(feel::tick_seconds);
            CHECK(ticks <= feel::ticks_per_second);
            CHECK(kinetra::length(ride.at() - from) < 3);
            CHECK(ride.rider.state().falls == 0);
        }
    CHECK(slides >= 5);
}

TEST_CASE("After a slide the leg pushes again, to the usual top speed") {
    Ride ride({ground()}, {.place = {-20, 0}});
    come_down(ride, {.speed = 4, .degrees = 75});
    slide_for(ride, 0);
    ride.go(1.5f, up);
    CHECK_FALSE(ride.rider.state().slips);
    ride.go(4, up);
    CHECK(ride.fastest == Approx(feel::push_top_speed).epsilon(0.05));
    CHECK(ride.rider.state().falls == 0);
}

TEST_CASE("Holding up after a crosswise landing at 5 m/s, a rider still rides two seconds later") {
    Ride ride({ground(80, 80)});
    const auto start = ride.rider.state();
    for (const float speed : {4.8f, 4.9f, 5.f, 5.1f, 5.2f})
        for (const float degrees : {-100.f, -80.f, 80.f, 100.f})
            for (const float falling : {1.f, 2.f, 3.f, 4.f}) {
                CAPTURE(speed);
                CAPTURE(degrees);
                CAPTURE(falling);
                ride.rider.state(start);
                come_down(ride, {.speed = speed,
                                 .degrees = degrees,
                                 .falling = falling,
                                 .above = 2 * falling * feel::tick_seconds});
                land(ride, up);
                REQUIRE(ride.rider.state().slips);
                ride.go(2, up);
                CHECK(ride.rider.state().falls == 0);
            }
}

TEST_CASE("A slide to one side is the mirror of a slide to the other") {
    for (const float degrees : {50.f, 90.f, 120.f}) {
        CAPTURE(degrees);
        Ride one({ground()}), other({ground()});
        come_down(one, {.speed = 4, .degrees = degrees});
        come_down(other, {.speed = 4, .degrees = -degrees});
        int one_slid = 0, other_slid = 0;
        for (int tick = 0; tick < feel::ticks_per_second; ++tick) {
            one.go(feel::tick_seconds, left);
            other.go(feel::tick_seconds, right);
            one_slid += one.rider.state().slips;
            other_slid += other.rider.state().slips;
        }
        CHECK(one_slid > 0);
        CHECK(std::abs(one_slid - other_slid) <= 2);
        CHECK(one.at().x == Approx(other.at().x).epsilon(0.02));
        CHECK(one.at().y == Approx(-other.at().y).scale(1).epsilon(0.05));
    }
}

TEST_CASE("Starting again or falling ends a slide") {
    Ride ride({ground()});
    come_down(ride, {.speed = 5, .degrees = 90});
    slide_for(ride, 3);
    ride.go(feel::tick_seconds, {.restart = true});
    CHECK_FALSE(ride.rider.state().slips);
    Ride fresh({ground()});
    ride.go(1, up);
    fresh.go(1, up);
    CHECK(ride.at() == fresh.at());

    Ride at_a_wall({ground(), wall()});
    come_down(at_a_wall, {.speed = 5, .degrees = 90});
    auto state = at_a_wall.rider.state();
    state.board = kinetra::rolling_state_at(
        {{4.2f, 0, kinetra::RollingSettings{}.wheel_radius + 0.05f}, state.board.pose().rotation},
        {0, 0, feel::stand});
    state.board.velocity = {8, 0, -2};
    at_a_wall.rider.state(state);
    bool slid = false;
    for (int tick = 0; tick < 2 * feel::ticks_per_second && at_a_wall.rider.state().falls == 0; ++tick) {
        slid |= at_a_wall.rider.state().slips;
        at_a_wall.go(feel::tick_seconds);
    }
    CHECK(slid);
    REQUIRE(at_a_wall.rider.state().stance == Stance::fallen);
    CHECK_FALSE(at_a_wall.rider.state().slips);
}

TEST_CASE("Who lands on a rail with the board across it grinds and does not slide on the wheels") {
    Ride ride({ground(), rail(PartKind::square_rail)});
    int grinds = 0;
    for (const float degrees : {-45.f, 45.f}) {
        CAPTURE(degrees);
        come_down(ride, {.speed = 5, .degrees = degrees}, rail_top);
        for (int tick = 0; tick < feel::ticks_per_second / 4; ++tick) {
            const bool ground_before = ride.rider.grinding();
            ride.go(feel::tick_seconds);
            if (ground_before && ride.rider.grinding()) {
                ++grinds;
                REQUIRE_FALSE(ride.rider.state().slips);
            }
        }
    }
    CHECK(grinds > 10);
}

namespace {

struct TurnedLanding {
    float speed{}, side{};
    int straight_ticks{};
    RideControls after{};
    bool flips{};
};

struct Outcome {
    float across{};
    bool slid{};
    int tricks{};
    std::uint64_t falls{};
};

Outcome pop_turn_and_land(Ride &ride, const TurnedLanding &landing) {
    ride.roll(landing.speed);
    ride.go(0.3f, popping);
    Outcome outcome;
    const auto step = [&](const RideControls &controls) {
        outcome.tricks += ride.rider.step(ride.place.scene, controls).trick_landed;
        outcome.slid |= ride.rider.state().slips;
    };
    while (!ride.rider.airborne() || ride.rider.state().air_seconds < feel::left_the_ground)
        step({});
    if (landing.flips)
        step({.direction = {1, 0}, .trick = true});
    for (int tick = 0; tick < landing.straight_ticks && ride.rider.airborne(); ++tick)
        step({});
    while (ride.rider.airborne()) {
        outcome.across = flat_speed_across(ride.rider.state().board);
        step({.direction = {landing.side, 0}});
    }
    for (int tick = 0; tick < feel::ticks_per_second && ride.rider.state().falls == 0; ++tick)
        step(landing.after);
    outcome.falls = ride.rider.state().falls;
    return outcome;
}

constexpr float near_the_start_speed = 0.05f;

}

TEST_CASE("Who pops at 3 to 5 m/s and lands turned slides exactly above 2 m/s across, and stays on") {
    Ride ride({ground()});
    const auto start = ride.rider.state();
    const std::array afterwards{RideControls{}, up, left};
    int slides = 0, others = 0;
    std::size_t landings = 0;
    for (const float speed : {3.f, 5.f, -4.f})
        for (const float side : {-1.f, 1.f})
            for (const int straight_ticks : {0, 20, 35, 45, 53, 60}) {
                const auto &after = afterwards[landings++ % afterwards.size()];
                CAPTURE(speed);
                CAPTURE(side);
                CAPTURE(straight_ticks);
                CAPTURE(after.direction.x);
                CAPTURE(after.direction.y);
                ride.rider.state(start);
                const auto landed = pop_turn_and_land(
                    ride, {.speed = speed, .side = side, .straight_ticks = straight_ticks, .after = after});
                CAPTURE(landed.across);
                CHECK(landed.falls == 0);
                if (std::abs(landed.across - 2) < near_the_start_speed)
                    continue;
                CHECK(landed.slid == (landed.across > 2));
                ++(landed.slid ? slides : others);
            }
    CHECK(slides >= 15);
    CHECK(others >= 10);
}

TEST_CASE("Who pops at 4.75 to 5 m/s, lands a little turned and brakes falls only below 2 m/s across") {
    Ride ride({ground()});
    const auto start = ride.rider.state();
    int sliding = 0, gripping = 0;
    std::uint64_t falls_without_a_slide = 0;
    for (const float speed : {4.75f, 5.f, -5.f})
        for (int straight_ticks = 46; straight_ticks <= 60; straight_ticks += 2) {
            CAPTURE(speed);
            CAPTURE(straight_ticks);
            ride.rider.state(start);
            const auto landed = pop_turn_and_land(
                ride, {.speed = speed, .side = 1, .straight_ticks = straight_ticks, .after = down});
            CAPTURE(landed.across);
            if (landed.across > 2) {
                ++sliding;
                CHECK(landed.falls == 0);
            } else {
                ++gripping;
                falls_without_a_slide += landed.falls;
            }
        }
    MESSAGE(sliding, " landings above 2 m/s across, ", gripping, " below with ", falls_without_a_slide,
            " falls");
    CHECK(sliding >= 5);
    CHECK(falls_without_a_slide <= 3);
}

TEST_CASE("Who rolls crouched off a low deck and lands crosswise slides, also while the legs stretch") {
    constexpr float width = 16, edge = 4;
    std::uint64_t falls = 0;
    for (const float height : {0.25f, 0.3f, 0.5f, 0.7f}) {
        CAPTURE(height);
        Ride ride({ground(),
                   {.kind = PartKind::platform,
                    .sizes = {{Size::length, 2 * edge}, {Size::width, width}, {Size::height, height}}}});
        const auto start = ride.rider.state();
        int slides = 0, stretching = 0;
        for (const float speed : {4.f, 4.5f, 5.f})
            for (const int crouched_ticks : {12, 50})
                for (const int straight_ticks : {0, 4, 8, 12}) {
                    CAPTURE(speed);
                    CAPTURE(crouched_ticks);
                    CAPTURE(straight_ticks);
                    ride.rider.state(start);
                    ride.roll(speed);
                    const float crouched_from =
                        edge - speed * static_cast<float>(crouched_ticks) * feel::tick_seconds;
                    float across = 0, stretch = 0;
                    int flown = 0;
                    bool landed = false;
                    for (int tick = 0; !landed && tick < 2 * feel::ticks_per_second; ++tick) {
                        const auto before = ride.rider.state();
                        flown += ride.rider.airborne();
                        ride.go(feel::tick_seconds, {.direction = {flown > straight_ticks ? -1.f : 0.f, 0},
                                                     .pop = ride.at().x > crouched_from});
                        across = flat_speed_across(before.board);
                        stretch = before.board.weight_velocity.z;
                        landed = ride.at().x > edge && before.air_seconds > feel::landing_air_seconds &&
                                 !ride.rider.airborne();
                    }
                    if (!landed)
                        continue;
                    CAPTURE(across);
                    CAPTURE(stretch);
                    if (std::abs(across - 2) > near_the_start_speed)
                        CHECK(ride.rider.state().slips == (across > 2));
                    slides += ride.rider.state().slips;
                    stretching += ride.rider.state().slips && stretch > 0.5f;
                    ride.go(1, down);
                    if (across > 2)
                        falls += ride.rider.state().falls;
                }
        CHECK(slides >= 7);
        CHECK(stretching >= 4);
    }
    CHECK(falls <= 1);
}

TEST_CASE("A flip that lands crosswise counts, and its rider slides and stays on the board") {
    Ride ride({ground()});
    const auto start = ride.rider.state();
    int slides = 0;
    for (const float speed : {4.f, -5.f})
        for (const int straight_ticks : {30, 35, 40, 45}) {
            CAPTURE(speed);
            CAPTURE(straight_ticks);
            ride.rider.state(start);
            const auto landed = pop_turn_and_land(
                ride, {.speed = speed, .side = -1, .straight_ticks = straight_ticks, .flips = true});
            CAPTURE(landed.across);
            CHECK(landed.falls == 0);
            CHECK(landed.tricks == 1);
            slides += landed.slid;
        }
    CHECK(slides >= 6);
}

TEST_CASE("A crosswise landing slides on a raised deck and on a bank as on the ground") {
    const Part deck{.kind = PartKind::platform,
                    .sizes = {{Size::length, 8}, {Size::width, 8}, {Size::height, 1}}};
    const Part slope{.kind = PartKind::bank,
                     .sizes = {{Size::length, 6}, {Size::width, 8}, {Size::height, 1.4f}, {Size::deck, 2}}};
    constexpr float gap = 0.05f, falling = 1.5f;
    for (const auto &part : {deck, slope}) {
        CAPTURE(static_cast<int>(part.kind));
        Ride ride({ground(), part});
        const auto start = ride.rider.state();
        const auto under = ride.place.scene.cast({{0, 0, 10}, {0, 0, -1}}, 20);
        REQUIRE(under);
        const auto normal = under->surface.normal;
        REQUIRE(under->point().z > 0.3f);
        CHECK((normal.z < 0.99f) == (part.kind == PartKind::bank));
        for (const float speed : {1.5f, 3.f, 4.f, -4.f}) {
            CAPTURE(speed);
            ride.rider.state(start);
            fly_at(ride, under->point(), {1, 0}, 0);
            auto state = ride.rider.state();
            auto pose = state.board.pose();
            pose.position = under->point() + normal * (kinetra::RollingSettings{}.wheel_radius + gap);
            pose.rotation = normalized(kinetra::rotation_between({0, 0, 1}, normal) * pose.rotation);
            state.board = kinetra::rolling_state_at(pose, {0, 0, feel::stand});
            state.board.velocity = kinetra::Vec3{0, speed, 0} - normal * falling;
            ride.rider.state(state);
            while (ride.rider.airborne())
                ride.go(feel::tick_seconds);
            CHECK(ride.rider.state().slips == (std::abs(speed) > 2));
            ride.go(1);
            CHECK(ride.rider.state().falls == 0);
        }
    }
}

TEST_CASE("A slide that goes over the edge of a deck ends in the air") {
    constexpr float height = 1.5f, half_length = 2;
    for (const float degrees : {-90.f, 90.f}) {
        CAPTURE(degrees);
        Ride ride({ground(),
                   {.kind = PartKind::platform,
                    .sizes = {{Size::length, 2 * half_length}, {Size::width, 8}, {Size::height, height}}}});
        come_down(ride, {.speed = 5, .degrees = degrees}, height);
        auto state = ride.rider.state();
        auto pose = state.board.pose();
        pose.position.x = half_length - 0.7f;
        const auto velocity = state.board.velocity;
        state.board = kinetra::rolling_state_at(pose, {0, 0, feel::stand});
        state.board.velocity = velocity;
        ride.rider.state(state);
        slide_for(ride, 0);
        bool slid_over_the_edge = false;
        int clear_of_the_ground = 0;
        for (int tick = 0; tick < feel::ticks_per_second; ++tick) {
            const auto &rider = ride.rider;
            slid_over_the_edge |= rider.state().slips && rider.airborne() && ride.at().x > half_length;
            if (rider.state().air_seconds > feel::landing_air_seconds + feel::tick_seconds &&
                rider.height() > height / 3) {
                ++clear_of_the_ground;
                REQUIRE_FALSE(rider.state().slips);
            }
            ride.go(feel::tick_seconds);
        }
        CHECK(slid_over_the_edge);
        CHECK(clear_of_the_ground > 0);
    }
}

TEST_CASE("A rider drops in from the deck of a quarter and comes out at the other side of the hollow") {
    const Part near{
        .kind = PartKind::quarter,
        .place = {-6, 0},
        .sizes = {{Size::width, 6}, {Size::height, 1.5f}, {Size::radius, 1.8f}, {Size::deck, 1.4f}}};
    auto far = near;
    far.place = {6, 0};
    far.turn = 4;
    const Park park{ground(), near, far};
    REQUIRE(park_problems(park).empty());
    Ride ride(park, {.place = {-7.2f, 0}});
    CHECK(ride.rider.height() == Approx(1.5f).epsilon(0.02));
    ride.push_once(0.9f);
    CHECK(ride.at().x > -4);
    CHECK(ride.rider.height() < 0.1f);
    CHECK(ride.rider.speed() * km_per_hour > 14);
    ride.go(3.5f);
    CHECK(ride.highest > 0.9f);
    CHECK(ride.at().x < 7);
    ride.go(3);
    CHECK(ride.rider.state().falls == 0);
}

TEST_CASE("A pop at speed lands on a ledge and rolls along it") {
    const Park park{ground(), ledge(0.4f)};
    Ride ride(park, {.place = {-6, 0}});
    ride.roll(4);
    ride.go(0.25f);
    ride.go(0.15f, popping);
    ride.go(1.1f);
    CHECK(ride.at().x > -2.5f);
    CHECK(ride.at().x < 2.5f);
    CHECK(ride.rider.height() == Approx(0.4f).epsilon(0.03));
    CHECK(ride.rider.state().board.wheels_touching() == kinetra::RollingState::wheel_count);
    CHECK(ride.rider.state().falls == 0);
}

TEST_CASE("Pumping carries a rider from the bowl's floor to its coping, and without it the ride dies down" *
          doctest::test_suite("long")) {
    const auto park = reference_park();
    int reached = 0;
    for (int turn = 0; turn < turns; ++turn) {
        CAPTURE(turn);
        const Spot start{in_the_bowl().place, turn};
        Ride pumped(park, start), passive(park, start);
        const float floor = pumped.rider.height();
        pumped.push_once();
        passive.push_once();
        pumped.go(26, up);
        passive.go(6);
        const float first_wall = passive.highest;
        passive.go(14);
        CHECK(passive.highest < first_wall);
        passive.go(6);
        reached += pumped.highest - floor > bowl_coping;
        CHECK(pumped.highest - floor > bowl_coping - 0.2f);
        CHECK(pumped.highest - floor < bowl_coping + 0.6f);
        CHECK(passive.highest - floor < 0.2f);
        CHECK(pumped.rider.state().falls == 0);
        CHECK(passive.rider.state().falls == 0);
    }
    CHECK(reached >= 6);
}

TEST_CASE("Between two quarters a rider pumps over the coping both ways, and loses it when up is let go") {
    const auto park = half_pipe();
    REQUIRE(park_problems(park).empty());
    for (const float speed : {3.f, -3.f, 4.f, -4.f}) {
        CAPTURE(speed);
        Ride pumped(park), passive(park);
        pumped.roll(speed);
        passive.roll(speed);
        passive.go(20);
        CHECK(passive.highest < bowl_coping);
        pumped.go(20, up);
        CHECK(pumped.highest > bowl_coping);
        pumped.go(20);
        pumped.go(6);
        CHECK(pumped.highest < bowl_coping / 2);
        CHECK(pumped.rider.state().falls == 0);
    }
}

TEST_CASE("A rider who rolls backwards into the bowl pumps to its coping too" * doctest::test_suite("long")) {
    const auto park = reference_park();
    int reached = 0;
    for (int turn = 0; turn < turns; ++turn) {
        CAPTURE(turn);
        Ride ride(park, {in_the_bowl().place, turn});
        const float floor = ride.rider.height();
        ride.roll(-4);
        ride.go(26, up);
        reached += ride.highest - floor > bowl_coping;
        CHECK(ride.rider.state().falls == 0);
    }
    CHECK(reached >= 6);
}

TEST_CASE("Pumping stretches the legs in the curve forwards and backwards, and no further than they reach") {
    Ride ride(half_pipe());
    ride.roll(4);
    float forwards = 0, backwards = 0;
    for (long i = std::lround(20 / feel::tick_seconds); i > 0; --i) {
        ride.rider.step(ride.place.scene, up);
        const auto &board = ride.rider.state().board;
        auto &highest = board.forward_speed() > 0 ? forwards : backwards;
        if (std::abs(board.forward_speed()) > 1)
            highest = std::max(highest, board.weight.z);
    }
    for (const float highest : {forwards, backwards}) {
        CHECK(highest > feel::stand + 0.1f);
        CHECK(highest <= feel::stretch);
    }
}

TEST_CASE("Holding up between two low quarters, a rider stays on the board" * doctest::test_suite("long")) {
    for (const float height : {0.4f, 0.5f, 0.6f})
        for (const float radius : {1.f, 1.4f}) {
            CAPTURE(height);
            CAPTURE(radius);
            CHECK(rides_with_a_fall({.kind = PartKind::quarter,
                                     .sizes = {{Size::radius, radius},
                                               {Size::height, height},
                                               {Size::width, 8},
                                               {Size::deck, 2}}},
                                    {4, 5, 6, 7}, {2.5f, 3.5f, 4.5f}, 8) == 0);
        }
}

TEST_CASE("A rider who lands with the rear wheels on a deck's back edge stays on the board") {
    CHECK(falls_at_a_back_edge({}) == 0);
}

TEST_CASE("Holding up, a rider who lands with the rear wheels on a deck's back edge stays on the board too") {
    CHECK(falls_at_a_back_edge(up) == 0);
}

TEST_CASE("A rider who lands backwards on a deck's back edge stays on the board") {
    CHECK(falls_at_a_back_edge({}, -1) == 0);
}

TEST_CASE("A rider who lands at a slant on a deck's back edge stays on the board") {
    CHECK(falls_at_a_back_edge({}, 1, 0.3f) == 0);
}

TEST_CASE("Braking, a rider who lands on a deck's back edge stays on the board") {
    CHECK(falls_at_a_back_edge(down) == 0);
}

TEST_CASE("A rider who rolls slowly off a deck of 0.6 to 0.8 m stays on the board") {
    constexpr float length = 4, before = 1;
    for (const float height : {0.6f, 0.7f, 0.8f})
        for (const float speed : {0.6f, 1.f, 1.4f, 1.8f}) {
            CAPTURE(height);
            CAPTURE(speed);
            Ride ride({ground(),
                       {.kind = PartKind::platform,
                        .sizes = {{Size::length, length}, {Size::width, 8}, {Size::height, height}}}},
                      {.place = {length / 2 - before, 0}});
            ride.roll(speed);
            ride.go(before / speed + 2);
            CHECK(ride.at().x > length / 2);
            CHECK(ride.rider.state().falls == 0);
        }
}

TEST_CASE("A rider whose nose falls high in the air keeps the legs as they are") {
    for (const float way : {1.f, -1.f}) {
        CAPTURE(way);
        Ride ride({ground()});
        fly_at(ride, {0, 0, 4}, {way, 0}, 3 * way);
        auto state = ride.rider.state();
        state.board.angular_velocity = {0, 5, 0};
        ride.rider.state(state);
        ride.go(0.1f);
        REQUIRE(ride.rider.airborne());
        CHECK(ride.rider.state().board.weight.z == Approx(feel::stand).epsilon(0.05));
    }
}

TEST_CASE("Holding up between two quarters of the reference park, a rider stays on the board" *
          doctest::test_suite("long")) {
    int quarters = 0;
    for (const auto &part : reference_park()) {
        if (part.kind != PartKind::quarter)
            continue;
        ++quarters;
        CAPTURE(part.sizes[Size::height]);
        CHECK(rides_with_a_fall({.kind = part.kind, .sizes = part.sizes}, {5.5f}, {2, 3.5f, 3.75f, 4.25f, 6},
                                10) == 0);
    }
    CHECK(quarters == 5);
}

TEST_CASE("Holding up, a rider who crosses the bowl through its corners stays on the board" *
          doctest::test_suite("long")) {
    const auto park = reference_park();
    for (const auto &start : {Spot{{-5, 1.8f}, 3}, Spot{{-4.95f, 1.4f}, 1}, Spot{{-4.75f, 1.4f}, 5}}) {
        CAPTURE(start.turn);
        Ride ride(park, start);
        ride.go(40, up);
        CHECK(ride.rider.state().falls == 0);
    }
}

TEST_CASE("A rider climbs a bank as steep as the steepest of the park at every speed, helped by default") {
    const Park park{ground(), bank(1.35f, 2.34f)};
    REQUIRE(park_problems(park).empty());
    const auto falls = [&](float speed, float help) {
        Ride ride(park, {.place = {-6, 0}}, help);
        ride.roll(speed);
        ride.go(3);
        return ride.rider.state().falls;
    };
    for (const float speed : {3.f, 4.f, 5.f, 6.f}) {
        CAPTURE(speed);
        CHECK(falls(speed, feel::help) == 0);
    }
    CHECK(falls(5, 0) > 0);
}

TEST_CASE("After a fall the rider gets up at the last safe place, and restart goes to the start") {
    Ride ride({ground(), wall()}, {.place = {-12, 0}});
    ride.go(1);
    ride.roll(8);
    while (ride.rider.state().falls == 0 && ride.rider.state().ticks < 1200)
        ride.go(feel::tick_seconds);
    REQUIRE(ride.rider.state().falls == 1);
    CHECK(ride.rider.state().stance == Stance::fallen);
    const float fallen_at = ride.at().x;
    CHECK(fallen_at > 3);
    ride.go(feel::lie_seconds + 0.1f);
    CHECK(ride.rider.state().stance == Stance::riding);
    CHECK(ride.at().x > -11);
    CHECK(ride.at().x < fallen_at - 0.5f);
    CHECK(ride.rider.state().board.wheels_touching() == kinetra::RollingState::wheel_count);
    ride.go(feel::tick_seconds, {.restart = true});
    CHECK(ride.at().x == Approx(-12));
    CHECK(ride.rider.speed() == 0);
    CHECK(ride.rider.state().falls == 1);
}

TEST_CASE("The grass around the park carries a rider, without a bump where it begins") {
    const auto park = reference_park();
    const auto edge = park_extent(park);
    const kinetra::Vec2 size = edge.max - edge.min;
    const std::array starts{Spot{.place = {edge.max.x - 1, edge.min.y + 0.35f * size.y}, .turn = 0},
                            Spot{.place = {edge.min.x + 0.2f * size.x, edge.max.y - 1}, .turn = 2},
                            Spot{.place = {edge.min.x + 1, edge.min.y + 0.5f * size.y}, .turn = 4},
                            Spot{.place = {edge.min.x + 0.5f * size.x, edge.min.y + 1}, .turn = 6}};
    for (const auto &start : starts) {
        CAPTURE(start.turn);
        const kinetra::Vec2 out = heading(start.turn), near = start.place;
        Ride ride(park, start);
        ride.go(0.5f);
        ride.roll(6);
        float lowest = 1;
        for (int tick = 0; tick < 240; ++tick) {
            ride.go(feel::tick_seconds, {.direction = {0, 1}});
            const auto at = ride.rider.state().board.pose().position;
            const auto grass = ride.place.scene.cast({at + kinetra::Vec3{0, 0, 1}, {0, 0, -1}}, 3);
            REQUIRE(grass);
            lowest = std::min(lowest, at.z - grass->point().z);
        }
        CHECK(kinetra::dot(ride.at() - near, out) > 5);
        CHECK(ride.rider.state().falls == 0);
        CHECK(lowest > 0);
    }
}

TEST_CASE("A rider who leaves the land gets up again in the park") {
    Ride ride({ground(10, 10)}, {.place = {0, 0}});
    ride.go(1);
    auto state = ride.rider.state();
    state.board.position.x += 2 * land_reaches;
    ride.rider.state(state);
    ride.go(5);
    CHECK(ride.rider.state().falls > 0);
    CHECK(ride.rider.state().stance == Stance::riding);
    CHECK(ride.at().x < 5);
    CHECK(ride.rider.height() == Approx(0).scale(1).epsilon(0.02));
}

TEST_CASE("The reference park starts its rider standing on level ground") {
    Ride ride(reference_park(), reference_start());
    const auto start = ride.at();
    ride.go(3);
    CHECK(kinetra::length(ride.at() - start) < 0.05f);
    CHECK(ride.rider.state().falls == 0);
    CHECK(ride.rider.state().board.wheels_touching() == kinetra::RollingState::wheel_count);
    ride.push_once(1);
    CHECK(ride.rider.state().falls == 0);
}

TEST_CASE("Riders in one scene do not change each other's ride") {
    const auto place = park_scene(reference_park());
    Rider one(place.scene, reference_start()), alone(place.scene, reference_start()),
        other(place.scene, in_the_bowl());
    for (int i = 0; i < 240; ++i) {
        one.step(place.scene, up);
        other.step(place.scene, left);
    }
    for (int i = 0; i < 240; ++i)
        alone.step(place.scene, up);
    CHECK(one.state() == alone.state());
}

TEST_CASE("A stored ride goes on exactly as the one it was taken from") {
    const auto park = reference_park();
    Ride ride(park, reference_start());
    for (const auto &controls : {up, left, popping, RideControls{}, right, down, up}) {
        ride.go(0.7f, controls);
        std::stringstream text;
        ride.rider.state().store(text);
        const auto restored = RiderState::restored(text);
        REQUIRE(restored == ride.rider.state());
        CHECK(restored.fingerprint() == ride.rider.state().fingerprint());
        Ride other(park, reference_start());
        other.rider.state(restored);
        auto same = ride.rider;
        for (int i = 0; i < 60; ++i) {
            other.rider.step(other.place.scene, controls);
            same.step(ride.place.scene, controls);
        }
        CHECK(other.rider.state() == same.state());
    }
}

TEST_CASE(
    "Rides from anywhere keep wheels and weight out of the concrete, and every fall ends in getting up" *
    doctest::test_suite("long")) {
    const auto park = reference_park();
    const auto place = park_scene(park);
    std::vector<std::pair<kinetra::Solid, kinetra::Aabb3>> concrete;
    for (const auto &part : park)
        for (const auto &[solid, surface] : solids(part))
            concrete.emplace_back(solid, kinetra::bounds(solid));
    const auto depth = [&](const Rider &rider) {
        const kinetra::RollingBody body{{}, rider.state().board};
        float deepest = 0;
        const auto look = [&](kinetra::Vec3 at, float radius) {
            for (const auto &[solid, box] : concrete)
                if (at.x > box.min.x - radius && at.x < box.max.x + radius && at.y > box.min.y - radius &&
                    at.y < box.max.y + radius && at.z > box.min.z - radius && at.z < box.max.z + radius)
                    deepest = std::max(deepest, radius - kinetra::nearest_surface(solid, at).distance);
        };
        for (std::size_t i = 0; i < kinetra::RollingState::wheel_count; ++i)
            look(body.wheel(i), body.settings().wheel_radius);
        look(rider.state().board.position, body.settings().weight_radius);
        return deepest;
    };
    constexpr float allowed = 0.2f * kinetra::RollingSettings{}.wheel_radius;
    const auto inside_the_park = park_extent(park);
    const auto longest_lie = static_cast<int>((feel::lost_seconds + 0.1f) / feel::tick_seconds);
    std::mt19937 random{262};
    const auto between = [&](float low, float high) { return kinetra::uniform_between(random, low, high); };
    std::uint64_t falls = 0;
    int rides = 0;
    while (rides < 12) {
        const float x = between(inside_the_park.min.x + 0.5f, inside_the_park.max.x - 0.5f);
        const float y = between(inside_the_park.min.y + 0.5f, inside_the_park.max.y - 0.5f);
        Rider rider(place.scene, {.place = {x, y}, .turn = rides % turns}, rides % 2 == 0 ? feel::help : 0);
        if (depth(rider) > allowed)
            continue;
        ++rides;
        CAPTURE(x);
        CAPTURE(y);
        CAPTURE(rides);
        RideControls controls;
        float deepest = 0;
        int lying = 0, longest = 0;
        for (int i = 0; i < 1200; ++i) {
            if (i % 40 == 0) {
                const float aside = between(-1, 1), along = between(-0.3f, 1);
                controls = {.direction = {aside, along}, .pop = between(0, 1) < 0.4f};
            }
            rider.step(place.scene, controls);
            const bool lies = rider.state().stance == Stance::fallen;
            lying = lies ? lying + 1 : 0;
            longest = std::max(longest, lying);
            deepest = std::max(deepest, depth(rider));
        }
        CHECK(deepest <= allowed);
        CHECK(longest <= longest_lie);
        falls += rider.state().falls;
    }
    CHECK(falls > 5);
}

TEST_CASE("A ride stored while crouched, in the air, popping or fallen goes on exactly the same") {
    const auto place = park_scene({ground(), wall()});
    const Spot start{.place = {-4, 0}};
    Rider rider(place.scene, start);
    std::set<std::pair<Stance, bool>> stored;
    for (int i = 0; i < 1200; ++i) {
        if (i == 600) {
            auto state = Rider(place.scene, start).state();
            state.board.velocity = state.board.forward() * 8;
            rider.state(state);
        }
        const RideControls controls{.direction = {0, 1}, .pop = i % 90 < 45};
        rider.step(place.scene, controls);
        if (!stored.emplace(rider.state().stance, rider.airborne()).second)
            continue;
        CAPTURE(i);
        std::stringstream text;
        rider.state().store(text);
        Rider other(place.scene, start);
        other.state(RiderState::restored(text));
        auto same = rider;
        for (int j = 0; j < 400; ++j) {
            const RideControls next{.direction = {j % 80 < 40 ? 1.f : -1.f, 1}, .pop = j % 70 < 30};
            other.step(place.scene, next);
            same.step(place.scene, next);
        }
        CHECK(other.state() == same.state());
        CHECK(other.state().fingerprint() == same.state().fingerprint());
    }
    for (const auto stance : {Stance::riding, Stance::crouching, Stance::popping, Stance::fallen})
        CHECK(stored.contains({stance, false}));
    CHECK(stored.contains({Stance::riding, true}));
}

TEST_CASE("A rider restored while fallen gets no help to stay up") {
    const auto place = park_scene({ground()});
    Rider helped(place.scene, {}), strict(place.scene, {}, 0);
    auto state = helped.state();
    state.stance = Stance::fallen;
    state.board.angular_velocity.x = 0.5f;
    helped.state(state);
    strict.state(state);
    for (int i = 0; i < 100; ++i) {
        helped.step(place.scene, {});
        strict.step(place.scene, {});
    }
    CHECK(helped.state() == strict.state());
}

TEST_CASE("A stored ride that is cut off or has an unknown stance is refused") {
    Ride ride({ground()});
    std::stringstream text;
    ride.rider.state().store(text);
    const auto whole = text.str();
    std::istringstream cut(whole.substr(0, whole.size() / 2));
    CHECK_THROWS_AS(RiderState::restored(cut), std::runtime_error);
    auto unknown = ride.rider.state();
    unknown.stance = Stance::count;
    std::stringstream wrong;
    unknown.store(wrong);
    CHECK_THROWS_AS(RiderState::restored(wrong), std::runtime_error);
}

TEST_CASE("Every part of a rider's state is in its fingerprint") {
    const RiderState state = Ride({ground()}).rider.state();
    const auto changed = [&](auto change) {
        auto other = state;
        change(other);
        return other.fingerprint() != state.fingerprint();
    };
    CHECK(changed([](RiderState &s) { s.board.position.x += 1; }));
    CHECK(changed([](RiderState &s) { s.stance = Stance::popping; }));
    CHECK(changed([](RiderState &s) { s.travel = -1; }));
    CHECK(changed([](RiderState &s) { s.stance_seconds += 1; }));
    CHECK(changed([](RiderState &s) { s.push_left += 1; }));
    CHECK(changed([](RiderState &s) { s.stopped_seconds += 1; }));
    CHECK(changed([](RiderState &s) { s.backing = 1; }));
    CHECK(changed([](RiderState &s) { s.still_seconds += 1; }));
    CHECK(changed([](RiderState &s) { s.air_seconds += 1; }));
    CHECK(changed([](RiderState &s) { s.safe_age += 1; }));
    CHECK(changed([](RiderState &s) { s.slips = !s.slips; }));
    CHECK(changed([](RiderState &s) { s.tricks.now.kind = Trick::grab; }));
    CHECK(changed([](RiderState &s) { s.tricks.now.backwards = true; }));
    CHECK(changed([](RiderState &s) { s.tricks.seconds = 1; }));
    CHECK(changed([](RiderState &s) { s.tricks.same_press = true; }));
    CHECK(changed([](RiderState &s) { s.tricks.grind_seconds = 1; }));
    CHECK(changed([](RiderState &s) { s.tricks.grind_backwards = true; }));
    CHECK(changed([](RiderState &s) { s.tricks.last.kind = Trick::grind; }));
    CHECK(changed([](RiderState &s) { s.tricks.last.backwards = true; }));
    CHECK(changed([](RiderState &s) { s.tricks.landed = 1; }));
    CHECK(changed([](RiderState &s) { s.safe.position.y += 1; }));
    CHECK(changed([](RiderState &s) { s.next_safe.rotation.z += 1; }));
    CHECK(changed([](RiderState &s) { s.proven = !s.proven; }));
    CHECK(changed([](RiderState &s) { ++s.ticks; }));
    CHECK(changed([](RiderState &s) { ++s.falls; }));
    CHECK(changed([](RiderState &s) { ++s.pops; }));
}

TEST_CASE("Keys and controller give the same direction, POP and TRICK") {
    const auto read = [](std::initializer_list<Key> keys) {
        kinetra::SyntheticInput input;
        for (const auto key : keys)
            input.press(key);
        return ride_controls(kinetra::read_actions(input.next_frame(), bindings()));
    };
    for (const auto key : {Key::w, Key::up, Key::pad_up})
        CHECK(read({key}).direction == kinetra::Vec2{0, 1});
    for (const auto key : {Key::s, Key::down, Key::pad_down})
        CHECK(read({key}).direction == kinetra::Vec2{0, -1});
    for (const auto key : {Key::a, Key::left, Key::pad_left})
        CHECK(read({key}).direction == kinetra::Vec2{-1, 0});
    for (const auto key : {Key::d, Key::right, Key::pad_right})
        CHECK(read({key}).direction == kinetra::Vec2{1, 0});
    for (const auto key : {Key::space, Key::pad_a})
        CHECK(read({key}).pop);
    for (const auto key : {Key::f, Key::pad_b})
        CHECK(read({key}).trick);
    CHECK(read({Key::r}).restart);
    CHECK(read({}) == RideControls{});
}

TEST_CASE("A stored ride with a number that is not finite is refused") {
    const auto state = Ride({ground()}).rider.state();
    const auto refused = [&](auto change) {
        auto broken = state;
        change(broken);
        std::stringstream text;
        broken.store(text);
        CHECK_THROWS_AS(RiderState::restored(text), std::runtime_error);
    };
    const float nothing = std::numeric_limits<float>::quiet_NaN();
    refused([&](RiderState &s) { s.travel = nothing; });
    refused([&](RiderState &s) { s.travel = 1000; });
    refused([&](RiderState &s) { s.backing = -20; });
    refused([&](RiderState &s) { s.stance_seconds = nothing; });
    refused([&](RiderState &s) { s.safe.position.x = nothing; });
    refused([&](RiderState &s) { s.safe.rotation = {0, 0, 0, 0}; });
    refused([&](RiderState &s) { s.next_safe.position.z = nothing; });
    refused([&](RiderState &s) { s.next_safe.rotation = {0, 0, 0, 0}; });
}

TEST_CASE("A rider who gets up after riding a turn stands on the wheels, not in the ground") {
    Ride ride({ground()});
    ride.go(3, {.direction = {0.5f, 1}});
    REQUIRE(ride.rider.state().proven);
    auto state = ride.rider.state();
    state.board.position.x += 2 * land_reaches;
    ride.rider.state(state);
    float lowest = 1;
    const auto falls = state.falls;
    while (ride.rider.state().falls == falls || ride.rider.state().stance == Stance::fallen)
        ride.go(feel::tick_seconds);
    const kinetra::RollingBody body{{}, ride.rider.state().board};
    for (std::size_t i = 0; i < kinetra::RollingState::wheel_count; ++i)
        lowest = std::min(lowest, body.wheel(i).z);
    CHECK(lowest > 0.8f * body.settings().wheel_radius);
}

TEST_CASE("A rider who pops too late against a ledge does not hang on it for good") {
    struct Start {
        float place, speed;
    };
    for (const auto &[place, speed] : {Start{-1.925f, 2.5f}, Start{-2.45f, 4}}) {
        CAPTURE(speed);
        Ride ride({ground(), ledge(0.6f)}, {.place = {0, place}, .turn = 2});
        ride.roll(speed);
        ride.go(0.35f, popping);
        auto before = ride.rider.state();
        while (ride.rider.state().falls == 0 && ride.rider.state().ticks < 600) {
            before = ride.rider.state();
            ride.go(feel::tick_seconds);
        }
        CHECK(ride.rider.state().pops == 1);
        CHECK(ride.rider.state().falls == 1);
        CHECK(before.still_seconds > feel::hung_up_seconds - 0.1f);
        CHECK(before.still_seconds < feel::hung_up_seconds + 3 * feel::tick_seconds);
        CHECK(before.board.weight_contact);
        CHECK(before.board.wheels_touching() < kinetra::RollingState::wheel_count);
    }
}

namespace {

struct LipRides {
    int on_the_board{}, held{};
};

LipRides rides_onto_a_lip(const Part &ramp, const RideControls &controls, float slowest, float fastest,
                          float way, unsigned seed) {
    const float reach = (ramp.sizes[Size::deck] + ramp_run(ramp)) / 2 + 2;
    Part west = ramp, east = ramp;
    west.place = {-reach, 0};
    east.place = {reach, 0};
    east.turn = 4;
    Ride ride({ground(), west, east});
    const auto start = ride.rider.state();
    std::mt19937 random{seed};
    LipRides seen;
    for (int i = 0; i < 24; ++i) {
        CAPTURE(i);
        const float speed = kinetra::uniform_between(random, slowest, fastest);
        const float aside = kinetra::uniform_between(random, -0.35f, 0.35f);
        auto state = start;
        state.board.rotation = kinetra::rotation_about({0, 0, 1}, aside);
        ride.rider.state(state);
        ride.roll(way * speed);
        float seconds = 0, longest = 0;
        bool touched = false;
        for (int tick = 0; tick < 4 * feel::ticks_per_second && ride.rider.state().falls == 0; ++tick) {
            ride.go(feel::tick_seconds, controls);
            touched = touched || ride.rider.state().board.board_contact.has_value();
            const bool stuck =
                hangs_on_a_lip(ride.rider.state().board) && ride.rider.speed() < feel::hung_up_speed;
            seconds = stuck ? seconds + feel::tick_seconds : 0;
            longest = std::max(longest, seconds);
        }
        seen.on_the_board += touched;
        CHECK(longest < feel::hung_up_seconds + 3 * feel::tick_seconds);
        if (longest < feel::hung_up_seconds)
            continue;
        ++seen.held;
        CHECK(ride.rider.state().stance == Stance::fallen);
        ride.go(feel::lie_seconds + 2 * feel::tick_seconds);
        CHECK(ride.rider.state().stance == Stance::riding);
        CHECK_FALSE(hangs_on_a_lip(ride.rider.state().board));
    }
    return seen;
}

Part thin_quarter(float height, float deck) {
    return {.kind = PartKind::quarter,
            .sizes = {{Size::radius, 2}, {Size::height, height}, {Size::width, 20}, {Size::deck, deck}}};
}

Part steep_bank() {
    return {.kind = PartKind::bank, .sizes = {{Size::length, 1.2f}, {Size::height, 1}, {Size::width, 20}}};
}

}

TEST_CASE(
    "A rider on a thin lip lies on it with the board, and one who hangs on a steep bank falls and gets up") {
    struct Lip {
        Part ramp;
        RideControls controls;
        float slowest, fastest;
        int least_on_the_board, most_held, least_held;
    };
    for (const auto &[ramp, controls, slowest, fastest, least_on_the_board, most_held, least_held] :
         {Lip{thin_quarter(1.2f, 0), up, 6, 7, 8, 0, 0}, Lip{thin_quarter(1.6f, 0.2f), {}, 6, 8, 8, 0, 0},
          Lip{steep_bank(), {}, 5, 6, 8, 24, 6}}) {
        CAPTURE(name(ramp.kind));
        CAPTURE(ramp.sizes[Size::deck]);
        const LipRides seen = rides_onto_a_lip(ramp, controls, slowest, fastest, 1, 787);
        CHECK(seen.on_the_board >= least_on_the_board);
        CHECK(seen.held <= most_held);
        CHECK(seen.held >= least_held);
    }
}

TEST_CASE("A rider who comes down backwards lies on a quarter's thin lip and hangs on a steep bank until the "
          "fall") {
    const LipRides quarter = rides_onto_a_lip(thin_quarter(1.2f, 0), up, 6, 7, -1, 1475);
    CHECK(quarter.on_the_board >= 8);
    CHECK(quarter.held == 0);
    const LipRides bank = rides_onto_a_lip(steep_bank(), {}, 5, 6, -1, 1475);
    CHECK(bank.held >= 6);
}

TEST_CASE("A rider who stands on all wheels in a steep ditch holds no edge and does not fall") {
    for (const float height : {1.f, 1.5f, 2.f}) {
        for (const int turn : {0, 2}) {
            CAPTURE(height);
            CAPTURE(turn);
            const Part west{.kind = PartKind::bank,
                            .place = {-0.5f, 0},
                            .sizes = {{Size::length, 1}, {Size::height, height}, {Size::width, 20}}};
            Part east = west;
            east.place = {0.5f, 0};
            east.turn = 4;
            Ride ride({ground(), west, east}, {.turn = turn});
            ride.go(3 * feel::hung_up_seconds);
            const auto &state = ride.rider.state();
            CHECK(state.falls == 0);
            CHECK(state.board.wheels_touching() == kinetra::RollingState::wheel_count);
            CHECK(state.board.up().z > feel::safe_flatness);
        }
    }
}

TEST_CASE("A stick held almost sideways steers and neither pushes, pumps, brakes nor rolls back") {
    for (const float tilt : {-0.3f, -0.01f, 0.01f, 0.3f}) {
        CAPTURE(tilt);
        Ride standing({ground()}), rolling({ground()}), sideways({ground()});
        standing.go(3, {.direction = {0.95f, tilt}});
        CHECK(standing.rider.speed() < 0.1f);
        rolling.roll(3);
        rolling.go(2, {.direction = {0.95f, tilt}});
        sideways.roll(3);
        sideways.go(2, {.direction = {0.95f, 0}});
        CHECK(rolling.rider.state() == sideways.rider.state());
    }
}

TEST_CASE("Held down, a rider who already rolls back faster than the slow roll brakes to it") {
    Ride ride({ground()});
    ride.go(1, down);
    REQUIRE(ride.rider.state().backing == -1);
    ride.roll(-5);
    ride.go(2, down);
    CHECK(ride.rider.speed() == Approx(feel::back_off_top_speed).epsilon(0.1));
    CHECK(ride.rider.state().falls == 0);
}

TEST_CASE("A rider who stands on the wheels and leans over a ledge is not thrown off") {
    for (const auto &[height, pop] : {std::pair{0.5f, false}, std::pair{0.36f, true}}) {
        CAPTURE(height);
        Ride ride({ground(), ledge(height)}, {.place = {-1, -0.86f}});
        int leaning = 0;
        for (int i = 0; i < 5 * feel::ticks_per_second; ++i) {
            ride.go(feel::tick_seconds, {.direction = {i < 360 ? -0.6f : 0, 0}, .pop = pop});
            const auto &board = ride.rider.state().board;
            const bool on_top = board.weight_contact && board.weight_contact->normal.z > 0.5f;
            leaning += on_top && board.wheels_touching() == kinetra::RollingState::wheel_count ? 1 : 0;
        }
        CHECK(static_cast<float>(leaning) > feel::hung_up_seconds * feel::ticks_per_second);
        CHECK(ride.rider.state().falls == 0);
    }
}

TEST_CASE("A rider who backs into a wall and holds down leans on it and is not thrown off") {
    Ride ride({ground(), wall()}, {.place = {3.63f, 0}, .turn = 4});
    int leaning = 0;
    for (int i = 0; i < 5 * feel::ticks_per_second; ++i) {
        ride.go(feel::tick_seconds, down);
        const auto &board = ride.rider.state().board;
        const bool lifted = board.wheels_touching() < kinetra::RollingState::wheel_count;
        leaning += lifted && board.weight_contact && ride.rider.speed() < feel::hung_up_speed ? 1 : 0;
    }
    CHECK(static_cast<float>(leaning) > feel::hung_up_seconds * feel::ticks_per_second);
    CHECK(ride.at().x > 4.7f);
    CHECK(ride.rider.state().falls == 0);
}

TEST_CASE("A rider who rolls slowly into a wall comes back slower and does not fall") {
    for (const float speed : {1.f, 1.5f, 1.75f, 2.5f, 3.f}) {
        CAPTURE(speed);
        Ride ride({ground(), wall()}, {.place = {3.6f, 0}});
        ride.roll(speed);
        float back = 0;
        for (int i = 0; i < 3 * feel::ticks_per_second; ++i) {
            ride.go(feel::tick_seconds);
            back = std::max(back, -ride.rider.state().board.velocity.x);
        }
        CHECK(back < speed);
        CHECK(ride.rider.state().falls == 0);
    }
}

TEST_CASE("A rider who rolls slowly off a low ledge leans back and stays on the board") {
    for (int turn = 0; turn < turns; ++turn)
        for (const float speed : {-2.5f, -1.7f, -1.4f, -0.7f, 0.7f, 1.f, 1.4f, 1.7f, 2.f, 2.5f}) {
            CAPTURE(turn);
            CAPTURE(speed);
            Ride ride({ground(),
                       {.kind = PartKind::ledge,
                        .sizes = {{Size::length, 3}, {Size::width, 0.6f}, {Size::height, 0.3f}}}},
                      {.turn = turn});
            ride.roll(speed);
            ride.go(4);
            CHECK(ride.rider.state().falls == 0);
            CHECK(ride.rider.height() < 0.31f);
        }
}

namespace {

constexpr float block_edge = 2;

Park block(float height) {
    return {ground(),
            {.kind = PartKind::platform,
             .sizes = {{Size::length, 2 * block_edge}, {Size::width, 20}, {Size::height, height}}}};
}

float longest_creep(Ride &ride, float seconds) {
    float creeping = 0, longest = 0;
    for (float remaining = seconds; remaining > 0; remaining -= feel::tick_seconds) {
        ride.go(feel::tick_seconds, up);
        creeping = ride.rider.speed() < 0.1f ? creeping + feel::tick_seconds : 0;
        longest = std::max(longest, creeping);
    }
    return longest;
}

struct OverTheEdge {
    float past, turn;
};

void check_that_up_gets_the_rider_off_an_edge(float rest, std::initializer_list<OverTheEdge> starts) {
    for (const float height : {0.2f, 0.3f, 0.4f, 0.5f, 0.6f}) {
        Ride ride(block(height));
        auto state = ride.rider.state();
        for (const auto &[past, turn] : starts)
            for (const float way : {1.f, -1.f}) {
                CAPTURE(height);
                CAPTURE(past);
                CAPTURE(turn);
                CAPTURE(way);
                const float facing = way > 0 ? turn : turn + std::numbers::pi_v<float>;
                state.board = kinetra::rolling_state_at(
                    {{block_edge + past, 0, height + kinetra::RollingSettings{}.wheel_radius},
                     kinetra::rotation_about({0, 0, 1}, facing)},
                    {0, 0, feel::stand});
                state.travel = way;
                ride.rider.state(state);
                ride.go(rest);
                const auto &board = ride.rider.state().board;
                CHECK((rest == 0 || (board.board_contact && board.wheels_touching() == 2)));
                CHECK((rest == 0 || ride.rider.speed() < feel::hung_up_speed));
                CHECK(longest_creep(ride, 2.5f) < feel::hung_up_seconds);
                CHECK(ride.rider.speed() > 1);
                CHECK(ride.rider.state().falls == 0);
            }
    }
}

constexpr float inward = std::numbers::pi_v<float>, outward = 0;

}

TEST_CASE("A rider who rests with the board on an edge and one axle down rides off it when up is held") {
    check_that_up_gets_the_rider_off_an_edge(1.5f, {{0, inward}});
}

TEST_CASE("A rider who holds up while the board tips over an edge does not stay on it") {
    check_that_up_gets_the_rider_off_an_edge(0, {{-0.1f, inward}, {0.05f, outward + 0.3f}});
}

TEST_CASE("A rider whose short pop leaves one axle on an edge rides on when up is held") {
    struct Start {
        float height, before, aside;
    };
    for (const auto &[height, before, aside] :
         {Start{0.3f, 0.95f, 0.3f}, Start{0.4f, 0.65f, 0}, Start{0.6f, 0.95f, 0}})
        for (const bool backwards : {false, true}) {
            CAPTURE(height);
            CAPTURE(before);
            CAPTURE(backwards);
            Ride ride(block(height), {.place = {-block_edge - before, 0}});
            auto state = ride.rider.state();
            state.board.rotation =
                kinetra::rotation_about({0, 0, 1}, backwards ? aside + std::numbers::pi_v<float> : aside);
            ride.rider.state(state);
            ride.roll(backwards ? -1.f : 1.f);
            ride.go(0.1f, {.direction = up.direction, .pop = true});
            CHECK(longest_creep(ride, 5) < feel::hung_up_seconds);
            CHECK(ride.rider.state().pops == 1);
            CHECK(ride.rider.state().falls == 0);
        }
}

namespace {

constexpr float edge_patience = 2;

Ride placed(const Park &park, kinetra::Vec3 deck_place, float facing, float along) {
    Ride ride(park);
    auto state = ride.rider.state();
    state.board = kinetra::rolling_state_at(
        {deck_place + kinetra::Vec3{0, 0, kinetra::RollingSettings{}.wheel_radius},
         kinetra::rotation_about({0, 0, 1}, along < 0 ? facing + std::numbers::pi_v<float> : facing)},
        {0, 0, feel::stand});
    state.travel = along < 0 ? -1.f : 1.f;
    ride.rider.state(state);
    ride.roll(along);
    return ride;
}

float longest_creep_on_the_board(Ride &ride, float seconds, const RideControls &controls) {
    float creeping = 0, longest = 0;
    for (long tick = std::lround(seconds * feel::ticks_per_second); tick > 0; --tick) {
        ride.go(feel::tick_seconds, controls);
        const bool creeps = ride.rider.state().stance != Stance::fallen && ride.rider.speed() < 0.1f;
        creeping = creeps ? creeping + feel::tick_seconds : 0;
        longest = std::max(longest, creeping);
    }
    return longest;
}

}

namespace {

struct AtABlock {
    float x, along, aside;
};

void check_that_no_rider_creeps_on_a_block(bool on_the_deck, std::initializer_list<AtABlock> starts) {
    for (const float height : {0.2f, 0.3f, 0.4f, 0.5f, 0.6f})
        for (const auto &[x, along, aside] : starts)
            for (const float steer : {0.f, 0.4f}) {
                CAPTURE(height);
                CAPTURE(x);
                CAPTURE(along);
                CAPTURE(steer);
                Ride ride = placed(block(height), {x, 0, on_the_deck ? height : 0}, aside, along);
                ride.go(0.1f, {.direction = {steer, 1}, .pop = true});
                CHECK(longest_creep_on_the_board(ride, 5, {.direction = {steer, 1}}) < edge_patience);
            }
}

}

TEST_CASE("A rider who comes to a block, aslant or steering, does not creep on its edge") {
    check_that_no_rider_creeps_on_a_block(false,
                                          {{-block_edge - 1.2f, 1.5f, 0}, {-block_edge - 0.8f, -1, 1.2f}});
}

TEST_CASE("A rider who comes off the deck of a block, aslant or steering, does not creep on its edge") {
    check_that_no_rider_creeps_on_a_block(
        true, {{block_edge - 0.8f, -0.7f, 0.4f}, {block_edge - 0.45f, 0.3f, 0.4f}});
}

namespace {

void check_that_no_rider_creeps_on_a_ledge(float width) {
    for (const float height : {0.3f, 0.5f})
        for (const float past : {-0.15f, 0.f, 0.15f})
            for (const float aside : {0.4f, 2.75f}) {
                CAPTURE(height);
                CAPTURE(past);
                CAPTURE(aside);
                const Park park{ground(),
                                {.kind = PartKind::ledge,
                                 .sizes = {{Size::length, 4}, {Size::width, width}, {Size::height, height}}}};
                Ride ride =
                    placed(park, {0, width / 2 + past, height}, aside + std::numbers::pi_v<float> / 2, 0);
                CHECK(longest_creep_on_the_board(ride, 5, up) < edge_patience);
            }
}

}

TEST_CASE("Holding up, a rider with the board on a ledge of 0.3 m, narrower than the board, does not creep") {
    check_that_no_rider_creeps_on_a_ledge(0.3f);
}

TEST_CASE("Holding up, a rider with the board on a ledge of 0.6 m, narrower than the board, does not creep") {
    check_that_no_rider_creeps_on_a_ledge(0.6f);
}

TEST_CASE("A ride stored on an edge while up is held goes on exactly as the one it was taken from") {
    const Park park = block(0.4f);
    Ride ride = placed(park, {block_edge, 0, 0.4f}, std::numbers::pi_v<float>, 0);
    ride.go(1.5f);
    REQUIRE(ride.rider.state().board.board_contact);
    for (int part = 0; part < 40; ++part) {
        CAPTURE(part);
        Ride other(park);
        other.rider.state(ride.rider.state());
        ride.go(0.05f, up);
        other.go(0.05f, up);
        CHECK(other.rider.state() == ride.rider.state());
    }
}

TEST_CASE("Holding up changes nothing in the tick of a crosswise landing with one axle past an edge") {
    constexpr float deck = 0.3f, wall = 0.5f, wall_width = 3;
    Park park = block(deck);
    park.push_back({.kind = PartKind::platform,
                    .place = {block_edge, wall + wall_width / 2},
                    .sizes = {{Size::length, 3}, {Size::width, wall_width}, {Size::height, deck + 1}}});
    Ride ride(park);
    int stopped_by_the_wall = 0;
    for (const float across : {2.1f, 2.2f})
        for (int step = 0; step < 30; ++step) {
            const float gap = 0.2f + 0.005f * static_cast<float>(step);
            CAPTURE(across);
            CAPTURE(gap);
            fly_at(ride, {block_edge, wall - gap, deck + kinetra::RollingSettings{}.wheel_radius + 0.04f},
                   {1, 0}, 0);
            auto state = ride.rider.state();
            state.board.velocity = {0, across, -0.5f};
            ride.rider.state(state);
            Rider without = ride.rider;
            for (int tick = 0; tick < 30 && ride.rider.airborne(); ++tick) {
                ride.go(feel::tick_seconds, up);
                without.step(ride.place.scene, {});
                CHECK(ride.rider.state() == without.state());
            }
            const auto &landed = ride.rider.state();
            CHECK_FALSE(ride.rider.airborne());
            CHECK(landed.board.wheels_touching() < kinetra::RollingState::wheel_count);
            stopped_by_the_wall += landed.slips && landed.stance == Stance::riding &&
                                   landed.board.wheels_touching() == 2 &&
                                   ride.rider.speed() < feel::hung_up_speed;
        }
    CHECK(stopped_by_the_wall > 0);
}

TEST_CASE("A rider who was just placed, at the start or after a fall, is not in the air") {
    Ride ride({ground(), wall()});
    CHECK_FALSE(ride.rider.airborne());
    ride.go(feel::tick_seconds, {.restart = true});
    CHECK_FALSE(ride.rider.airborne());
    ride.go(1);
    ride.roll(8);
    while (ride.rider.state().falls == 0 && ride.rider.state().ticks < 1200)
        ride.go(feel::tick_seconds);
    REQUIRE(ride.rider.state().stance == Stance::fallen);
    while (ride.rider.state().stance == Stance::fallen)
        ride.go(feel::tick_seconds);
    CHECK_FALSE(ride.rider.airborne());
}

namespace {

std::vector<kinetra::Vec2> slopes_of_the_land_wide_enough_to_stand_on(const Park &park) {
    const auto whole = park_scene(park), land = park_scene({park.front()});
    const auto &grid = park.front().grid;
    constexpr float level = 0.9995f, same = 0.9999f, reach = 0.25f, sky = 100;
    const auto normal_at = [&whole, &land](kinetra::Vec2 place) {
        const kinetra::Ray3 down_from_the_sky{kinetra::at_height(place, sky), {0, 0, -1}};
        const auto top = whole.scene.cast(down_from_the_sky, 2 * sky);
        const auto earth = land.scene.cast(down_from_the_sky, 2 * sky);
        const bool bare = top && earth && std::abs(top->distance - earth->distance) < 0.001f;
        return bare ? top->surface.normal : kinetra::Vec3{};
    };
    std::vector<kinetra::Vec2> found;
    for (std::size_t i = 0; i + 1 < grid.across.size(); ++i)
        for (std::size_t j = 0; j + 1 < grid.along.size(); ++j)
            for (const float share : {0.3f, 0.7f}) {
                const kinetra::Vec2 place{std::lerp(grid.across[i], grid.across[i + 1], share),
                                          std::lerp(grid.along[j], grid.along[j + 1], share)};
                const auto normal = normal_at(place);
                bool wide = normal.z > 0 && normal.z < level;
                for (int turn = 0; turn < 8 && wide; ++turn)
                    wide = dot(normal_at(place + heading(turn) * reach), normal) > same;
                if (wide)
                    found.push_back(place);
            }
    return found;
}

void check_that_a_push_moves(Ride &ride, const Spot &start) {
    constexpr float well_moved = 0.5f;
    constexpr int most_steps = 3 * feel::ticks_per_second;
    CAPTURE(start.place.x);
    CAPTURE(start.place.y);
    CAPTURE(start.turn);
    ride.rider = Rider(ride.place.scene, start);
    for (const bool again : {false, true}) {
        CAPTURE(again);
        if (again)
            ride.rider.step(ride.place.scene, {.restart = true});
        int steps = 0;
        for (; steps < most_steps && kinetra::length(ride.at() - start.place) < well_moved; ++steps)
            ride.rider.step(ride.place.scene, up);
        CHECK(steps < most_steps);
        CHECK(ride.rider.state().falls == 0);
    }
}

float steepness_towards(kinetra::Vec3 normal, int turn) {
    return -dot(normal, kinetra::at_height(heading(turn), 0)) / normal.z;
}

bool a_push_holds_ahead(const kinetra::SolidScene &park, const kinetra::SolidScene &land, const Spot &start) {
    constexpr float sky = 100, apart = 0.1f, faced = 0.05f;
    constexpr int looks = 20;
    for (int look = 0; look < looks; ++look) {
        const kinetra::Vec2 place = start.place + heading(start.turn) * (static_cast<float>(look) * apart);
        const kinetra::Ray3 down_from_the_sky{kinetra::at_height(place, sky), {0, 0, -1}};
        const auto top = park.cast(down_from_the_sky, 2 * sky), earth = land.cast(down_from_the_sky, 2 * sky);
        if (!top || !earth || top->surface.normal.z < feel::push_flatness ||
            std::abs(top->distance - earth->distance) > faced)
            return false;
    }
    return true;
}

void check_that_up_climbs(Ride &ride, const Spot &start, bool restart) {
    CAPTURE(start.place.x);
    CAPTURE(start.place.y);
    CAPTURE(start.turn);
    CAPTURE(restart);
    ride.rider = Rider(ride.place.scene, start);
    if (restart) {
        ride.go(0.5f, up);
        ride.rider.step(ride.place.scene, {.restart = true});
    }
    bool turned = false;
    for (int tick = 0; tick < 3 * feel::ticks_per_second / 2; ++tick) {
        ride.rider.step(ride.place.scene, up);
        turned = turned || ride.rider.state().travel < 0;
    }
    CHECK(dot(ride.at() - start.place, heading(start.turn)) > 0.5f);
    CHECK_FALSE(turned);
    CHECK(ride.rider.state().falls == 0);
}
}

TEST_CASE("A push moves a rider who starts or restarts on a slope of the reference park's land") {
    const Park park = reference_park();
    Ride ride(park);
    const auto places = slopes_of_the_land_wide_enough_to_stand_on(park);
    REQUIRE(places.size() >= 10);
    for (const auto place : places)
        for (const int turn : {0, 2, 4, 6})
            check_that_a_push_moves(ride, {.place = place, .turn = turn});
    check_that_a_push_moves(ride, {.place = {11.6f, 2.3f}, .turn = 4});
    check_that_a_push_moves(ride, {.place = {0, 15.2f}, .turn = 6});
}

TEST_CASE("A push moves a rider who starts or restarts on the slope of a bank in a built park") {
    Ride ride({ground(), bank(1, 4)});
    REQUIRE(standing_at(ride.place.scene, {}).position.z > 0.2f);
    for (int turn = 0; turn < 8; ++turn)
        check_that_a_push_moves(ride, {.turn = turn});
}

TEST_CASE("A rider placed on a bank, gentle or steep, stands along its slope on all wheels within a second") {
    for (const auto &[height, length] : {std::pair{1.f, 4.f}, std::pair{1.35f, 2.34f}}) {
        const kinetra::Vec3 out_of_the_slope = normalized(kinetra::Vec3{-height, 0, length});
        for (int turn = 0; turn < 8; ++turn) {
            CAPTURE(height);
            CAPTURE(turn);
            Ride ride({ground(), bank(height, length)}, {.turn = turn});
            ride.go(1);
            const auto &board = ride.rider.state().board;
            CHECK(board.wheels_touching() == kinetra::RollingState::wheel_count);
            CHECK(dot(board.up(), out_of_the_slope) > 0.99f);
            CHECK(ride.rider.state().falls == 0);
        }
    }
}

TEST_CASE("A rider placed nose down on a bank gains speed as its slope pulls, without a push") {
    constexpr float settled = 0.75f, seconds = 0.25f;
    for (const auto &[height, length] : {std::pair{1.f, 4.f}, std::pair{1.35f, 2.34f}}) {
        CAPTURE(height);
        Ride ride({ground(), bank(height, length)}, {.turn = 4});
        const kinetra::RollingSettings body;
        const float slope = std::hypot(height, length);
        const float pull = -body.gravity.z * (height - body.rolling_drag * length) / slope;
        ride.go(settled);
        const float before = ride.rider.state().board.forward_speed();
        ride.go(seconds);
        const float gained = ride.rider.state().board.forward_speed() - before;
        CHECK(gained == Approx(pull * seconds).epsilon(0.05));
    }
}

TEST_CASE("A push takes a rider who starts across or down a bank further ahead than the slope alone") {
    const auto ahead = [](int turn, float wait, const RideControls &controls) {
        Ride ride({ground(), bank(1, 4)}, {.turn = turn});
        ride.go(wait);
        const auto before = ride.at();
        ride.go(feel::push_seconds, controls);
        CHECK(ride.rider.state().falls == 0);
        return dot(ride.at() - before, heading(turn));
    };
    for (const auto &[turn, wait] :
         {std::pair{2, 0.f}, std::pair{3, 0.f}, std::pair{4, 0.f}, std::pair{5, 0.f}, std::pair{6, 0.f},
          std::pair{2, 1.f}, std::pair{6, 1.f}}) {
        CAPTURE(turn);
        CAPTURE(wait);
        CHECK(ahead(turn, wait, up) - ahead(turn, wait, {}) > 0.5f);
    }
}

TEST_CASE("Holding up from the start, a rider who faces uphill on the land climbs it") {
    constexpr float uphill = 0.035f;
    const Park park = reference_park();
    Ride ride(park);
    const auto land = park_scene({park.front()});
    int starts = 0;
    for (const auto place : slopes_of_the_land_wide_enough_to_stand_on(park))
        for (int turn = 0; turn < 8; ++turn) {
            const Spot start{.place = place, .turn = turn};
            const auto under = ride.place.scene.cast({kinetra::at_height(place, 100), {0, 0, -1}}, 200);
            REQUIRE(under);
            if (steepness_towards(under->surface.normal, turn) < uphill ||
                !a_push_holds_ahead(ride.place.scene, land.scene, start))
                continue;
            ++starts;
            check_that_up_climbs(ride, start, false);
        }
    MESSAGE(starts, " uphill starts on the land");
    CHECK(starts >= 40);
}

TEST_CASE(
    "Holding up from the start, a rider who faces uphill on a bank climbs it as steep as a push holds") {
    for (const float height : {0.3f, 0.7f, 1.f, 1.4f}) {
        CAPTURE(height);
        Ride ride({ground(), bank(height, 4)});
        const auto slope =
            ride.place.scene.cast({kinetra::at_height({}, 100), {0, 0, -1}}, 200)->surface.normal;
        REQUIRE(slope.z > feel::push_flatness);
        for (const float along : {-1.8f, -0.9f, 0.f})
            for (const int turn : {0, 1, 7})
                for (const bool restart : {false, true})
                    check_that_up_climbs(ride, {.place = {along, 0.4f}, .turn = turn}, restart);
    }
}

TEST_CASE("A rider starts along a slope with every wheel down, and level where the wheels share no slope") {
    Ride ride({ground(), bank(1, 4)});
    const kinetra::Vec3 slope = normalized(kinetra::Vec3{-1, 0, 4});
    constexpr float foot = -3;
    for (int turn = 0; turn < 8; ++turn) {
        CAPTURE(turn);
        ride.rider = Rider(ride.place.scene, {.turn = turn});
        CHECK(dot(ride.rider.state().board.up(), slope) == Approx(1));
        CHECK(dot(kinetra::normalized(ride.rider.state().board.forward()),
                  kinetra::at_height(heading(turn), 0)) > 0.95f);
        ride.go(feel::tick_seconds);
        CHECK(ride.rider.state().board.wheels_touching() == kinetra::RollingState::wheel_count);
        for (const float along : {foot + 0.05f, foot - 0.5f}) {
            ride.rider = Rider(ride.place.scene, {.place = {along, 0}, .turn = turn});
            CHECK(ride.rider.state().board.up().z == Approx(1));
        }
    }
}

TEST_CASE("A rider who starts on a slope and holds nothing keeps every wheel down, whichever way they face") {
    for (const float height : {0.3f, 0.7f, 1.4f}) {
        CAPTURE(height);
        Ride ride({ground(), bank(height, 4)});
        for (int turn = 0; turn < 8; ++turn) {
            CAPTURE(turn);
            ride.rider = Rider(ride.place.scene, {.turn = turn});
            std::size_t fewest = kinetra::RollingState::wheel_count;
            for (int tick = 0; tick < feel::ticks_per_second / 2; ++tick) {
                ride.rider.step(ride.place.scene, {});
                fewest = std::min(fewest, ride.rider.state().board.wheels_touching());
            }
            CHECK(fewest == kinetra::RollingState::wheel_count);
            CHECK(ride.rider.state().falls == 0);
        }
    }
}

TEST_CASE(
    "Holding up from the start climbs the steepest bank a push holds on, whichever way the bank faces") {
    constexpr float steepest = 1.45f;
    for (int turn = 0; turn < 8; ++turn) {
        auto slope = bank(steepest, 4);
        slope.turn = turn;
        Ride ride({ground(), slope});
        const auto under = ride.place.scene.cast({{0, 0, 100}, {0, 0, -1}}, 200);
        REQUIRE(under);
        REQUIRE(under->surface.normal.z > feel::push_flatness);
        REQUIRE(under->surface.normal.z < feel::push_flatness + 0.001f);
        check_that_up_climbs(ride, {.turn = (turn + 4) % 8}, false);
    }
}

TEST_CASE("A rider who falls on a slope before any safe place gets up along it, as at the start") {
    Ride ride({ground(), bank(1, 4)});
    for (int turn = 0; turn < 8; ++turn) {
        CAPTURE(turn);
        ride.rider = Rider(ride.place.scene, {.turn = turn});
        const auto start = ride.rider.state().board;
        auto fallen = ride.rider.state();
        fallen.stance = Stance::fallen;
        REQUIRE_FALSE(fallen.proven);
        ride.rider.state(fallen);
        int ticks = 0;
        for (; ticks < 3 * feel::ticks_per_second && ride.rider.state().stance == Stance::fallen; ++ticks)
            ride.rider.step(ride.place.scene, {});
        REQUIRE(ride.rider.state().stance == Stance::riding);
        const auto &again = ride.rider.state().board;
        CHECK(kinetra::length(again.pose().position - start.pose().position) < 0.01f);
        CHECK(dot(again.up(), normalized(kinetra::Vec3{-1, 0, 4})) > 0.999f);
    }
}

TEST_CASE("A rider whose wheels stand on two parallel slopes of different height starts level") {
    auto near = bank(1, 4), far = bank(1, 4);
    near.place = {0, -3};
    far.place = {0.08f, 3};
    Ride ride({ground(), near, far});
    for (const int turn : {0, 4}) {
        CAPTURE(turn);
        ride.rider = Rider(ride.place.scene, {.place = {0, 0.02f}, .turn = turn});
        CHECK(ride.rider.state().board.up().z == Approx(1));
        ride.rider = Rider(ride.place.scene, {.place = {0, 0.5f}, .turn = turn});
        CHECK(ride.rider.state().board.up().z < 0.98f);
    }
}

TEST_CASE("A rider who starts across the joint of two banks side by side starts along their one slope") {
    auto bank_on_the_left = bank(1, 4), bank_on_the_right = bank(1, 4);
    bank_on_the_left.place = {0, 3};
    bank_on_the_right.place = {0, -3};
    Ride ride({ground(), bank_on_the_left, bank_on_the_right});
    const kinetra::Vec3 slope = normalized(kinetra::Vec3{-1, 0, 4});
    for (const float beside : {0.f, 0.05f, 0.1f})
        for (int turn = 0; turn < 8; ++turn) {
            CAPTURE(beside);
            CAPTURE(turn);
            const Spot start{.place = {0, beside}, .turn = turn};
            ride.rider = Rider(ride.place.scene, start);
            CHECK(dot(ride.rider.state().board.up(), slope) == Approx(1));
            ride.go(feel::tick_seconds);
            CHECK(ride.rider.state().board.wheels_touching() == kinetra::RollingState::wheel_count);
            if (turn == 0)
                check_that_up_climbs(ride, start, true);
        }
}
