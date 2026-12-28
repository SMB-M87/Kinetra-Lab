#include "evo/presentation/lab_view.h"

#include "drawing.h"
#include "evo/births_deaths.h"
#include "evo/configuration.h"
#include "evo/inspection.h"
#include "evo/ladder.h"
#include "evo/newcomer.h"
#include "evo/presentation/documentary_view.h"
#include "evo/presentation/ground_look.h"
#include "evo/presentation/hand_menu_view.h"
#include "evo/presentation/presentation.h"
#include "evo/presentation/rule_panel.h"
#include "evo/relations.h"
#include "world_drawing.h"

#include <kinetra/runtime/bitmap_text.h>
#include <kinetra/runtime/frame_time_graph.h>
#include <kinetra/runtime/overlay_style.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/runtime/ui/draw.h>
#include <kinetra/view/ui/touch_target.h>

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <limits>
#include <span>

namespace evo {
namespace {
namespace ui = kinetra::ui;
using kinetra::Color;
using kinetra::Runtime;
using kinetra::Vec2;
using ui::Rect;

constexpr float row_height = kinetra::SettingsOverlay::toolbar_height,
                row_inset = kinetra::SettingsOverlay::toolbar_inset, chip_height = row_height - 2 * row_inset;
constexpr float view_width = 60, least_view_width = 26, chip_width = 92, chip_gap = 6, edge = 12;
constexpr float timed_chip = kinetra::text_width("ACROSS 10:00") + 14;
constexpr std::size_t usual_rungs = 5;
constexpr std::array<std::string_view, 2> view_labels{"PLAY", "LAB"},
    view_cards{"evo.lab.play", "evo.lab.lab"};

constexpr float text = 1.4f, text_height = 7 * text;
constexpr float strip_least_top = 36, strip_height = 30, see_gap = 6, see_pad = 8, see_label_width = 32;
constexpr float see_margin = 4, see_inset = 8, see_button_height = 28, strip_button_height = 24;
constexpr std::string_view see_hint = "Tap a creature: senses, goal, family, brain";
constexpr std::array<std::string_view, static_cast<std::size_t>(SeeLayer::ground) + 1> see_cards{
    "evo.lab.see_senses",  "evo.lab.see_goals", "evo.lab.see_trails", "evo.lab.see_family",
    "evo.lab.see_density", "evo.lab.see_bonds", "evo.lab.see_ground"};

constexpr float panel_pad = 14, panel_top = 72, panel_margin = 10, panel_gap = 6, close_size = 24;
constexpr float full_least = 520, tabbed_least = 168, sheet_least = 150, sheet_grip = 6;
constexpr float button_width = 84, button_height = 24, tab_height = 28, tabs_top = 44, body_top = 84;
constexpr float bar_step = 23, bar_height = 16, bar_label_share = 0.45f;
constexpr std::array<std::string_view, lab_tab_count> tab_labels{"SENSES", "GOAL", "BRAIN"},
    tab_cards{"evo.lab.tab_senses", "evo.lab.tab_goal", "evo.lab.tab_brain"};
constexpr float relation_step = 18, least_relation_step = 14, least_relation_width = 130, relation_label = 58,
                name_gap = 10;
constexpr std::array<std::string_view, 4> bar_cards{"evo.lab.food", "evo.lab.rocks", "evo.lab.hunters",
                                                    "evo.lab.heard"};
constexpr std::string_view naming_keys = "ENTER SAVE   ESC CANCEL";

constexpr std::array<std::string_view, sense_groups.size()> group_labels{
    "GOAL", "SPEED", "HUNGER", "NEAR x8", "ROCK x8", "HUNT x8", "HEAR x3"};
constexpr std::array<std::string_view, output_count> output_labels{"FWD", "LEFT", "CALL"},
    output_cards{"evo.brain.forward", "evo.brain.left", "evo.brain.call"};
constexpr float node = 9, heavy = 0.35f, working = 0.12f, thickest = 4;

std::string_view see_card(SeeLayer layer) {
    return see_cards[static_cast<std::size_t>(layer)];
}

float drawn_height(float scale) {
    return 7 * scale;
}

float fitting(std::string_view words, float width) {
    return std::min(text, std::max(1.f, width / kinetra::text_width(words)));
}

bool touched(const HandControls *controls) {
    return controls && controls->shown();
}

struct Thumbs {
    float height{}, left{}, right{};
};

Thumbs thumbs(Vec2 viewport) {
    constexpr ui::TouchStyle style;
    const float scale = ui::touch_scale(viewport);
    const float diameter = 2 * style.button_radius;
    Thumbs room;
    room.height = (style.margin + diameter) * scale;
    room.left = (style.margin + diameter) * scale + panel_gap;
    room.right = viewport.x - panel_gap;
    return room;
}

void lay_buttons(LabPanel &panel, float top) {
    const float left = panel.bounds.left() + panel_pad;
    const float most = (panel.bounds.size.x - 2 * panel_pad - 2 * panel_gap) / 3;
    const float width = panel.kept ? std::min(button_width, most) : button_width;
    panel.follow = Rect{{left, top}, {width, button_height}};
    panel.rename = Rect{{left + width + panel_gap, top}, {width, button_height}};
    if (panel.kept)
        panel.keep = Rect{{left + 2 * (width + panel_gap), top}, {width, button_height}};
    panel.name_field = Rect{{left, top}, {panel.bounds.size.x - 2 * panel_pad, button_height}};
}

void lay_bars(LabPanel &panel, float top, float step) {
    const float left = panel.bounds.left() + panel_pad, width = panel.bounds.size.x - 2 * panel_pad;
    auto &bars = panel.bars.emplace();
    for (std::size_t bar = 0; bar < bars.size(); ++bar)
        bars[bar] = {{left, top + step * static_cast<float>(bar)}, {width, std::min(bar_height, step - 2)}};
}

std::size_t relation_count(const Application &application) {
    const auto *creature = application.panel_creature();
    return application.world().settings().bonds.on && creature->role == Role::grazer ? 4 : 2;
}

void lay_relations(LabPanel &panel, Rect room, std::size_t rows) {
    std::size_t columns = 1;
    if (room.size.y < least_relation_step * static_cast<float>(rows))
        columns = 2;
    const std::size_t lines = rows / columns;
    const float step = std::min(relation_step, room.size.y / static_cast<float>(lines));
    const auto across = static_cast<float>(columns);
    const float width = (room.size.x - (across - 1) * name_gap) / across;
    if (step < least_relation_step || width < least_relation_width)
        return;
    for (std::size_t row = 0; row < rows; ++row) {
        const std::size_t column = row / lines, line = row % lines;
        panel.relations.push_back({room.corner + Vec2{static_cast<float>(column) * (width + name_gap),
                                                      static_cast<float>(line) * step},
                                   {width, step - 2}});
    }
}

void lay_whole(LabPanel &panel, std::size_t relations) {
    const auto &bounds = panel.bounds;
    const float left = bounds.left() + panel_pad, width = bounds.size.x - 2 * panel_pad;
    lay_buttons(panel, bounds.top() + 40);
    panel.goal = Rect{{left, bounds.top() + 80}, {width, 40}};
    lay_bars(panel, bounds.top() + 156, bar_step);
    const float related = relation_step * static_cast<float>(relations);
    lay_relations(panel, {{left, bounds.top() + 252}, {width, related}}, relations);
    const float brain = bounds.top() + 276 + related;
    panel.brain = Rect{{left, brain}, {width, bounds.bottom() - panel_pad - brain}};
}

void lay_tabs(LabPanel &panel, LabTab shown, std::size_t relations) {
    const auto &bounds = panel.bounds;
    const float left = bounds.left() + panel_pad, width = bounds.size.x - 2 * panel_pad;
    const auto many = static_cast<float>(lab_tab_count);
    const float tab = (width - (many - 1) * panel_gap) / many;
    for (std::size_t index = 0; index < lab_tab_count; ++index)
        panel.tabs[index] = {{left + static_cast<float>(index) * (tab + panel_gap), bounds.top() + tabs_top},
                             {tab, tab_height}};
    const Rect body{{left, bounds.top() + body_top},
                    {width, bounds.size.y - body_top - (panel.sheet ? panel_gap : panel_pad)}};
    switch (shown) {
    case LabTab::senses:
        lay_bars(panel, body.top() + 4, std::min(1.4f * bar_step, (body.size.y - 4) / 4));
        break;
    case LabTab::goal:
        lay_buttons(panel, body.top());
        panel.goal = Rect{{left, body.top() + button_height + 14}, {width, 40}};
        lay_relations(panel, {{left, panel.goal->bottom()}, {width, body.bottom() - panel.goal->bottom()}},
                      relations);
        break;
    case LabTab::brain:
        panel.brain = body;
        break;
    }
}

std::optional<Rect> side_room(const Application &application, Vec2 viewport, const HandControls *controls,
                              const ui::Theme &theme, const std::optional<StatisticsSheet> &sheet) {
    const auto bar = top_bar(application, viewport);
    const float width = std::min(lab_panel_width, viewport.x - 2 * panel_margin);
    const float left = viewport.x - panel_margin - width;
    float top = bar.two_rows ? chrome_bottom(application, viewport) + panel_gap : panel_top;
    if (const auto clock = application.world().night_clock(); application.one_line() && clock) {
        const auto shown = night_clock_rect(application, viewport, night_clock_text(*clock));
        if (shown.max.x > left)
            top = std::max(top, shown.max.y + panel_gap);
    }
    top = std::max(top, top_right_bottom(application, viewport) + panel_gap);
    if (const auto map = map_layout(application, theme, viewport); map && map->bounds.right() > left)
        top = std::max(top, map->bounds.bottom() + panel_gap);
    float floor = sheet ? sheet->bounds.top() : viewport.y;
    if (touched(controls)) {
        const float ground = thumb_floor(application, viewport, controls, theme);
        floor = ground - thumbs({viewport.x, ground}).height;
    }
    const float room = floor - panel_gap - top;
    if (room < tabbed_least)
        return std::nullopt;
    return Rect{{left, top}, {width, room}};
}

std::string one_decimal(float value) {
    char digits[32];
    std::snprintf(digits, sizeof digits, "%.1f", static_cast<double>(value));
    return digits;
}

std::string energy_words(const WorldSettings &settings, const Creature &creature, bool whole) {
    if (!whole)
        return "E " + one_decimal(creature.energy);
    auto most = one_decimal(most_energy(creature, settings));
    if (most.ends_with(".0"))
        most.resize(most.size() - 2);
    return "ENERGY " + one_decimal(creature.energy) + " OF " + most;
}

struct BrainGraph {
    std::array<Vec2, sense_groups.size()> inputs{};
    std::array<Vec2, hidden_count> hidden{};
    std::array<Vec2, output_count> outputs{};
    float input_left{}, row{};
};

BrainGraph brain_graph(Rect area) {
    BrainGraph graph;
    graph.input_left = area.left();
    graph.row = area.size.y / static_cast<float>(sense_groups.size());
    const float input_x = area.left() + kinetra::text_width("HUNGER ") * text + 14;
    const float output_x = area.right() - kinetra::text_width("LEFT") * text - 14;
    for (std::size_t group = 0; group < graph.inputs.size(); ++group)
        graph.inputs[group] = {input_x, area.top() + graph.row * (static_cast<float>(group) + 0.5f)};
    const float unit = area.size.y / static_cast<float>(hidden_count);
    for (std::size_t index = 0; index < hidden_count; ++index)
        graph.hidden[index] = {(input_x + output_x) / 2,
                               area.top() + unit * (static_cast<float>(index) + 0.5f)};
    const float output = area.size.y / static_cast<float>(output_count);
    for (std::size_t index = 0; index < output_count; ++index)
        graph.outputs[index] = {output_x, area.top() + output * (static_cast<float>(index) + 0.5f)};
    return graph;
}

void draw_graph(Runtime &runtime, const Application &application, const Creature &creature, Rect area) {
    const auto state = brain_state(application.world(), creature);
    const auto held = state.mind ? hidden_values(creature.mind) : state.thought.hidden;
    const auto brain = brain_at_work(creature.learned.genome(), state.felt, held, state.thought.action);
    const auto graph = brain_graph(area);
    const auto &colors = runtime.theme().colors;
    const auto lines = [&](bool at_work) {
        const auto line = [&](Vec2 from, Vec2 to, float weight, float work) {
            const float strength = work < 0 ? -work : work;
            if (at_work && strength >= working)
                screen_line(runtime, from, to, std::min(thickest, 1.5f + 2 * strength), signed_color(work));
            else if (!at_work && (weight > heavy || weight < -heavy))
                screen_line(runtime, from, to, 1, scaled(colors.border, 0.9f));
        };
        for (std::size_t unit = 0; unit < hidden_count; ++unit) {
            for (std::size_t group = 0; group < graph.inputs.size(); ++group)
                line(graph.inputs[group], graph.hidden[unit], brain.weights_in[group][unit],
                     brain.work_in[group][unit]);
            for (std::size_t output = 0; output < output_count; ++output)
                line(graph.hidden[unit], graph.outputs[output], brain.weights_out[unit][output],
                     brain.work_out[unit][output]);
        }
    };
    lines(false);
    lines(true);
    const auto square = [&](Vec2 at, float value) {
        kinetra::overlay::draw_rectangle(runtime, at - Vec2{node, node} / 2, {node, node},
                                         signed_color(value));
        kinetra::overlay::draw_outline(runtime, at - Vec2{node, node} / 2, {node, node}, 1, colors.border);
    };
    const auto active = [&](float value) {
        return value >= working || value <= -working ? colors.text : colors.dim;
    };
    for (std::size_t group = 0; group < graph.inputs.size(); ++group) {
        square(graph.inputs[group], brain.inputs[group]);
        kinetra::draw_text(
            runtime, group_labels[group],
            kinetra::overlay::snapped({graph.input_left, graph.inputs[group].y - drawn_height(1) / 2}), 1,
            active(brain.inputs[group]));
    }
    for (std::size_t unit = 0; unit < hidden_count; ++unit)
        square(graph.hidden[unit], brain.hidden[unit]);
    for (std::size_t output = 0; output < output_count; ++output) {
        square(graph.outputs[output], brain.outputs[output]);
        kinetra::draw_text(
            runtime, output_labels[output],
            kinetra::overlay::snapped(graph.outputs[output] + Vec2{node, -drawn_height(1) / 2}), 1,
            active(brain.outputs[output]));
    }
}

void draw_bars(Runtime &runtime, const Application &application, const Creature &creature,
               std::span<const Rect> rows) {
    const auto &colors = runtime.theme().colors;
    const auto &world = application.world();
    const auto bars = sense_bars(world, creature, brain_state(world, creature).felt);
    const std::array<Color, sense_bar_count> tones{colors.on, colors.dim, colors.danger, colors.value};
    for (std::size_t bar = 0; bar < bars.size(); ++bar) {
        const auto &row = rows[bar];
        const float label = row.size.x * bar_label_share;
        const float scale = fitting(bars[bar].label, label - panel_gap);
        kinetra::draw_text(runtime, bars[bar].label,
                           kinetra::overlay::snapped({row.left(), row.center().y - drawn_height(scale) / 2}),
                           scale, bars[bar].share > 0 ? colors.text : colors.dim);
        const Vec2 corner{row.left() + label, row.top() + 2}, size{row.size.x - label, row.size.y - 4};
        kinetra::overlay::draw_rectangle(runtime, corner, size, colors.button);
        kinetra::overlay::draw_rectangle(
            runtime, corner, {size.x * std::clamp(bars[bar].share, 0.f, 1.f), size.y}, tones[bar]);
    }
}

Vec2 above(Rect rect) {
    return {rect.left(), rect.top() - 16};
}

Rect naming_keys_rect(const LabPanel &panel) {
    const float width = kinetra::text_width(naming_keys);
    return {{panel.goal->right() - width, panel.goal->top()}, {width, 8}};
}

std::optional<Rect> see_hint_rect(const Application &application, Vec2 viewport, const HandControls *controls,
                                  const ui::Theme &theme) {
    const auto sheet = statistics_sheet(application, viewport, controls, theme);
    const auto row = see_row(application, viewport, controls, sheet);
    if (!row || row->strip || touched(controls))
        return std::nullopt;
    const Vec2 size{kinetra::text_width(see_hint), 8};
    const Vec2 corner{row->bounds.right() + edge, row->buttons.front().center().y - size.y / 2};
    if (corner.x + size.x + edge > viewport.x)
        return std::nullopt;
    return Rect{corner, size};
}
}

void draw_cell(Runtime &runtime, Rect rect, std::string_view label, float scale, bool lit, bool available) {
    const auto &colors = runtime.theme().colors;
    kinetra::overlay::draw_rectangle(runtime, rect.corner, rect.size, lit ? colors.accent : colors.button);
    kinetra::overlay::draw_outline(runtime, rect.corner, rect.size, 1, lit ? colors.accent : colors.border);
    const Vec2 size{kinetra::drawn_text_width(runtime, label) * scale, drawn_height(scale)};
    kinetra::draw_text(runtime, label, kinetra::overlay::snapped(rect.center() - size / 2), scale,
                       !available ? colors.dim
                       : lit      ? colors.surface
                                  : colors.text);
}

void draw_sheet_grip(Runtime &runtime, Rect bounds) {
    kinetra::overlay::draw_rectangle(runtime, {bounds.center().x - 20, bounds.top() + 4},
                                     {40, sheet_grip / 2}, runtime.theme().colors.border);
}

std::optional<Rect> lab_sheet_room(const Application &application, Vec2 viewport) {
    const auto thumb = thumbs(viewport);
    const float above = clock_bottom(application, viewport) + panel_gap;
    const auto map = map_layout(application, ui::default_theme(), viewport);
    const float top = viewport.y - lab_sheet_height;
    if (top - thumb.height >= above && (!map || map->bounds.bottom() <= top))
        return Rect{{0, top}, {viewport.x, lab_sheet_height}};
    const float height = std::min(lab_sheet_height, viewport.y - above);
    const float beside = viewport.x - hand_menu_room(viewport);
    const float right = beside - thumb.left >= lab_panel_width ? beside : thumb.right;
    Rect room{{thumb.left, viewport.y - height}, {right - thumb.left, height}};
    if (map && map->bounds.bottom() > room.top() && map->bounds.right() > room.left()) {
        const float left = map->bounds.right() + panel_gap;
        room = {{left, room.top()}, {room.right() - left, height}};
    }
    if (height < sheet_least || room.size.x < 2 * button_width)
        return std::nullopt;
    return room;
}

TopBar top_bar(const Application &application, Vec2 viewport) {
    const auto &world = application.world();
    const auto rungs = application.one_line() ? rungs_of(world.settings().habitat).size() : usual_rungs;
    const auto many = static_cast<float>(rungs);
    const float gaps = (many - 1) * chip_gap;
    TopBar bar;
    float left = viewport.x / 2 + view_width + edge, right = viewport.x - edge;
    bar.two_rows = right - left < many * timed_chip + gaps;
    const auto stats = stats_button(application);
    float beside_rules = viewport.x - row_inset - stats.right() - stats_button_width;
    if (const float beside = beside_rules - cinema_button_width;
        !bar.two_rows || (beside - 1) / 2 >= least_view_width) {
        beside_rules = beside;
        bar.cinema = {{stats.left() + stats_button_width, stats.top()},
                      {cinema_button_width - stats_button_width + stats.size.x, stats.size.y}};
    }
    const float beside_stats = bar.cinema ? bar.cinema->right() : stats.right();
    const float width =
        bar.two_rows ? std::clamp((beside_rules - 1) / 2, least_view_width, view_width) : view_width;
    const float first = bar.two_rows ? viewport.x - row_inset - 2 * width : viewport.x / 2 - width;
    for (std::size_t view = 0; view < bar.views.size(); ++view)
        bar.views[view] = {{first + static_cast<float>(view) * width, row_inset}, {width, chip_height}};
    bar.bottom = row_height;
    if (application.one_line()) {
        float top = row_inset;
        if (bar.two_rows) {
            left = chip_gap;
            right = viewport.x - chip_gap;
            top += row_height;
            bar.bottom += row_height;
        }
        const float chip = std::min(chip_width, (right - left - gaps) / many);
        if (bar.two_rows)
            left = viewport.x / 2 - (many * chip + gaps) / 2;
        for (std::size_t rung = 0; rung < rungs; ++rung, left += chip + chip_gap)
            bar.chips.push_back({{left, top}, {left + chip, top + chip_height}});
        return bar;
    }
    const auto label = configuration_label(configuration_of(world.settings()));
    const Vec2 size{kinetra::text_width(label) + 16, chip_height};
    Vec2 corner{left, row_inset};
    if (bar.two_rows) {
        const float free = beside_stats + row_inset + 8 + (application.lab() ? stats_button_width : 0);
        corner.x = std::max(viewport.x / 2 - size.x / 2, free);
        if (corner.x + size.x > first - 8) {
            corner = {viewport.x / 2 - size.x / 2, row_height + row_inset};
            bar.bottom += row_height;
        }
    }
    bar.title = {corner, corner + size};
    return bar;
}

std::vector<SeeLayer> see_row_layers(const Application &application) {
    const auto &settings = application.world().settings();
    std::vector<SeeLayer> layers(see_layers.begin(), see_layers.end());
    if (settings.bonds.on)
        layers.push_back(SeeLayer::bonds);
    if (settings.ground.mode == GroundMode::on)
        layers.push_back(SeeLayer::ground);
    return layers;
}

namespace {
std::string mark_words(const ground_look::Mark &mark) {
    return std::string(mark.name) + ' ' + ground_look::percent(mark.richness);
}

std::optional<GroundLegend> ground_legend(const Application &application, float room) {
    if (!application.sees(SeeLayer::ground))
        return std::nullopt;
    GroundLegend legend;
    Vec2 at{kinetra::text_width(ground_look::legend_title) + ground_look::mark_gap, 0};
    float widest = at.x;
    for (const auto &mark : ground_look::marks) {
        const float width =
            ground_look::swatch_size + ground_look::swatch_gap + kinetra::text_width(mark_words(mark));
        if (at.x > 0 && at.x + width > room)
            at = {0, at.y + ground_look::mark_line};
        legend.marks.push_back(at);
        widest = std::max(widest, at.x + width);
        at.x += width + ground_look::mark_gap;
    }
    legend.bounds.size = {widest, at.y + ground_look::mark_line};
    return legend;
}

float strip_legend_height(const Application &application, Vec2 viewport) {
    const auto legend = ground_legend(application, viewport.x - 2 * see_gap);
    return legend ? ground_look::strip_legend_gap + legend->bounds.size.y : 0;
}
}

float chrome_bottom(const Application &application, Vec2 viewport) {
    const auto bar = top_bar(application, viewport);
    return application.lab() && bar.two_rows ? std::max(bar.bottom, strip_least_top) + strip_height +
                                                   strip_legend_height(application, viewport)
                                             : bar.bottom;
}

std::optional<SeeRow> see_row(const Application &application, Vec2 viewport, const HandControls *controls,
                              const ui::Theme &theme) {
    if (!application.lab())
        return std::nullopt;
    return see_row(application, viewport, controls, statistics_sheet(application, viewport, controls, theme));
}

std::optional<SeeRow> see_row(const Application &application, Vec2 viewport, const HandControls *controls,
                              const std::optional<StatisticsSheet> &sheet) {
    if (!application.lab())
        return std::nullopt;
    SeeRow row;
    row.strip = top_bar(application, viewport).two_rows;
    const auto layers = see_row_layers(application);
    float width = see_label_width;
    std::vector<float> widths(layers.size());
    for (std::size_t index = 0; index < layers.size(); ++index) {
        widths[index] = kinetra::text_width(see_label(layers[index])) * text + 2 * see_pad;
        width += widths[index] + (index > 0 ? see_gap : 0);
    }
    const float button = row.strip ? strip_button_height : see_button_height;
    Vec2 at{};
    if (row.strip) {
        const float below = strip_legend_height(application, viewport);
        const float top = chrome_bottom(application, viewport) - below - strip_height;
        row.bounds = {{0, top}, {viewport.x, strip_height + below}};
        row.ground = ground_legend(application, viewport.x - 2 * see_gap);
        if (row.ground)
            row.ground->bounds.corner = {see_gap, top + strip_height + ground_look::strip_legend_gap};
        row.longest_scroll = std::max(0.f, width + 2 * see_gap - viewport.x);
        at = {see_gap - std::clamp(application.see_scroll, 0.f, row.longest_scroll),
              top + (strip_height - button) / 2};
    } else {
        row.ground = ground_legend(application, width);
        const float above = row.ground ? row.ground->bounds.size.y + see_gap : 0;
        const Vec2 size{width + 2 * see_inset, above + button + 2 * see_inset};
        const float floor = sheet ? sheet->bounds.top() : viewport.y;
        const float left = touched(controls) ? thumbs(viewport).left : see_margin;
        row.bounds = {
            {left, std::max(chrome_bottom(application, viewport) + see_margin, floor - see_margin - size.y)},
            size};
        if (row.ground)
            row.ground->bounds.corner = row.bounds.corner + Vec2{see_inset, see_inset};
        at = row.bounds.corner + Vec2{see_inset, see_inset + above};
    }
    row.label = {at.x, at.y + (button - text_height) / 2};
    at.x += see_label_width;
    for (const float wide : widths) {
        row.buttons.push_back({at, {wide, button}});
        at.x += wide + see_gap;
    }
    return row;
}

void scroll_see_row(Application &application, float pixels, Vec2 viewport, const HandControls *controls,
                    const ui::Theme &theme) {
    if (const auto row = see_row(application, viewport, controls, theme))
        application.see_scroll = std::clamp(application.see_scroll - pixels, 0.f, row->longest_scroll);
}

float thumb_floor(const Application &application, Vec2 viewport, const HandControls *controls,
                  const ui::Theme &theme) {
    if (!application.lab() || !touched(controls))
        return viewport.y;
    if (const auto sheet = statistics_sheet(application, viewport, controls, theme))
        return sheet->bounds.top();
    if (!top_bar(application, viewport).two_rows)
        return viewport.y;
    if (application.panel_creature() || rule_panel(application, viewport, controls, theme))
        if (const auto room = lab_sheet_room(application, viewport); room && room->left() == 0)
            return room->top();
    return viewport.y;
}

std::optional<LabPanel> lab_panel(const Application &application, Vec2 viewport, const HandControls *controls,
                                  const ui::Theme &theme) {
    if (!application.panel_creature())
        return std::nullopt;
    return lab_panel(application, viewport, controls, theme,
                     statistics_sheet(application, viewport, controls, theme));
}

std::optional<LabPanel> lab_panel(const Application &application, Vec2 viewport, const HandControls *controls,
                                  const ui::Theme &theme, const std::optional<StatisticsSheet> &sheet) {
    if (!application.panel_creature())
        return std::nullopt;
    LabPanel panel;
    panel.kept = application.panel_creature()->role == Role::grazer;
    panel.sheet = touched(controls) && top_bar(application, viewport).two_rows;
    const auto room = panel.sheet ? lab_sheet_room(application, viewport)
                                  : side_room(application, viewport, controls, theme, sheet);
    if (!room || (panel.sheet && application.statistics))
        return std::nullopt;
    panel.bounds = *room;
    panel.tabbed = panel.sheet || room->size.y < full_least;
    if (!panel.sheet)
        panel.bounds.size.y = std::min(room->size.y, panel.tabbed ? lab_sheet_height : lab_panel_height);
    panel.close = {{panel.bounds.right() - panel_pad - close_size, panel.bounds.top() + 10},
                   {close_size, close_size}};
    panel.title = {panel.bounds.left() + panel_pad, panel.close.center().y - text_height / 2};
    if (panel.tabbed)
        lay_tabs(panel, application.lab_tab, relation_count(application));
    else
        lay_whole(panel, relation_count(application));
    return panel;
}

std::string creature_title(const Application &application, const Creature &creature) {
    if (const auto name = application.name_of(creature.id); !name.empty())
        return std::string(name);
    if (const auto line = newcomer_line_name(application.world(), creature.tribe); !line.empty())
        return std::string(line) + "'S LINE";
    return (creature.role == Role::hunter ? "HUNTER " : "GRAZER ") + std::to_string(creature.id);
}

std::string lab_panel_title(const Application &application, const Creature &creature, float width) {
    auto name = creature_title(application, creature);
    const auto &settings = application.world().settings();
    const auto generation = "  GEN " + std::to_string(creature.generation) + "  ";
    auto title = name + generation + energy_words(settings, creature, true);
    if (kinetra::text_width(title) * text <= width)
        return title;
    title = name + generation + energy_words(settings, creature, false);
    while (kinetra::text_width(title) > width && name.size() > 1) {
        name.pop_back();
        title = name + "." + generation + energy_words(settings, creature, false);
    }
    return title;
}

namespace {
struct RelationWords {
    std::vector<std::string> forms;
    std::string ending{};
    std::optional<std::uint32_t> id{};
    bool lit{};
};

RelationWords dim_words(std::string words) {
    return {.forms = {std::move(words)}};
}

RelationWords related(const Application &application, std::uint32_t id, Role role) {
    RelationWords words{.forms = {}, .id = id, .lit = true};
    if (const auto name = application.name_of(id); !name.empty())
        words.forms = {std::string(name)};
    else
        words.forms = {(role == Role::hunter ? "HUNTER " : "GRAZER ") + std::to_string(id),
                       std::to_string(id)};
    return words;
}

std::string tribe_words(const Application &application, std::uint8_t tribe) {
    const auto line = newcomer_line_name(application.world(), tribe);
    return capitals(line.empty() ? feed_origin(application, tribe) : std::string(line) + "'S LINE");
}

RelationWords partner_words(const Application &application, std::uint32_t id) {
    auto words = related(application, id, Role::grazer);
    const auto *partner = creature_with(application.world().creatures(), id);
    const auto of_tribe = " OF " + tribe_words(application, partner->tribe);
    const auto names = words.forms;
    for (std::size_t form = 0; form < names.size(); ++form)
        words.forms.insert(words.forms.begin() + static_cast<std::ptrdiff_t>(form), names[form] + of_tribe);
    return words;
}

RelationWords gone_words(const Application &application, std::uint32_t id, Role role) {
    auto words = related(application, id, role);
    words.ending = ", GONE";
    words.id.reset();
    words.lit = false;
    return words;
}

std::string words_within(const RelationWords &name, float room) {
    const auto fits = [room](const std::string &words, float scale) {
        return kinetra::text_width(words) * scale <= room;
    };
    for (const float scale : {text, 1.f})
        for (const auto &form : name.forms)
            if (fits(form + name.ending, scale))
                return form + name.ending;
    auto start = name.forms.back();
    auto words = start + name.ending;
    while (!fits(words, 1) && start.size() > 1) {
        do
            start.pop_back();
        while (start.ends_with(' ') && start.size() > 1);
        words = start + "." + name.ending;
    }
    return words;
}

std::optional<float> width_of_second(const std::vector<RelationWords> &names, float room) {
    if (names.size() != 2)
        return std::nullopt;
    const float half = (room - name_gap) / 2, small = kinetra::text_width(words_within(names[1], half)),
                second = small * text <= half ? small * text : small, rest = room - name_gap - second;
    const bool fits = second <= half && kinetra::text_width(words_within(names[0], rest)) <= rest;
    return fits ? std::optional(second) : std::nullopt;
}

void lay_names(RelationRow &row, const std::vector<RelationWords> &names, bool share = false) {
    const float right = row.bounds.right();
    float left = row.bounds.left() + relation_label;
    const auto second = share ? width_of_second(names, right - left) : std::nullopt;
    const auto lay = [&](RelationName name) {
        name.bounds = {{left, row.bounds.top()},
                       {kinetra::text_width(name.words) * name.scale, row.bounds.size.y}};
        left = name.bounds.right() + name_gap;
        row.names.push_back(std::move(name));
    };
    for (std::size_t name = 0; name < names.size(); ++name) {
        const auto &[forms, ending, id, lit] = names[name];
        const auto others = "+" + std::to_string(names.size() - name);
        const float after =
            name + 1 == names.size() ? 0 : name_gap + second.value_or(kinetra::text_width(others) * text);
        const float room = right - left - after;
        const auto words = name == 0 || second ? words_within(names[name], room) : forms.front() + ending;
        const bool whole = kinetra::text_width(words) * text <= room;
        if (name > 0 && !whole && !second) {
            lay({.words = others, .lit = true, .scale = text});
            return;
        }
        lay({.words = words, .id = id, .lit = lit, .scale = whole ? text : 1});
    }
}
}

std::vector<RelationRow> relation_rows(const Application &application, const LabPanel &panel) {
    std::vector<RelationRow> rows;
    const auto *creature = application.panel_creature();
    if (!creature || panel.relations.empty())
        return rows;
    const auto relations = relations_of(application.world(), *creature);
    const auto add = [&](std::string_view label, std::string_view card, Color color,
                         const std::vector<RelationWords> &names, bool share = false) {
        RelationRow row{label, card, color, panel.relations[rows.size()], {}};
        lay_names(row, names, share);
        rows.push_back(std::move(row));
    };
    if (relations.acquainted)
        add("PARTNER", "evo.lab.partner", bond_color,
            {relations.partner ? partner_words(application, relations.partner->id) : dim_words("NONE YET")});
    std::vector<RelationWords> parents, children;
    for (const auto &[id, lives] : relations.parents)
        parents.push_back(lives ? related(application, id, creature->role)
                                : gone_words(application, id, creature->role));
    if (parents.empty())
        parents.push_back(dim_words("NONE"));
    for (const auto id : relations.children)
        children.push_back(related(application, id, creature->role));
    if (children.empty())
        children.push_back(dim_words(creature->children > 0 ? "NONE ALIVE" : "NONE YET"));
    add("PARENTS", "evo.lab.parents", kin_color, parents, true);
    add("CHILDREN", "evo.lab.children", kin_color, children);
    if (relations.acquainted) {
        const auto many = relations.known.size();
        add("KNOWS", "evo.lab.knows", bond_color,
            {many == 0
                 ? dim_words("NOBODY YET")
                 : RelationWords{.forms = {std::to_string(many) + (many == 1 ? " CREATURE" : " CREATURES")},
                                 .lit = true}});
    }
    return rows;
}

namespace {
bool on_lab_panel(const Application &application, Vec2 at, Vec2 viewport, const HandControls *controls,
                  const ui::Theme &theme, const std::optional<StatisticsSheet> &sheet) {
    if (const auto row = see_row(application, viewport, controls, sheet); row && row->bounds.contains(at))
        return true;
    if (const auto rules = rule_panel(application, viewport, controls, theme, sheet);
        rules && rules->bounds.contains(at))
        return true;
    const auto panel = lab_panel(application, viewport, controls, theme, sheet);
    return panel && panel->bounds.contains(at);
}
}

bool on_lab_chrome(const Application &application, Vec2 at, Vec2 viewport, const HandControls *controls,
                   const ui::Theme &theme) {
    return at.y <= chrome_bottom(application, viewport) ||
           on_lab_panel(application, at, viewport, controls, theme,
                        statistics_sheet(application, viewport, controls, theme));
}

std::optional<BarButton> bar_button_at(const Application &application, Vec2 at, float minimum, Vec2 viewport,
                                       const HandControls *controls, const ui::Theme &theme) {
    const auto sheet = statistics_sheet(application, viewport, controls, theme);
    const auto map = map_layout(application, theme, viewport);
    if ((sheet && sheet->bounds.contains(at)) || (map && map->bounds.contains(at)) ||
        on_lab_panel(application, at, viewport, controls, theme, sheet))
        return std::nullopt;
    const auto bar = top_bar(application, viewport);
    const std::array row{stats_button(application), bar.cinema.value_or(Rect{}),
                         rules_button(application, viewport).value_or(Rect{}), bar.views[0], bar.views[1]};
    const auto hit = ui::touch_hit(row, at, minimum);
    return hit ? std::optional(static_cast<BarButton>(*hit)) : std::nullopt;
}

LabPress press_lab(const Application &application, Vec2 at, float minimum, Vec2 viewport,
                   const HandControls *controls, const ui::Theme &theme) {
    LabPress press;
    press.taken = on_lab_chrome(application, at, viewport, controls, theme);
    if (const auto row = see_row(application, viewport, controls, theme); row && row->bounds.contains(at)) {
        if (row->ground && row->ground->bounds.contains(at))
            return press;
        if (const auto hit = ui::touch_hit(row->buttons, at, minimum))
            press.see = see_row_layers(application)[*hit];
        return press;
    }
    if (const auto panel = lab_panel(application, viewport, controls, theme);
        panel && panel->bounds.contains(at)) {
        std::vector<Rect> targets{panel->close, panel->follow.value_or(Rect{}),
                                  panel->rename.value_or(Rect{}), panel->keep.value_or(Rect{})};
        targets.insert(targets.end(), panel->tabs.begin(), panel->tabs.end());
        std::vector<std::optional<std::uint32_t>> related;
        for (const auto &row : relation_rows(application, *panel))
            for (const auto &name : row.names) {
                targets.push_back(name.bounds);
                related.push_back(name.id);
            }
        if (const auto hit = ui::touch_hit(targets, at, minimum)) {
            press.close = *hit == 0;
            press.follow = *hit == 1;
            press.rename = *hit == 2;
            press.keep = *hit == 3;
            if (const std::size_t names = 4 + panel->tabs.size(); *hit >= names)
                press.visit = related[*hit - names];
            else if (*hit > 3)
                press.tab = static_cast<LabTab>(*hit - 4);
        }
        return press;
    }
    if (const auto rules = rule_panel(application, viewport, controls, theme);
        rules && rules->bounds.contains(at)) {
        const auto hit = ui::touch_hit(std::array{rules->close, rules->reset}, at, minimum);
        press.rules = hit == 0u;
        press.reset_rules = hit == 1u;
        return press;
    }
    const auto button = bar_button_at(application, at, minimum, viewport, controls, theme);
    press.rules = button == BarButton::rules;
    if (button == BarButton::play || button == BarButton::lab)
        press.view = button == BarButton::play ? View::play : View::lab;
    press.taken = press.taken || press.rules || press.view;
    return press;
}

void draw_view_switch(Runtime &runtime, const Application &application) {
    const auto bar = top_bar(application, runtime.camera.viewport);
    for (std::size_t view = 0; view < bar.views.size(); ++view)
        draw_cell(runtime, bar.views[view], view_labels[view], 1, application.lab() == (view == 1));
}

namespace {
void draw_ground_legend(Runtime &runtime, const GroundLegend &legend) {
    const auto corner = legend.bounds.corner;
    kinetra::draw_text(runtime, ground_look::legend_title, kinetra::overlay::snapped(corner), 1,
                       runtime.theme().colors.dim);
    for (std::size_t index = 0; index < legend.marks.size(); ++index) {
        const auto &mark = ground_look::marks[index];
        const Vec2 at = corner + legend.marks[index],
                   swatch{ground_look::swatch_size, ground_look::swatch_size};
        kinetra::overlay::draw_rectangle(runtime, at, swatch, floor_color);
        kinetra::overlay::draw_rectangle(runtime, at, swatch,
                                         see_through(ground_look::pale, ground_look::pallor(mark.richness)));
        kinetra::overlay::draw_outline(runtime, at, swatch, 1, runtime.theme().colors.border);
        kinetra::draw_text(
            runtime, mark_words(mark),
            kinetra::overlay::snapped(at + Vec2{ground_look::swatch_size + ground_look::swatch_gap, 0}), 1,
            ground_look::number_color(mark.richness));
    }
}
}

void draw_see_row(Runtime &runtime, const Application &application, const HandControls *controls) {
    const auto viewport = runtime.camera.viewport;
    const auto &theme = ui::overlay_theme(runtime);
    const auto row = see_row(application, viewport, controls, theme);
    if (!row)
        return;
    const auto &colors = runtime.theme().colors;
    auto back = colors.surface;
    if (row->strip)
        back.a = 0.85f;
    kinetra::overlay::draw_rectangle(runtime, row->bounds.corner, row->bounds.size, back);
    if (!row->strip)
        kinetra::overlay::draw_outline(runtime, row->bounds.corner, row->bounds.size, 1, colors.border);
    kinetra::draw_text(runtime, "SEE", kinetra::overlay::snapped(row->label), text, colors.dim);
    const auto layers = see_row_layers(application);
    for (std::size_t index = 0; index < layers.size(); ++index)
        draw_cell(runtime, row->buttons[index], see_label(layers[index]), text,
                  application.sees(layers[index]));
    if (row->ground)
        draw_ground_legend(runtime, *row->ground);
    if (const auto hint = see_hint_rect(application, viewport, controls, theme)) {
        const Vec2 around{see_pad, see_pad};
        kinetra::overlay::draw_rectangle(runtime, hint->corner - around, hint->size + around * 2,
                                         colors.surface);
        kinetra::draw_text(runtime, see_hint, kinetra::overlay::snapped(hint->corner), 1, colors.dim);
    }
}

void draw_lab_panel(Runtime &runtime, const Application &application, const HandControls *controls,
                    std::optional<std::string_view> name_draft) {
    const auto &theme = ui::overlay_theme(runtime);
    const auto panel = lab_panel(application, runtime.camera.viewport, controls, theme);
    if (!panel)
        return;
    const auto &creature = *application.panel_creature();
    const auto &colors = runtime.theme().colors;
    const auto &bounds = panel->bounds;
    kinetra::overlay::draw_rectangle(runtime, bounds.corner, bounds.size, colors.surface);
    kinetra::overlay::draw_outline(runtime, bounds.corner, bounds.size, 1, colors.border);
    if (panel->sheet)
        draw_sheet_grip(runtime, bounds);
    const float room = panel->close.left() - panel_gap - panel->title.x;
    const auto title = lab_panel_title(application, creature, room);
    kinetra::draw_text(runtime, title, kinetra::overlay::snapped(panel->title), fitting(title, room),
                       colors.bright);
    ui::draw_icon_button(runtime, theme, panel->close, ui::Icon::close, 1.5f, false);
    if (panel->tabbed)
        for (std::size_t tab = 0; tab < lab_tab_count; ++tab)
            draw_cell(runtime, panel->tabs[tab], tab_labels[tab], text,
                      application.lab_tab == static_cast<LabTab>(tab));
    if (panel->follow && !name_draft) {
        const float size = fitting("FOLLOW", panel->follow->size.x - see_pad);
        draw_cell(runtime, *panel->follow, "FOLLOW", size, application.camera_locked());
        draw_cell(runtime, *panel->rename, "RENAME", size, false);
        if (panel->keep)
            draw_cell(runtime, *panel->keep, "KEEP", size, false);
    } else if (panel->follow) {
        const Rect field = *panel->name_field;
        const auto draft = "NAME  " + std::string(*name_draft) + "_";
        const float scale = fitting(draft, field.size.x - 2 * see_pad);
        kinetra::overlay::draw_rectangle(runtime, field.corner, field.size, colors.button);
        kinetra::overlay::draw_outline(runtime, field.corner, field.size, 1, attractor_color);
        kinetra::draw_text(
            runtime, draft,
            kinetra::overlay::snapped({field.left() + see_pad, field.center().y - drawn_height(scale) / 2}),
            scale, colors.text);
    }
    if (panel->goal) {
        kinetra::draw_text(runtime, "GOAL", kinetra::overlay::snapped(panel->goal->corner), 1, colors.dim);
        if (name_draft)
            kinetra::draw_text(runtime, naming_keys, naming_keys_rect(*panel).corner, 1, colors.dim);
        const auto words = goal_words(application.world(), creature);
        kinetra::draw_text(runtime, words, kinetra::overlay::snapped(panel->goal->corner + Vec2{0, 16}),
                           fitting(words, panel->goal->size.x), attractor_color);
    }
    if (panel->bars) {
        if (!panel->tabbed)
            kinetra::draw_text(runtime, "SENSES", kinetra::overlay::snapped(above(panel->bars->front())), 1,
                               colors.dim);
        draw_bars(runtime, application, creature, *panel->bars);
    }
    for (const auto &row : relation_rows(application, *panel)) {
        const float middle = row.bounds.center().y;
        kinetra::draw_text(runtime, row.label,
                           kinetra::overlay::snapped({row.bounds.left(), middle - drawn_height(1) / 2}), 1,
                           colors.dim);
        for (const auto &name : row.names)
            kinetra::draw_text(
                runtime, name.words,
                kinetra::overlay::snapped({name.bounds.left(), middle - drawn_height(name.scale) / 2}),
                name.scale, name.lit ? row.color : colors.dim);
    }
    if (panel->brain) {
        if (!panel->tabbed)
            kinetra::draw_text(runtime, "BRAIN AT WORK", kinetra::overlay::snapped(above(*panel->brain)), 1,
                               colors.dim);
        draw_graph(runtime, application, creature, *panel->brain);
    }
}

void explain_view_switch(ui::Frame &frame, const Application &application, Vec2 viewport) {
    const auto bar = top_bar(application, viewport);
    for (std::size_t view = 0; view < bar.views.size(); ++view)
        frame.explain(bar.views[view], view_cards[view]);
}

void explain_see_row(ui::Frame &frame, const Application &application, Vec2 viewport,
                     const HandControls *controls) {
    const auto row = see_row(application, viewport, controls, frame.theme());
    if (!row)
        return;
    frame.explain(row->bounds, "evo.lab.see");
    const auto layers = see_row_layers(application);
    for (std::size_t index = 0; index < row->buttons.size(); ++index) {
        const auto &button = row->buttons[index];
        const float left = std::max(button.left(), row->bounds.left()),
                    right = std::min(button.right(), row->bounds.right());
        if (right > left)
            frame.explain({{left, button.top()}, {right - left, button.size.y}}, see_card(layers[index]));
    }
    if (row->ground)
        frame.explain(row->ground->bounds, "evo.overlay.ground");
    if (const auto hint = see_hint_rect(application, viewport, controls, frame.theme()))
        frame.explain(*hint, "evo.lab.hint");
}

void explain_lab_panel(ui::Frame &frame, const Application &application, Vec2 viewport,
                       const HandControls *controls, bool naming) {
    const auto panel = lab_panel(application, viewport, controls, frame.theme());
    if (!panel)
        return;
    const auto &creature = *application.panel_creature();
    frame.explain(panel->bounds, "evo.lab.panel");
    const float room = panel->close.left() - panel_gap - panel->title.x;
    const auto title = lab_panel_title(application, creature, room);
    const float scale = fitting(title, room);
    frame.explain({panel->title, {kinetra::text_width(title) * scale, drawn_height(scale)}}, "evo.lab.title");
    frame.explain(panel->close, "evo.lab.close");
    if (panel->tabbed)
        for (std::size_t tab = 0; tab < lab_tab_count; ++tab)
            frame.explain(panel->tabs[tab], tab_cards[tab]);
    if (panel->follow && naming) {
        frame.explain(*panel->name_field, "evo.brain.naming");
        frame.explain(naming_keys_rect(*panel), "evo.brain.naming");
    } else if (panel->follow) {
        frame.explain(*panel->follow, "evo.lab.follow");
        frame.explain(*panel->rename, "evo.lab.rename");
        if (panel->keep)
            frame.explain(*panel->keep, "evo.lab.keep");
    }
    if (panel->goal)
        frame.explain({panel->goal->corner + Vec2{0, naming ? 12.f : 0.f},
                       panel->goal->size - Vec2{0, naming ? 12.f : 0.f}},
                      "evo.lab.goal");
    if (panel->bars)
        for (std::size_t bar = 0; bar < panel->bars->size(); ++bar)
            frame.explain((*panel->bars)[bar], bar_cards[bar]);
    for (const auto &row : relation_rows(application, *panel))
        frame.explain(row.bounds, row.card);
    if (!panel->brain)
        return;
    frame.explain(*panel->brain, "evo.lab.brain");
    const auto graph = brain_graph(*panel->brain);
    const float inputs = graph.inputs.front().x + node - graph.input_left;
    frame.explain({panel->brain->corner, {inputs, panel->brain->size.y}}, "evo.lab.inputs");
    const auto top = graph.hidden.front(), bottom = graph.hidden.back();
    frame.explain({{top.x - node, top.y - node / 2}, {2 * node, bottom.y - top.y + node}},
                  "evo.brain.hidden");
    for (std::size_t output = 0; output < output_count; ++output)
        frame.explain({graph.outputs[output] - Vec2{node / 2, node / 2},
                       {node * 1.5f + kinetra::text_width(output_labels[output]), node}},
                      output_cards[output]);
}

}
