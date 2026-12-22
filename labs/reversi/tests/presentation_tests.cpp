#include "reversi/opponents.h"
#include "reversi/presentation/layout.h"
#include "reversi/presentation/pace.h"
#include "reversi/presentation/session.h"
#include "reversi/presentation/theme.h"
#include "reversi/testing/positions.h"

#include "kinetra_lab/guide.h"

#include <kinetra/runtime/debug_menu.h>
#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/ui/draw.h>
#include <kinetra/view/synthetic_input.h>

#include <doctest/doctest.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <memory>

using namespace reversi;
namespace ui = kinetra::ui;
using kinetra::Vec2;
using reversi::testing::sq;

namespace {
bool shows(const kinetra::Runtime &runtime, Vec2 point, kinetra::Color color) {
    const auto pixel = runtime.reader().frame().pixel(static_cast<int>(point.x), static_cast<int>(point.y));
    const auto near = [](std::uint8_t value, float channel) {
        return std::abs(static_cast<float>(value) - (channel * 255)) <= 6;
    };
    return near(pixel[0], color.r) && near(pixel[1], color.g) && near(pixel[2], color.b);
}
}

TEST_CASE("the board shows its discs, its legal moves and the newest disc on a desktop and a phone") {
    for (const auto &[width, height] : {std::array{1280, 800}, std::array{390, 844}}) {
        CAPTURE(width);
        kinetra::Runtime runtime("Reversi board", width, height);
        runtime.poll(false);
        const Layout layout = layout_for(runtime.camera.viewport);
        const auto session = create_session({.seed = 4});
        kinetra::SyntheticInput input;
        runtime.reader().read_back(true);
        const auto frame = [&](double elapsed) {
            session->advance(elapsed, input.next_frame(), runtime.camera);
            session->render(runtime);
        };
        const auto middle = [&](const char *square) { return layout.square(sq(square)).center(); };
        const float side = layout.square(0).size.x;
        const auto ring_at = [&](const char *square) {
            bool found = false;
            for (float right = 0; right < side / 2; ++right)
                found = found || shows(runtime, middle(square) + Vec2{right, 0}, board_color::choice);
            return found;
        };
        frame(0);
        CHECK(shows(runtime, middle("d5"), board_color::square));
        frame(start_seconds);
        CHECK(shows(runtime, middle("d5"), board_color::black));
        CHECK(shows(runtime, middle("e4"), board_color::black));
        CHECK(shows(runtime, middle("d4"), board_color::white));
        CHECK(shows(runtime, middle("a1"), board_color::square));
        CHECK(shows(runtime, middle("h8"), board_color::square));
        for (const char *square : {"d3", "c4", "f5", "e6"}) {
            CAPTURE(square);
            CHECK(ring_at(square));
        }
        CHECK_FALSE(ring_at("c3"));

        input.touch_tap(1, middle("d3"));
        frame(1.0 / 60);
        CHECK(shows(runtime, middle("d3"), board_color::newest));
        CHECK(shows(runtime, middle("d4"), board_color::white));
        CHECK_FALSE(ring_at("c4"));
        const Vec2 beside{side / 4, 0};
        CHECK(shows(runtime, middle("d4") + beside, board_color::white));
        frame(first_flip_seconds + flip_seconds / 2 - 1.0 / 60);
        CHECK(shows(runtime, middle("d4") + beside, board_color::square));
        CHECK_FALSE(shows(runtime, middle("d4"), board_color::square));
        frame(flip_seconds / 2);
        CHECK(shows(runtime, middle("d4") + beside, board_color::black));
    }
}

TEST_CASE("calm mode draws the start and a turn in their steady form at once") {
    kinetra::Runtime runtime("Reversi calm", 1280, 800);
    runtime.poll(false);
    runtime.reader().read_back(true);
    const Layout layout = layout_for(runtime.camera.viewport);
    const auto memory = std::make_shared<kinetra_lab::GuideMemory>();
    memory->accessibility->calm = true;
    const auto session = create_session({.seed = 4}, memory);
    kinetra::SyntheticInput input;
    const auto frame = [&](double elapsed) {
        session->advance(elapsed, input.next_frame(), runtime.camera);
        session->render(runtime);
    };
    const auto middle = [&](const char *square) { return layout.square(sq(square)).center(); };
    const Vec2 edge{0.44f * layout.square(0).size.x, 0};
    frame(0);
    CHECK(shows(runtime, middle("d5"), board_color::black));
    CHECK(shows(runtime, middle("d4"), board_color::white));
    input.touch_tap(1, middle("d3"));
    frame(1.0 / 60);
    CHECK(shows(runtime, middle("d4"), board_color::black));
    CHECK(shows(runtime, middle("d4") + edge, board_color::newest));
    CHECK(shows(runtime, middle("d5") + edge, board_color::square));
    frame(turn_seconds(session->table().newest_turn()));
    CHECK(shows(runtime, middle("d4"), board_color::black));
    CHECK(shows(runtime, middle("d4") + edge, board_color::square));
}

TEST_CASE(
    "a hint frames its square, and the open view marks the chosen move, only while they are asked for") {
    for (const auto &[width, height] : {std::array{1280, 800}, std::array{390, 844}}) {
        CAPTURE(width);
        kinetra::Runtime runtime("Reversi insight", width, height);
        runtime.poll(false);
        runtime.reader().read_back(true);
        const Layout layout = layout_for(runtime.camera.viewport);
        const auto session = create_session({.seed = 4, .opponent = Opponent::minimax});
        kinetra::SyntheticInput input;
        const auto advance = [&](int frames) {
            for (int frame = 0; frame < frames; ++frame)
                session->advance(1.0 / 60, input.next_frame(), runtime.camera);
        };
        const auto drawn = [&](Square square, kinetra::Color color) {
            const ui::Rect place = layout.square(square);
            bool found = false;
            session->render(runtime);
            for (float x = place.left(); x < place.right(); ++x)
                for (const float y : {place.top() + 0.06f * place.size.y, place.bottom() - 5})
                    found = found || shows(runtime, {x, y}, color);
            return found;
        };
        const kinetra::Color hinted = theme().colors.warning, chosen = theme().colors.accent;
        advance(60);
        input.tap(kinetra::Key::h);
        int waited = 0;
        while (!session->insight().hint()) {
            REQUIRE(++waited < 1000);
            advance(1);
        }
        const Square hint = session->insight().hint()->answer.move.square;
        CHECK(drawn(hint, hinted));
        CHECK_FALSE(drawn(hint, chosen));
        input.tap(kinetra::Key::v).move_to({1, 1});
        advance(1);
        input.tap(kinetra::Key::v);
        advance(2);
        CHECK(session->insight().view() == View::your_moves);
        CHECK(drawn(hint, chosen));
        input.touch_tap(1, layout.square(hint).center());
        advance(1);
        CHECK_FALSE(drawn(hint, hinted));
        CHECK_FALSE(drawn(hint, chosen));
    }
}

TEST_CASE("every opponent's name fits its score with the count, as it is drawn on the smallest phone") {
    for (const auto &[width, height] : {std::array{1280, 800}, std::array{390, 844}, std::array{320, 568}}) {
        CAPTURE(width);
        kinetra::Runtime runtime("Reversi names", width, height);
        runtime.poll(false);
        const auto look = theme();
        const Layout layout = layout_for(runtime.camera.viewport);
        const float scale = kinetra::DebugMenu::scale(runtime.camera.viewport);
        const float count = ui::drawn_text_width(runtime, look, ui::TextRole::title, "64");
        for (const OpponentCard &card : opponent_cards) {
            CAPTURE(card.name);
            const float name = ui::drawn_text_width(runtime, look, ui::TextRole::small, card.name);
            const float disc = layout.opponent.size.y / 2;
            CHECK(disc + (3 * look.metrics.padding + name + count) * scale <= layout.opponent.size.x);
        }
    }
}
