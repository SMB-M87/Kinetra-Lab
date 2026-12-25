#include "parks_player.h"

#include "skatepark/presentation/ride_screen.h"
#include "skatepark/presentation/watch_screen.h"
#include "skatepark/presentation/watch_session.h"

#include <kinetra/runtime/settings_view.h>
#include <kinetra/view/gestures.h>
#include <kinetra/view/ui/touch_target.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <tuple>
#include <utility>
#include <vector>

using kinetra::Key;
using kinetra::Vec2;
using skatepark::ParksButton;
using skatepark::ParksPage;
using skatepark::RideAction;
using skatepark::RideView;
using skatepark::WatchAction;
using skatepark::testing::ParksPlayer;
using skatepark::testing::phone;
using skatepark::testing::small_phone;
using skatepark::testing::Way;

namespace {

constexpr auto gif = kinetra::SettingsOverlay::gif_cell(kinetra::GifButton::shown);
constexpr std::int64_t thumb = 1, other_finger = 2, third_finger = 3;

enum class Place { ride, watch, build, parks };
constexpr std::array places{Place::ride, Place::watch, Place::build, Place::parks};

struct Hands : ParksPlayer {
    explicit Hands(Place where, Vec2 viewport = phone) : ParksPlayer(Way::finger, viewport) {
        REQUIRE(session->build().open());
        if (where == Place::ride || where == Place::watch)
            tap(Key::b);
        if (where == Place::watch)
            tap(Key::v);
        if (where == Place::parks)
            open_parks();
        else
            touch.show_controls();
        touch.frames(20);
        REQUIRE(session->build().open() == (where == Place::build || where == Place::parks));
        REQUIRE((session->watch() != nullptr) == (where == Place::watch));
        REQUIRE(gifs(1) == 0);
    }

    int gifs(int frames) {
        int asked = 0;
        for (int frame = 0; frame < frames; ++frame) {
            touch.frames(1);
            asked += guide->gif->take();
            CHECK_FALSE(guide->gif->take());
        }
        return asked;
    }
    int gifs_at(float density) {
        auto given = touch.input.next_frame();
        given.density = density;
        session->advance(touch.step, given, touch.camera);
        return guide->gif->take();
    }
    Vec2 rest() const { return {90, touch.camera.viewport.y - 104}; }
    void steer() {
        touch.input.touch_down(thumb, rest());
        touch.frames(2);
        touch.input.touch_move(thumb, rest() + Vec2{12, -30});
        touch.frames(2);
    }
    Vec2 button(RideAction action) const {
        return skatepark::button_rect(action, touch.camera.viewport).center();
    }
    Vec2 button(WatchAction action) const {
        return skatepark::watch_button_rect(action, touch.camera.viewport).center();
    }
    int tapped(Vec2 at) {
        touch.input.touch_tap(other_finger, at);
        return gifs(4);
    }
};

}

TEST_CASE("GIF counts one tap whichever finger came down first and whichever is lifted first") {
    enum class Step { thumb_down, thumb_up, gif_down, gif_up, frame };
    using enum Step;
    const std::array<std::vector<Step>, 6> orders{{
        {gif_down, frame, thumb_down, frame, gif_up, frame, thumb_up},
        {gif_down, frame, thumb_down, frame, thumb_up, frame, gif_up},
        {thumb_down, frame, gif_down, frame, thumb_up, frame, gif_up},
        {thumb_down, frame, gif_down, frame, thumb_up, gif_up},
        {thumb_down, frame, thumb_up, gif_down, gif_up},
        {gif_down, gif_up, thumb_down, frame, thumb_up},
    }};
    for (const auto where : places) {
        CAPTURE(int(where));
        Hands hands(where);
        const Vec2 rest = where == Place::parks ? Vec2{phone.x / 2, phone.y - 8} : hands.rest();
        for (std::size_t order = 0; order < orders.size(); ++order) {
            CAPTURE(order);
            int asked = 0;
            for (const auto step : orders[order]) {
                if (step == thumb_down)
                    hands.touch.input.touch_down(thumb, rest);
                if (step == thumb_up)
                    hands.touch.input.touch_up(thumb);
                if (step == gif_down)
                    hands.touch.input.touch_down(other_finger, gif.center());
                if (step == gif_up)
                    hands.touch.input.touch_up(other_finger);
                if (step == frame)
                    asked += hands.gifs(2);
            }
            CHECK(asked + hands.gifs(6) == 1);
        }
    }
}

TEST_CASE("While the thumb steers, GIF and the buttons beside it each answer their own tap, in turn") {
    Hands hands(Place::ride);
    hands.steer();
    const auto &session = *hands.session;
    CHECK(hands.tapped(gif.center()) == 1);
    CHECK(session.view() == RideView::behind);
    CHECK_FALSE(session.paused());
    CHECK(hands.tapped(hands.button(RideAction::camera)) == 0);
    const auto view = session.view();
    CHECK(view != RideView::behind);
    CHECK(hands.tapped(gif.center()) == 1);
    CHECK(session.view() == view);
    CHECK(hands.tapped(hands.button(RideAction::pause)) == 0);
    CHECK(session.paused());
    CHECK(hands.tapped(gif.center()) == 1);
    CHECK(session.paused());
    CHECK(hands.tapped(hands.button(RideAction::pause)) == 0);
    CHECK_FALSE(session.paused());

    CHECK(hands.tapped(hands.button(RideAction::watch)) == 0);
    REQUIRE(session.watch() != nullptr);
    const auto &watch = *session.watch();
    const auto camera = watch.view();
    CHECK(hands.tapped(gif.center()) == 1);
    CHECK(hands.tapped(hands.button(WatchAction::camera)) == 0);
    const auto next = watch.view();
    CHECK(next != camera);
    CHECK(hands.tapped(gif.center()) == 1);
    CHECK(watch.view() == next);
    CHECK(hands.tapped(hands.button(WatchAction::pause)) == 0);
    CHECK(watch.paused());
    CHECK(hands.tapped(gif.center()) == 1);
    CHECK(watch.paused());
    CHECK(hands.tapped(hands.button(WatchAction::ride)) == 0);
    REQUIRE(session.watch() == nullptr);
    CHECK(hands.tapped(gif.center()) == 1);
    CHECK_FALSE(session.build().open());
}

TEST_CASE("While the thumb steers, a finger on GIF may move as far as a tap may, on any screen density") {
    for (const auto where : {Place::ride, Place::watch}) {
        CAPTURE(int(where));
        Hands hands(where);
        hands.steer();
        auto &input = hands.touch.input;
        for (const float density : {1.f, 2.f, 3.f}) {
            const float still = kinetra::GestureThresholds{}.tap_slop_at(density);
            for (const auto &[farthest, back, expected] : {std::tuple{still - 0.5f, false, 1},
                                                           {still - 0.5f, true, 1},
                                                           {still + 0.5f, false, 0},
                                                           {still + 0.5f, true, 0}}) {
                CAPTURE(density);
                CAPTURE(farthest);
                CAPTURE(back);
                input.touch_down(other_finger, gif.center());
                int asked = hands.gifs_at(density);
                input.touch_move(other_finger, gif.center() + Vec2{0, farthest});
                asked += hands.gifs_at(density);
                if (back)
                    input.touch_move(other_finger, gif.center());
                asked += hands.gifs_at(density);
                input.touch_up(other_finger);
                asked += hands.gifs_at(density);
                asked += hands.gifs_at(density);
                CHECK(asked == expected);
            }
        }
    }
}

TEST_CASE("With POP held and the thumb on the stick, a third finger on GIF saves one and pops nothing") {
    const auto ridden = [](bool with_gif) {
        auto hands = std::make_unique<Hands>(Place::ride);
        hands->steer();
        hands->touch.frames(20);
        const auto &entries = hands->session->explained().entries();
        const auto pop = std::ranges::find(entries, "skatepark.hud.pop", &kinetra::ui::ExplainEntry::card);
        REQUIRE(pop != entries.end());
        hands->touch.input.touch_down(other_finger, pop->rect.center());
        hands->touch.frames(6);
        const auto &state = hands->session->rider().state();
        const auto pops = state.pops;
        if (with_gif)
            hands->touch.input.touch_down(third_finger, gif.center());
        int asked = hands->gifs(3);
        if (with_gif)
            hands->touch.input.touch_up(third_finger);
        asked += hands->gifs(3);
        CHECK(asked == int(with_gif));
        CHECK(state.pops == pops);
        CHECK(state.stance == skatepark::Stance::crouching);
        hands->touch.input.touch_up(other_finger);
        CHECK(hands->gifs(6) == 0);
        CHECK(state.pops == pops + 1);
        return hands;
    };
    const auto quiet = ridden(false), tapped = ridden(true);
    CHECK(tapped->session->rider().state() == quiet->session->rider().state());
}

TEST_CASE(
    "In BUILD a tap on GIF beside a finger that drags or two that zoom saves one and disturbs neither") {
    const auto built = [](bool with_gif) {
        auto hands = std::make_unique<Hands>(Place::build);
        auto &input = hands->touch.input;
        const auto &build = hands->session->build();
        const auto park = hands->session->park();
        const auto tool = build.tool();
        std::vector<Vec2> markers;
        std::vector<float> heights;
        const auto played = [&](int fingers) {
            const Vec2 one{120, 300}, two{230, 300};
            if (with_gif)
                input.touch_down(third_finger, gif.center());
            hands->touch.frames(1);
            input.touch_down(thumb, one);
            if (fingers == 2)
                input.touch_down(other_finger, two);
            int asked = 0;
            for (int step = 1; step <= 24; ++step) {
                const float by = 3.f * static_cast<float>(step);
                input.touch_move(thumb, one + Vec2{-by, by});
                if (fingers == 2)
                    input.touch_move(other_finger, two + Vec2{by, -by});
                if (with_gif && step == 12)
                    input.touch_up(third_finger);
                asked += hands->gifs(1);
                markers.push_back(build.marker());
                heights.push_back(build.eye(phone).view().place.z);
            }
            CHECK(asked == int(with_gif));
            input.touch_up(thumb);
            if (fingers == 2)
                input.touch_up(other_finger);
            CHECK(hands->gifs(5) == 0);
        };
        const auto began = build.marker();
        played(1);
        CHECK(kinetra::length(build.marker() - began) > 0.5f);
        const float height = heights.back();
        played(2);
        CHECK(std::abs(heights.back() - height) > 0.2f);
        CHECK(hands->session->park() == park);
        CHECK(build.tool() == tool);
        CHECK(build.open());
        return std::pair{markers, heights};
    };
    CHECK(built(true) == built(false));
}

TEST_CASE("In YOUR PARKS a tap on GIF beside a resting finger saves one and changes nothing on any page") {
    for (const Vec2 viewport : {phone, small_phone}) {
        CAPTURE(viewport.x);
        Hands hands(Place::build, viewport);
        hands.build_something();
        const auto park = hands.session->park();
        hands.open_parks();
        const auto saves_one = [&](ParksPage page) {
            CAPTURE(int(page));
            REQUIRE(hands.parks().page() == page);
            const auto selected = hands.parks().selected();
            const auto files = hands.store->entries().size();
            const auto &cells = hands.picture().cells;
            REQUIRE_FALSE(cells.empty());
            const std::vector<Vec2> rests{cells.front().rect.center(), cells.back().rect.center()};
            for (const Vec2 rest : rests) {
                hands.touch.input.touch_down(thumb, rest);
                hands.touch.frames(2);
                CHECK(hands.tapped(gif.center()) == 1);
                hands.touch.input.touch_move(thumb, {viewport.x / 2, viewport.y - 4});
                hands.touch.frames(2);
                hands.touch.input.touch_up(thumb);
                CHECK(hands.gifs(4) == 0);
            }
            CHECK(hands.parks().page() == page);
            CHECK(hands.parks().selected() == selected);
            CHECK(hands.store->entries().size() == files);
            CHECK(hands.session->park() == park);
            CHECK(hands.session->request() == kinetra::SessionRequest::none);
        };
        saves_one(ParksPage::list);
        hands.press(ParksButton::back);
        hands.leave();
        saves_one(ParksPage::question);
    }
}

TEST_CASE("In explain mode GIF answers another finger as it answers one alone, and explaining goes on") {
    for (const auto where : {Place::ride, Place::watch, Place::build}) {
        CAPTURE(int(where));
        Hands hands(where);
        hands.touch.tap_help();
        REQUIRE(hands.session->explaining());
        const int alone = hands.tapped(gif.center());
        hands.touch.input.touch_down(thumb, hands.rest());
        hands.touch.frames(2);
        CHECK(hands.tapped(gif.center()) == alone);
        CHECK(hands.session->explaining());
        hands.touch.input.touch_up(thumb);
        hands.touch.frames(3);
        hands.touch.tap_help();
        REQUIRE_FALSE(hands.session->explaining());
        hands.steer();
        CHECK(hands.tapped(gif.center()) == 1);
    }
}

TEST_CASE("Without a GIF button another finger at its place does nothing while the thumb steers") {
    const auto window = ParksPlayer::memory(std::make_shared<skatepark::testing::MoodyStore>());
    for (const auto &guide :
         {std::shared_ptr<kinetra_lab::GuideMemory>{}, kinetra_lab::preview_memory(window)}) {
        const auto played = [&](bool tapped) {
            auto session = skatepark::create_session(skatepark::testing::field(),
                                                     skatepark::testing::field_start, guide);
            kinetra_lab::testing::TouchSession touch{*session, {}};
            touch.camera.viewport = phone;
            touch.frames();
            touch.show_controls();
            touch.input.touch_down(thumb, {90, phone.y - 104});
            touch.frames(2);
            touch.input.touch_move(thumb, {102, phone.y - 134});
            touch.frames(4);
            for (int screen = 0; screen < 2; ++screen) {
                if (tapped)
                    touch.input.touch_tap(other_finger, gif.center());
                touch.frames(6);
                CHECK((session->watch() != nullptr) == (screen == 1));
                touch.input.tap(Key::v);
                touch.frames(3);
            }
            CHECK(session->watch() == nullptr);
            CHECK_FALSE(session->build().open());
            CHECK_FALSE(session->paused());
            CHECK(session->view() == RideView::behind);
            return session->rider().state();
        };
        CHECK(played(true) == played(false));
        CHECK_FALSE(window->gif->take());
    }
}

TEST_CASE("Two fingers that tap GIF and PAUSE in one frame while the thumb steers get both") {
    for (const auto where : {Place::ride, Place::watch}) {
        CAPTURE(int(where));
        Hands hands(where);
        hands.steer();
        const Vec2 pause =
            where == Place::ride ? hands.button(RideAction::pause) : hands.button(WatchAction::pause);
        hands.touch.input.touch_down(other_finger, gif.center()).touch_down(third_finger, pause);
        CHECK(hands.gifs(2) == 0);
        hands.touch.input.touch_up(other_finger).touch_up(third_finger);
        CHECK(hands.gifs(4) == 1);
        CHECK((where == Place::ride ? hands.session->paused() : hands.session->watch()->paused()));
    }
}

TEST_CASE("A tap between GIF and the button beside it leaves PAUSE its press in the same frame") {
    constexpr float density = 2, near = kinetra::min_touch_target * density;
    Hands hands(Place::ride, small_phone);
    for (const bool rides : {true, false}) {
        CAPTURE(rides);
        if (!rides)
            hands.tap(Key::v);
        REQUIRE((hands.session->watch() == nullptr) == rides);
        const auto beside = rides ? skatepark::button_rect(RideAction::camera, small_phone)
                                  : skatepark::watch_button_rect(WatchAction::ride, small_phone);
        const Vec2 pause = rides ? hands.button(RideAction::pause) : hands.button(WatchAction::pause);
        const auto paused = [&] {
            return rides ? hands.session->paused() : hands.session->watch()->paused();
        };
        const Vec2 between{(gif.right() + beside.left()) / 2, gif.center().y};
        REQUIRE(kinetra::ui::touch_target(gif, near).contains(between));
        REQUIRE(kinetra::ui::touch_target(beside, near).contains(between));
        for (const bool gif_first : {true, false}) {
            CAPTURE(gif_first);
            const bool before = paused();
            hands.touch.input.touch_down(other_finger, gif_first ? between : pause)
                .touch_down(third_finger, gif_first ? pause : between)
                .touch_up(other_finger)
                .touch_up(third_finger);
            CHECK(hands.gifs_at(density) + hands.gifs(2) == 1);
            REQUIRE((hands.session->watch() == nullptr) == rides);
            CHECK(paused() != before);
            CHECK(hands.session->view() == RideView::behind);
        }
    }
}

TEST_CASE("Two quick taps in one frame, on GIF and on PAUSE, each get their answer whichever is last") {
    Hands hands(Place::ride);
    const Vec2 pause = hands.button(RideAction::pause);
    for (const bool gif_first : {true, false}) {
        CAPTURE(gif_first);
        const bool before = hands.session->paused();
        hands.touch.input.touch_tap(other_finger, gif_first ? gif.center() : pause)
            .touch_tap(third_finger, gif_first ? pause : gif.center());
        CHECK(hands.gifs(3) == 1);
        CHECK(hands.session->paused() != before);
    }
}
