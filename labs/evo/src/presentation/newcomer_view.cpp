#include "evo/presentation/newcomer_view.h"

#include "evo/configuration.h"
#include "evo/presentation/lab_view.h"
#include "evo/presentation/presentation.h"
#include "evo/presentation/rule_panel.h"
#include "world_drawing.h"

#include <kinetra/runtime/debug_menu.h>
#include <kinetra/runtime/frame_time_graph.h>
#include <kinetra/runtime/hud_text.h>
#include <kinetra/runtime/ui/draw.h>
#include <kinetra/runtime/ui/widgets.h>
#include <kinetra/view/actions.h>
#include <kinetra/view/ui/touch_target.h>

#include <algorithm>
#include <cctype>
#include <utility>

namespace evo {
namespace ui = kinetra::ui;
using kinetra::Vec2;
using ui::Rect;
using ui::TextRole;

namespace {
constexpr std::string_view panel_card = "evo.newcomer.panel";
constexpr float clearance = 6, middle_reach = 64, swatch_share = 0.7f;

std::string capitals(std::string_view name) {
    std::string shown(name);
    std::ranges::transform(shown, shown.begin(), [](char letter) {
        return static_cast<char>(std::toupper(static_cast<unsigned char>(letter)));
    });
    return shown;
}

}

std::string family_of(std::string_view name) {
    return (capitals(name) == name ? written_name(name) : std::string(name)) + "'s line";
}

namespace {
std::string shortened(const ui::Theme &theme, TextRole role, std::string name, std::string_view after,
                      float room) {
    std::string shown = name + std::string(after);
    while (ui::text_width(theme, role, shown) > room && name.size() > 1) {
        name.pop_back();
        shown = name + "." + std::string(after);
    }
    return shown;
}

std::string short_words(const NewcomerTell &tell) {
    return (tell.died_out ? "died out, " : std::to_string(tell.living) + " alive, ") + tell.time;
}

std::vector<NewcomerRow> words_of(const std::vector<NewcomerTell> &tells) {
    std::vector<NewcomerRow> rows;
    if (tells.size() == 1) {
        const auto &tell = tells.front();
        rows.push_back({{},
                        {},
                        (tell.died_out ? "None" : std::to_string(tell.living)) +
                            (tell.died_out ? " left" : " alive") + " in the open world",
                        {}});
        rows.push_back({{},
                        {},
                        (tell.died_out ? "Died out after " : "Here for ") + tell.time +
                            (tell.lasted ? ", it lasted" : ""),
                        {}});
        return rows;
    }
    for (const auto &tell : tells)
        rows.push_back({{}, {}, tell.name, short_words(tell)});
    return rows;
}

std::optional<Vec2> free_corner(const Application &application, Vec2 viewport, Vec2 size,
                                std::span<const Rect> taken, const std::optional<MapLayout> &map) {
    const float top = chrome_bottom(application, viewport) + 2 * clearance;
    const float middle = (viewport.x - size.x) / 2;
    std::vector<Vec2> corners{{middle, top}};
    if (map) {
        const float under = map->bounds.bottom() + 2 * clearance;
        corners.push_back({map->bounds.right() + clearance, top});
        corners.push_back({middle, under});
        corners.push_back({map->bounds.left(), under});
    }
    for (const auto corner : corners) {
        const kinetra::Aabb box{corner, corner + size};
        const bool inside = box.min.x >= clearance && box.max.x <= viewport.x - clearance &&
                            box.max.y <= viewport.y - clearance;
        if (inside && std::ranges::none_of(taken, [&](const Rect &other) {
                return kinetra::Aabb{other.corner, other.corner + other.size}
                    .expanded({clearance / 2, clearance / 2})
                    .overlaps(box);
            }))
            return corner;
    }
    return std::nullopt;
}
}

std::vector<Rect> panel_places(const Application &application, const kinetra::SceneCamera &eye,
                               const HandControls *controls, const ui::Theme &theme) {
    const auto viewport = eye.camera().viewport;
    std::vector<Rect> taken;
    const auto sheet = statistics_sheet(application, viewport, controls, theme);
    if (sheet)
        taken.push_back(sheet->bounds);
    if (const auto map = map_layout(application, theme, viewport))
        taken.push_back(map->bounds);
    if (controls && controls->shown()) {
        const auto areas = controls->areas(theme);
        taken.insert(taken.end(), areas.begin(), areas.end());
    } else
        taken.push_back(rect_of(placed_hand(application, viewport, controls, theme, sheet).bounds()));
    if (const auto see = see_row(application, viewport, controls, sheet))
        taken.push_back(see->bounds);
    if (const auto panel = lab_panel(application, viewport, controls, theme, sheet))
        taken.push_back(panel->bounds);
    if (const auto rules = rule_panel(application, viewport, controls, theme, sheet))
        taken.push_back(rules->bounds);
    if (const auto *whole = application.whole_brain()) {
        const float lowered = brain_lowered(application, viewport);
        taken.push_back(rect_of(brain_panel(viewport, lowered).bounds));
        if (whole->learned.kind() == BrainKind::mind)
            taken.push_back(rect_of(attention_panel(viewport, lowered)));
    }
    if (const auto rows = overlay_legend_rows(application, theme, visible_floor(eye)); !rows.empty())
        taken.push_back(overlay_legend_rect(application, theme, viewport, rows, controls));
    if (const float below = top_right_bottom(application, viewport); below > 0) {
        const float graph = application.frame_times ? kinetra::FrameTimeGraph::width + 4 : 0.f;
        const float width = 12 + std::max({graph, kinetra::text_width(application.fire_feedback()),
                                           kinetra::text_width(application.drought_countdown())});
        taken.push_back({{viewport.x - width, 0}, {width, below}});
    }
    return taken;
}

std::vector<NewcomerTell> newcomer_tells(std::span<const NewcomerLine> lines, const World &world) {
    std::vector<NewcomerTell> tells;
    for (const auto &line : lines)
        if (line.living > 0 || line.ended)
            tells.push_back({line.tribe, capitals(line.arrival.name),
                             run_time(line.ended.value_or(world.ticks()) - line.arrival.tick,
                                      world.settings().tick_seconds),
                             line.living, line.ended.has_value(), line.lasted});
    return tells;
}

std::optional<NewcomerPanel> newcomer_panel(const Application &application, const kinetra::SceneCamera &eye,
                                            const HandControls *controls, const ui::Theme &theme) {
    NewcomerPanel panel;
    panel.tells = newcomer_tells(application.newcomers(), application.world());
    if (panel.tells.empty())
        return std::nullopt;
    const auto viewport = eye.camera().viewport;
    panel.scale = kinetra::DebugMenu::scale(viewport);
    panel.rows = words_of(panel.tells);
    const auto &metrics = theme.metrics;
    const float swatch = swatch_share * metrics.row_height, indent = swatch + metrics.padding;
    float words = newcomer_panel_width;
    const bool alone = panel.tells.size() == 1;
    for (const auto &row : panel.rows)
        words = std::max(words,
                         ui::text_width(theme, TextRole::body, row.words) +
                             (row.beside.empty()
                                  ? 0.f
                                  : 2 * metrics.padding + ui::text_width(theme, TextRole::body, row.beside)));
    const float room = (viewport.x - 3 * clearance) / panel.scale - 2 * metrics.padding - indent;
    words = std::min(words, room);
    panel.title =
        alone ? shortened(theme, TextRole::heading, panel.tells.front().name, "'S LINE", words + indent)
              : "LINES FROM ELSEWHERE";
    for (auto &row : panel.rows)
        if (!row.beside.empty())
            row.words =
                shortened(theme, TextRole::body, row.words, "",
                          words - 2 * metrics.padding - ui::text_width(theme, TextRole::body, row.beside));
    const auto count = static_cast<float>(panel.rows.size());
    const Vec2 size =
        Vec2{words + indent + 2 * metrics.padding, (1 + count) * metrics.row_height + 2 * metrics.padding} *
        panel.scale;
    auto taken = panel_places(application, eye, controls, theme);
    const Vec2 reach{middle_reach, middle_reach};
    taken.push_back({viewport / 2 - reach, reach * 2});
    const auto corner =
        free_corner(application, viewport, size, taken, map_layout(application, theme, viewport));
    if (!corner)
        return std::nullopt;
    panel.bounds = {*corner, size};
    const float row_height = metrics.row_height * panel.scale, pad = metrics.padding * panel.scale;
    float top = corner->y + row_height + pad;
    for (std::size_t index = 0; index < panel.rows.size(); ++index, top += row_height) {
        auto &row = panel.rows[index];
        row.bounds = {{corner->x + pad, top}, {size.x - 2 * pad, row_height}};
        const float side = swatch * panel.scale;
        if (!alone || index == 0)
            row.swatch = {{row.bounds.left(), row.bounds.center().y - side / 2}, {side, side}};
    }
    return panel;
}

NewcomerPress press_newcomers(const Application &application, const kinetra::Input &input,
                              const kinetra::SceneCamera &eye, const HandControls *controls,
                              const ui::Theme &theme) {
    NewcomerPress press;
    const auto point = kinetra::ui_actions(input).point;
    if (!point.started)
        return press;
    const auto panel = newcomer_panel(application, eye, controls, theme);
    if (!panel || !panel->bounds.contains(point.position))
        return press;
    press.taken = true;
    std::size_t line = 0;
    if (panel->tells.size() > 1) {
        std::vector<Rect> rows;
        for (const auto &row : panel->rows)
            rows.push_back(row.bounds);
        line = ui::touch_hit(rows, point.position).value_or(panel->tells.size());
    }
    if (line < panel->tells.size())
        if (const auto *bearer = name_bearer(application.world(), panel->tells[line].tribe))
            press.follow = bearer->id;
    return press;
}

std::optional<std::uint32_t> pressed_name(const Application &application, const kinetra::SceneCamera &eye,
                                          Vec2 at, float touch_minimum) {
    std::vector<Rect> names;
    std::vector<std::uint32_t> bearers;
    each_newcomer_name(application, eye,
                       [&](std::string_view, const kinetra::Aabb &box, bool, std::uint32_t bearer) {
                           names.push_back(rect_of(box));
                           bearers.push_back(bearer);
                       });
    const auto hit = ui::touch_hit(names, at, touch_minimum);
    return hit ? std::optional{bearers[*hit]} : std::nullopt;
}

void draw_newcomers(kinetra::Runtime &runtime, const Application &application,
                    const kinetra::SceneCamera &eye, const HandControls *controls) {
    const auto &theme = ui::overlay_theme(runtime);
    const auto panel = newcomer_panel(application, eye, controls, theme);
    if (!panel)
        return;
    const kinetra::Input none{};
    ui::FrameState state;
    ui::Frame frame(none, theme, panel->scale, state, &runtime);
    ui::panel(frame, panel->bounds, panel->title, panel_card);
    const float indent = (swatch_share * theme.metrics.row_height + theme.metrics.padding) * panel->scale;
    const float drop = (theme.metrics.row_height - ui::text_height(theme, TextRole::body)) / 2 * panel->scale;
    const bool alone = panel->tells.size() == 1;
    for (std::size_t index = 0; index < panel->rows.size(); ++index) {
        const auto &row = panel->rows[index];
        const auto &tell = panel->tells[alone ? 0 : index];
        const auto color = tell.died_out ? theme.colors.dim : theme.colors.text;
        if (row.swatch.size.x > 0)
            ui::draw_frame(runtime, row.swatch,
                           {.fill = census_color(theme, tell.tribe), .radius = theme.metrics.corner_radius},
                           panel->scale);
        const float top = row.bounds.top() + drop;
        ui::draw_text(runtime, theme, TextRole::body, row.words, {row.bounds.left() + indent, top},
                      panel->scale, color);
        if (!row.beside.empty()) {
            const float width =
                ui::drawn_text_width(runtime, theme, TextRole::body, row.beside) * panel->scale;
            ui::draw_text(runtime, theme, TextRole::body, row.beside, {row.bounds.right() - width, top},
                          panel->scale, color);
        }
    }
}

void explain_newcomers(ui::Frame &frame, const Application &application, const kinetra::SceneCamera &eye,
                       const HandControls *controls) {
    if (const auto panel = newcomer_panel(application, eye, controls, frame.theme()))
        frame.explain(panel->bounds, panel_card);
}

std::string line_end_title(const NewcomerEnd &end, bool brief) {
    return (brief ? "THE LINE" : capitals(end.line.arrival.name) + "'S LINE") +
           (end.lasted() ? " LASTED" : " DIED OUT");
}

std::string line_end_reason(const NewcomerEnd &end, const WorldSettings &settings) {
    const auto family = family_of(end.line.arrival.name);
    const auto lived = run_time(end.tick - end.line.arrival.tick, settings.tick_seconds);
    if (end.lasted() && end.line.ended)
        return family + " lasted " + std::to_string(newcomer_line_seconds / 60) +
               " minutes by its own strength. It has died out since, after " + lived + " in the open world.";
    return end.lasted() ? family + " has lived " + lived + " in the open world by its own strength."
                        : family + " lived " + lived + " in the open world, and none of it is left.";
}

ui::EndScreen line_end_screen(const NewcomerEnd &end, const WorldSettings &settings) {
    ui::EndScreen screen;
    screen.title = line_end_title(end);
    screen.subtitle = line_end_reason(end, settings);
    const auto minutes = std::to_string(newcomer_line_seconds / 60);
    ui::EndFigures figures;
    const auto figure = [&](std::string label, std::string value) {
        ui::EndFigure shown;
        shown.label = std::move(label);
        shown.value = std::move(value);
        figures.figures.push_back(std::move(shown));
    };
    figure("TIME", run_time(end.tick - end.line.arrival.tick, settings.tick_seconds));
    figure("GENERATIONS", std::to_string(end.line.generation));
    figure("MOST ALIVE", std::to_string(end.line.most));
    if (end.lasted())
        figure("ALIVE NOW", std::to_string(end.line.living));
    else
        figure("LASTS AT", minutes + ":00");
    screen.sections.emplace_back(std::move(figures));
    if (end.line.watched > end.line.arrival.tick)
        screen.sections.emplace_back(
            ui::EndNotes{{"This world was loaded when the line was at " +
                          run_time(end.line.watched - end.line.arrival.tick, settings.tick_seconds) +
                          ": MOST ALIVE counts from there."}});
    screen.action = go_on_label;
    screen.hint = "SPACE, ENTER, CLICK OR TAP";
    screen.card = end.lasted() ? "evo.end.line_lasted" : "evo.end.line_died_out";
    return screen;
}

std::vector<EndButton> line_end_buttons() {
    return {
        {std::string(launcher_label), std::string(launcher_label), "evo.end.launcher", EndChoice::launcher}};
}

void fit_line_end(ui::EndScreen &screen, const ui::Frame &frame, Rect area, const NewcomerEnd &end,
                  std::vector<EndButton> &buttons) {
    fit_end_screen(screen, frame, area, buttons);
    const auto layout = ui::end_screen_layout(frame, area, screen);
    const auto fits = [&](const std::string &title) {
        return ui::text_width(frame.theme(), TextRole::title, title) * frame.scale() <= layout.title.size.x;
    };
    screen.title = line_end_title(end);
    if (!fits(screen.title))
        screen.title = line_end_title(end, true);
}

void explain_line_end(ui::Frame &frame, const ui::EndScreenLayout &layout) {
    for (const auto &section : layout.sections)
        frame.explain(section, "evo.end.line_figures");
    frame.explain(layout.action, "evo.end.go_on");
}

}
