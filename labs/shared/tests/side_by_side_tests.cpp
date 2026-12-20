#include "kinetra_lab/side_by_side.h"

#include <doctest/doctest.h>

#include <cstdint>
#include <stdexcept>

namespace {
using kinetra::Vec2;
using kinetra::ui::Rect;

float area_of(Rect rect) {
    return rect.size.x * rect.size.y;
}
bool apart(Rect a, Rect b) {
    return a.right() <= b.left() || b.right() <= a.left() || a.bottom() <= b.top() || b.bottom() <= a.top();
}
bool inside(Rect inner, Rect outer) {
    return inner.left() >= outer.left() && inner.top() >= outer.top() && inner.right() <= outer.right() &&
           inner.bottom() <= outer.bottom();
}

struct Counter {
    std::uint64_t ticks{};
    std::uint64_t stuck_at{UINT64_MAX};
    void tick() {
        if (ticks < stuck_at)
            ++ticks;
    }
};
}

TEST_CASE("the side-by-side layout tiles the area at the web size and a phone's, upright and on its side") {
    for (const Vec2 window : {Vec2{1280, 800}, Vec2{844, 390}, Vec2{390, 844}}) {
        CAPTURE(window.x);
        CAPTURE(window.y);
        const Rect area{{0, 24}, {window.x, window.y - 24}};
        const auto layout = kinetra_lab::side_by_side(area);
        CHECK(layout.upright == (window.y > window.x));
        for (const Rect part : {layout.a, layout.b, layout.between}) {
            CHECK(inside(part, area));
            CHECK(part.size.x > 0);
            CHECK(part.size.y > 0);
        }
        CHECK(apart(layout.a, layout.b));
        CHECK(apart(layout.a, layout.between));
        CHECK(apart(layout.b, layout.between));
        CHECK(area_of(layout.a) + area_of(layout.b) + area_of(layout.between) ==
              doctest::Approx(area_of(area)));
        CHECK(layout.a.size.x == doctest::Approx(layout.b.size.x).epsilon(0.01));
        CHECK(layout.a.size.y == doctest::Approx(layout.b.size.y).epsilon(0.01));
        if (layout.upright) {
            CHECK(layout.a.bottom() == doctest::Approx(layout.between.top()));
            CHECK(layout.between.bottom() == doctest::Approx(layout.b.top()));
        } else {
            CHECK(layout.a.right() == doctest::Approx(layout.between.left()));
            CHECK(layout.between.right() == doctest::Approx(layout.b.left()));
        }
    }
}

TEST_CASE("the measurements between the halves never take more than a third") {
    const auto narrow = kinetra_lab::side_by_side({{0, 0}, {300, 200}});
    CHECK(narrow.between.size.x <= doctest::Approx(100));
    const auto low = kinetra_lab::side_by_side({{0, 0}, {200, 300}});
    CHECK(low.between.size.y <= doctest::Approx(100));
    const auto wide = kinetra_lab::side_by_side({{0, 0}, {1280, 776}});
    CHECK(wide.between.size.x == doctest::Approx(kinetra_lab::between_column));
    const auto phone = kinetra_lab::side_by_side({{0, 0}, {844, 366}});
    CHECK(phone.between.size.x == doctest::Approx(kinetra_lab::between_column_narrow));
}

TEST_CASE("an empty area has no side-by-side layout") {
    CHECK_THROWS_AS(kinetra_lab::side_by_side({{0, 0}, {0, 100}}), std::invalid_argument);
    CHECK_THROWS_AS(kinetra_lab::side_by_side({{0, 0}, {100, -1}}), std::invalid_argument);
}

TEST_CASE("lockstep ticks the follower up to the leader and no further") {
    Counter follower;
    const auto ticks = [&] { return follower.ticks; };
    const auto step = [&] { follower.tick(); };
    CHECK(kinetra_lab::lockstep(5, ticks, step) == 5);
    CHECK(follower.ticks == 5);
    CHECK(kinetra_lab::lockstep(5, ticks, step) == 0);
    CHECK(kinetra_lab::lockstep(3, ticks, step) == 0);
    CHECK(follower.ticks == 5);
}

TEST_CASE("lockstep stops when the follower takes no tick") {
    Counter follower{.ticks = 0, .stuck_at = 2};
    CHECK(kinetra_lab::lockstep(10, [&] { return follower.ticks; }, [&] { follower.tick(); }) == 2);
    CHECK(follower.ticks == 2);
}

TEST_CASE("the better side of a pair follows the measure's direction") {
    using kinetra_lab::Better;
    CHECK(kinetra_lab::better({"COLLISIONS", 3, 1, true}) == Better::b);
    CHECK(kinetra_lab::better({"COMPLETED", 3, 1, false}) == Better::a);
    CHECK(kinetra_lab::better({"COMPLETED", 2, 2, false}) == Better::neither);
}

TEST_CASE("a measure shows whole numbers without a fraction and others with one decimal") {
    CHECK(kinetra_lab::measure_text(0) == "0");
    CHECK(kinetra_lab::measure_text(6) == "6");
    CHECK(kinetra_lab::measure_text(84.6) == "84.6");
    CHECK(kinetra_lab::measure_text(0.24) == "0.2");
    CHECK(kinetra_lab::measure_text(-3) == "-3");
    CHECK(kinetra_lab::measure_text(1e20) == "100000000000000000000");
}
