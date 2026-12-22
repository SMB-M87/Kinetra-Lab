#include "reversi/presentation/layout.h"

#include <kinetra/runtime/debug_menu.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/view/gestures.h>

#include <doctest/doctest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

using namespace reversi;
using kinetra::Vec2;
using kinetra::ui::Rect;

namespace {
constexpr std::array<Vec2, 9> windows{{{1280, 800},
                                       {1920, 1080},
                                       {2560, 1440},
                                       {960, 540},
                                       {390, 844},
                                       {320, 568},
                                       {844, 390},
                                       {768, 1024},
                                       {700, 700}}};

bool overlap(Rect a, Rect b) {
    return a.left() < b.right() && b.left() < a.right() && a.top() < b.bottom() && b.top() < a.bottom();
}
}

TEST_CASE("the board is square, whole and on the screen, and nothing lies over anything else") {
    for (const Vec2 window : windows) {
        CAPTURE(window.x);
        CAPTURE(window.y);
        const Layout layout = layout_for(window);
        CHECK(layout.board.size.x == layout.board.size.y);
        CHECK(layout.square(0).size.x == std::floor(layout.square(0).size.x));
        const std::array parts{layout.board,      layout.human,   layout.opponent,    layout.status,
                               layout.insight,    layout.hint,    layout.look_inside, layout.new_game,
                               layout.swap_color, layout.give_up, layout.take_back};
        for (std::size_t one = 0; one < parts.size(); ++one) {
            CAPTURE(one);
            CHECK(parts[one].left() >= 0);
            CHECK(parts[one].top() >= kinetra::SettingsOverlay::toolbar_height);
            CHECK(parts[one].right() <= window.x);
            CHECK(parts[one].bottom() <= window.y);
            for (std::size_t other = one + 1; other < parts.size(); ++other) {
                CAPTURE(other);
                CHECK_FALSE(overlap(parts[one], parts[other]));
            }
        }
        for (const Rect button : {layout.hint, layout.look_inside, layout.new_game, layout.swap_color,
                                  layout.give_up, layout.take_back}) {
            CHECK(button.size.x >= kinetra::min_touch_target);
            CHECK(button.size.y >= kinetra::min_touch_target);
        }
    }
}

TEST_CASE("a desktop has the panel beside the board, a phone held upright above and below it") {
    const Layout desktop = layout_for({1280, 800});
    CHECK(desktop.beside);
    CHECK(desktop.board.size.y >= 0.9f * 800);
    CHECK(desktop.insight.size.x >= 300);
    CHECK(desktop.insight.size.y >= 400);
    const Layout phone = layout_for({390, 844});
    CHECK_FALSE(phone.beside);
    CHECK(phone.board.size.x >= 0.9f * 390);
    CHECK(phone.square(0).size.x >= kinetra::min_touch_target);
    CHECK(phone.insight.size.y >= 115);
    CHECK(layout_for({844, 390}).beside);
}

TEST_CASE("the ladder shows every opponent in the usual windows, and never less than the one you play") {
    const auto lines = [](Vec2 window) {
        return ladder_lines_in(layout_for(window).insight, kinetra::DebugMenu::scale(window));
    };
    for (const Vec2 window :
         {Vec2{1280, 800}, Vec2{1920, 1080}, Vec2{960, 540}, Vec2{390, 844}, Vec2{844, 390}, Vec2{768, 1024},
          Vec2{810, 1080}, Vec2{800, 900}, Vec2{900, 900}, Vec2{1024, 1024}}) {
        CAPTURE(window.x);
        CAPTURE(window.y);
        CHECK(lines(window) == ladder_lines);
    }
    for (const Vec2 window :
         {Vec2{390, 664}, Vec2{393, 660}, Vec2{360, 640}, Vec2{375, 667}, Vec2{320, 568}}) {
        CAPTURE(window.x);
        CAPTURE(window.y);
        CHECK(lines(window) == folded_ladder_lines);
    }
    for (const Vec2 window : {Vec2{375, 553}, Vec2{700, 700}}) {
        CAPTURE(window.x);
        CHECK(lines(window) == 1);
        CHECK(layout_for(window).board.size.x >= 0.6f * window.x);
    }
}

TEST_CASE("every square is found from its middle and its corners, and nothing outside the board") {
    for (const Vec2 window : windows) {
        const Layout layout = layout_for(window);
        for (Square square = 0; square < square_count; ++square) {
            CAPTURE(static_cast<int>(square));
            const Rect place = layout.square(square);
            CHECK(layout.square_at(place.center()) == square);
            CHECK(layout.square_at(place.corner) == square);
            CHECK(layout.square_at(place.corner + place.size - Vec2{0.5f, 0.5f}) == square);
        }
        CHECK_FALSE(layout.square_at(layout.board.corner - Vec2{1, 1}));
        CHECK_FALSE(layout.square_at(layout.board.corner + layout.board.size));
        CHECK_FALSE(layout.square_at(layout.new_game.center()));
    }
}

TEST_CASE("a window without room still gives a board") {
    for (const Vec2 window : {Vec2{0, 0}, Vec2{40, 40}, Vec2{1, 900}}) {
        const Layout layout = layout_for(window);
        CHECK(layout.board.size.x >= board_side);
        CHECK(layout.board.size.x == layout.board.size.y);
    }
}

TEST_CASE("while a window is dragged from small to large, every part stays whole and has its place") {
    for (float width = 320; width <= 2000; width += 24)
        for (float height = 390; height <= 1400; height += 22) {
            if (width < 844 && height < 568)
                continue;
            CAPTURE(width);
            CAPTURE(height);
            const Layout layout = layout_for({width, height});
            REQUIRE(layout.board.size.x == layout.board.size.y);
            const std::array parts{layout.board,      layout.human,   layout.opponent,    layout.status,
                                   layout.insight,    layout.hint,    layout.look_inside, layout.new_game,
                                   layout.swap_color, layout.give_up, layout.take_back};
            for (std::size_t one = 0; one < parts.size(); ++one) {
                CAPTURE(one);
                REQUIRE(parts[one].size.x > 0);
                REQUIRE(parts[one].left() >= 0);
                REQUIRE(parts[one].top() >= kinetra::SettingsOverlay::toolbar_height);
                REQUIRE(parts[one].right() <= width);
                REQUIRE(parts[one].bottom() <= height);
                for (std::size_t other = one + 1; other < parts.size(); ++other)
                    REQUIRE_FALSE(overlap(parts[one], parts[other]));
            }
            for (const Rect button : {layout.hint, layout.look_inside, layout.new_game, layout.swap_color,
                                      layout.give_up, layout.take_back})
                REQUIRE(button.size.y >= kinetra::min_touch_target);
            REQUIRE(layout.insight.size.y >= least_ladder_line * kinetra::DebugMenu::scale({width, height}));
        }
}

TEST_CASE("the board makes room for the view of the opponent only where the panel is too low for it") {
    for (const Vec2 window : {Vec2{1280, 800}, Vec2{1920, 1080}, Vec2{390, 844}, Vec2{360, 640},
                              Vec2{375, 667}, Vec2{320, 568}, Vec2{844, 390}})
        CHECK(layout_for(window, true).board == layout_for(window).board);
    for (float width = 320; width <= 2000; width += 24)
        for (float height = 390; height <= 1400; height += 22) {
            if (width < 844 && height < 568)
                continue;
            CAPTURE(width);
            CAPTURE(height);
            const Layout looking = layout_for({width, height}, true);
            REQUIRE(looking.board.size.x <= layout_for({width, height}).board.size.x);
            REQUIRE(looking.board.size.x == looking.board.size.y);
            std::vector<Rect> parts{looking.board,   looking.human, looking.opponent,   looking.status,
                                    looking.insight, looking.hint,  looking.look_inside};
            if (looking.game_buttons)
                parts.insert(parts.end(),
                             {looking.new_game, looking.swap_color, looking.give_up, looking.take_back});
            for (std::size_t one = 0; one < parts.size(); ++one) {
                CAPTURE(one);
                REQUIRE(parts[one].left() >= 0);
                REQUIRE(parts[one].top() >= kinetra::SettingsOverlay::toolbar_height);
                REQUIRE(parts[one].right() <= width);
                REQUIRE(parts[one].bottom() <= height);
                for (std::size_t other = one + 1; other < parts.size(); ++other)
                    REQUIRE_FALSE(overlap(parts[one], parts[other]));
            }
        }
}

TEST_CASE(
    "the buttons of the game are there while the view is closed, and give way to it only on a small phone") {
    for (const Vec2 window : windows) {
        CAPTURE(window.x);
        CAPTURE(window.y);
        CHECK(layout_for(window).game_buttons);
        CHECK(layout_for(window, true).game_buttons == (window != Vec2{320, 568}));
    }
    for (const Vec2 window : {Vec2{320, 568}, Vec2{360, 640}, Vec2{375, 667}}) {
        CAPTURE(window.x);
        const Layout closed = layout_for(window), looking = layout_for(window, true);
        CHECK(closed.game_buttons);
        CHECK_FALSE(looking.game_buttons);
        CHECK(looking.board == closed.board);
        CHECK(looking.hint == closed.hint);
        CHECK(looking.look_inside == closed.look_inside);
        CHECK(looking.insight.size.y >= closed.insight.size.y + kinetra::min_touch_target);
    }
}

TEST_CASE(
    "the board stands in the middle of the window, or as near to it as the panel and the buttons allow") {
    constexpr float snap = 2;
    const auto middle_down = [](Vec2 window) {
        return (kinetra::SettingsOverlay::toolbar_height + window.y) / 2;
    };
    for (const Vec2 window : {Vec2{1280, 800}, Vec2{1920, 1080}, Vec2{1000, 700}, Vec2{390, 844},
                              Vec2{320, 568}, Vec2{844, 390}, Vec2{700, 700}}) {
        CAPTURE(window.x);
        CAPTURE(window.y);
        for (const bool looking : {false, true}) {
            CAPTURE(looking);
            const Layout layout = layout_for(window, looking);
            const float scale = kinetra::DebugMenu::scale(window);
            const float across = window.x / 2 - layout.board.center().x;
            const float down = middle_down(window) - layout.board.center().y;
            CHECK(across >= -snap);
            if (layout.beside) {
                CHECK(std::abs(down) <= snap);
                CHECK((across <= snap || layout.insight.size.x <= 200 * scale + snap));
            } else {
                CHECK(across <= snap);
                const float under = window.y - 8 * scale - layout.insight.top();
                const float over = layout.human.top() - kinetra::SettingsOverlay::toolbar_height - 8 * scale;
                CHECK((std::abs(down) <= snap || (down > 0 && under <= 90 * scale + snap) ||
                       (down < 0 && over <= snap) || !layout.game_buttons));
            }
        }
    }
    CHECK(layout_for({1920, 1080}).board.center().x == doctest::Approx(960).epsilon(0.002));
    CHECK(layout_for({844, 390}).board.center().x == doctest::Approx(422).epsilon(0.005));
    CHECK(std::abs(layout_for({390, 844}).board.center().y - middle_down({390, 844})) <= 14);
    CHECK(640 - layout_for({1280, 800}).board.center().x <= 67);
}

TEST_CASE("the board stays where it is when the view opens, wherever the panel has its room without it") {
    for (const Vec2 window :
         {Vec2{1280, 800}, Vec2{1920, 1080}, Vec2{1000, 700}, Vec2{390, 844}, Vec2{320, 568}, Vec2{844, 390}})
        CHECK(layout_for(window, true).board == layout_for(window).board);
    for (float width = 320; width <= 2000; width += 24)
        for (float height = 390; height <= 1400; height += 22) {
            if (width < 844 && height < 568)
                continue;
            CAPTURE(width);
            CAPTURE(height);
            const Layout closed = layout_for({width, height}), looking = layout_for({width, height}, true);
            if (looking.board.size == closed.board.size)
                REQUIRE(looking.board == closed.board);
        }
}

TEST_CASE("on a phone held sideways the view opens beside a board that keeps its size and place") {
    for (const Vec2 window : {Vec2{640, 360}, Vec2{667, 331}, Vec2{740, 360}, Vec2{568, 320}, Vec2{640, 480},
                              Vec2{740, 304}, Vec2{667, 375}, Vec2{844, 390}, Vec2{932, 430}}) {
        CAPTURE(window.x);
        CAPTURE(window.y);
        const Layout closed = layout_for(window), open = layout_for(window, true);
        CHECK(closed.beside);
        CHECK(closed.game_buttons);
        CHECK(open.board == closed.board);
        CHECK(open.hint == closed.hint);
        CHECK(open.look_inside == closed.look_inside);
        CHECK(open.insight.size.y >= 100 * kinetra::DebugMenu::scale(window));
        for (const Layout &layout : {closed, open}) {
            std::vector<Rect> parts{layout.board,   layout.human, layout.opponent,   layout.status,
                                    layout.insight, layout.hint,  layout.look_inside};
            if (layout.game_buttons)
                parts.insert(parts.end(),
                             {layout.new_game, layout.swap_color, layout.give_up, layout.take_back});
            for (std::size_t one = 0; one < parts.size(); ++one) {
                CAPTURE(one);
                CHECK(parts[one].size.x > 0);
                CHECK(parts[one].top() >= kinetra::SettingsOverlay::toolbar_height);
                CHECK(parts[one].right() <= window.x);
                CHECK(parts[one].bottom() <= window.y);
                for (std::size_t other = one + 1; other < parts.size(); ++other)
                    CHECK_FALSE(overlap(parts[one], parts[other]));
            }
        }
    }
    for (float width = 320; width <= 1920; width += 24)
        for (float height = 320; height <= 1240; height += 22) {
            CAPTURE(width);
            CAPTURE(height);
            const Layout closed = layout_for({width, height}), open = layout_for({width, height}, true);
            if (closed.beside)
                REQUIRE(open.board == closed.board);
        }
}
