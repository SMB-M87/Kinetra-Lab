#include "skatepark/presentation/build_bar.h"

#include "skatepark/offers.h"
#include "skatepark/park.h"
#include "skatepark/presentation/ride_screen.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/ui/draw.h>
#include <kinetra/view/ui/touch_target.h>

#include <algorithm>
#include <cctype>
#include <iterator>
#include <limits>
#include <span>
#include <sstream>

namespace skatepark {
namespace {

namespace ui = kinetra::ui;
using kinetra::Vec2;

constexpr float edge = 8, gap = 4, cell_padding = 8, arrow_width = 28, bar_width = 620;
constexpr float mouse_height = 24, touch_height = 44, narrow = 560, strip_width = 620;

constexpr std::array<std::string_view, bar_actions.size()> action_cards{
    "skatepark.build.place", "skatepark.build.turn", "skatepark.build.remove", "skatepark.build.undo",
    "skatepark.build.view",  "skatepark.build.zoom", "skatepark.build.parks",  "skatepark.build.ride"};

std::string upper(std::string_view text) {
    std::string result(text);
    std::ranges::transform(result, result.begin(),
                           [](unsigned char each) { return static_cast<char>(std::toupper(each)); });
    return result;
}

std::string percent(float share) {
    std::ostringstream text;
    text.precision(0);
    text << std::fixed << std::clamp(share, 0.f, 1.f) * 100 << '%';
    return text.str();
}

std::vector<std::string> lines_of(const ui::Theme &theme, const std::string &text, float width) {
    std::vector<std::string> lines(1);
    std::istringstream words(text);
    for (std::string word; words >> word;) {
        auto longer = lines.back().empty() ? word : lines.back() + ' ' + word;
        if (!lines.back().empty() && ui::text_width(theme, ui::TextRole::body, longer) > width)
            lines.push_back(word);
        else
            lines.back() = std::move(longer);
    }
    return lines;
}

}

std::vector<Tool> build_tools() {
    std::vector<Tool> tools{{"MOVE", "skatepark.build.move"}};
    std::ranges::transform(parts_on_offer(), std::back_inserter(tools),
                           [](const Part &part) { return Tool{upper(name(part.kind)), card_of(part.kind)}; });
    return tools;
}

std::string_view label(BuildAction action) {
    switch (action) {
    case BuildAction::place:
        return "PLACE";
    case BuildAction::turn:
        return "TURN";
    case BuildAction::remove:
        return "REMOVE";
    case BuildAction::undo:
        return "UNDO";
    case BuildAction::view:
        return "VIEW";
    case BuildAction::zoom:
        return "ZOOM";
    case BuildAction::parks:
        return "PARKS";
    case BuildAction::ride:
        return "RIDE";
    default:
        return {};
    }
}

BarLayout bar_layout(const ui::Theme &theme, const std::vector<Tool> &tools, Vec2 viewport, bool touch,
                     std::size_t first) {
    BarLayout layout;
    const float height = touch ? touch_height : mouse_height, room = viewport.x - 2 * edge;
    const std::size_t rows = touch && viewport.x < narrow ? 2 : 1;
    const std::size_t across = (bar_actions.size() + rows - 1) / rows;
    const float width = std::min(room, bar_width), left = (viewport.x - width) / 2;
    const float cell = (width - gap * static_cast<float>(across - 1)) / static_cast<float>(across);
    const float top = viewport.y - edge - static_cast<float>(rows) * (height + gap) + gap;
    for (std::size_t each = 0; each < bar_actions.size(); ++each) {
        const std::size_t row = each / across, column = each % across;
        layout.actions[each] = {{left + static_cast<float>(column) * (cell + gap),
                                 top + static_cast<float>(row) * (height + gap)},
                                {cell, height}};
    }
    float widest = 0;
    for (const auto &tool : tools)
        widest = std::max(widest, ui::text_width(theme, ui::TextRole::body, tool.label));
    const float tool_width = widest + 2 * cell_padding;
    const auto fitting = [&](float space) {
        std::size_t count = 1;
        while (count < tools.size() && static_cast<float>(count + 1) * (tool_width + gap) - gap <= space)
            ++count;
        return count;
    };
    const bool whole = fitting(room) == tools.size();
    layout.shown = whole ? tools.size() : fitting(room - 2 * (arrow_width + gap));
    layout.first = std::min(first, tools.size() - layout.shown);
    const float row = top - gap - height;
    const float taken = static_cast<float>(layout.shown) * (tool_width + gap) - gap;
    const float begin = (viewport.x - taken) / 2;
    for (std::size_t each = 0; each < layout.shown; ++each)
        layout.tools.push_back(
            {{begin + static_cast<float>(each) * (tool_width + gap), row}, {tool_width, height}});
    if (!whole) {
        layout.before = ui::Rect{{begin - gap - arrow_width, row}, {arrow_width, height}};
        layout.after = ui::Rect{{begin + taken + gap, row}, {arrow_width, height}};
    }
    layout.area = {{0, row - gap}, {viewport.x, viewport.y - row + gap}};
    return layout;
}

std::size_t first_with(const BarLayout &layout, std::size_t tool) {
    if (tool < layout.first)
        return tool;
    return tool < layout.first + layout.shown ? layout.first : tool + 1 - layout.shown;
}

BarPress bar_frame(ui::Frame &frame, const std::vector<Tool> &tools, const BarLayout &layout,
                   const BarLook &look, ScreenWords &words) {
    struct Cell {
        ui::Rect rect;
        std::string_view text, card;
        BarPress press;
        bool chosen, usable;
    };
    std::vector<Cell> cells;
    for (std::size_t each = 0; each < layout.shown; ++each) {
        const auto tool = layout.first + each;
        cells.push_back({layout.tools[each],
                         tools[tool].label,
                         tools[tool].card,
                         {.on = BarPlace{false, tool}},
                         tool == look.chosen,
                         true});
    }
    const auto last = tools.size() - layout.shown;
    if (layout.before)
        cells.push_back({*layout.before,
                         "<",
                         "skatepark.build.parts",
                         {.scrolled = layout.first - std::min(layout.first, layout.shown)},
                         false,
                         layout.first > 0});
    if (layout.after)
        cells.push_back({*layout.after,
                         ">",
                         "skatepark.build.parts",
                         {.scrolled = std::min(layout.first + layout.shown, last)},
                         false,
                         layout.first < last});
    for (std::size_t each = 0; each < bar_actions.size(); ++each) {
        const auto action = bar_actions[each];
        const bool usable = (action != BuildAction::undo || look.can_undo) &&
                            (action != BuildAction::remove || look.can_remove);
        cells.push_back({layout.actions[each],
                         label(action),
                         action_cards[each],
                         {.on = BarPlace{true, each}},
                         false,
                         usable});
    }
    std::vector<ui::Rect> rects;
    for (const auto &cell : cells) {
        rects.push_back(cell.rect);
        frame.explain(cell.rect, cell.card);
    }
    const auto actions = kinetra::ui_actions(frame.input());
    const auto at = ui::touch_hit(rects, actions.point.position,
                                  ui::touch_minimum(actions.device, frame.input().density));
    if (frame.runtime()) {
        const auto &theme = frame.theme();
        for (std::size_t each = 0; each < cells.size(); ++each) {
            const auto &cell = cells[each];
            const bool focused = look.focus && cell.press.on == look.focus;
            auto style = ui::control_frame(theme, cell.chosen || focused || at == each);
            if (focused)
                style.border_width *= 2;
            const auto color = !cell.usable                ? theme.colors.dim
                               : cell.chosen || at == each ? theme.colors.bright
                                                           : theme.colors.text;
            draw_button(frame, cell.rect, std::string(cell.text), style, color, words);
        }
    }
    return actions.point.started && at ? cells[*at].press : BarPress{};
}

std::vector<ui::StatusRow> build_rows(const ui::Theme &theme, const BuildTold &told, float width) {
    std::vector<ui::StatusRow> rows{
        {{"", told.holding},
         {"Parts", std::to_string(told.parts)},
         {.name = "Full", .value = percent(told.full), .meter = std::clamp(told.full, 0.f, 1.f)}}};
    const float mark = told.refused ? 2 * theme.metrics.row_height : 0;
    bool first = true;
    for (auto &line : lines_of(theme, told.message, width - mark)) {
        ui::StatusItem item{.name = "", .value = std::move(line)};
        if (told.refused && std::exchange(first, false))
            item.dot = theme.colors.danger;
        rows.push_back({std::move(item)});
    }
    return rows;
}

ui::Rect build_strip_frame(ui::Frame &frame, Vec2 viewport, const BarLayout &layout, const BuildTold &told,
                           ScreenWords &words) {
    const auto &theme = frame.theme();
    const float width = std::min(viewport.x - 2 * edge, strip_width);
    const auto rows = build_rows(theme, told, width - 2 * theme.metrics.padding);
    const auto strip =
        ui::status_strip_layout(theme, rows, {(viewport.x - width) / 2, layout.area.top() - gap}, width, 1);
    frame.explain(strip.panel, "skatepark.build.strip");
    if (frame.runtime())
        draw_strip(frame, rows, strip, 1, words);
    return strip.panel;
}

}
