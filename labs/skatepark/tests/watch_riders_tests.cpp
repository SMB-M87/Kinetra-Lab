#include "watch_helpers.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <vector>

using kinetra::Key;
using skatepark::testing::desktop;
using skatepark::testing::Player;
using skatepark::testing::Viewer;
using skatepark::testing::watched_park;

namespace {

constexpr double on_time = 1.0 / 60, late = 0.025, very_late = 1.0 / 30, idle = 0.002, busy = 0.012;

struct Pace {
    double interval, work;
};

struct Chooser : Viewer {
    explicit Chooser(const skatepark::Park &park = watched_park(), skatepark::WatchStart start = {})
        : Viewer(desktop, park, by_frame_time(start)) {
        touch.step = 0;
        while (!lent.model.shaded())
            touch.frames(1);
    }

    static skatepark::WatchStart by_frame_time(skatepark::WatchStart start) {
        start.by_frame_time = true;
        return start;
    }

    std::size_t here() const { return session->shown().count(); }
    void run(double seconds, const std::function<Pace(std::size_t)> &pace) {
        for (double at = 0; at < seconds; at += touch.step) {
            const auto [interval, work] = pace(here());
            std::vector<float> before;
            for (std::size_t rider = 0; rider < session->riders().count(); ++rider)
                before.push_back(session->shown().share(rider));
            session->worked(work);
            touch.step = interval;
            touch.frames(1);
            if (session->riders().count() != before.size())
                continue;
            const auto seen = session->seen();
            for (std::size_t rider = 0; rider < before.size(); ++rider)
                if (std::abs(session->shown().share(rider) - before[rider]) > 0.1f)
                    popped += skatepark::in_view(eye(), seen[rider]);
            lost += session->chosen() && session->shown().share(*session->chosen()) < 1;
        }
    }
    void run(double seconds, Pace pace) {
        run(seconds, [pace](std::size_t) { return pace; });
    }
    void pick(Key way) {
        for (const Key key : {Key::control, Key::down, way, Key::control})
            tap(key);
    }

    int popped{}, lost{};
};

}

TEST_CASE("Asked to choose by itself, WATCH opens with four riders and reaches eight on a fast device" *
          doctest::test_suite("long")) {
    Chooser viewer;
    CHECK(viewer.here() == 4);
    CHECK(viewer.shown("1 of 4"));
    CHECK(viewer.session->scene().moving.size() ==
          Viewer(desktop, watched_park(), {}).session->scene().moving.size());
    viewer.run(12, {on_time, idle});
    CHECK(viewer.here() == 8);
    CHECK(viewer.shown("1 of 8"));
    CHECK(viewer.popped == 0);
    CHECK(viewer.lost == 0);
    CHECK(viewer.unexplained() == 0);
}

TEST_CASE("Where eight riders are too many the followed one stays, whoever that is" *
          doctest::test_suite("long")) {
    Chooser viewer;
    viewer.run(12, {on_time, idle});
    REQUIRE(viewer.here() == 8);
    while (viewer.session->chosen() != 7)
        viewer.tap(Key::space);
    CHECK(viewer.shown("8 of 8"));
    viewer.run(12, [](std::size_t riders) { return Pace{riders > 4 ? very_late : on_time, busy}; });
    CHECK(viewer.here() == 4);
    CHECK(viewer.session->scene().resolution.scale == 1);
    CHECK(viewer.session->chosen() == 7);
    CHECK(viewer.shown("4 of 4"));
    CHECK(viewer.popped == 0);
    CHECK(viewer.lost == 0);
    for (int press = 0; press < 5; ++press) {
        viewer.tap(Key::space);
        CHECK(viewer.session->shown().shown(*viewer.session->chosen()));
    }
}

TEST_CASE("A rider who is not there cannot be clicked") {
    Chooser viewer;
    viewer.show(skatepark::WatchView::free);
    viewer.stop();
    int clicked = 0;
    for (std::size_t rider = 0; rider < viewer.session->riders().count(); ++rider) {
        const auto at = viewer.eye().screen(viewer.session->seen()[rider].body.at(skatepark::Joint::chest));
        if (viewer.session->shown().shown(rider) || !at)
            continue;
        viewer.click(*at);
        ++clicked;
        CHECK(viewer.session->shown().shown(*viewer.session->chosen()));
    }
    CHECK(clicked > 0);
}

TEST_CASE("A number picked under RIDERS wins over the frame time" * doctest::test_suite("long")) {
    Chooser viewer;
    viewer.pick(Key::right);
    CHECK_FALSE(viewer.session->rides_by_frame_time());
    CHECK(viewer.session->riders().count() == 2);
    CHECK(viewer.here() == 2);
    viewer.run(10, {on_time, idle});
    CHECK(viewer.here() == 2);
    viewer.pick(Key::left);
    CHECK(viewer.here() == 4);
    CHECK(viewer.session->asked_riders() == 4);
}

TEST_CASE("The frame time and a number picked by hand both hold after riding yourself" *
          doctest::test_suite("long")) {
    Player player;
    player.session->watch_by_frame_time();
    player.tap(Key::v);
    REQUIRE(player.watching());
    CHECK(player.session->watch()->rides_by_frame_time());
    CHECK(player.session->watch()->shown().count() == 4);
    player.tap(Key::v);
    player.tap(Key::v);
    REQUIRE(player.watching());
    CHECK(player.session->watch()->rides_by_frame_time());
    for (const Key key : {Key::control, Key::down, Key::left, Key::control})
        player.tap(key);
    CHECK(player.session->watch()->riders().count() == 8);
    player.tap(Key::v);
    player.tap(Key::v);
    REQUIRE(player.watching());
    CHECK_FALSE(player.session->watch()->rides_by_frame_time());
    CHECK(player.session->watch()->shown().count() == 8);
}

TEST_CASE("Without being asked WATCH keeps its four riders, however fast or slow the frames are" *
          doctest::test_suite("long")) {
    Viewer viewer(desktop, watched_park(), {});
    const auto unchanged = [&] {
        const auto &shown = viewer.session->shown();
        return viewer.session->riders().count() == 4 && shown.count() == 4 && shown.share(3) == 1 &&
               std::ranges::all_of(viewer.session->scene().moving,
                                   [](const auto &piece) { return piece.surface.color.a == 1; });
    };
    CHECK_FALSE(viewer.session->rides_by_frame_time());
    for (const double step : {on_time, late}) {
        viewer.touch.step = step;
        for (int frame = 0; frame < 480; ++frame) {
            viewer.session->worked(idle);
            viewer.touch.frames(1);
        }
        CHECK(unchanged());
    }
}

TEST_CASE("A capture keeps the riders it opened with" * doctest::test_suite("long")) {
    Chooser viewer;
    viewer.session->run_every_due_tick();
    viewer.run(9, {on_time, idle});
    CHECK(viewer.here() == 4);
}
