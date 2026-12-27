#include "skatepark/riders_by_time.h"

#include "skatepark/frame_room.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <vector>

using skatepark::RidersByTime;

namespace {

constexpr double refresh = 1.0 / 60;

struct Machine {
    double processor{}, processor_each{}, picture{}, picture_each{};

    double work(std::size_t riders) const { return processor + processor_each * static_cast<double>(riders); }
    double interval(std::size_t riders) const {
        const double drawn = picture + picture_each * static_cast<double>(riders);
        return std::ceil(std::max(work(riders), drawn) / refresh) * refresh;
    }
};

constexpr Machine fast{.processor = 0.001, .processor_each = 0.0003};
constexpr Machine eight_cost_too_much_drawing{.processor = 0.001, .picture = 0.004, .picture_each = 0.002};
constexpr Machine two_at_most{.processor = 0.001, .picture = 0.010, .picture_each = 0.003};
constexpr Machine slow_whoever_rides{.processor = 0.002, .picture = 0.030};

struct Watching {
    RidersByTime riders;
    double at{};
    std::vector<double> changes{};

    void frame(double interval, std::optional<double> work, bool counts = true) {
        const auto before = riders.riders();
        riders.frame({.interval = interval, .work = work, .counts = counts});
        at += interval;
        if (riders.riders() != before)
            changes.push_back(at);
    }
    void watch(const Machine &machine, double seconds) {
        for (const double end = at + seconds; at < end;)
            frame(machine.interval(riders.riders()), machine.work(riders.riders()));
    }
};

}

TEST_CASE("A fast device goes from four riders to eight after some seconds with room, and stays there") {
    Watching watching{{4, 8}};
    watching.watch(fast, 5);
    CHECK(watching.riders.riders() == 4);
    watching.watch(fast, 5);
    CHECK(watching.riders.riders() == 8);
    watching.watch(fast, 600);
    CHECK(watching.riders.riders() == 8);
    CHECK(watching.changes.size() == 1);
}

TEST_CASE("Without half a frame to spare more riders are never tried, however steady the display is") {
    Watching watching{{4, 8}};
    constexpr Machine half_busy{.processor = 0.001, .processor_each = 0.002};
    REQUIRE(half_busy.interval(4) == doctest::Approx(refresh));
    watching.watch(half_busy, 600);
    CHECK(watching.riders.riders() == 4);
    CHECK(watching.changes.empty());
}

TEST_CASE("Frames on time without a measured work time bring no more riders") {
    Watching watching{{4, 8}};
    for (int frame = 0; frame < 3600; ++frame)
        watching.frame(refresh, std::nullopt);
    CHECK(watching.riders.riders() == 4);
}

TEST_CASE("A device that cannot draw eight settles on four and tries eight no more than twice") {
    Watching watching{{4, 8}};
    watching.watch(eight_cost_too_much_drawing, 180);
    CHECK(watching.riders.riders() == 4);
    REQUIRE(watching.changes.size() == 4);
    CHECK(watching.changes[1] - watching.changes[0] < 8);
    CHECK(watching.changes[2] - watching.changes[1] > 55);
    watching.watch(eight_cost_too_much_drawing, 1800);
    CHECK(watching.changes.size() == 4);
}

TEST_CASE("A device that cannot carry four settles on two") {
    Watching watching{{4, 8}};
    watching.watch(two_at_most, 8);
    CHECK(watching.riders.riders() == 2);
    watching.watch(two_at_most, 180);
    const auto changes = watching.changes.size();
    CHECK(changes <= 3);
    watching.watch(two_at_most, 1800);
    CHECK(watching.changes.size() == changes);
    CHECK(watching.riders.riders() == 2);
}

TEST_CASE("Where fewer riders make no frame faster the first number comes back and stays") {
    Watching watching{{4, 8}};
    watching.watch(slow_whoever_rides, 600);
    CHECK(watching.riders.riders() == 4);
    CHECK(watching.changes.size() == 2);
    watching.watch(fast, 60);
    CHECK(watching.riders.riders() == 4);
    watching.riders.start_over();
    watching.watch(fast, 10);
    CHECK(watching.riders.riders() == 8);
}

TEST_CASE("A single slow frame changes nothing: a tab in the background, loading, one hiccup") {
    for (const double odd : {0.05, 0.4, 5.0, 3600.0}) {
        CAPTURE(odd);
        Watching steady{{4, 8}};
        constexpr Machine near_its_limit{.processor = 0.012};
        for (int minute = 0; minute < 5; ++minute) {
            steady.watch(near_its_limit, 60);
            steady.frame(odd, odd);
        }
        CHECK(steady.riders.riders() == 4);
        CHECK(steady.changes.empty());

        Watching rising{{4, 8}};
        rising.watch(fast, 3);
        rising.frame(odd, odd);
        rising.watch(fast, 7);
        CHECK(rising.riders.riders() == 8);
        rising.frame(odd, odd);
        rising.watch(fast, 60);
        CHECK(rising.riders.riders() == 8);
        CHECK(rising.changes.size() == 1);
    }
}

TEST_CASE("A few late frames among many bring neither more riders nor fewer") {
    Watching watching{{4, 8}};
    for (int frame = 0; frame < 36000; ++frame)
        watching.frame(frame % 10 == 0 ? 2 * refresh : refresh, 0.002);
    CHECK(watching.riders.riders() == 4);
    CHECK(watching.changes.empty());
}

TEST_CASE("Two seconds of late frames in a row take no rider away") {
    Watching watching{{4, 8}};
    for (int time = 0; time < 20; ++time) {
        for (int frame = 0; frame < 60; ++frame)
            watching.frame(2 * refresh, 0.030);
        for (int frame = 0; frame < 360; ++frame)
            watching.frame(refresh, 0.012);
    }
    CHECK(watching.changes.empty());
}

TEST_CASE("Frames that do not count change nothing and start the measurement again") {
    Watching watching{{4, 8}};
    for (int frame = 0; frame < 3600; ++frame)
        watching.frame(2 * refresh, 0.030, false);
    CHECK(watching.riders.riders() == 4);
    for (int time = 0; time < 20; ++time) {
        watching.watch(fast, 5);
        watching.frame(refresh, 0.001, false);
    }
    CHECK(watching.changes.empty());
}

TEST_CASE("The park's limit is never passed, whatever the frames take") {
    for (const std::size_t most : {0u, 1u, 2u, 3u, 4u, 6u, 8u}) {
        CAPTURE(most);
        Watching watching{{4, most}};
        CHECK(watching.riders.riders() == std::min<std::size_t>(4, most));
        for (const auto &machine : {fast, two_at_most, fast, slow_whoever_rides, fast}) {
            for (int second = 0; second < 90; ++second) {
                watching.watch(machine, 1);
                REQUIRE(watching.riders.riders() <= most);
            }
        }
        Watching rising{{4, most}};
        rising.watch(fast, 60);
        CHECK(rising.riders.riders() == most);
    }
}

TEST_CASE("Riders who come by themselves never take the surroundings away") {
    using skatepark::FrameRoom, skatepark::room_to_grow;
    constexpr std::size_t limit = 150000, around = 14000, rider = 8000;
    const auto room = [](std::size_t park) {
        return room_to_grow({.park = park, .surroundings = around, .rider = rider}, 4);
    };
    CHECK(room(0) == FrameRoom{8, true});
    CHECK(room(limit - around - 8 * rider) == FrameRoom{8, true});
    CHECK(room(limit - around - 8 * rider + 1) == FrameRoom{4, true});
    CHECK(room(limit - around - 4 * rider) == FrameRoom{4, true});
    CHECK(room(limit - around - 4 * rider + 1) == FrameRoom{4, false});
    CHECK(room(limit - 4 * rider + 1) == FrameRoom{2, true});
    CHECK(room(limit) == FrameRoom{2, false});
}

namespace {

struct Beat {
    int on_time{}, late{};
    double quick{}, slow{};
};

std::size_t riders_after(const Beat &beat, double work, double seconds = 30, std::size_t first = 4) {
    RidersByTime riders(first, 8);
    for (double at = 0; at < seconds; at += beat.on_time * beat.quick + beat.late * beat.slow) {
        for (int frame = 0; frame < beat.on_time; ++frame)
            riders.frame({.interval = beat.quick, .work = work, .counts = true});
        for (int frame = 0; frame < beat.late; ++frame)
            riders.frame({.interval = beat.slow, .work = work, .counts = true});
    }
    return riders.riders();
}

}

TEST_CASE("A frame is late over 22 milliseconds, so a display of 50 frames a second keeps its riders") {
    constexpr double busy = 0.019;
    CHECK(riders_after({.on_time = 1, .quick = 0.020}, busy, 8) == 4);
    CHECK(riders_after({.on_time = 1, .quick = 0.022}, busy, 8) == 4);
    CHECK(riders_after({.on_time = 1, .quick = 0.0221}, busy, 8) == 2);
}

TEST_CASE("One frame in five may be late, and more than that takes riders away") {
    constexpr double busy = 0.012, quick = 1.0 / 64, slow = 4.0 / 64;
    CHECK(riders_after({.on_time = 64, .late = 16, .quick = quick, .slow = slow}, busy, 8) == 4);
    CHECK(riders_after({.on_time = 60, .late = 17, .quick = quick, .slow = slow}, busy, 8) == 2);
}

TEST_CASE("More riders come while one frame in twenty is late, and not while more are") {
    constexpr double idle = 0.002, quick = 3.0 / 256, slow = 7.0 / 256;
    CHECK(riders_after({.on_time = 19, .late = 1, .quick = quick, .slow = slow}, idle) == 8);
    CHECK(riders_after({.on_time = 145, .late = 11, .quick = quick, .slow = slow}, idle) == 4);
}

TEST_CASE("There is room when the work, scaled to the higher number, fits in 80% of a frame") {
    constexpr Beat steady{.on_time = 1, .quick = refresh};
    for (const std::size_t first : {4u, 2u}) {
        CAPTURE(first);
        CHECK(riders_after(steady, 0.0067, 60, first) == first);
        CHECK(riders_after(steady, 0.0066, 60, first) == 8);
    }
}

TEST_CASE("The work of one frame in twelve may be long, of one in five not") {
    const auto after = [](int every) {
        RidersByTime riders(4, 8);
        for (int frame = 0; frame < 1800; ++frame)
            riders.frame({.interval = refresh, .work = frame % every == 0 ? 0.015 : 0.002, .counts = true});
        return riders.riders();
    };
    CHECK(after(12) == 8);
    CHECK(after(5) == 4);
}

TEST_CASE("Late frames count only when they last, wherever in the measurement they begin") {
    for (double before = 5; before < 7; before += 0.13) {
        CAPTURE(before);
        constexpr Machine busy{.processor = 0.012};
        Watching watching{{4, 8}};
        watching.watch(busy, before);
        for (int time = 0; time < 10; ++time) {
            for (double at = 0; at < 2.4; at += 2 * refresh)
                watching.frame(2 * refresh, 0.012);
            watching.watch(busy, 4.1);
        }
        CHECK(watching.changes.empty());
        for (double at = 0; at < 8.5; at += 2 * refresh)
            watching.frame(2 * refresh, 0.012);
        CHECK(watching.riders.riders() == 2);
    }
}

TEST_CASE("Starting over forgets which number was too much") {
    Watching watching{{4, 8}};
    watching.watch(eight_cost_too_much_drawing, 180);
    REQUIRE(watching.riders.riders() == 4);
    watching.watch(fast, 120);
    CHECK(watching.riders.riders() == 4);
    watching.riders.start_over();
    CHECK(watching.riders.riders() == 4);
    watching.watch(fast, 10);
    CHECK(watching.riders.riders() == 8);
}

TEST_CASE("Starting over while riders leave begins again at the first number") {
    for (const double seconds : {8.0, 9.5, 12.0}) {
        CAPTURE(seconds);
        Watching watching{{4, 8}};
        watching.watch(slow_whoever_rides, seconds);
        REQUIRE(watching.riders.riders() == 2);
        watching.riders.start_over();
        CHECK(watching.riders.riders() == 4);
        watching.watch(slow_whoever_rides, 60);
        CHECK(watching.riders.riders() == 4);
        CHECK(watching.changes.size() == 3);
        watching.watch(fast, 60);
        CHECK(watching.riders.riders() == 4);
    }
}

TEST_CASE("Starting over on the way down from eight does not bring the eight back") {
    Watching watching{{4, 8}};
    watching.watch(fast, 10);
    REQUIRE(watching.riders.riders() == 8);
    watching.watch(slow_whoever_rides, 8);
    REQUIRE(watching.riders.riders() == 4);
    watching.riders.start_over();
    CHECK(watching.riders.riders() == 4);
    watching.watch(slow_whoever_rides, 60);
    CHECK(watching.riders.riders() == 4);
}

TEST_CASE("On any device the number comes to rest, on time wherever some number is on time" *
          doctest::test_suite("long")) {
    for (const std::size_t first : {2u, 4u, 8u}) {
        for (double picture = 0.002; picture < 0.05; picture += 0.006) {
            for (double each = 0; each < 0.006; each += 0.0013) {
                CAPTURE(first);
                CAPTURE(picture);
                CAPTURE(each);
                const Machine machine{.processor = 0.001, .picture = picture, .picture_each = each};
                Watching watching{{first, 8}};
                watching.watch(machine, 300);
                const auto changes = watching.changes.size();
                const auto riders = watching.riders.riders();
                watching.watch(machine, 900);
                CHECK(watching.changes.size() == changes);
                CHECK(watching.riders.riders() == riders);
                if (machine.interval(2) <= refresh)
                    CHECK(machine.interval(riders) <= refresh);
            }
        }
    }
}

TEST_CASE("From two riders the number grows to four where eight would take the surroundings away") {
    using skatepark::FrameRoom, skatepark::room_to_grow;
    constexpr std::size_t limit = 150000, around = 14000, rider = 8000;
    const auto room = [](std::size_t park, std::size_t first) {
        return room_to_grow({.park = park, .surroundings = around, .rider = rider}, first);
    };
    CHECK(room(limit - around - 8 * rider, 2) == FrameRoom{8, true});
    CHECK(room(limit - around - 8 * rider + 1, 2) == FrameRoom{4, true});
    CHECK(room(limit - around - 4 * rider + 1, 2) == FrameRoom{2, true});
    CHECK(room(limit - around - 8 * rider + 1, 8) == FrameRoom{8, false});
}
