#include "reversi/presentation/layout.h"

#include <kinetra/runtime/debug_menu.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/view/gestures.h>

#include <doctest/doctest.h>

#include <array>
#include <cmath>
#include <cstddef>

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
        const std::array parts{layout.board,   layout.human,   layout.opponent,   layout.status,
                               layout.insight, layout.actions, layout.swap_color, layout.give_up};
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
        for (const Rect button : {layout.actions, layout.swap_color, layout.give_up}) {
            CHECK(button.size.x >= kinetra::min_touch_target);
            CHECK(button.size.y >= kinetra::min_touch_target);
        }
    }
}

TEST_CASE("a desktop has the panel beside the board, a phone held upright above and below it") {
    const Layout desktop = layout_for({1280, 800});
    CHECK(desktop.beside);
    CHECK(desktop.board.size.y >= 0.9f * 800);
    CHECK(desktop.insight.size.x >= 350);
    CHECK(desktop.insight.size.y >= 500);
    const Layout phone = layout_for({390, 844});
    CHECK_FALSE(phone.beside);
    CHECK(phone.board.size.x >= 0.9f * 390);
    CHECK(phone.square(0).size.x >= kinetra::min_touch_target);
    CHECK(phone.insight.size.y >= 240);
    CHECK(layout_for({844, 390}).beside);
}

TEST_CASE("the ladder has its seven lines in the usual windows, and never less than the one you play") {
    const auto lines = [](Vec2 window) {
        return layout_for(window).insight.size.y / (least_ladder_line * kinetra::DebugMenu::scale(window));
    };
    for (const Vec2 window :
         {Vec2{1280, 800}, Vec2{1920, 1080}, Vec2{960, 540}, Vec2{390, 844}, Vec2{390, 664}, Vec2{393, 660},
          Vec2{360, 640}, Vec2{320, 568}, Vec2{844, 390}, Vec2{768, 1024}, Vec2{810, 1080}, Vec2{800, 900},
          Vec2{900, 900}, Vec2{1024, 1024}}) {
        CAPTURE(window.x);
        CAPTURE(window.y);
        CHECK(lines(window) >= ladder_lines);
    }
    for (const Vec2 window : {Vec2{375, 553}, Vec2{700, 700}}) {
        CAPTURE(window.x);
        CHECK(lines(window) >= 1);
        CHECK(lines(window) < ladder_lines);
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
        CHECK_FALSE(layout.square_at(layout.actions.center()));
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
            const std::array parts{layout.board,   layout.human,   layout.opponent,   layout.status,
                                   layout.insight, layout.actions, layout.swap_color, layout.give_up};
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
            for (const Rect button : {layout.actions, layout.swap_color, layout.give_up})
                REQUIRE(button.size.y >= kinetra::min_touch_target);
            REQUIRE(layout.insight.size.y >= least_ladder_line * kinetra::DebugMenu::scale({width, height}));
        }
}
