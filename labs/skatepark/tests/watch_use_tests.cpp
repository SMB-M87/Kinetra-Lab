#include "watch_helpers.h"

#include "kinetra_lab/gif_button.h"

#include "skatepark/presentation/ride_screen.h"
#include "skatepark/presentation/rider_model.h"
#include "skatepark/watch_look.h"

#include <kinetra/simulation/geometry.h>
#include <kinetra/simulation/random.h>
#include <kinetra/view/input.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <random>
#include <set>
#include <vector>

using kinetra::Key;
using kinetra::Vec2;
using kinetra::Vec3;
using skatepark::Joint;
using skatepark::RideAction;
using skatepark::WatchAction;
using skatepark::WatchView;
using skatepark::testing::desktop;
using skatepark::testing::phone;
using skatepark::testing::phone_on_its_side;
using skatepark::testing::Player;
using skatepark::testing::Viewer;

namespace {

constexpr std::int64_t thumb = 1, other_finger = 2;

std::shared_ptr<kinetra_lab::GuideMemory> with_gif_button() {
    auto guide = std::make_shared<kinetra_lab::GuideMemory>();
    guide->gif = std::make_shared<kinetra_lab::GifPress>();
    return guide;
}

constexpr Vec2 stick_place{90, 740};

struct Flyer : Viewer {
    Flyer() : Viewer(phone) {
        stop();
        show(WatchView::free);
        touch.show_controls();
        touch.input.touch_down(thumb, stick_place);
        touch.frames(1);
        touch.input.touch_move(thumb, stick_place + Vec2{0, -12});
        touch.frames(2);
    }
};

std::optional<std::size_t> other_rider_in_sight(const Viewer &viewer) {
    const auto riders = viewer.session->seen();
    const Vec2 size = viewer.touch.camera.viewport;
    for (std::size_t rider = 0; rider < riders.size(); ++rider) {
        const auto at = viewer.eye().screen(riders[rider].body.at(Joint::chest));
        if (rider != viewer.session->chosen() && at && at->x > 20 && at->x < size.x - 20 && at->y > 90 &&
            at->y < size.y * 0.6f &&
            skatepark::rider_at(viewer.eye(), viewer.lent.place.scene, riders, *at, 0) == rider)
            return rider;
    }
    return std::nullopt;
}

std::size_t stop_with_another_rider_in_sight(Viewer &viewer) {
    std::optional<std::size_t> rider;
    for (int tries = 0; tries < 120 && !rider; ++tries) {
        if (tries > 0) {
            viewer.show(WatchView::drone);
            viewer.tap(Key::p);
            viewer.watch(0.5);
        }
        viewer.stop();
        viewer.show(WatchView::free);
        rider = other_rider_in_sight(viewer);
    }
    REQUIRE(rider);
    return *rider;
}

}

TEST_CASE("While the thumb flies, a tap of another finger chooses the rider under it") {
    Flyer viewer;
    std::optional<std::size_t> rider;
    for (int tries = 0; tries < 200 && !rider; ++tries) {
        viewer.touch.input.touch_down(other_finger, {200, 300});
        viewer.touch.frames(1);
        viewer.touch.input.touch_move(other_finger, {230, 300});
        viewer.touch.frames(1);
        viewer.touch.input.touch_up(other_finger);
        viewer.touch.frames(1);
        rider = other_rider_in_sight(viewer);
    }
    REQUIRE(rider);
    const auto at = *viewer.eye().screen(viewer.session->seen().at(*rider).body.at(Joint::chest));
    viewer.touch.input.touch_tap(other_finger, at);
    viewer.touch.frames();
    CHECK(viewer.session->chosen() == rider);
}

TEST_CASE("While the thumb flies, another finger presses the buttons") {
    Flyer viewer;
    const auto tap = [&](WatchAction action) {
        viewer.touch.input.touch_tap(other_finger, viewer.button(action));
        viewer.touch.frames();
    };
    REQUIRE(viewer.session->paused());
    REQUIRE(viewer.session->chosen() == 0);
    tap(WatchAction::pause);
    CHECK_FALSE(viewer.session->paused());
    tap(WatchAction::next);
    CHECK(viewer.session->chosen() == 1);
    tap(WatchAction::camera);
    CHECK(viewer.session->view() != WatchView::free);
    viewer.touch.input.touch_tap(other_finger, viewer.button(WatchAction::ride));
    viewer.touch.frames(1);
    CHECK(viewer.session->left());
}

TEST_CASE("CAMERA goes from the free camera to behind the rider while a key still flies") {
    for (const Key fly : {Key::w, Key::pad_up}) {
        CAPTURE(static_cast<int>(fly));
        Viewer viewer;
        viewer.show(WatchView::free);
        viewer.touch.input.press(fly);
        viewer.touch.frames(10);
        viewer.tap(Key::c);
        CHECK(viewer.session->view() == WatchView::behind);
        viewer.touch.input.release(fly);
        viewer.touch.frames(5);
        CHECK(viewer.session->view() == WatchView::behind);
        viewer.hold(fly, 0.2);
        CHECK(viewer.session->view() == WatchView::drone);
    }
}

TEST_CASE("While the thumb steers the ride, another finger opens WATCH") {
    Player player(phone);
    player.touch.show_controls();
    player.touch.input.touch_down(thumb, stick_place);
    player.touch.frames(1);
    player.touch.input.touch_move(thumb, stick_place + Vec2{0, -30});
    player.touch.frames(10);
    player.touch.input.touch_tap(other_finger, skatepark::button_rect(RideAction::watch, phone).center());
    player.touch.frames();
    CHECK(player.watching());
}

namespace {

constexpr auto gif_button = kinetra::SettingsOverlay::gif_cell(kinetra::GifButton::shown);

enum class Screen { ride, drone, free };
constexpr std::array screens{Screen::ride, Screen::drone, Screen::free};

struct Steerer : Player {
    Steerer(Screen screen, Vec2 viewport) : Steerer(screen, viewport, with_gif_button()) {}
    Steerer(Screen screen, Vec2 viewport, const std::shared_ptr<kinetra_lab::GuideMemory> &memory)
        : Player(viewport, memory), guide(memory), stick{90, viewport.y - 104} {
        if (screen != Screen::ride)
            tap(Key::v);
        if (screen == Screen::free)
            while (session->watch()->view() != WatchView::free)
                tap(Key::c);
        touch.show_controls();
        steer();
        touch.frames(10);
        REQUIRE(watching() == (screen != Screen::ride));
        REQUIRE(gifs() == 0);
    }

    void steer() {
        touch.input.touch_down(thumb, stick);
        touch.frames(2);
        touch.input.touch_move(thumb, stick + Vec2{12, -30});
        touch.frames(2);
    }
    void let_go() {
        touch.input.touch_up(thumb);
        touch.frames(2);
    }
    int gifs() const {
        int asked = 0;
        while (guide->gif->take())
            ++asked;
        return asked;
    }
    int gifs_in(int frames) {
        int asked = 0;
        for (int frame = 0; frame < frames; ++frame) {
            touch.frames(1);
            asked += gifs();
        }
        return asked;
    }
    void check_same_as(const Steerer &other) const {
        CHECK(session->rider().state() == other.session->rider().state());
        CHECK(session->paused() == other.session->paused());
        CHECK(session->view() == other.session->view());
        CHECK(session->build().open() == other.session->build().open());
        REQUIRE(watching() == other.watching());
        if (!watching())
            return;
        const auto &watch = *session->watch(), &same = *other.session->watch();
        CHECK(watch.view() == same.view());
        CHECK(watch.chosen() == same.chosen());
        CHECK(watch.paused() == same.paused());
        CHECK(kinetra::length(watch.eye().place - same.eye().place) == 0);
        CHECK(watch.eye().turn == same.eye().turn);
    }

    std::shared_ptr<kinetra_lab::GuideMemory> guide;
    Vec2 stick;
};

}

TEST_CASE(
    "While the thumb steers, a tap of another finger on GIF asks for one GIF, and the thumb steers on") {
    for (const auto screen : screens) {
        CAPTURE(static_cast<int>(screen));
        Steerer tapped(screen, phone), quiet(screen, phone);
        const auto placed = [&] {
            const auto *watch = tapped.session->watch();
            return watch ? watch->eye().place : tapped.session->rider().state().board.pose().position;
        };
        for (const auto &[held, part] : {std::pair{0, 0.1f}, {0, 0.95f}, {1, 0.5f}, {6, 0.5f}}) {
            CAPTURE(held);
            CAPTURE(part);
            const auto began = placed();
            tapped.touch.input.touch_down(
                other_finger, gif_button.corner + Vec2{gif_button.size.x * part, gif_button.size.y / 2});
            CHECK(tapped.gifs_in(held) == 0);
            tapped.touch.input.touch_up(other_finger);
            CHECK(tapped.gifs_in(8) == 1);
            CHECK(quiet.gifs_in(held + 8) == 0);
            tapped.check_same_as(quiet);
            CHECK(kinetra::length(placed() - began) > 0.001f);
        }
    }
}

TEST_CASE("The finger that steers asks for no GIF when it slides over the button or is let go there") {
    for (const auto screen : screens) {
        CAPTURE(static_cast<int>(screen));
        Steerer player(screen, phone);
        auto &input = player.touch.input;
        for (const bool company : {false, true}) {
            CAPTURE(company);
            if (company) {
                player.steer();
                input.touch_down(other_finger, {phone.x / 2, phone.y / 2});
                player.touch.frames(2);
            }
            int gifs = 0;
            for (const Vec2 to :
                 {gif_button.center(), gif_button.center() + Vec2{60, 40}, gif_button.center()}) {
                input.touch_move(thumb, to);
                gifs += player.gifs_in(3);
            }
            input.touch_up(thumb);
            CHECK(gifs + player.gifs_in(5) == 0);
        }
    }
}

TEST_CASE("While the thumb steers, a finger dragged from GIF or onto it asks for no GIF") {
    const Vec2 away{phone.x / 2, phone.y / 3};
    for (const auto screen : screens) {
        CAPTURE(static_cast<int>(screen));
        Steerer player(screen, phone);
        for (const bool onto : {false, true}) {
            CAPTURE(onto);
            player.touch.input.touch_down(other_finger, onto ? away : gif_button.center());
            int gifs = player.gifs_in(2);
            player.touch.input.touch_move(other_finger, onto ? gif_button.center() : away);
            gifs += player.gifs_in(2);
            player.touch.input.touch_up(other_finger);
            CHECK(gifs + player.gifs_in(5) == 0);
        }
    }
}

TEST_CASE("While the thumb steers, another finger between GIF and the button beside it never presses both") {
    for (const auto screen : {Screen::ride, Screen::drone}) {
        const Vec2 viewport{320, 568};
        const auto beside = screen == Screen::ride
                                ? skatepark::button_rect(RideAction::camera, viewport)
                                : skatepark::watch_button_rect(WatchAction::ride, viewport);
        REQUIRE(beside.center().y == doctest::Approx(gif_button.center().y));
        Steerer player(screen, viewport);
        int saved = 0, pressed = 0;
        for (float x = gif_button.left() + 1; x < beside.right(); x += 4) {
            CAPTURE(static_cast<int>(screen));
            CAPTURE(x);
            const auto view = player.session->view();
            player.touch.input.touch_tap(other_finger, {x, gif_button.center().y});
            const int gifs = player.gifs_in(3);
            const bool left = screen == Screen::drone && !player.watching();
            const bool other = left || player.session->view() != view;
            CHECK(gifs + static_cast<int>(other) <= 1);
            if (x < gif_button.right())
                CHECK(gifs == 1);
            if (x > beside.left())
                CHECK(other);
            saved += gifs;
            pressed += other;
            if (left) {
                player.let_go();
                player.tap(Key::v);
                REQUIRE(player.watching());
                player.touch.show_controls();
                player.steer();
            }
        }
        CHECK(saved >= 8);
        CHECK(pressed >= 8);
    }
}

TEST_CASE(
    "While the thumb steers, taps on GIF ask for none under the open settings, and later for one each") {
    for (const auto screen : screens) {
        CAPTURE(static_cast<int>(screen));
        Steerer player(screen, phone);
        player.tap(Key::control);
        player.touch.input.touch_tap(other_finger, gif_button.center());
        CHECK(player.gifs_in(5) == 0);
        player.tap(Key::control);
        for (int tap = 0; tap < 3; ++tap) {
            const auto sounds = player.session->sounds().size();
            player.touch.input.touch_tap(other_finger, gif_button.center());
            CHECK(player.gifs_in(5) == 1);
            CHECK(player.session->sounds().size() == sounds + 1);
        }
    }
}

TEST_CASE("Opening WATCH while crouching gives no pop afterwards") {
    Player player;
    player.touch.input.press(Key::space);
    player.touch.frames(10);
    REQUIRE(player.session->rider().state().stance == skatepark::Stance::crouching);
    player.tap(Key::v);
    REQUIRE(player.watching());
    player.touch.input.release(Key::space);
    player.touch.frames(5);
    CHECK(player.session->watch()->chosen() == 0);
    player.tap(Key::v);
    REQUIRE_FALSE(player.watching());
    player.touch.frames(60);
    CHECK(player.session->rider().state().pops == 0);
}

TEST_CASE("Opening WATCH with a controller gives no pop, whichever button of the three comes first") {
    for (const int between : {1, 5, 15}) {
        std::array order{Key::pad_a, Key::pad_b, Key::pad_up};
        std::ranges::sort(order);
        do {
            CAPTURE(between);
            CAPTURE(static_cast<int>(order[0]));
            CAPTURE(static_cast<int>(order[1]));
            CAPTURE(static_cast<int>(order[2]));
            Player player;
            player.touch.frames(10);
            for (const Key key : order) {
                player.touch.input.press(key);
                player.touch.frames(between);
            }
            REQUIRE(player.watching());
            CHECK(player.session->rider().state().pops == 0);
            for (const Key key : order) {
                player.touch.input.release(key);
                player.touch.frames(between);
            }
            CHECK(player.session->watch()->view() == WatchView::drone);
            CHECK(player.session->watch()->chosen() == 0);
            CHECK_FALSE(player.session->watch()->paused());
            player.tap(Key::v);
            REQUIRE_FALSE(player.watching());
            player.touch.frames(60);
            CHECK(player.session->rider().state().pops == 0);
        } while (std::ranges::next_permutation(order).found);
    }
}

TEST_CASE("What is still held when WATCH opens moves nothing until it is pressed again") {
    const auto opened = [](const std::vector<Key> &held) {
        Player player;
        for (const Key key : held)
            player.touch.input.press(key);
        player.touch.frames(5);
        player.tap(Key::v);
        REQUIRE(player.watching());
        player.tap(Key::p);
        player.touch.frames(20);
        return player;
    };
    const auto calm = opened({});
    const auto eye = calm.session->watch()->eye();
    const auto rows = calm.session->watch()->strip().size();
    for (const auto &held : {std::vector{Key::w}, std::vector{Key::a, Key::left}, std::vector{Key::e},
                             std::vector{Key::pad_up, Key::pad_b}}) {
        CAPTURE(static_cast<int>(held.front()));
        auto player = opened(held);
        CHECK(kinetra::length(player.session->watch()->eye().place - eye.place) < 0.05f);
        CHECK(player.session->watch()->strip().size() == rows);
        for (const Key key : held)
            player.touch.input.release(key);
        player.touch.frames(2);
        CHECK(player.session->watch()->view() == WatchView::drone);
        for (const Key key : held)
            player.touch.input.press(key);
        player.touch.frames(20);
        CHECK(kinetra::length(player.session->watch()->eye().place - eye.place) > 0.2f);
        CHECK(player.session->watch()->strip().size() < rows);
    }
}

TEST_CASE("The thumb that steered the ride does not move the drone, and chooses nobody when it lifts") {
    Player player(phone);
    player.touch.show_controls();
    player.touch.input.touch_down(thumb, stick_place);
    player.touch.frames(5);
    player.touch.input.touch_tap(other_finger, skatepark::button_rect(RideAction::watch, phone).center());
    player.touch.frames(5);
    REQUIRE(player.watching());
    const auto rows = player.session->watch()->strip().size();
    for (int step = 1; step <= 20; ++step) {
        player.touch.input.touch_move(thumb, stick_place + Vec2{3.f * static_cast<float>(step), 0});
        player.touch.frames(1);
    }
    player.touch.input.touch_up(thumb);
    player.touch.frames(2);
    CHECK(player.session->watch()->strip().size() == rows);
    CHECK(player.session->watch()->chosen() == 0);
    player.touch.input.touch_down(thumb, stick_place);
    player.touch.frames(1);
    player.touch.input.touch_move(thumb, stick_place + Vec2{60, 0});
    player.touch.frames(2);
    CHECK(player.session->watch()->strip().size() < rows);
}

TEST_CASE("CAMERA stays behind the rider while the thumb that flew still moves, until it is put down again") {
    Flyer viewer;
    viewer.touch.input.touch_tap(other_finger, viewer.button(WatchAction::camera));
    viewer.touch.frames();
    REQUIRE(viewer.session->view() == WatchView::behind);
    for (int step = 0; step < 20; ++step) {
        viewer.touch.frames(3);
        viewer.touch.input.touch_move(thumb, stick_place + Vec2{static_cast<float>(step), 0});
        viewer.touch.frames(1);
    }
    CHECK(viewer.session->view() == WatchView::behind);
    viewer.touch.input.touch_up(thumb);
    viewer.touch.frames(2);
    CHECK(viewer.session->view() == WatchView::behind);
    viewer.touch.input.touch_down(thumb, stick_place);
    viewer.touch.frames(1);
    viewer.touch.input.touch_move(thumb, stick_place + Vec2{60, 0});
    viewer.touch.frames(2);
    CHECK(viewer.session->view() == WatchView::drone);
}

TEST_CASE("GIF in WATCH saves one GIF and changes nothing else, by mouse and by finger") {
    const auto gif = kinetra::SettingsOverlay::gif_cell(kinetra::GifButton::shown);
    enum class Way { none, mouse, finger };
    for (const Vec2 viewport : {desktop, phone, Vec2{320, 568}})
        for (const auto view : {WatchView::drone, WatchView::free, WatchView::behind}) {
            CAPTURE(viewport.x);
            CAPTURE(static_cast<int>(view));
            const auto played = [&](Way way) {
                const auto guide = with_gif_button();
                auto player = std::make_unique<Player>(viewport, guide);
                player->tap(Key::v);
                REQUIRE(player->watching());
                while (player->session->watch()->view() != view)
                    player->tap(Key::c);
                auto &input = player->touch.input;
                for (const Vec2 at : {gif.center(), Vec2{gif.center().x, gif.bottom() - 1}}) {
                    if (way == Way::mouse)
                        input.move_to(at).press_button(kinetra::MouseButton::left);
                    if (way == Way::finger)
                        input.touch_down(3, at);
                    player->touch.frames(3);
                    if (way == Way::mouse)
                        input.release_button(kinetra::MouseButton::left);
                    if (way == Way::finger)
                        input.touch_up(3);
                    player->touch.frames(3);
                    CHECK(guide->gif->take() == (way != Way::none));
                    CHECK_FALSE(guide->gif->take());
                }
                return player;
            };
            const auto quiet = played(Way::none);
            for (const auto way : {Way::mouse, Way::finger}) {
                CAPTURE(static_cast<int>(way));
                const auto pressed = played(way);
                const auto *watch = pressed->session->watch();
                REQUIRE(watch);
                CHECK(watch->view() == view);
                CHECK(watch->chosen() == quiet->session->watch()->chosen());
                CHECK_FALSE(watch->paused());
                CHECK(kinetra::length(watch->eye().place - quiet->session->watch()->eye().place) < 0.001f);
                CHECK(watch->eye().turn == doctest::Approx(quiet->session->watch()->eye().turn));
                CHECK(kinetra::ui::unexplained(watch->explained(), watch->cards()).empty());
            }
        }
}

TEST_CASE("In WATCH on a narrow phone a finger between GIF and RIDE presses one of the two, never both") {
    const auto gif = kinetra::SettingsOverlay::gif_cell(kinetra::GifButton::shown);
    const auto guide = with_gif_button();
    Player player({320, 568}, guide);
    const auto ride = skatepark::watch_button_rect(WatchAction::ride, player.touch.camera.viewport);
    CHECK(ride.center().y == doctest::Approx(gif.center().y));
    int gifs = 0, rides = 0;
    for (float x = gif.left() + 1; x < ride.right(); x += 2) {
        CAPTURE(x);
        if (!player.watching())
            player.tap(Key::v);
        REQUIRE(player.watching());
        player.press({x, gif.center().y}, true);
        const bool saved = guide->gif->take();
        CHECK(saved == player.watching());
        gifs += saved;
        rides += !saved;
    }
    CHECK(gifs > 10);
    CHECK(rides > 10);
}

TEST_CASE("A press dragged from GIF turns no camera and chooses nobody") {
    for (const bool by_finger : {false, true}) {
        CAPTURE(by_finger);
        const auto played = [by_finger](bool dragged) {
            auto player = std::make_unique<Player>(phone, with_gif_button());
            player->tap(Key::v);
            player->tap(Key::p);
            REQUIRE(player->watching());
            const Vec2 from = kinetra::SettingsOverlay::gif_cell(kinetra::GifButton::shown).center();
            auto &input = player->touch.input;
            if (dragged) {
                if (by_finger)
                    input.touch_down(3, from);
                else
                    input.move_to(from).press_button(kinetra::MouseButton::left);
            }
            player->touch.frames(1);
            for (int step = 1; step <= 10; ++step) {
                const Vec2 at = from + Vec2{8.f * static_cast<float>(step), 30.f * static_cast<float>(step)};
                if (dragged && by_finger)
                    input.touch_move(3, at);
                else if (dragged)
                    input.move_to(at);
                player->touch.frames(1);
            }
            if (dragged) {
                if (by_finger)
                    input.touch_up(3);
                else
                    input.release_button(kinetra::MouseButton::left);
            }
            player->touch.frames(3);
            return player;
        };
        const auto quiet = played(false), pressed = played(true);
        CHECK(pressed->session->watch()->eye().turn == doctest::Approx(quiet->session->watch()->eye().turn));
        CHECK(pressed->session->watch()->eye().tilt == doctest::Approx(quiet->session->watch()->eye().tilt));
        CHECK(pressed->session->watch()->chosen() == quiet->session->watch()->chosen());
    }
}

TEST_CASE("Every button of WATCH clicks, RIDE too") {
    for (const auto action :
         {WatchAction::pause, WatchAction::next, WatchAction::camera, WatchAction::ride}) {
        CAPTURE(static_cast<int>(action));
        Player player;
        player.tap(Key::v);
        REQUIRE(player.session->sounds().empty());
        player.touch.input.move_to(skatepark::watch_button_rect(action, desktop).center()).click();
        player.touch.frames(1);
        CHECK(player.watching() == (action != WatchAction::ride));
        CHECK(player.session->sounds().size() == 1);
    }
}

TEST_CASE("A rider the camera is inside of is left out of the picture") {
    Viewer viewer;
    viewer.stop();
    viewer.show(WatchView::free);
    const auto all = viewer.session->scene().moving.size();
    int inside = 0;
    viewer.touch.input.press(Key::w);
    for (int frame = 0; frame < 600; ++frame) {
        const auto chest = viewer.session->seen().front().body.at(Joint::chest);
        viewer.touch.frames(1);
        const auto riders = viewer.session->seen();
        const bool fills = skatepark::rider_fills_the_view(viewer.session->eye().place, riders.front().body);
        CHECK((viewer.session->scene().moving.size() < all) == fills);
        inside += fills ? 1 : 0;
        if (kinetra::length(viewer.session->eye().place - chest) > 20)
            break;
    }
    CHECK(inside > 0);
}

TEST_CASE("The controller's way into WATCH and back does nothing else, in whatever order it is let go") {
    for (const auto &order :
         {std::array{Key::pad_up, Key::pad_a, Key::pad_b}, std::array{Key::pad_b, Key::pad_a, Key::pad_up},
          std::array{Key::pad_a, Key::pad_up, Key::pad_b}}) {
        CAPTURE(static_cast<int>(order[0]));
        Player player;
        const auto chord = [&] {
            for (const Key key : {Key::pad_b, Key::pad_a, Key::pad_up})
                player.touch.input.press(key);
            player.touch.frames(10);
            for (const Key key : order) {
                player.touch.input.release(key);
                player.touch.frames(2);
            }
            player.touch.frames(5);
        };
        chord();
        REQUIRE(player.watching());
        CHECK(player.session->watch()->view() == WatchView::drone);
        CHECK(player.session->watch()->chosen() == 0);
        CHECK_FALSE(player.session->watch()->paused());
        chord();
        REQUIRE_FALSE(player.watching());
        CHECK_FALSE(player.session->paused());
        CHECK(player.session->rider().state().pops == 0);
        CHECK(player.session->view() == skatepark::RideView::behind);
    }
}

TEST_CASE("A ride that was paused or seen on the map is still so after watching") {
    Player player;
    player.tap(Key::c);
    player.tap(Key::p);
    REQUIRE(player.session->view() == skatepark::RideView::map);
    REQUIRE(player.session->paused());
    player.tap(Key::v);
    REQUIRE(player.watching());
    CHECK_FALSE(player.session->watch()->paused());
    player.tap(Key::p);
    player.tap(Key::p);
    player.tap(Key::v);
    REQUIRE_FALSE(player.watching());
    CHECK(player.session->view() == skatepark::RideView::map);
    CHECK(player.session->paused());
}

TEST_CASE("A pause in WATCH does not pause the ride") {
    Player player;
    player.tap(Key::v);
    player.tap(Key::p);
    REQUIRE(player.session->watch()->paused());
    player.tap(Key::v);
    REQUIRE_FALSE(player.watching());
    CHECK_FALSE(player.session->paused());
}

TEST_CASE("Turning the phone keeps the rider in the picture and the buttons under the finger") {
    for (const auto view : {WatchView::drone, WatchView::behind}) {
        CAPTURE(static_cast<int>(view));
        Viewer viewer(phone);
        viewer.show(view);
        viewer.stop();
        viewer.watch(1);
        viewer.touch.camera.viewport = phone_on_its_side;
        viewer.watch(1);
        const auto at = viewer.eye().screen(viewer.session->seen().at(0).board.middle());
        REQUIRE(at);
        CHECK(std::abs(at->x - phone_on_its_side.x / 2) < phone_on_its_side.x / 4);
        CHECK(std::abs(at->y - phone_on_its_side.y / 2) < phone_on_its_side.y / 2);
        viewer.finger(viewer.button(WatchAction::next));
        CHECK(viewer.session->chosen() == 1);
        CHECK(viewer.session->view() == view);
    }
}

TEST_CASE("NEXT goes past every rider and back to the first, and each comes into the picture" *
          doctest::test_suite("long")) {
    Viewer viewer(desktop, skatepark::reference_park(), {.riders = 8});
    viewer.stop();
    for (const auto view : {WatchView::drone, WatchView::behind}) {
        viewer.show(view);
        const std::size_t riders = viewer.session->riders().count();
        REQUIRE(riders == 8);
        for (std::size_t turn = 1; turn <= riders; ++turn) {
            CAPTURE(static_cast<int>(view));
            CAPTURE(turn);
            viewer.tap(Key::space);
            viewer.watch(1.5);
            REQUIRE(viewer.session->chosen() == turn % riders);
            const auto at = viewer.eye().screen(viewer.session->seen().at(turn % riders).board.middle());
            REQUIRE(at);
            CHECK(std::abs(at->x - desktop.x / 2) < desktop.x / 4);
            CHECK(std::abs(at->y - desktop.y / 2) < desktop.y / 2);
        }
    }
}

TEST_CASE("While the settings are open a click in the picture and the keys change nothing in WATCH") {
    Viewer viewer;
    const auto rider = stop_with_another_rider_in_sight(viewer);
    viewer.watch(1);
    const auto at = *viewer.eye().screen(viewer.session->seen().at(rider).body.at(Joint::chest));
    const auto eye = viewer.session->eye();
    viewer.tap(Key::control);
    viewer.click(at);
    for (const Key key : {Key::c, Key::p, Key::v})
        viewer.tap(key);
    viewer.touch.input.scroll(5);
    viewer.watch(0.5);
    CHECK(viewer.session->chosen() == 0);
    CHECK(viewer.session->view() == WatchView::free);
    CHECK(viewer.session->paused());
    CHECK_FALSE(viewer.session->left());
    CHECK(kinetra::length(viewer.session->eye().place - eye.place) < 1e-3f);
    viewer.tap(Key::control);
    viewer.click(at);
    CHECK(viewer.session->chosen() == rider);
}

TEST_CASE("Losing the focus with B or the mouse held changes no camera and chooses nobody") {
    Viewer viewer;
    viewer.stop();
    viewer.touch.input.press(Key::pad_b);
    viewer.touch.frames(2);
    viewer.touch.input.lose_focus();
    viewer.touch.frames(5);
    CHECK(viewer.session->view() == WatchView::drone);
    const auto rider = stop_with_another_rider_in_sight(viewer);
    const auto at = *viewer.eye().screen(viewer.session->seen().at(rider).body.at(Joint::chest));
    viewer.touch.input.move_to(at).press_button(kinetra::MouseButton::left);
    viewer.touch.frames(2);
    viewer.touch.input.lose_focus();
    viewer.touch.frames(5);
    CHECK(viewer.session->chosen() == 0);
    viewer.click(at);
    CHECK(viewer.session->chosen() == rider);
}

TEST_CASE("The drone turns and zooms no farther than its limits, however much you ask") {
    const skatepark::Park park{skatepark::testing::ground(120, 120)};
    const auto place = skatepark::park_scene(park);
    skatepark::WatchCamera camera(park, place);
    const skatepark::Filmed filmed{.point = {0, 0, 1}, .ahead = {1, 0, 0}};
    const auto ask = [&](const skatepark::WatchControls &controls) {
        camera.advance(filmed, controls, 1.0 / 60, false, desktop);
        for (int frame = 0; frame < 240; ++frame)
            camera.advance(filmed, {}, 1.0 / 60, false, desktop);
    };
    const auto away = [&] { return kinetra::length(camera.view().place - filmed.point); };
    ask({.zoom = -500});
    CHECK(away() == doctest::Approx(skatepark::look::drone_reach.maximum).epsilon(0.01));
    ask({.zoom = 500});
    CHECK(away() == doctest::Approx(skatepark::look::drone_reach.minimum).epsilon(0.01));
    ask({.zoom = -5});
    ask({.drag = {0, 5000}});
    CHECK(camera.view().tilt == doctest::Approx(skatepark::look::drone_highest).epsilon(0.02));
    ask({.drag = {0, -5000}});
    CHECK(camera.view().tilt == doctest::Approx(skatepark::look::drone_lowest).epsilon(0.02));
    CHECK(camera.view().place.z > 0);
    CHECK(camera.shows() == WatchView::drone);
}

TEST_CASE("A long gap between two frames does not make the riders catch up") {
    Viewer viewer;
    viewer.watch(1);
    const auto before = viewer.session->riders().ticks();
    viewer.session->advance(10, viewer.touch.input.next_frame(), viewer.touch.camera);
    CHECK(viewer.session->riders().ticks() - before < 30);
    CHECK(viewer.session->riders().ticks() > before);
}

TEST_CASE("Watching in between changes nothing about the ride, not even in the middle of a jump") {
    std::vector<skatepark::RiderState> ends;
    for (const bool watches : {false, true}) {
        Player player;
        player.touch.input.press(Key::w);
        player.touch.frames(60);
        player.touch.input.release(Key::w);
        player.touch.input.press(Key::space);
        player.touch.frames(20);
        player.touch.input.release(Key::space);
        const auto in_the_air = [&] { return player.session->rider().state().air_seconds > 0; };
        for (int frame = 0; frame < 60 && !in_the_air(); ++frame)
            player.touch.frames(1);
        REQUIRE(in_the_air());
        if (watches) {
            player.touch.input.tap(Key::v);
            player.touch.frames(1);
            REQUIRE(player.watching());
            player.touch.frames(50);
            player.touch.input.tap(Key::v);
            player.touch.frames(1);
            REQUIRE_FALSE(player.watching());
        }
        player.touch.frames(90);
        ends.push_back(player.session->rider().state());
    }
    CHECK(ends[1].ticks == ends[0].ticks);
    CHECK(ends[1].board.position == ends[0].board.position);
    CHECK(ends[1].pops == ends[0].pops);
    CHECK(ends[1].falls == ends[0].falls);
}

TEST_CASE("The launcher is reached from WATCH as from the ride") {
    Player player;
    player.tap(Key::v);
    REQUIRE(player.watching());
    player.tap(Key::control);
    REQUIRE(player.touch.shows("skatepark.settings.launcher"));
    for (const auto &entry : player.session->explained().entries())
        if (entry.card == "skatepark.settings.launcher") {
            player.touch.input.move_to(entry.rect.center()).click();
            break;
        }
    kinetra::SessionRequest asked{};
    for (int frame = 0; frame < 3 && asked == kinetra::SessionRequest::none; ++frame) {
        player.touch.frames(1);
        asked = player.session->request();
    }
    CHECK(asked != kinetra::SessionRequest::none);
}

TEST_CASE("In calm mode the drone is at once at the next rider, else it glides there") {
    for (const bool calm : {false, true}) {
        CAPTURE(calm);
        const auto memory = std::make_shared<kinetra_lab::GuideMemory>();
        memory->accessibility->calm = calm;
        skatepark::testing::Lent lent(skatepark::testing::watched_park());
        const auto session = skatepark::create_watch(lent.watched(), memory, {.riders = 3});
        kinetra_lab::testing::TouchSession touch{*session, {}};
        touch.camera.viewport = desktop;
        touch.input.tap(Key::p);
        touch.frames(60);
        const auto before = session->eye().place;
        touch.input.tap(Key::space);
        touch.frames(1);
        REQUIRE(session->chosen() == 1);
        const auto at_once = session->eye().place;
        touch.frames(240);
        const auto after = session->eye().place;
        const float whole = kinetra::length(after - before), left = kinetra::length(after - at_once);
        REQUIRE(whole > 1);
        CHECK((left < whole * 0.1f) == calm);
        CHECK((left > whole * 0.5f) == !calm);
    }
}

TEST_CASE("The drone comes back as far away as you left it, after the other two cameras") {
    Viewer viewer;
    viewer.stop();
    viewer.touch.input.scroll(-6);
    viewer.watch(2);
    const auto away = [&] {
        return kinetra::length(viewer.session->eye().place - viewer.session->seen().at(0).board.middle());
    };
    const float before = away();
    REQUIRE(before > skatepark::look::drone_away * 1.2f);
    viewer.tap(Key::c);
    viewer.watch(0.5);
    viewer.tap(Key::c);
    viewer.watch(0.5);
    viewer.tap(Key::c);
    viewer.watch(3);
    REQUIRE(viewer.session->view() == WatchView::drone);
    CHECK(away() == doctest::Approx(before).epsilon(0.1));
}

TEST_CASE("Letting go of a pinch chooses nobody and turns nothing") {
    Viewer viewer;
    const auto rider = stop_with_another_rider_in_sight(viewer);
    viewer.touch.show_controls();
    const auto at = *viewer.eye().screen(viewer.session->seen().at(rider).body.at(Joint::chest));
    viewer.touch.input.touch_down(3, {at.x, at.y}).touch_down(4, {at.x, at.y + 150});
    viewer.touch.frames(2);
    viewer.touch.input.touch_up(4);
    viewer.touch.frames(2);
    const float turn = viewer.session->eye().turn;
    viewer.touch.input.touch_up(3);
    viewer.touch.frames(3);
    CHECK(viewer.session->chosen() == 0);
    CHECK(viewer.session->eye().turn == doctest::Approx(turn));
}

TEST_CASE("A finger reaches farther beside a rider than the mouse, and as far on a denser screen") {
    struct Reach {
        bool by_finger;
        float density, beside;
        bool chooses;
    };
    for (const auto &[by_finger, density, beside, chooses] :
         {Reach{false, 1, 4, true}, Reach{false, 1, 15, false}, Reach{true, 1, 15, true},
          Reach{true, 1, 36, false}, Reach{true, 2, 36, true}, Reach{true, 2, 64, false}}) {
        CAPTURE(by_finger);
        CAPTURE(density);
        CAPTURE(beside);
        Viewer viewer;
        const auto rider = stop_with_another_rider_in_sight(viewer);
        const auto riders = viewer.session->seen();
        const auto under = [&](Vec2 pixel) {
            return skatepark::rider_at(viewer.eye(), viewer.lent.place.scene, riders, pixel, 0);
        };
        Vec2 edge = *viewer.eye().screen(riders.at(rider).body.at(Joint::head));
        while (under(edge) == rider)
            edge.y -= 1;
        const Vec2 at = edge - Vec2{0, beside};
        REQUIRE_FALSE(under(at));
        if (by_finger)
            viewer.touch.input.touch_tap(3, at);
        else
            viewer.touch.input.move_to(at).click();
        for (int frame = 0; frame < 3; ++frame) {
            auto input = viewer.touch.input.next_frame();
            input.density = density;
            viewer.session->advance(1.0 / 60, input, viewer.touch.camera);
        }
        CHECK((viewer.session->chosen() == rider) == chooses);
    }
}

TEST_CASE("Whatever keys, fingers and window come, watching keeps a rider chosen and its camera in the open" *
          doctest::test_suite("long")) {
    constexpr std::array keys{Key::space, Key::space, Key::pad_a,  Key::c,        Key::c,
                              Key::p,     Key::f,     Key::w,      Key::w,        Key::s,
                              Key::a,     Key::left,  Key::up,     Key::down,     Key::q,
                              Key::e,     Key::pad_b, Key::pad_up, Key::pad_left, Key::pad_down};
    constexpr std::array sizes{desktop, phone, phone_on_its_side, Vec2{1, 1}, Vec2{320, 568}};
    std::mt19937 random(262);
    const auto one_of = [&random](std::size_t count) {
        return static_cast<std::size_t>(kinetra::uniform_index(random, static_cast<int>(count)));
    };
    Viewer viewer;
    auto &input = viewer.touch.input;
    std::array<bool, 3> fingers{};
    float closest = 1;
    std::array<int, 3> views{};
    std::array<int, skatepark::look::rider_choices.front()> chosen{};
    std::set<Key> down;
    bool mouse = false;
    for (int frame = 0; frame < 4000; ++frame) {
        const Vec2 size = viewer.touch.camera.viewport;
        const float x = kinetra::uniform_unit(random), y = kinetra::uniform_unit(random);
        const Vec2 at{x * size.x, y * size.y};
        const auto finger = one_of(fingers.size());
        const auto id = static_cast<std::int64_t>(finger);
        const Key key = keys[one_of(keys.size())];
        switch (one_of(16)) {
        case 0:
        case 1:
            if (down.erase(key) > 0) {
                input.release(key);
            } else {
                input.press(key);
                down.insert(key);
            }
            break;
        case 2:
            fingers[finger] ? input.touch_up(id) : input.touch_down(id, at);
            fingers[finger] = !fingers[finger];
            break;
        case 3:
            if (fingers[finger])
                input.touch_move(id, at);
            break;
        case 4:
            input.move_to(at);
            mouse ? input.release_button(kinetra::MouseButton::left)
                  : input.press_button(kinetra::MouseButton::left);
            mouse = !mouse;
            break;
        case 5:
            input.scroll(8 * kinetra::uniform_signed_unit(random));
            break;
        case 6:
            if (one_of(20) == 0) {
                input.lose_focus();
                fingers = {};
                down.clear();
                mouse = false;
            }
            break;
        case 7:
            if (one_of(20) == 0)
                viewer.touch.camera.viewport = sizes[one_of(sizes.size())];
            break;
        default:
            break;
        }
        viewer.touch.frames(1);
        REQUIRE(viewer.session->chosen());
        REQUIRE(*viewer.session->chosen() < viewer.session->riders().count());
        const auto place = viewer.session->eye().place;
        REQUIRE(kinetra::finite(place));
        closest = std::min(closest, skatepark::testing::room_around(viewer.lent.place.scene, place));
        ++views.at(static_cast<std::size_t>(viewer.session->view()));
        ++chosen.at(*viewer.session->chosen());
    }
    for (std::size_t each = 0; each < 3; ++each) {
        CAPTURE(each);
        CHECK(views.at(each) > 0);
        CHECK(chosen.at(each) > 100);
    }
    CHECK(closest < 1);
    CHECK(closest > skatepark::look::camera_radius * 0.45f);
}
