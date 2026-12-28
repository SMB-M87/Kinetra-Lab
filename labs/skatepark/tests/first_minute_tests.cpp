#include "beginner.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <numbers>
#include <string>
#include <vector>

using namespace skatepark;
using namespace skatepark::testing;
using doctest::Approx;

namespace {

constexpr RideControls up{.direction = {0, 1}};
constexpr float face = 5;

Park with_an_edge(float height) {
    return {ground(),
            {.kind = PartKind::platform,
             .place = {face + 2, 0},
             .sizes = {{Size::length, 4}, {Size::width, 20}, {Size::height, height}}}};
}

constexpr float bank_run = 4, bank_deck = 2, bank_foot = (bank_run + bank_deck) / 2;

Park bank_before_a_ledge(float bank_height, float gap, float ledge_height = 0.4f) {
    constexpr float width = 1.5f;
    return {ground(),
            {.kind = PartKind::bank,
             .sizes = {{Size::length, bank_run},
                       {Size::width, 6},
                       {Size::height, bank_height},
                       {Size::deck, bank_deck}}},
            {.kind = PartKind::ledge,
             .place = {bank_foot + gap + width / 2, 0},
             .turn = 2,
             .sizes = {{Size::length, 6}, {Size::width, width}, {Size::height, ledge_height}}}};
}

void stand_on_the_bank(Ride &ride, float bank_height, float above_the_foot, float aside) {
    const kinetra::Vec3 down = normalized(kinetra::Vec3{bank_run, 0, -bank_height});
    const kinetra::Vec3 out{-down.z, 0, down.x};
    auto state = ride.rider.state();
    state.board = kinetra::rolling_state_at(
        {kinetra::Vec3{bank_foot, 0, 0} - down * above_the_foot +
             out * kinetra::RollingSettings{}.wheel_radius,
         kinetra::rotation_between({1, 0, 0}, down) * kinetra::rotation_about({0, 0, 1}, aside)},
        {0, 0, feel::stand});
    ride.rider.state(state);
}

void roll_down_the_last_metre(Ride &ride, float bank_height, float speed_at_the_foot, float aside = 0) {
    const bool backwards = speed_at_the_foot < 0;
    stand_on_the_bank(ride, bank_height, 1, backwards ? aside + std::numbers::pi_v<float> : aside);
    const float drop = bank_height / std::hypot(bank_run, bank_height);
    const float speed =
        std::sqrt(speed_at_the_foot * speed_at_the_foot + 2 * kinetra::RollingSettings{}.gravity.z * drop);
    ride.roll(backwards ? -speed : speed);
}

struct LowEdgeRide {
    float nearest = 0, highest = 0;
    std::uint64_t falls = 0;
};

LowEdgeRide ride_at_a_low_edge(float height, float speed, float aside, const RideControls &controls) {
    Ride ride(with_an_edge(height), {.place = {face - 2, 0}});
    auto state = ride.rider.state();
    state.board.rotation =
        kinetra::rotation_about({0, 0, 1}, speed > 0 ? aside : aside + std::numbers::pi_v<float>);
    ride.rider.state(state);
    ride.roll(speed);
    LowEdgeRide seen;
    for (int tick = 0; tick < 2 * feel::ticks_per_second; ++tick) {
        ride.go(feel::tick_seconds, controls);
        seen.nearest = std::max(seen.nearest, ride.at().x);
        seen.highest = std::max(seen.highest, ride.rider.state().board.position.z);
    }
    seen.falls = ride.rider.state().falls;
    return seen;
}

FirstMinute minutes(Mix mix) {
    FirstMinute all;
    for (std::uint32_t seed = 1; seed <= 8; ++seed) {
        Ride ride(reference_park(), reference_start());
        all += first_minute(ride, Beginner(mix, seed));
    }
    MESSAGE(std::string(name(mix)), ": 8 minutes, ", all.over_an_edge, " falls over an edge, ",
            all.against_a_wall, " against a wall, ", all.hung_up, " hung up, ", all.other_falls, " others, ",
            all.standstills, " standstills, ", all.metres / 8, " m a minute");
    return all;
}

void check_first_minutes(Mix mix, int most_falls) {
    const auto all = minutes(mix);
    CHECK(all.falls() <= most_falls);
    CHECK(all.standstills <= 1);
    CHECK(all.metres > 8 * 100);
}

}

TEST_CASE(
    "A rider who rolls into an edge at pushing speed rolls back from it, and up pushes on away from it") {
    for (const float height : {0.2f, 0.4f, 0.54f, 0.8f, 2.f})
        for (const float speed : {1.f, 2.f, 3.f, 4.f, 5.f, -2.f, -4.f})
            for (const float aside : {0.f, 0.5f}) {
                CAPTURE(height);
                CAPTURE(speed);
                CAPTURE(aside);
                Ride ride(with_an_edge(height));
                auto state = ride.rider.state();
                state.board.rotation =
                    kinetra::rotation_about({0, 0, 1}, speed > 0 ? aside : aside + std::numbers::pi_v<float>);
                ride.rider.state(state);
                ride.roll(speed);
                float nearest = 0;
                for (int tick = 0; tick < 6 * feel::ticks_per_second; ++tick) {
                    ride.go(feel::tick_seconds, up);
                    nearest = std::max(nearest, ride.at().x);
                }
                CHECK(nearest > face - 0.4f);
                CHECK(nearest < face);
                CHECK(ride.at().x < face - 1);
                CHECK(ride.rider.state().falls == 0);
                CHECK(ride.rider.height() == Approx(0).epsilon(0.01));
            }
}

TEST_CASE(
    "A rider stays on the board at an edge up to the catch speed, and a harder hit throws the rider off") {
    for (const float height : {0.54f, 2.f})
        for (const float past : {-0.5f, -0.2f, -0.05f, 0.1f, 0.2f, 0.5f, 1.f, 2.f})
            for (const bool backwards : {false, true}) {
                CAPTURE(height);
                CAPTURE(past);
                CAPTURE(backwards);
                Ride ride(with_an_edge(height), {.place = {face - 1, 0}, .turn = backwards ? 4 : 0});
                ride.roll((feel::edge_catch_speed + past) * (backwards ? -1.f : 1.f));
                ride.go(1);
                CHECK(ride.rider.state().falls == (past > 0 ? 1 : 0));
            }
}

TEST_CASE("A rider who pushes at an edge low enough to climb rolls onto it") {
    for (const float height : {0.05f, 0.1f, 0.15f})
        for (const float speed : {1.f, 2.f, 4.f, 5.f, -2.f, -4.f})
            for (const float aside : {0.f, 0.5f}) {
                CAPTURE(height);
                CAPTURE(speed);
                CAPTURE(aside);
                Ride ride(with_an_edge(height));
                auto state = ride.rider.state();
                state.board.rotation =
                    kinetra::rotation_about({0, 0, 1}, speed > 0 ? aside : aside + std::numbers::pi_v<float>);
                ride.rider.state(state);
                ride.roll(speed);
                float highest = 0;
                for (int tick = 0; tick < 4 * feel::ticks_per_second; ++tick) {
                    ride.go(feel::tick_seconds, up);
                    highest = std::max(highest, ride.rider.state().board.position.z);
                }
                CHECK(highest > height);
                CHECK(ride.at().x > face + 1);
                CHECK(ride.rider.state().falls == 0);
            }
}

TEST_CASE("A rider who coasts onto an edge low enough to climb rolls over it and stays on the board") {
    for (const float height : {0.05f, 0.1f, 0.15f})
        for (const float speed : {3.f, 4.f, 5.f})
            for (const float aside : {0.f, 0.2f, 0.4f, 0.6f, 0.8f, 1.f}) {
                CAPTURE(height);
                CAPTURE(speed);
                CAPTURE(aside);
                const auto ride = ride_at_a_low_edge(height, speed, aside, {});
                if (aside < 1) {
                    CHECK(ride.highest > height);
                    CHECK(ride.nearest > face);
                }
                CHECK(ride.falls == 0);
            }
}

TEST_CASE("A rider who crouches at an edge low enough to climb rolls back from it and stays on the board") {
    for (const float height : {0.05f, 0.1f, 0.15f})
        for (const float speed : {3.f, 4.f, 5.f})
            for (const float aside : {0.f, 0.2f, 0.4f, 0.6f, 0.8f, 1.f}) {
                CAPTURE(height);
                CAPTURE(speed);
                CAPTURE(aside);
                const auto ride = ride_at_a_low_edge(height, speed, aside, {.pop = true});
                CHECK(ride.nearest > face - 0.5f);
                CHECK(ride.nearest < face);
                CHECK(ride.falls == 0);
            }
}

TEST_CASE("A rider who crouches backwards or with up held rolls back from a low edge too") {
    for (const float height : {0.05f, 0.1f, 0.15f})
        for (const float speed : {4.f, 5.f, -4.f})
            for (const float aside : {0.f, 0.2f, 0.4f, 0.6f, 0.8f, 1.f}) {
                CAPTURE(height);
                CAPTURE(speed);
                CAPTURE(aside);
                const auto ride = ride_at_a_low_edge(
                    height, speed, aside,
                    speed > 0 ? RideControls{.direction = {0, 1}, .pop = true} : RideControls{.pop = true});
                CHECK(ride.nearest > face - 0.5f);
                CHECK(ride.nearest < face);
                CHECK(ride.falls == 0);
            }
}

TEST_CASE("A rider who begins to crouch at any distance before a low edge stays on the board") {
    for (const float height : {0.05f, 0.1f, 0.15f})
        for (const float speed : {3.f, 4.f, 5.f})
            for (int step = 0; step <= 10; ++step) {
                const float before = 0.3f + 0.2f * static_cast<float>(step);
                CAPTURE(height);
                CAPTURE(speed);
                CAPTURE(before);
                Ride ride(with_an_edge(height), {.place = {face - before, 0}});
                ride.roll(speed);
                ride.go(1.5f, {.pop = true});
                CHECK(ride.rider.state().falls == 0);
            }
}

TEST_CASE("A rider who begins to crouch with the front wheels at or on a low edge stays on the board") {
    for (const float height : {0.05f, 0.1f, 0.15f})
        for (const float speed : {3.f, 5.f})
            for (const float aside : {0.f, 0.8f})
                for (int step = 0; step <= 5; ++step) {
                    const float before = 0.3f - 0.1f * static_cast<float>(step);
                    CAPTURE(height);
                    CAPTURE(speed);
                    CAPTURE(aside);
                    CAPTURE(before);
                    Ride ride(with_an_edge(height), {.place = {face - 1, 0}});
                    auto state = ride.rider.state();
                    state.board.rotation = kinetra::rotation_about({0, 0, 1}, aside);
                    ride.rider.state(state);
                    ride.roll(speed);
                    ride.go((1 - before) / speed);
                    ride.go(1, {.pop = true});
                    CHECK(ride.rider.state().falls == 0);
                }
}

TEST_CASE("A rider who crouched into a low edge pops once on letting go, and stays on the board") {
    for (const float height : {0.05f, 0.1f, 0.15f})
        for (const float speed : {3.f, 4.f, 5.f, -4.f})
            for (const float held_on : {0.f, 0.25f, 1.f}) {
                CAPTURE(height);
                CAPTURE(speed);
                CAPTURE(held_on);
                Ride ride(with_an_edge(height), {.place = {face - 2, 0}, .turn = speed > 0 ? 0 : 4});
                ride.roll(speed);
                for (int tick = 0; tick < feel::ticks_per_second && ride.rider.state().board.velocity.x > 0;
                     ++tick)
                    ride.go(feel::tick_seconds, {.pop = true});
                REQUIRE(ride.rider.state().board.velocity.x < 0);
                ride.go(held_on, {.pop = true});
                CHECK(ride.rider.state().pops == 0);
                ride.go(2);
                CHECK(ride.rider.state().pops == 1);
                CHECK(ride.highest > 0.3f);
                CHECK(ride.at().x < face);
                CHECK(ride.rider.state().falls == 0);
            }
}

TEST_CASE("A rider who crouches and lets go before a low edge pops onto it") {
    for (const float height : {0.05f, 0.1f, 0.15f})
        for (const float speed : {2.f, 3.f, 4.f, 5.f}) {
            CAPTURE(height);
            CAPTURE(speed);
            Ride ride(with_an_edge(height), {.place = {face - 0.5f - 0.35f * speed, 0}});
            ride.roll(speed);
            ride.go(0.25f, {.pop = true});
            float slowest = speed;
            for (int tick = 0; tick < feel::ticks_per_second; ++tick) {
                ride.go(feel::tick_seconds);
                slowest = std::min(slowest, ride.rider.state().board.velocity.x);
            }
            CHECK(ride.rider.state().pops == 1);
            CHECK(slowest > 0);
            CHECK(ride.at().x > face);
            CHECK(ride.rider.height() > height - 0.01f);
            CHECK(ride.rider.state().falls == 0);
        }
}

TEST_CASE("A speed bump is no edge for a rider who crouches either") {
    for (const float height : {0.05f, 0.1f})
        for (const float speed : {3.f, 4.f, 5.f, -4.f}) {
            CAPTURE(height);
            CAPTURE(speed);
            Ride ride({ground(),
                       {.kind = PartKind::speed_bump,
                        .place = {3, 0},
                        .sizes = {{Size::length, 1},
                                  {Size::width, 10},
                                  {Size::height, height},
                                  {Size::radius, 0.5f},
                                  {Size::crest_radius, 0.05f}}}},
                      {.turn = speed > 0 ? 0 : 4});
            ride.roll(speed);
            ride.go(2, {.pop = true});
            CHECK(ride.at().x > 4);
            CHECK(ride.rider.state().falls == 0);
        }
}

TEST_CASE("A rider who crouches slowly off a lip does not hang on it") {
    for (const float height : {0.4f, 0.54f, 0.8f})
        for (const float speed : {0.8f, 1.f, 1.6f, 1.9f, 2.2f, 2.5f})
            for (const bool backwards : {false, true}) {
                CAPTURE(height);
                CAPTURE(speed);
                CAPTURE(backwards);
                Ride ride({ground(),
                           {.kind = PartKind::platform,
                            .sizes = {{Size::length, 4}, {Size::width, 20}, {Size::height, height}}}},
                          {.place = {1.5f, 0}, .turn = backwards ? 4 : 0});
                ride.roll(backwards ? -speed : speed);
                int kicks = 0;
                float farthest = 0;
                for (int tick = 0; tick < 10 * feel::ticks_per_second; ++tick) {
                    const auto before = ride.rider.state();
                    ride.go(feel::tick_seconds, {.pop = true});
                    const auto &after = ride.rider.state();
                    kicks += before.stance != Stance::fallen && after.stance != Stance::fallen &&
                             kinetra::length(after.board.velocity - before.board.velocity) > 0.8f &&
                             after.travel != before.travel;
                    farthest = std::max(farthest, ride.at().x);
                }
                CHECK(farthest > 1.9f);
                CHECK(kicks == 0);
                CHECK(ride.rider.state().falls <= 1);
                CHECK(ride.rider.state().stance != Stance::fallen);
            }
}

TEST_CASE("A rider who does nothing between two edges touches them and comes to rest") {
    for (const float gap : {1.f, 2.f}) {
        CAPTURE(gap);
        const auto edge = [&](float side) {
            return Part{.kind = PartKind::platform,
                        .place = {side * (gap / 2 + 1), 0},
                        .sizes = {{Size::length, 2}, {Size::width, 20}, {Size::height, 0.4f}}};
        };
        Ride ride({ground(), edge(1), edge(-1)});
        ride.roll(1.5f);
        int turns_back = 0;
        for (int tick = 0; tick < 20 * feel::ticks_per_second; ++tick) {
            const float travel = ride.rider.state().travel;
            ride.go(feel::tick_seconds);
            turns_back += ride.rider.state().travel != travel;
        }
        CHECK(turns_back >= 1);
        CHECK(turns_back <= 4);
        CHECK(ride.rider.speed() < 0.05f);
        CHECK(ride.rider.state().falls == 0);
    }
}

TEST_CASE("A rider who touches a ledge at a slant keeps rolling along it") {
    constexpr float side = -2;
    for (const float height : {0.1f, 0.4f, 0.54f})
        for (const float aside : {0.1f, 0.3f, 0.5f})
            for (const float sign : {1.f, -1.f}) {
                CAPTURE(height);
                CAPTURE(aside);
                CAPTURE(sign);
                Ride ride({ground(),
                           {.kind = PartKind::platform,
                            .sizes = {{Size::length, 30}, {Size::width, 4}, {Size::height, height}}}},
                          {.place = {-8, side - 0.6f}});
                auto state = ride.rider.state();
                state.board.rotation =
                    kinetra::rotation_about({0, 0, 1}, sign > 0 ? aside : aside + std::numbers::pi_v<float>);
                ride.rider.state(state);
                ride.roll(4 * sign);
                float nearest = side - 1;
                for (int tick = 0; tick < 3 * feel::ticks_per_second; ++tick) {
                    ride.go(feel::tick_seconds);
                    nearest = std::max(nearest, ride.at().y);
                }
                CHECK(nearest > side - 0.2f);
                CHECK(ride.at().x > -2);
                CHECK(ride.rider.state().travel == sign);
                CHECK(ride.rider.state().falls == 0);
            }
}

TEST_CASE("A rider who holds up against an edge rolls back from it once and does not come again") {
    for (const float speed : {0.f, 2.f, 5.f}) {
        CAPTURE(speed);
        Ride ride(with_an_edge(0.54f), {.place = {speed > 0 ? 3 : face - 0.28f, 0}});
        ride.roll(speed);
        int turns_back = 0;
        for (int tick = 0; tick < 10 * feel::ticks_per_second; ++tick) {
            const float travel = ride.rider.state().travel;
            ride.go(feel::tick_seconds, up);
            turns_back += ride.rider.state().travel != travel;
        }
        CHECK(turns_back == 1);
        CHECK(ride.at().x < 0);
        CHECK(ride.rider.state().falls == 0);
    }
}

TEST_CASE("A rider pops from the ground onto a ledge and grinds along its edge") {
    int grinds = 0;
    for (const float speed : {3.5f, 4.f, 4.5f}) {
        CAPTURE(speed);
        Ride ride({ground(),
                   {.kind = PartKind::ledge,
                    .sizes = {{Size::length, 6}, {Size::width, 0.6f}, {Size::height, 0.4f}}}},
                  {.place = {-5.5f, 0.3f}});
        ride.roll(speed);
        ride.go(0.25f, {.pop = true});
        int grinding = 0;
        for (int tick = 0; tick < 2 * feel::ticks_per_second; ++tick) {
            ride.go(feel::tick_seconds);
            grinding += ride.rider.grinding();
        }
        grinds += static_cast<float>(grinding) > feel::grind_seconds * feel::ticks_per_second;
        CHECK(ride.at().x > -2);
        CHECK(ride.rider.state().falls == 0);
    }
    CHECK(grinds == 3);
}

TEST_CASE("A rider whose short pop puts only the front wheels on an edge rolls on over it, not back") {
    struct Start {
        float speed, before;
    };
    for (const auto &[speed, before] : {Start{2, 1.1f}, Start{2.5f, 1.15f}, Start{3.5f, 1.85f},
                                        Start{4, 2.1f}, Start{4.5f, 2.25f}, Start{5, 2.4f}}) {
        CAPTURE(speed);
        Ride ride(with_an_edge(0.4f), {.place = {face - before, 0}});
        ride.roll(speed);
        ride.go(0.25f, {.pop = true});
        int on_two_wheels = 0;
        float slowest = speed;
        for (int tick = 0; tick < 2 * feel::ticks_per_second; ++tick) {
            ride.go(feel::tick_seconds);
            const auto &board = ride.rider.state().board;
            const auto &wheels = board.wheels;
            on_two_wheels += ride.at().x < face && wheels[0] && wheels[1] && !wheels[2] && !wheels[3];
            slowest = std::min(slowest, board.velocity.x);
        }
        CHECK(ride.rider.state().pops == 1);
        CHECK(on_two_wheels > 0);
        CHECK(slowest > -0.1f);
        CHECK(ride.at().x > face);
        CHECK(ride.rider.state().falls == 0);
    }
}

TEST_CASE("The edges of the reference park's ground do not throw a rider who pushes into them") {
    struct Way {
        Spot start;
        kinetra::Vec2 edge;
    };
    for (const auto &[start, edge] : {Way{{.place = {5, -24}, .turn = 0}, {8.55f, -24}},
                                      Way{{.place = {5, -39}, .turn = 0}, {8.55f, -39}},
                                      Way{{.place = {7.2f, -42}, .turn = 6}, {7.2f, -46.98f}}}) {
        CAPTURE(edge.x);
        CAPTURE(edge.y);
        Ride ride(reference_park(), start);
        float nearest = 100;
        for (int tick = 0; tick < 5 * feel::ticks_per_second; ++tick) {
            ride.go(feel::tick_seconds, up);
            nearest = std::min(nearest, kinetra::length(ride.at() - edge));
        }
        CHECK(nearest < 0.4f);
        CHECK(kinetra::length(ride.at() - edge) > 1);
        CHECK(ride.rider.state().falls == 0);
    }
}

TEST_CASE("A rider who stands against an edge and does nothing stays there") {
    Ride ride(with_an_edge(0.54f), {.place = {face - 0.27f, 0}});
    ride.go(3);
    CHECK(ride.at().x == Approx(face - 0.27f).epsilon(0.01));
    CHECK(ride.rider.state().falls == 0);
    ride.go(2, up);
    CHECK(ride.at().x < face - 1);
}

TEST_CASE("A rider who meets the end of a narrow ledge with one wheel or both rolls back from it") {
    constexpr float end = 2.5f;
    for (const float aside : {-0.1f, 0.f, 0.1f})
        for (const float speed : {2.f, 4.f, -4.f}) {
            CAPTURE(aside);
            CAPTURE(speed);
            Ride ride({ground(),
                       {.kind = PartKind::ledge,
                        .place = {end + 1.5f, aside},
                        .sizes = {{Size::length, 3}, {Size::width, 0.2f}, {Size::height, 0.4f}}}},
                      {.turn = speed > 0 ? 0 : 4});
            ride.roll(speed);
            float nearest = 0;
            for (int tick = 0; tick < 3 * feel::ticks_per_second; ++tick) {
                ride.go(feel::tick_seconds, up);
                nearest = std::max(nearest, ride.at().x);
            }
            CHECK(nearest > end - 0.4f);
            CHECK(nearest < end);
            CHECK(ride.at().x < end - 1);
            CHECK(ride.rider.state().falls == 0);
        }
}

TEST_CASE("A rider who crouches or brakes into an edge stays on the board and can pop after it") {
    for (const RideControls held : {RideControls{.pop = true}, RideControls{.direction = {0, -1}}})
        for (const float speed : {4.f, 5.f, -5.f}) {
            CAPTURE(held.pop);
            CAPTURE(speed);
            Ride ride(with_an_edge(0.4f), {.place = {face - 2.5f, 0}, .turn = speed > 0 ? 0 : 4});
            ride.roll(speed);
            float nearest = 0;
            for (int tick = 0; tick < feel::ticks_per_second; ++tick) {
                ride.go(feel::tick_seconds, held);
                nearest = std::max(nearest, ride.at().x);
            }
            CHECK(nearest > face - 0.4f);
            CHECK(nearest < face);
            CHECK(ride.rider.state().falls == 0);
            ride.go(0.3f, {.pop = true});
            ride.go(1);
            CHECK(ride.highest > 0.5f);
            CHECK(ride.rider.state().falls == 0);
        }
}

TEST_CASE("A rider who begins to crouch at any distance before an edge stays on the board") {
    for (const float speed : {3.f, 4.f, 5.f})
        for (int step = 0; step <= 40; ++step) {
            const float before = 0.5f + 0.05f * static_cast<float>(step);
            CAPTURE(speed);
            CAPTURE(before);
            Ride ride(with_an_edge(0.4f), {.place = {face - before, 0}});
            ride.roll(speed);
            ride.go(1.5f, {.pop = true});
            CHECK(ride.rider.state().falls == 0);
        }
}

namespace {

void check_that_a_ledge_after_a_bank_throws_nobody(std::initializer_list<float> speeds) {
    int starts = 0, falls = 0;
    for (const float degrees : {15.f, 20.f, 25.f})
        for (const float gap : {0.6f, 0.95f, 1.3f}) {
            const float height = bank_run * std::tan(degrees * std::numbers::pi_v<float> / 180);
            const Park park = bank_before_a_ledge(height, gap);
            REQUIRE(park_problems(park).empty());
            Ride ride(park);
            const auto start = ride.rider.state();
            for (const float speed : speeds) {
                CAPTURE(degrees);
                CAPTURE(gap);
                CAPTURE(speed);
                ride.rider.state(start);
                roll_down_the_last_metre(ride, height, speed);
                float nearest = 0;
                for (int tick = 0; tick < 4 * feel::ticks_per_second; ++tick) {
                    ride.go(feel::tick_seconds);
                    nearest = std::max(nearest, ride.at().x);
                }
                ++starts;
                falls += ride.rider.state().falls > 0;
                CHECK(nearest > bank_foot + gap - 0.4f);
                CHECK(nearest < bank_foot + gap);
                CHECK(ride.rider.state().stance == Stance::riding);
                CHECK(ride.rider.state().board.wheels_touching() == kinetra::RollingState::wheel_count);
            }
        }
    CHECK(starts == 27);
    CHECK(falls == 0);
}

}

TEST_CASE("A rider who coasts off a bank just before a ledge rolls back from it and stays on the board") {
    check_that_a_ledge_after_a_bank_throws_nobody({3.3f, 3.6f, 3.9f});
}

TEST_CASE("A rider who coasts backwards off a bank just before a ledge stays on the board too") {
    check_that_a_ledge_after_a_bank_throws_nobody({-3.3f, -3.6f, -3.9f});
}

TEST_CASE("A rider who comes off a bank crouching just before a low ledge rolls back from it") {
    for (const float ledge_height : {0.1f, 0.15f})
        for (const float degrees : {15.f, 20.f, 25.f})
            for (const float gap : {0.6f, 0.95f, 1.3f})
                for (const float speed : {3.3f, 3.9f}) {
                    CAPTURE(ledge_height);
                    CAPTURE(degrees);
                    CAPTURE(gap);
                    CAPTURE(speed);
                    const float height = bank_run * std::tan(degrees * std::numbers::pi_v<float> / 180);
                    const Park park = bank_before_a_ledge(height, gap, ledge_height);
                    REQUIRE(park_problems(park).empty());
                    Ride ride(park);
                    roll_down_the_last_metre(ride, height, speed);
                    float nearest = 0;
                    for (int tick = 0; tick < 2 * feel::ticks_per_second; ++tick) {
                        ride.go(feel::tick_seconds, {.pop = true});
                        nearest = std::max(nearest, ride.at().x);
                    }
                    CHECK(nearest > bank_foot + gap - 0.5f);
                    CHECK(nearest < bank_foot + gap);
                    CHECK(ride.rider.state().falls == 0);
                }
}

namespace {

struct LedgeRides {
    int starts{}, falls{}, on_top{};
};

LedgeRides hold_up_off_a_bank_at_a_ledge(const std::vector<float> &slopes, const std::vector<float> &gaps,
                                         const std::vector<float> &speeds) {
    LedgeRides seen;
    for (const float degrees : slopes)
        for (const float gap : gaps) {
            const float height = bank_run * std::tan(degrees * std::numbers::pi_v<float> / 180);
            const Park park = bank_before_a_ledge(height, gap);
            REQUIRE(park_problems(park).empty());
            Ride ride(park);
            const auto start = ride.rider.state();
            for (const float speed : speeds) {
                ride.rider.state(start);
                roll_down_the_last_metre(ride, height, speed);
                bool stood_on_top = false;
                for (int tick = 0; tick < 4 * feel::ticks_per_second; ++tick) {
                    ride.go(feel::tick_seconds, up);
                    const auto &state = ride.rider.state();
                    stood_on_top =
                        stood_on_top ||
                        (state.falls == 0 && ride.at().x > bank_foot + gap && ride.rider.height() > 0.35f &&
                         state.board.wheels_touching() == kinetra::RollingState::wheel_count);
                }
                ++seen.starts;
                seen.falls += ride.rider.state().falls > 0;
                seen.on_top += stood_on_top;
            }
        }
    MESSAGE(seen.starts, " starts, ", seen.falls, " with a fall, ", seen.on_top, " on top of the ledge");
    return seen;
}

}

TEST_CASE("Holding up, a rider who comes off a bank just before a ledge hops onto it or rolls back") {
    const auto seen = hold_up_off_a_bank_at_a_ledge({15, 20, 25}, {0.6f, 0.95f, 1.3f}, {3.3f, 3.6f, 3.9f});
    CHECK(seen.starts == 27);
    CHECK(seen.falls == 0);
    CHECK(seen.on_top >= 15);
}

TEST_CASE("Holding up, a rider who comes backwards off a bank just before a ledge does so too") {
    const auto seen = hold_up_off_a_bank_at_a_ledge({15, 20, 25}, {0.6f, 0.95f, 1.3f}, {-3.3f, -3.6f, -3.9f});
    CHECK(seen.starts == 27);
    CHECK(seen.falls == 0);
    CHECK(seen.on_top >= 17);
}

TEST_CASE("Holding up, riders off many banks still hop onto the ledge after it" *
          doctest::test_suite("long")) {
    const auto seen = hold_up_off_a_bank_at_a_ledge({15, 17.5f, 20, 22.5f, 25},
                                                    {0.6f, 0.7f, 0.8f, 0.9f, 1, 1.1f, 1.2f, 1.3f},
                                                    {3.3f, 3.4f, 3.5f, 3.6f, 3.7f, 3.8f, 3.9f});
    CHECK(seen.starts == 280);
    CHECK(seen.falls <= 1);
    CHECK(seen.on_top >= 184);
}

TEST_CASE("Legs that stretch a little on level ground leave the wheels on it, and a full stretch hops") {
    const auto hop = [](float stretching) {
        Ride ride({ground()});
        ride.roll(3);
        auto state = ride.rider.state();
        state.board.weight_velocity.z = state.board.velocity.z = stretching;
        ride.rider.state(state);
        ride.go(1, up);
        CHECK(ride.rider.state().falls == 0);
        return ride.highest;
    };
    for (const float stretching : {0.5f, 1.f, 1.5f, 2.f}) {
        CAPTURE(stretching);
        CHECK(hop(stretching) < 0.02f);
    }
    CHECK(hop(2.8f) > 0.15f);
}

TEST_CASE("A rider who comes down in front of an edge rolls back from it and stays on the board") {
    for (const float height : {0.4f, 0.8f})
        for (const float speed : {1.5f, 2.5f, 3.5f, -2.5f})
            for (const float above : {0.05f, 0.15f, 0.25f}) {
                CAPTURE(height);
                CAPTURE(speed);
                CAPTURE(above);
                Ride ride(with_an_edge(height));
                fly_at(ride, {face - 0.4f, 0, above + kinetra::RollingSettings{}.wheel_radius},
                       {speed > 0 ? 1.f : -1.f, 0}, speed);
                ride.go(2, up);
                CHECK(ride.at().x < face);
                CHECK(ride.rider.state().falls == 0);
            }
}

TEST_CASE("A rider who comes down in front of a high wall stays on the board whatever is held") {
    for (const RideControls held : {RideControls{}, up, RideControls{.direction = {0, -1}},
                                    RideControls{.pop = true}, RideControls{.trick = true}})
        for (const float speed : {2.f, 5.f, -3.f})
            for (const float above : {0.5f, 1.5f})
                for (const float before : {0.45f, 0.7f}) {
                    CAPTURE(held.direction.y);
                    CAPTURE(held.pop);
                    CAPTURE(held.trick);
                    CAPTURE(speed);
                    CAPTURE(above);
                    CAPTURE(before);
                    Ride ride(with_an_edge(3));
                    fly_at(ride, {face - before, 0, above + kinetra::RollingSettings{}.wheel_radius},
                           {speed > 0 ? 1.f : -1.f, 0}, speed);
                    ride.go(1.5f, held);
                    CHECK(ride.rider.state().falls == 0);
                    CHECK(ride.at().x < face);
                    CHECK(ride.rider.height() < 0.05f);
                }
}

TEST_CASE("A rider who falls beside a high wall rolls back from it without stopping in the air") {
    for (const float speed : {2.f, 5.f, -3.f})
        for (const float down : {1.f, 2.5f, 4.f}) {
            CAPTURE(speed);
            CAPTURE(down);
            Ride ride(with_an_edge(3));
            fly_at(ride, {face - 0.7f, 0, 1.5f + kinetra::RollingSettings{}.wheel_radius},
                   {speed > 0 ? 1.f : -1.f, 0}, speed);
            auto state = ride.rider.state();
            state.board.velocity.z = -down;
            ride.rider.state(state);
            bool rolled_back = false;
            while (ride.rider.height() > 0.3f) {
                const float falling = ride.rider.state().board.velocity.z;
                ride.go(feel::tick_seconds, up);
                const auto velocity = ride.rider.state().board.velocity;
                CHECK(velocity.z <= falling);
                rolled_back = rolled_back || velocity.x < 0;
            }
            CHECK(rolled_back);
            ride.go(1, up);
            CHECK(ride.at().x < face);
            CHECK(ride.rider.state().falls == 0);
        }
}

TEST_CASE("A rider who flies along a wall with the board turned to it keeps the speed along the wall") {
    for (const float aside : {0.8f, 1.f, 1.2f})
        for (const float along : {3.f, -3.f})
            for (const RideControls held : {RideControls{}, up}) {
                CAPTURE(aside);
                CAPTURE(along);
                CAPTURE(held.direction.y);
                Ride ride(with_an_edge(3));
                fly_at(ride, {face - 0.5f, 0, 1.f + kinetra::RollingSettings{}.wheel_radius},
                       {std::sin(aside), std::copysign(std::cos(aside), along)}, 1);
                auto state = ride.rider.state();
                state.board.velocity = {2, along, -1};
                ride.rider.state(state);
                bool turned_back = false;
                while (ride.rider.height() > 0.3f) {
                    const auto before = ride.rider.state().board.velocity;
                    ride.go(feel::tick_seconds, held);
                    const auto after = ride.rider.state().board.velocity;
                    CHECK(std::abs(after.y - before.y) < 0.2f);
                    turned_back = turned_back || (before.x > 1 && after.x <= 0);
                }
                CHECK(turned_back);
                CHECK(ride.rider.state().falls == 0);
            }
}

TEST_CASE("A rider who falls fast in front of a low edge turns back from it and keeps falling") {
    for (const float speed : {2.f, 3.f, -3.f})
        for (const float down : {4.f, 5.f}) {
            CAPTURE(speed);
            CAPTURE(down);
            Ride ride(with_an_edge(0.4f));
            fly_at(ride, {face - 0.32f, 0, 0.3f + kinetra::RollingSettings{}.wheel_radius},
                   {speed > 0 ? 1.f : -1.f, 0}, speed);
            auto state = ride.rider.state();
            state.board.velocity.z = -down;
            ride.rider.state(state);
            bool turned_back = false;
            while (ride.rider.airborne() && !turned_back) {
                const float falling = ride.rider.state().board.velocity.z;
                ride.go(feel::tick_seconds, up);
                const auto velocity = ride.rider.state().board.velocity;
                turned_back = ride.rider.airborne() && velocity.x < 0;
                if (turned_back)
                    CHECK(velocity.z <= falling);
            }
            CHECK(turned_back);
            ride.go(1, up);
            CHECK(ride.at().x < face);
            CHECK(ride.rider.state().falls == 0);
        }
}

TEST_CASE("A rider who already flies away from a wall with the board turned to it is not slowed down") {
    for (const float leaving : {1.5f, 2.f})
        for (const float along : {3.f, -3.f}) {
            CAPTURE(leaving);
            CAPTURE(along);
            Ride ride(with_an_edge(3));
            fly_at(ride, {face - 0.23f, 0, 1.f + kinetra::RollingSettings{}.wheel_radius},
                   {std::sin(0.7f), std::copysign(std::cos(0.7f), along)}, 1);
            auto state = ride.rider.state();
            state.board.velocity = {-leaving, along, -1};
            ride.rider.state(state);
            for (int tick = 0; tick < 6; ++tick) {
                ride.go(feel::tick_seconds, up);
                CHECK(ride.rider.state().board.velocity.x < -leaving + 0.1f);
            }
            ride.go(1, up);
            CHECK(ride.rider.state().falls == 0);
        }
}

TEST_CASE("A rider who rolls back from a wall in the air still lands the trick") {
    for (const float speed : {2.f, 3.f, -3.f})
        for (const float above : {1.f, 2.f}) {
            CAPTURE(speed);
            CAPTURE(above);
            Ride ride(with_an_edge(3));
            fly_at(ride, {face - 0.7f, 0, above + kinetra::RollingSettings{}.wheel_radius},
                   {speed > 0 ? 1.f : -1.f, 0}, speed);
            int started = 0, landed = 0;
            for (int tick = 0; tick < 3 * feel::ticks_per_second / 2; ++tick) {
                const bool flicks = tick < 6;
                const auto events = ride.rider.step(ride.place.scene,
                                                    {.direction = {flicks ? -1.f : 0.f, 0}, .trick = flicks});
                started += events.trick_started;
                landed += events.trick_landed;
            }
            CHECK(started == 1);
            CHECK(landed == 1);
            CHECK(ride.rider.state().falls == 0);
        }
}

TEST_CASE("A rider who still rises in front of an edge is not turned back and gets on top of it") {
    constexpr float top = 0.8f;
    for (const float speed : {2.f, 3.f, -2.f, -3.f})
        for (const float rising : {3.5f, 4.f}) {
            CAPTURE(speed);
            CAPTURE(rising);
            Ride ride(with_an_edge(top));
            fly_at(ride, {face - 0.45f, 0, 0.1f + kinetra::RollingSettings{}.wheel_radius},
                   {speed > 0 ? 1.f : -1.f, 0}, speed);
            auto state = ride.rider.state();
            state.board.velocity.z = rising;
            ride.rider.state(state);
            ride.go(1, up);
            CHECK(ride.at().x > face);
            CHECK(ride.rider.height() > top - 0.05f);
            CHECK(ride.rider.state().falls == 0);
        }
}

TEST_CASE("A rider who comes down in front of an edge low enough to climb rolls on over it") {
    for (const float height : {0.05f, 0.08f})
        for (const float speed : {2.f, 4.f, -3.f})
            for (const float above : {0.02f, 0.03f})
                for (const float before : {0.35f, 0.5f}) {
                    CAPTURE(height);
                    CAPTURE(speed);
                    CAPTURE(above);
                    CAPTURE(before);
                    Ride ride(with_an_edge(height));
                    fly_at(ride, {face - before, 0, above + kinetra::RollingSettings{}.wheel_radius},
                           {speed > 0 ? 1.f : -1.f, 0}, speed);
                    ride.go(1, up);
                    CHECK(ride.at().x > face);
                    CHECK(ride.rider.state().falls == 0);
                }
}

TEST_CASE("Holding up, a rider who comes off a bank just before a ledge of 25 cm stays on the board") {
    int falls = 0;
    for (const float degrees : {15.f, 20.f, 25.f})
        for (const float gap : {0.6f, 0.95f, 1.3f}) {
            const float height = bank_run * std::tan(degrees * std::numbers::pi_v<float> / 180);
            const Park park = bank_before_a_ledge(height, gap, 0.25f);
            REQUIRE(park_problems(park).empty());
            Ride ride(park);
            const auto start = ride.rider.state();
            for (const float speed : {3.3f, 3.6f, 3.9f, -3.3f, -3.6f, -3.9f}) {
                ride.rider.state(start);
                roll_down_the_last_metre(ride, height, speed);
                ride.go(1.5f, up);
                falls += ride.rider.state().falls > 0;
            }
        }
    CHECK(falls == 0);
}

TEST_CASE("A rider who comes off a bank turned aside before a ledge stays on the board") {
    for (const float degrees : {15.f, 25.f})
        for (const float gap : {0.6f, 1.3f}) {
            const float height = bank_run * std::tan(degrees * std::numbers::pi_v<float> / 180);
            Ride ride(bank_before_a_ledge(height, gap));
            const auto start = ride.rider.state();
            for (const float aside : {-0.3f, 0.3f})
                for (const float speed : {3.6f, -3.6f}) {
                    CAPTURE(degrees);
                    CAPTURE(gap);
                    CAPTURE(aside);
                    CAPTURE(speed);
                    ride.rider.state(start);
                    roll_down_the_last_metre(ride, height, speed, aside);
                    float nearest = 0;
                    for (int tick = 0; tick < 4 * feel::ticks_per_second; ++tick) {
                        ride.go(feel::tick_seconds);
                        nearest = std::max(nearest, ride.at().x);
                    }
                    CHECK(nearest > bank_foot + gap - 0.5f);
                    CHECK(nearest < bank_foot + gap);
                    CHECK(ride.rider.state().falls == 0);
                }
        }
}

TEST_CASE("A rider who rolls down a bank into a wall that stands on it stays on the board") {
    constexpr float wall = 1, above_the_bank = 0.4f;
    for (const float degrees : {15.f, 20.f, 25.f}) {
        const float slope = std::tan(degrees * std::numbers::pi_v<float> / 180);
        Park park = bank_before_a_ledge(bank_run * slope, 1);
        park.back() = {.kind = PartKind::platform,
                       .place = {wall + 2, 0},
                       .sizes = {{Size::length, 4},
                                 {Size::width, 6},
                                 {Size::height, (bank_foot - wall) * slope + above_the_bank}}};
        Ride ride(park);
        const auto start = ride.rider.state();
        for (const float speed : {2.f, 3.f, 4.f, -3.f}) {
            CAPTURE(degrees);
            CAPTURE(speed);
            ride.rider.state(start);
            stand_on_the_bank(ride, bank_run * slope, (bank_foot - wall + 1) * std::hypot(1.f, slope),
                              speed < 0 ? std::numbers::pi_v<float> : 0);
            ride.roll(speed);
            float nearest = 0;
            for (int tick = 0; tick < 3 * feel::ticks_per_second; ++tick) {
                ride.go(feel::tick_seconds);
                nearest = std::max(nearest, ride.at().x);
            }
            CHECK(nearest > wall - 0.4f);
            CHECK(nearest < wall);
            CHECK(ride.rider.state().falls == 0);
        }
    }
}

TEST_CASE("A speed bump is no edge: a rider who pushes rolls over it") {
    for (const float speed : {2.f, 4.f, 5.f}) {
        CAPTURE(speed);
        Ride ride({ground(),
                   {.kind = PartKind::speed_bump,
                    .place = {3, 0},
                    .sizes = {{Size::length, 1},
                              {Size::width, 10},
                              {Size::height, 0.1f},
                              {Size::radius, 0.5f},
                              {Size::crest_radius, 0.1f}}}});
        ride.roll(speed);
        ride.go(3, up);
        CHECK(ride.at().x > 4);
        CHECK(ride.rider.state().falls == 0);
    }
}

TEST_CASE("A steep bank is no edge: a rider who pushes rolls up it and comes back down") {
    for (const float height : {0.8f, 0.9f, 1.f})
        for (const float speed : {2.f, 4.f}) {
            CAPTURE(height);
            CAPTURE(speed);
            Ride ride(
                {ground(),
                 {.kind = PartKind::bank,
                  .place = {3, 0},
                  .turn = 4,
                  .sizes = {
                      {Size::length, 0.9f}, {Size::width, 10}, {Size::height, height}, {Size::deck, 4}}}});
            ride.roll(speed);
            float highest = 0;
            for (int tick = 0; tick < 4 * feel::ticks_per_second; ++tick) {
                ride.go(feel::tick_seconds, up);
                highest = std::max(highest, ride.rider.height());
            }
            CHECK(highest > 0.3f);
            CHECK(ride.rider.state().falls == 0);
        }
}

TEST_CASE("In the first minute a beginner who pushes or steers stays on the board" *
          doctest::test_suite("long")) {
    check_first_minutes(Mix::push_or_steer, 10);
}
TEST_CASE("In the first minute a beginner who steers while pushing stays on the board" *
          doctest::test_suite("long")) {
    check_first_minutes(Mix::push_and_steer, 10);
}
TEST_CASE("In the first minute a beginner who pops as well stays on the board" *
          doctest::test_suite("long")) {
    check_first_minutes(Mix::push_steer_and_pop, 10);
}
TEST_CASE("In the first minute a beginner who tries every key in turn stays on the board" *
          doctest::test_suite("long")) {
    check_first_minutes(Mix::all_in_turn, 10);
}
