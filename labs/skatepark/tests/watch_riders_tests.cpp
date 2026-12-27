#include "watch_helpers.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <optional>
#include <string_view>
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
                if (std::abs(session->shown().share(rider) - before[rider]) > 0.1f) {
                    popped += skatepark::in_view(eye(), seen[rider]);
                    shadows_popped += skatepark::shadow_in_view(eye(), lent.place.scene, seen[rider],
                                                                session->scene().light.toward_sun);
                }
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

    int popped{}, shadows_popped{}, lost{};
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

TEST_CASE("In the evening no shadow comes or goes at once in the picture" * doctest::test_suite("long")) {
    Chooser viewer(watched_park(), {.seed = 2});
    viewer.lent.appearance.hour = skatepark::look::Hour::evening;
    viewer.show(skatepark::WatchView::free);
    viewer.run(12, {on_time, idle});
    CHECK(viewer.here() == 8);
    CHECK(viewer.popped == 0);
    CHECK(viewer.shadows_popped == 0);
    viewer.run(12, [](std::size_t riders) { return Pace{riders > 4 ? very_late : on_time, busy}; });
    CHECK(viewer.here() == 4);
    CHECK(viewer.popped == 0);
    CHECK(viewer.shadows_popped == 0);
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

namespace {

skatepark::Park park_where_eight_cost_the_surroundings() {
    using skatepark::Size;
    constexpr std::size_t triangles = 78000, in_row = 6;
    constexpr float apart = 6, corner = -15;
    skatepark::Park park{skatepark::testing::ground(40, 40)};
    skatepark::Part quarter{
        .kind = skatepark::PartKind::quarter,
        .sizes = {{Size::radius, 2}, {Size::height, 1.5f}, {Size::width, 4}, {Size::deck, 1}}};
    const auto bare = skatepark::ParkModel(park).triangles();
    const auto each = skatepark::ParkModel({park.front(), quarter}).triangles() - bare;
    for (std::size_t made = 0; made < (triangles - bare) / each; ++made) {
        quarter.place = {static_cast<float>(made % in_row) * apart + corner,
                         static_cast<float>(made / in_row % in_row) * apart + corner};
        quarter.turn = static_cast<int>(made / (in_row * in_row)) * 2;
        park.push_back(quarter);
    }
    return park;
}

void press_last_option(Chooser &viewer, std::string_view card) {
    viewer.tap(Key::control);
    std::optional<kinetra::Vec2> last;
    for (const auto &entry : viewer.session->explained().entries())
        if (entry.card == card)
            last = kinetra::Vec2{entry.rect.right() - 26, entry.rect.center().y};
    REQUIRE(last);
    viewer.click(*last);
    viewer.tap(Key::control);
}

}

TEST_CASE("Frames while watching is paused or the settings are open say nothing about the riders" *
          doctest::test_suite("long")) {
    for (const Key held : {Key::p, Key::control}) {
        CAPTURE(static_cast<int>(held));
        Chooser viewer;
        viewer.tap(held);
        viewer.run(12, {on_time, idle});
        CHECK(viewer.here() == 4);
        viewer.run(12, {late, idle});
        CHECK(viewer.here() == 4);
        viewer.tap(held);
        viewer.run(4, {on_time, idle});
        CHECK(viewer.here() == 4);
        viewer.run(10, {on_time, idle});
        CHECK(viewer.here() == 8);
    }
}

TEST_CASE("Picking the number that is there already holds it too" * doctest::test_suite("long")) {
    Chooser viewer;
    viewer.run(12, [](std::size_t riders) { return Pace{riders > 2 ? late : on_time, busy}; });
    REQUIRE(viewer.here() == 2);
    press_last_option(viewer, "skatepark.settings.riders");
    CHECK_FALSE(viewer.session->rides_by_frame_time());
    CHECK(viewer.session->asked_riders() == 2);
    CHECK(viewer.here() == 2);
    viewer.run(12, {on_time, idle});
    CHECK(viewer.here() == 2);
}

TEST_CASE("A detail chosen by hand has the riders measured afresh" * doctest::test_suite("long")) {
    Chooser viewer;
    viewer.run(24, {late, busy});
    REQUIRE(viewer.here() == 4);
    viewer.run(12, {on_time, idle});
    REQUIRE(viewer.here() == 4);
    press_last_option(viewer, "skatepark.settings.detail");
    REQUIRE(viewer.session->scene().resolution.scale == 0.5f);
    CHECK(viewer.here() == 4);
    viewer.run(12, {on_time, idle});
    CHECK(viewer.here() == 8);
    CHECK(viewer.popped == 0);
    CHECK(viewer.lost == 0);
}

TEST_CASE("In a park where eight riders cost the surroundings a fast device stays at four" *
          doctest::test_suite("long")) {
    const auto park = park_where_eight_cost_the_surroundings();
    REQUIRE(Viewer(desktop, park, {.riders = 8}).session->scene().fixed.size() <
            Viewer(desktop, park, {}).session->scene().fixed.size());
    Chooser viewer(park);
    const auto around = viewer.session->scene().fixed.size();
    CHECK(around == Viewer(desktop, park, {}).session->scene().fixed.size());
    viewer.run(12, {on_time, idle});
    CHECK(viewer.here() == 4);
    CHECK(viewer.session->riders().count() == 4);
    CHECK(viewer.session->scene().fixed.size() == around);
    viewer.pick(Key::left);
    CHECK(viewer.here() == 8);
}

TEST_CASE("A park without room for riders is watched by frame time as it is without") {
    Chooser viewer(skatepark::Park{skatepark::testing::ground(1, 1)});
    viewer.run(7, {on_time, idle});
    viewer.run(7, {late, busy});
    CHECK(viewer.here() == 0);
    CHECK_FALSE(viewer.session->chosen());
    CHECK(viewer.shown("No room to ride"));
    viewer.tap(Key::space);
    viewer.click(desktop / 2);
    CHECK_FALSE(viewer.session->chosen());
    CHECK(viewer.unexplained() == 0);
}

TEST_CASE("At a steady 30 frames a second, as a phone saving power gives, four riders and the detail stay" *
          doctest::test_suite("long")) {
    Chooser viewer;
    std::size_t fewest = 4;
    viewer.run(45, [&fewest](std::size_t riders) {
        fewest = std::min(fewest, riders);
        return Pace{very_late, busy};
    });
    CHECK(fewest == 2);
    CHECK(viewer.here() == 4);
    CHECK(viewer.session->scene().resolution.scale == 1);
    CHECK(viewer.popped == 0);
    CHECK(viewer.lost == 0);
}
