#include "beginner.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstdint>
#include <initializer_list>
#include <numbers>
#include <string>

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
    for (const float height : {0.1f, 0.2f, 0.4f, 0.54f, 0.8f, 2.f})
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

TEST_CASE("A rider who rolls faster into an edge than pushing goes still falls") {
    for (const float height : {0.54f, 2.f}) {
        CAPTURE(height);
        Ride ride(with_an_edge(height));
        ride.roll(7);
        ride.go(1.5f);
        CHECK(ride.rider.state().falls == 1);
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

TEST_CASE("In the first minute a beginner who pushes or steers stays on the board" *
          doctest::test_suite("long")) {
    check_first_minutes(Mix::push_or_steer, 12);
}
TEST_CASE("In the first minute a beginner who steers while pushing stays on the board" *
          doctest::test_suite("long")) {
    check_first_minutes(Mix::push_and_steer, 12);
}
TEST_CASE("In the first minute a beginner who pops as well stays on the board" *
          doctest::test_suite("long")) {
    check_first_minutes(Mix::push_steer_and_pop, 20);
}
TEST_CASE("In the first minute a beginner who tries every key in turn stays on the board" *
          doctest::test_suite("long")) {
    check_first_minutes(Mix::all_in_turn, 12);
}
