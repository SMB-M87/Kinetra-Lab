#include "reversi/opponents.h"
#include "reversi/presentation/game_files.h"
#include "reversi/presentation/games_screen.h"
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
#include <chrono>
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

TEST_CASE("your games draw the board of each move, and both sides in the chart") {
    for (const auto &[width, height] : {std::array{1280, 800}, std::array{390, 844}, std::array{320, 568}}) {
        CAPTURE(width);
        kinetra::Runtime runtime("Reversi games", width, height);
        runtime.poll(false);
        runtime.reader().read_back(true);
        const auto store = std::make_shared<kinetra_lab::MemoryStore>();
        Match match({.seed = 1});
        while (match.turn() != Turn::over)
            match.play(testing::moves_of(match.position()).front());
        REQUIRE(keep_game(*store, saved_game(match, std::chrono::sys_seconds{})));
        const auto session = create_session({.seed = 4}, kinetra_lab::guide_memory(store, "reversi"));
        kinetra::SyntheticInput input;
        const auto frame = [&] {
            session->advance(1.0 / 60, input.next_frame(), runtime.camera);
            session->render(runtime);
        };
        frame();
        input.tap(kinetra::Key::g);
        frame();
        frame();
        REQUIRE(session->games());
        const GamesLayout places = games_layout(runtime.camera.viewport);
        const Layout board{.board = places.board};
        const auto board_matches = [&](const Position &position) {
            for (Square square = 0; square < square_count; ++square) {
                CAPTURE(int{square});
                const Vec2 cell = board.square(square).size;
                const Vec2 point = board.square(square).center() + Vec2{cell.x / 4, 0};
                const auto color = (position.of(Side::black) & square_bit(square)) != 0 ? board_color::black
                                   : (position.of(Side::white) & square_bit(square)) != 0
                                       ? board_color::white
                                       : board_color::square;
                CHECK(shows(runtime, point, color));
            }
        };
        const auto in_chart = [&](kinetra::Color color) {
            const ui::Rect area = places.chart;
            for (float y = area.top() + 20; y < area.bottom(); ++y)
                for (float x = area.left(); x < area.right(); ++x)
                    if (shows(runtime, {x, y}, color))
                        return true;
            return false;
        };
        board_matches(match.position());
        CHECK(in_chart(board_color::newest));
        CHECK(in_chart(theme().colors.accent));
        for (int step = 0; step < 10; ++step) {
            input.tap(kinetra::Key::left);
            frame();
            frame();
        }
        REQUIRE(session->games()->replay()->step() == match.moves().size() - 10);
        board_matches(session->games()->replay()->position());
    }
}
