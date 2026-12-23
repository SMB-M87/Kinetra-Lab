#include "skatepark/picture_detail.h"

#include <doctest/doctest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <random>
#include <vector>

using skatepark::DetailLevel;
using skatepark::DetailNotice;
using skatepark::PictureDetail;

namespace {

using Times = std::array<double, 3>;

constexpr double steady = 1.0 / 60;

constexpr Times always(double time) {
    return {time, time, time};
}

struct Device {
    void run(const Times &times, double during, bool counts = true) {
        for (const double end = seconds + during; seconds < end;)
            frame(times[static_cast<std::size_t>(detail.level())], counts);
    }
    void frame(double elapsed, bool counts = true) {
        const auto before = detail.level();
        detail.frame(elapsed, {.counts = counts, .shading = shading, .reads = true});
        seconds += elapsed;
        if (detail.level() != before) {
            levels.push_back(detail.level());
            changed_at.push_back(seconds);
        }
    }

    PictureDetail detail;
    bool shading{};
    double seconds{};
    std::vector<DetailLevel> levels;
    std::vector<double> changed_at;
};

using Levels = std::vector<DetailLevel>;

}

TEST_CASE("A device that keeps up keeps the full picture") {
    for (const double time : {1.0 / 144, 1.0 / 60, 1.0 / 50, 0.029}) {
        CAPTURE(time);
        Device device;
        device.run(always(time), 600);
        CHECK(device.levels.empty());
        CHECK(device.detail.level() == DetailLevel::full);
        CHECK(device.detail.notice() == DetailNotice::none);
    }
}

TEST_CASE("A device just over the limit steps to MID, one far over it to LOW at once") {
    Device slow;
    slow.run({0.040, 0.027, 0.018}, 60);
    CHECK(slow.levels == Levels{DetailLevel::mid});
    CHECK(slow.changed_at.front() == doctest::Approx(4.6).epsilon(0.05));
    Device barely;
    barely.run({0.031, 0.021, 0.014}, 60);
    CHECK(barely.levels == Levels{DetailLevel::mid});
    Device software;
    software.run({0.272, 0.187, 0.116}, 120);
    CHECK(software.levels == Levels{DetailLevel::low});
    CHECK(software.changed_at.front() == doctest::Approx(7.9).epsilon(0.05));
}

TEST_CASE("MID steps on to LOW while it stays slow, and later when the park gets heavier") {
    Device device;
    device.run({0.044, 0.034, 0.022}, 60);
    CHECK(device.levels == Levels{DetailLevel::mid, DetailLevel::low});
    Device warm;
    warm.run({0.040, 0.027, 0.018}, 30);
    REQUIRE(warm.levels == Levels{DetailLevel::mid});
    warm.run({0.090, 0.060, 0.040}, 30);
    CHECK(warm.levels == Levels{DetailLevel::mid, DetailLevel::low});
}

TEST_CASE("One slow window between good ones is not enough") {
    Device device;
    for (int turn = 0; turn < 20; ++turn) {
        device.run(always(steady), 6);
        device.run(always(0.040), 2.5);
    }
    CHECK(device.levels.empty());
}

TEST_CASE("A hitch, a hidden tab and slow frames after each of them never step down") {
    Device hitches;
    for (int frame = 0; frame < 20000; ++frame)
        hitches.frame(frame % 10 == 0 ? 0.4 : steady);
    CHECK(hitches.levels.empty());
    Device tabs;
    for (int turn = 0; turn < 50; ++turn) {
        tabs.frame(60);
        tabs.run(always(0.040), 2);
    }
    CHECK(tabs.levels.empty());
}

TEST_CASE("Two seconds a frame, one after another, is a slow device and not a hidden tab") {
    Device device;
    device.run({2, 1.4, 0.9}, 200);
    CHECK(device.levels == Levels{DetailLevel::low});
}

TEST_CASE("Frames that do not count never step, and what follows them warms up first") {
    Device device;
    device.run(always(0.272), 600, false);
    CHECK(device.levels.empty());
    for (int turn = 0; turn < 50; ++turn) {
        device.run(always(0.040), 4);
        device.frame(0.040, false);
    }
    CHECK(device.levels.empty());
    device.run({0.040, 0.027, 0.018}, 5);
    CHECK(device.levels == Levels{DetailLevel::mid});
}

TEST_CASE("Time that stands still or is no number does not count") {
    for (const double time : {0.0, -1.0, std::numeric_limits<double>::quiet_NaN()}) {
        CAPTURE(time);
        PictureDetail detail;
        for (int frame = 0; frame < 1000; ++frame)
            detail.frame(time, {.counts = true, .reads = true});
        CHECK(detail.level() == DetailLevel::full);
    }
}

TEST_CASE("A device that gains nothing from fewer pixels gets its full picture back, once") {
    for (const double time : {1.0 / 30, 0.040, 0.100}) {
        CAPTURE(time);
        Device device;
        device.run(always(time), 600);
        REQUIRE_FALSE(device.levels.empty());
        CHECK(device.levels.size() <= 3);
        CHECK(device.levels.back() == DetailLevel::full);
        CHECK(device.changed_at.back() < 25);
    }
}

TEST_CASE("LOW goes back to MID when MID had helped before") {
    Device device;
    device.run({0.040, 0.027, 0.018}, 30);
    device.run(always(0.050), 60);
    CHECK(device.levels == Levels{DetailLevel::mid, DetailLevel::low, DetailLevel::mid});
}

TEST_CASE("Frame times around the limit never make the picture go up and down") {
    Device device;
    for (int frame = 0; frame < 60000; ++frame) {
        const bool slow = (frame / 200) % 3 != 0;
        device.frame(slow ? 0.031 : 0.029);
    }
    CHECK(device.levels.size() <= 3);
    std::size_t ups = 0;
    for (std::size_t i = 1; i < device.levels.size(); ++i)
        ups += device.levels[i] < device.levels[i - 1];
    CHECK(ups <= 1);
}

TEST_CASE("A choice by hand stays whatever the frames do, also the level already shown") {
    for (const auto level : {DetailLevel::full, DetailLevel::mid, DetailLevel::low}) {
        CAPTURE(static_cast<int>(level));
        Device device;
        device.detail.choose(level);
        CHECK(device.detail.notice() == DetailNotice::none);
        device.run(always(0.272), 300);
        CHECK(device.levels.empty());
        CHECK(device.detail.level() == level);
        CHECK(device.detail.notice() == DetailNotice::none);
    }
    Device stepped;
    stepped.run({0.040, 0.035, 0.030}, 5);
    REQUIRE(stepped.detail.level() == DetailLevel::mid);
    stepped.detail.choose(DetailLevel::mid);
    CHECK(stepped.detail.notice() == DetailNotice::none);
    stepped.run(always(0.272), 300);
    CHECK(stepped.levels == Levels{DetailLevel::mid});
}

TEST_CASE("The player is told of each step the lab takes itself, for six seconds in which it can be read") {
    Device device;
    while (device.detail.level() == DetailLevel::full)
        device.frame(0.100);
    CHECK(device.detail.notice() == DetailNotice::lowered);
    for (int frame = 0; frame < 200; ++frame) {
        device.detail.frame(0.100, {});
        CHECK(device.detail.notice() == DetailNotice::lowered);
    }
    while (device.detail.level() != DetailLevel::full)
        device.frame(0.100);
    CHECK(device.detail.notice() == DetailNotice::put_back);
    device.run(always(0.100), 5.8);
    CHECK(device.detail.notice() == DetailNotice::put_back);
    device.run(always(0.100), 0.5);
    CHECK(device.detail.notice() == DetailNotice::none);
}

TEST_CASE("While the park is shading only a device far over the limit steps, and straight to LOW") {
    Device software;
    software.shading = true;
    software.run({0.272, 0.187, 0.116}, 10);
    CHECK(software.levels == Levels{DetailLevel::low});
    software.run({0.272, 0.187, 0.116}, 60);
    software.shading = false;
    software.run({0.272, 0.187, 0.116}, 60);
    CHECK(software.levels == Levels{DetailLevel::low});
    for (const double time : {steady + 0.0015, 0.032, 0.045 + 0.0015}) {
        CAPTURE(time);
        Device device;
        device.shading = true;
        device.run(always(time), 600);
        CHECK(device.levels.empty());
    }
}

TEST_CASE("A device just over the limit waits while the park is shading, and steps to MID after it") {
    Device device;
    device.shading = true;
    device.run({0.040, 0.027, 0.018}, 60);
    CHECK(device.levels.empty());
    device.shading = false;
    device.run({0.040, 0.027, 0.018}, 5);
    CHECK(device.levels == Levels{DetailLevel::mid});
    CHECK(device.changed_at.front() > 64);
}

TEST_CASE("LOW is taken back while shading when it gains nothing, and kept when shading ends first") {
    Device through;
    through.shading = true;
    through.run(always(0.100), 60);
    CHECK(through.levels == Levels{DetailLevel::low, DetailLevel::full});
    const double low_at = through.changed_at.front(), judged_at = through.changed_at.back();
    for (double end = low_at; end < judged_at - 0.1; end += 0.1) {
        CAPTURE(end);
        Device device;
        device.shading = true;
        device.run(always(0.100), end);
        REQUIRE(device.levels == Levels{DetailLevel::low});
        device.shading = false;
        device.run(always(0.100), 60);
        CHECK(device.levels == Levels{DetailLevel::low});
    }
}

TEST_CASE("Shading that begins at LOW puts the judgement off until it is done") {
    Device device;
    while (device.levels.empty())
        device.frame(0.100);
    REQUIRE(device.levels == Levels{DetailLevel::low});
    device.shading = true;
    device.run(always(0.100), 60);
    CHECK(device.levels == Levels{DetailLevel::low});
    device.shading = false;
    device.run(always(0.100), 5);
    CHECK(device.levels == Levels{DetailLevel::low, DetailLevel::full});
}

TEST_CASE("A window that holds the end of shading does not count towards a step") {
    Device device;
    device.shading = true;
    device.run(always(0.100), 4.5);
    REQUIRE(device.levels.empty());
    device.shading = false;
    device.run(always(0.100), 4);
    CHECK(device.levels.empty());
    device.run(always(0.100), 1.5);
    CHECK(device.levels == Levels{DetailLevel::low});
}

TEST_CASE("A frame time on a limit is not over it") {
    const auto after = [](double time, bool shading) {
        Device device;
        device.shading = shading;
        while (device.levels.empty() && device.seconds < 60)
            device.frame(time);
        return device.detail.level();
    };
    CHECK(after(0.0300, false) == DetailLevel::full);
    CHECK(after(0.0301, false) == DetailLevel::mid);
    CHECK(after(0.0450, false) == DetailLevel::mid);
    CHECK(after(0.0451, false) == DetailLevel::low);
    CHECK(after(0.0470, true) == DetailLevel::full);
    CHECK(after(0.0471, true) == DetailLevel::low);
}

TEST_CASE("LOW stays when it is fifteen percent faster, and goes back when it is a little less") {
    for (const bool shading : {false, true}) {
        CAPTURE(shading);
        Device helped;
        helped.shading = shading;
        helped.run({0.100, 0.100, 0.0849}, 120);
        CHECK(helped.levels == Levels{DetailLevel::low});
        Device wasted;
        wasted.shading = shading;
        wasted.run({0.100, 0.100, 0.0851}, 120);
        CHECK(wasted.levels == Levels{DetailLevel::low, DetailLevel::full});
    }
}

TEST_CASE("The time a hidden tab was away does not use up what the player is told") {
    Device device;
    while (device.levels.empty())
        device.frame(0.040);
    REQUIRE(device.detail.notice() == DetailNotice::lowered);
    device.frame(steady);
    device.frame(60);
    CHECK(device.detail.notice() == DetailNotice::lowered);
}

TEST_CASE("After a hidden tab the line of the undo stays for the rest of its six seconds of play") {
    Device device;
    while (device.levels.size() < 2)
        device.frame(0.100);
    REQUIRE(device.detail.notice() == DetailNotice::put_back);
    device.run(always(steady), 3);
    device.frame(60);
    device.run(always(steady), 2.9);
    CHECK(device.detail.notice() == DetailNotice::put_back);
    device.run(always(steady), 0.2);
    CHECK(device.detail.notice() == DetailNotice::none);
}

TEST_CASE("Whatever the frames do, the picture goes up once at most, only to take a descent back") {
    std::mt19937 random(1511);
    const auto below = [&random](std::uint32_t limit) {
        return static_cast<std::uint32_t>(random()) % limit;
    };
    std::size_t lowered = 0, taken_back = 0;
    for (int run = 0; run < 400; ++run) {
        CAPTURE(run);
        PictureDetail detail;
        double usual = 0.040;
        bool counts = true, shading = false, went_back = false;
        for (int frame = 0; frame < 3000; ++frame) {
            if (below(150) == 0)
                usual = 0.010 + 0.001 * below(120);
            if (below(200) == 0)
                counts = !counts;
            if (below(400) == 0)
                shading = !shading;
            const double elapsed = below(40) == 0 ? 0.1 * below(30) : usual;
            const auto before = detail.level();
            detail.frame(elapsed, {.counts = counts, .shading = shading, .reads = true});
            const auto after = detail.level();
            if (after == before)
                continue;
            CAPTURE(frame);
            CHECK(counts);
            CHECK_FALSE(went_back);
            if (after > before) {
                CHECK(detail.notice() == DetailNotice::lowered);
                CHECK((!shading || after == DetailLevel::low));
                ++lowered;
            } else {
                CHECK(before == DetailLevel::low);
                CHECK(detail.notice() == DetailNotice::put_back);
                went_back = true;
                ++taken_back;
            }
        }
    }
    CHECK(lowered > 100);
    CHECK(taken_back > 20);
}
