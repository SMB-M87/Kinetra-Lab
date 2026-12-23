#pragma once

#include "kinetra_lab/session.h"
#include "kinetra_lab/settings.h"

#include <kinetra/runtime/settings_view.h>
#include <kinetra/runtime/ui/explain_mode.h>
#include <kinetra/view/synthetic_input.h>
#include <kinetra/view/ui/explain.h>
#include <kinetra/view/view_mode.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace kinetra_lab::testing {

inline void run(Session &session, kinetra::SyntheticInput &input, kinetra::Camera2D &camera, int frames = 3) {
    for (int frame = 0; frame < frames; ++frame)
        session.advance(1.0 / 60, input.next_frame(), camera);
}

inline std::optional<kinetra::ui::Rect> rect_of(const Session &session, std::string_view card,
                                                std::size_t nth = 0) {
    std::size_t seen = 0;
    for (const auto &entry : session.explained().entries())
        if (!entry.world && entry.card == card && seen++ == nth)
            return entry.rect;
    return std::nullopt;
}

inline void check_place(const Session &session, std::string_view card, kinetra::ui::Rect place) {
    CAPTURE(card);
    const auto shown = rect_of(session, card);
    REQUIRE(shown.has_value());
    CHECK(shown->left() == doctest::Approx(place.left()));
    CHECK(shown->top() == doctest::Approx(place.top()));
    CHECK(shown->size.x == doctest::Approx(place.size.x));
    CHECK(shown->size.y == doctest::Approx(place.size.y));
}

inline bool overlap(const kinetra::ui::Rect &a, const kinetra::ui::Rect &b) {
    return a.corner.x < b.corner.x + b.size.x && b.corner.x < a.corner.x + a.size.x &&
           a.corner.y < b.corner.y + b.size.y && b.corner.y < a.corner.y + a.size.y;
}

inline bool shows(const Session &session, std::string_view card) {
    return std::ranges::any_of(session.explained().entries(),
                               [card](const auto &entry) { return entry.card == card; });
}

inline std::size_t count_shown(const Session &session, std::string_view card) {
    std::size_t count = 0;
    for (const auto &entry : session.explained().entries())
        count += !entry.world && entry.card == card ? std::size_t{1} : std::size_t{0};
    return count;
}

inline std::size_t unexplained(const Session &session) {
    const auto missing = kinetra::ui::unexplained(session.explained(), session.cards());
    for (const auto &entry : missing)
        MESSAGE("no card for '" << entry.card << "' at " << entry.rect.corner.x << ","
                                << entry.rect.corner.y);
    return missing.size();
}

inline std::vector<kinetra::ui::ExplainEntry>
toolbar(const Session &session, float right = kinetra::SettingsOverlay::debug_button_right) {
    std::vector<kinetra::ui::ExplainEntry> cells;
    for (const auto &entry : session.explained().entries())
        if (!entry.world && entry.rect.corner.y < kinetra::SettingsOverlay::toolbar_height &&
            entry.rect.corner.x < right)
            cells.push_back(entry);
    std::ranges::sort(cells, {}, [](const kinetra::ui::ExplainEntry &entry) { return entry.rect.corner.x; });
    return cells;
}

inline void check_toolbar(const Session &session, const std::vector<std::string> &cards,
                          float right = kinetra::SettingsOverlay::debug_button_right) {
    const auto cells = toolbar(session, right);
    std::string shown, expected;
    for (const auto &cell : cells)
        shown += cell.card + " ";
    for (const auto &card : cards)
        expected += card + " ";
    CHECK(shown == expected);
    for (std::size_t index = 1; index < cells.size(); ++index)
        CHECK(cells[index - 1].rect.corner.x + cells[index - 1].rect.size.x <= cells[index].rect.corner.x);
    if (!cells.empty())
        CHECK(cells.back().rect.corner.x + cells.back().rect.size.x <= right);
}

inline void click_card(Session &session, kinetra::SyntheticInput &input, kinetra::Camera2D &camera,
                       std::string_view card, kinetra::Vec2 rest, std::size_t nth = 0) {
    const auto rect = rect_of(session, card, nth);
    INFO(card);
    REQUIRE(rect.has_value());
    input.move_to(rect->center()).click();
    run(session, input, camera, 1);
    input.move_to(rest);
    run(session, input, camera, 1);
}

inline void toggle_debug_mode(Session &session, kinetra::SyntheticInput &input, kinetra::Camera2D &camera,
                              kinetra::Vec2 rest, bool with_view = false) {
    bool statistics{}, debug{}, frame_times{};
    kinetra::Accessibility accessibility;
    kinetra::SoundSettings sound;
    kinetra::ViewSettings view;
    const kinetra::SettingsOverlay mirror(
        settings_rows(statistics, debug, frame_times, accessibility, sound, {}, {}, {},
                      with_view ? std::optional(kinetra::view_row(view)) : std::nullopt),
        &debug);
    input.tap(kinetra::Key::control);
    run(session, input, camera, 1);
    input.move_to(mirror.row_point(camera.viewport, settings_row("DEBUG MODE", 0, with_view))).click();
    run(session, input, camera, 1);
    input.tap(kinetra::Key::control);
    run(session, input, camera, 1);
    input.move_to(rest);
    run(session, input, camera, 1);
}

}
