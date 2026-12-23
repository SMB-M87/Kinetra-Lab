#include "ride_helpers.h"

#include "skatepark/park_change.h"
#include "skatepark/rider_pose.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <sstream>

using namespace skatepark;
using namespace skatepark::testing;

namespace {

constexpr float wall_top = 0.6f;
constexpr RideControls up{.direction = {0, 1}};

Part thin_wall() {
    return {.kind = PartKind::platform,
            .sizes = {{Size::length, 0.1f}, {Size::width, 6}, {Size::height, wall_top}}};
}

bool only_on_the_board(const RiderState &ride) {
    return ride.board.wheels_touching() == 0 && ride.board.board_contact && !ride.board.weight_contact;
}

Ride across_the_wall(const Park &park = {ground(), thin_wall()}) {
    Ride ride(park, {.place = {-5, 0}});
    fly_at(ride, {0, 0, wall_top + 0.02f}, {1, 0}, 0);
    for (int tick = 0; tick < feel::ticks_per_second / 2 && !only_on_the_board(ride.rider.state()); ++tick)
        ride.go(feel::tick_seconds);
    REQUIRE(only_on_the_board(ride.rider.state()));
    return ride;
}

}

TEST_CASE("A rider who rests on the board is not in the air, falls after a second and gets up at the start") {
    auto ride = across_the_wall();
    CHECK_FALSE(ride.rider.airborne());
    const auto began = ride.rider.state().ticks;
    while (ride.rider.state().falls == 0 && ride.rider.state().ticks < began + 240) {
        ride.go(feel::tick_seconds);
        REQUIRE((only_on_the_board(ride.rider.state()) || ride.rider.state().falls == 1));
        REQUIRE(ride.rider.state().air_seconds == 0);
    }
    const auto lasted = static_cast<float>(ride.rider.state().ticks - began) * feel::tick_seconds;
    CHECK(ride.rider.state().stance == Stance::fallen);
    CHECK(lasted > feel::hung_up_seconds - 0.1f);
    CHECK(lasted < feel::hung_up_seconds + 0.1f);
    ride.go(feel::lie_seconds + 2 * feel::tick_seconds);
    CHECK(ride.rider.state().stance == Stance::riding);
    CHECK(ride.at().x == doctest::Approx(-5).epsilon(0.01));
    CHECK(ride.rider.state().falls == 1);
}

TEST_CASE("TRICK with a direction starts no trick while the rider rests on the board") {
    for (const float side : {-1.f, 1.f}) {
        CAPTURE(side);
        auto ride = across_the_wall();
        for (int tick = 0; tick < feel::ticks_per_second / 2; ++tick) {
            const auto events =
                ride.rider.step(ride.place.scene, {.direction = {side, 0}, .trick = tick % 20 > 9});
            REQUIRE_FALSE(events.trick_started);
            REQUIRE(ride.rider.state().tricks.now.kind == Trick::none);
        }
    }
}

TEST_CASE("A ride stored while the rider rests on the board goes on exactly the same to the fall") {
    auto ride = across_the_wall();
    ride.go(feel::hung_up_seconds / 2);
    std::stringstream stored;
    ride.rider.state().store(stored);
    Ride other({ground(), thin_wall()}, {.place = {-5, 0}});
    other.rider.state(RiderState::restored(stored));
    CHECK(other.rider.state() == ride.rider.state());
    for (int tick = 0; tick < 3 * feel::ticks_per_second; ++tick) {
        ride.go(feel::tick_seconds);
        other.go(feel::tick_seconds);
        REQUIRE(other.rider.state().fingerprint() == ride.rider.state().fingerprint());
    }
    CHECK(ride.rider.state().falls == 1);
}

TEST_CASE("A park that is the same again names the wall under a rider who rests on the board") {
    const Park park{ground(), thin_wall()};
    auto ride = across_the_wall(park);
    const auto before = ride.rider.state();
    const auto room = room_around(park, ride.place, before);
    change_scene(ride.place, {}, park_change(park, {}));
    change_scene(ride.place, park, park_change({}, park));
    const auto now = ride_on(park, ride.place, ride.rider, {.place = {-5, 0}}, room).state().board;
    CHECK(now.position == before.board.position);
    REQUIRE(now.board_contact);
    CHECK(ride.place.scene.contains(now.board_contact->solid));
    CHECK(part_of(ride.place, now.board_contact->solid) == std::size_t{1});
}

TEST_CASE("Every flight ends in a landing, a grind or a fall, also when the board comes down first") {
    int board_first = 0;
    for (const auto &under : {ground(), low_ledge(), rail(PartKind::square_rail), thin_wall()})
        for (const float drop : {0.15f, 0.35f}) {
            CAPTURE(name(under.kind));
            CAPTURE(drop);
            Ride ride({ground(), under}, {.place = {-5, 0}});
            fly_at(ride, {0, 0, under.sizes[Size::height] + drop}, {0, 1}, 0.5f);
            if (under.kind == PartKind::platform)
                fly_at(ride, {0, 0, wall_top + drop}, {1, 0}, 0);
            int flights = 0;
            for (int tick = 0; tick < feel::ticks_per_second; ++tick) {
                const float flown = ride.rider.state().air_seconds;
                const auto events = ride.rider.step(ride.place.scene, {});
                if (flown <= feel::landing_air_seconds || ride.rider.airborne())
                    continue;
                ++flights;
                if (ride.rider.state().board.wheels_touching() == 0 && ride.rider.state().board.board_contact)
                    ++board_first;
                CHECK((events.landing_speed || events.grind_started || events.fell));
                if (events.landing_speed)
                    CHECK(*events.landing_speed > 1);
            }
            CHECK(flights > 0);
        }
    CHECK(board_first > 0);
}

TEST_CASE("A rider on the board with no wheel down keeps both feet on it, also with up held") {
    auto ride = across_the_wall();
    RiderFigure figure(ride.place.scene, ride.rider.state());
    for (int tick = 0; tick < feel::ticks_per_second / 2; ++tick) {
        ride.go(feel::tick_seconds, up);
        figure.step(ride.place.scene, ride.rider.state(), moves_of(ride.rider.state()));
        REQUIRE(only_on_the_board(ride.rider.state()));
        REQUIRE(figure.pose().left_foot_on_board);
        REQUIRE(figure.pose().right_foot_on_board);
    }
}

TEST_CASE("A push stroke under way is broken when the board comes to rest with no wheel down") {
    const auto rested = across_the_wall().rider.state().board;
    Ride ride({ground(), thin_wall()}, {.place = {-5, 0}});
    RiderFigure figure(ride.place.scene, ride.rider.state());
    const auto both_feet = [&figure] {
        return figure.pose().left_foot_on_board && figure.pose().right_foot_on_board;
    };
    for (int tick = 0; tick < feel::ticks_per_second && both_feet(); ++tick) {
        ride.go(feel::tick_seconds, up);
        figure.step(ride.place.scene, ride.rider.state(), moves_of(ride.rider.state()));
    }
    REQUIRE_FALSE(both_feet());
    auto state = ride.rider.state();
    state.board = rested;
    ride.rider.state(state);
    const int grace = feel::ticks_per_second / 8;
    for (int tick = 0; tick < feel::ticks_per_second / 2; ++tick) {
        ride.go(feel::tick_seconds, up);
        figure.step(ride.place.scene, ride.rider.state(), moves_of(ride.rider.state()));
        REQUIRE(only_on_the_board(ride.rider.state()));
        if (tick >= grace)
            REQUIRE(both_feet());
    }
}
