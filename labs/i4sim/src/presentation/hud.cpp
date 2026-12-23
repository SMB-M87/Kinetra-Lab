#include "i4sim/presentation/detail/hud.h"

#include "i4sim/presentation/end_report.h"
#include "kinetra_lab/session.h"
#include "kinetra_lab/status.h"

#include <kinetra/runtime/bitmap_text.h>
#include <kinetra/runtime/font.h>
#include <kinetra/runtime/hud_text.h>
#include <kinetra/runtime/overlay_style.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/runtime/ui/draw.h>
#include <kinetra/runtime/ui/status_strip.h>
#include <kinetra/view/ui/touch_target.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace i4sim {
namespace {
using namespace kinetra;

constexpr int description_gap = 2;
constexpr std::string_view ups_card = "i4sim.hud.ups";
constexpr float least_inspector_height = inspector_title_height + 60, graph_gap = 12;

template <typename... Parts> std::string counter(const Parts &...parts) {
    std::ostringstream text;
    (text << ... << parts);
    return text.str();
}

kinetra::ui::StatusItem ups_item(const Simulation &simulation, double measured_ups) {
    return kinetra_lab::ups_item(measured_ups, double(simulation.updates_per_second()));
}

std::vector<HudCounter> motion_counters(const Simulation &simulation) {
    const auto &motion = simulation.motion_settings();
    std::vector<HudCounter> counters{
        {"", simulation.running() ? "Running" : "Paused", "i4sim.hud.running", true},
        {"Speed", counter(motion.speed), "i4sim.hud.speed"},
        {"Force", counter(motion.acceleration_limit), "i4sim.hud.force"},
        {"Horizon", counter(motion.horizon), "i4sim.hud.horizon"},
        {"Step", counter(motion.steps_per_second), "i4sim.hud.step"}};
    if (motion.profile == SteeringProfile::reciprocal)
        counters.push_back(
            {"Avoid limit", counter(simulation.motion().avoidance_limited()), "i4sim.hud.avoid_limit"});
    if (motion.parking_traffic)
        counters.push_back(
            {"Park wait", counter(simulation.fleet().parking_waiting()), "i4sim.hud.park_wait"});
    if (motion.junction_traffic)
        counters.push_back(
            {"Cross wait",
             counter(simulation.fleet().junction_waiting(), " / ", simulation.floor_plan().junction_count()),
             "i4sim.hud.cross_wait"});
    if (motion.corridor_traffic)
        counters.push_back(
            {"Lane wait",
             counter(simulation.fleet().corridor_waiting(), " / ", simulation.floor_plan().corridor_count()),
             "i4sim.hud.lane_wait"});
    if (motion.junction_traffic || motion.corridor_traffic)
        counters.push_back({"Exit", counter(simulation.fleet().exit_waiting()), "i4sim.hud.exit"});
    return counters;
}

std::vector<std::vector<HudCounter>> strip_counters(const Simulation &simulation, double measured_ups) {
    return {totals_counters(simulation, measured_ups), motion_counters(simulation)};
}

std::string counter_text(const HudCounter &each) {
    return each.name.empty() ? each.value : each.name + " " + each.value;
}

std::vector<kinetra::ui::StatusRow> status_rows(const std::vector<std::vector<HudCounter>> &groups,
                                                const Simulation &simulation, double measured_ups,
                                                const kinetra::ui::Theme &theme) {
    std::vector<kinetra::ui::StatusRow> rows;
    for (const auto &group : groups) {
        auto &row = rows.emplace_back();
        for (const auto &each : group) {
            row.push_back({each.name, each.value});
            if (each.dot)
                row.back().dot = simulation.running() ? theme.colors.on : theme.colors.dim;
            if (each.card == ups_card)
                row.back().meter = ups_item(simulation, measured_ups).meter;
        }
    }
    return rows;
}

kinetra::ui::StatusStripLayout strip_layout(Vec2 viewport, const HudPlace &place,
                                            const std::vector<kinetra::ui::StatusRow> &rows,
                                            const kinetra::ui::Theme &theme) {
    return kinetra::ui::status_strip_layout(theme, rows, {place.left, viewport.y - hud::margin},
                                            place.width * place.scale, place.scale);
}

std::string producer_text(const Simulation &simulation, std::size_t index) {
    const auto &producer = simulation.production().producers().at(index);
    return producer.definition.id + " | QUEUE " + std::to_string(producer.queue.size()) + " | REMAINING " +
           std::to_string(producer.remaining) + " | TASKS " + std::to_string(producer.interactions) +
           (producer.blocked ? " | BLOCKED" : "");
}

bool touch_shown(const HudContent &content) {
    return content.controls && content.controls->shown();
}

float line_height(const HudPlace &place) {
    return hud::line_height * place.scale / hud::text_scale;
}

kinetra::ui::Rect text_rect(Vec2 viewport, const HudPlace &place, int line, std::string_view text) {
    return {{place.left, place.line_top(viewport, line)},
            {kinetra::text_width(text) * place.scale, line_height(place)}};
}

void draw_line(Runtime &runtime, const HudPlace &place, std::string_view text, int line, Color color) {
    draw_text(runtime, text, {place.left, place.line_top(runtime.camera.viewport, line)}, place.scale, color);
}

int strip_lines(Vec2 viewport, const HudPlace &place, const kinetra::ui::StatusStripLayout &layout) {
    if (!(layout.panel.size.y > 0) || !(line_height(place) > 0))
        return 0;
    int lines = 0;
    while (place.line_top(viewport, lines) > layout.panel.top())
        ++lines;
    return lines;
}
}

std::vector<HudCounter> totals_counters(const Simulation &simulation, double measured_ups) {
    const auto &motion = simulation.motion_settings();
    std::vector<HudCounter> counters{
        {"Time", counter(std::fixed, std::setprecision(2), simulation.time(), " s"), "i4sim.hud.time"},
        {"UPS", ups_item(simulation, measured_ups).value, ups_card},
        {"Contacts", counter(simulation.motion().collisions()), "i4sim.hud.contacts"},
        {"Duration", counter(std::fixed, std::setprecision(2), simulation.motion().contact_seconds(), " s"),
         "i4sim.hud.duration"}};
    if (motion.predictive_passing && supports_predictive_passing(motion.profile))
        counters.push_back({"Pass", counter(simulation.passing().pairs()), "i4sim.hud.pass"});
    if (motion.corridor_traffic)
        counters.push_back(
            {"Retreat", counter(simulation.traffic().corridor_recoveries()), "i4sim.hud.retreat"});
    return counters;
}

kinetra::ui::TouchControls<FactoryAction> touch_controls() {
    return kinetra::ui::TouchControls<FactoryAction>{{}};
}

float HudPlace::line_top(Vec2 viewport, int line) const {
    if (scale == hud::text_scale)
        return hud::line_top(viewport, line);
    return viewport.y - static_cast<float>(line) * hud::line_height * scale / hud::text_scale;
}

HudPlace hud_place(Vec2 viewport, const Simulation &simulation, const HudContent &content) {
    if (!touch_shown(content))
        return {hud::margin, hud::text_scale, hud::line_width(viewport.x)};
    float widest = 0;
    const auto widen = [&widest](std::string_view text) {
        widest = std::max(widest, kinetra::text_width(text));
    };
    if (content.statistics)
        for (const auto &group : strip_counters(simulation, content.measured_ups))
            for (const auto &each : group)
                widen(counter_text(each));
    if (content.selected_producer)
        widen(producer_text(simulation, *content.selected_producer));
    widen(content.description);
    const auto span = content.controls->free_span(viewport);
    const float room = std::max(0.f, span.width() - 2 * hud::margin);
    const float scale = widest > 0 ? std::clamp(room / widest, 0.f, hud::text_scale) : hud::text_scale;
    const float start = span.left + hud::margin;
    const float width = scale > 0 ? std::max(0.f, (span.right - hud::margin - start) / scale) : 0;
    return {start, scale, width};
}

kinetra::ui::StatusMessage hud_message(std::string_view message) {
    const auto colon = message.find(": ");
    if (colon == std::string_view::npos)
        return {kinetra_lab::sentence_case(message), {}};
    return {kinetra_lab::sentence_case(message.substr(0, colon)),
            kinetra_lab::sentence_case(message.substr(colon + 2))};
}

std::optional<kinetra::ui::StatusMeter> ups_meter(Vec2 viewport, const Simulation &simulation,
                                                  const HudContent &content,
                                                  const kinetra::ui::Theme &theme) {
    if (!content.statistics)
        return std::nullopt;
    const auto place = hud_place(viewport, simulation, content);
    const auto groups = strip_counters(simulation, content.measured_ups);
    const auto layout =
        strip_layout(viewport, place, status_rows(groups, simulation, content.measured_ups, theme), theme);
    for (const auto &item : layout.rows.front())
        if (item.meter)
            return item.meter;
    return std::nullopt;
}

HudLines hud_lines(int statistics_lines) {
    if (statistics_lines < 0)
        throw std::invalid_argument("The statistics cannot cover a negative number of lines");
    HudLines lines;
    lines.inspection = statistics_lines + 1;
    lines.description = lines.inspection + description_gap;
    return lines;
}

namespace {
kinetra::ui::MessageCardLayout message_card(Vec2 viewport, const HudPlace &place, const HudContent &content,
                                            const kinetra::ui::Theme &theme) {
    if (content.message.empty() || !(place.scale > 0))
        return {};
    const auto below = [&](float top) {
        return kinetra::ui::message_card_layout(theme, hud_message(content.message),
                                                {{0, top}, {viewport.x, std::max(0.f, viewport.y - top)}},
                                                place.scale);
    };
    auto card = below(kinetra::SettingsOverlay::toolbar_height);
    const auto &avoid = content.avoid;
    if (avoid && card.card.left() < avoid->right() && avoid->left() < card.card.right() &&
        card.card.top() < avoid->bottom() && avoid->top() < card.card.bottom())
        card = below(avoid->bottom());
    return card;
}

HudLines lines_above(Vec2 viewport, const Simulation &simulation, const HudContent &content,
                     const HudPlace &place, const kinetra::ui::Theme &theme) {
    if (!content.statistics)
        return hud_lines(0);
    const auto rows = status_rows(strip_counters(simulation, content.measured_ups), simulation,
                                  content.measured_ups, theme);
    return hud_lines(strip_lines(viewport, place, strip_layout(viewport, place, rows, theme)));
}

int description_top(const HudLines &lines, const std::vector<std::string> &description) {
    return lines.description + static_cast<int>(description.size()) - 1;
}
}

std::vector<std::string> description_lines(Vec2 viewport, const HudPlace &place, const HudContent &content,
                                           const HudLines &lines) {
    if (content.description.empty())
        return {};
    if (touch_shown(content))
        return {std::string(content.description)};
    if (!(place.width > 0))
        return {};
    const int room =
        hud::lines_below(viewport, kinetra::SettingsOverlay::toolbar_height) - lines.description + 1;
    return hud::error_lines(content.description, place.width, std::max(1, room));
}

void draw_hud(Runtime &runtime, const Simulation &simulation, const HudContent &content) {
    const Vec2 viewport = runtime.camera.viewport;
    const auto &theme = runtime.theme();
    const auto place = hud_place(viewport, simulation, content);
    if (content.statistics) {
        const auto rows = status_rows(strip_counters(simulation, content.measured_ups), simulation,
                                      content.measured_ups, theme);
        kinetra::ui::draw_status_strip(runtime, theme, rows, strip_layout(viewport, place, rows, theme),
                                       place.scale);
    }
    kinetra::ui::draw_message_card(runtime, theme, message_card(viewport, place, content, theme), place.scale,
                                   kinetra::ui::message_opacity(content.message_age, theme.motion));
    const auto lines = lines_above(viewport, simulation, content, place, theme);
    if (content.selected_producer)
        draw_line(runtime, place, producer_text(simulation, *content.selected_producer), lines.inspection,
                  theme.colors.text);
    const auto description = description_lines(viewport, place, content, lines);
    int line = description_top(lines, description);
    for (const auto &text : description)
        draw_line(runtime, place, text, line--, theme.colors.value);
}

void explain_hud(kinetra::ui::Frame &frame, Vec2 viewport, const Simulation &simulation,
                 const HudContent &content) {
    const auto &theme = frame.theme();
    const auto place = hud_place(viewport, simulation, content);
    if (content.statistics) {
        const auto groups = strip_counters(simulation, content.measured_ups);
        const auto layout = strip_layout(viewport, place,
                                         status_rows(groups, simulation, content.measured_ups, theme), theme);
        for (std::size_t r = 0; r < groups.size(); ++r)
            for (std::size_t i = 0; i < groups[r].size(); ++i)
                frame.explain(layout.rows[r][i].item, groups[r][i].card);
    }
    const auto card = message_card(viewport, place, content, theme);
    if (card.card.size.x > 0 && kinetra::ui::message_opacity(content.message_age, theme.motion) > 0)
        frame.explain(card.card, "i4sim.hud.message");
    const auto lines = lines_above(viewport, simulation, content, place, theme);
    if (content.selected_producer)
        frame.explain(text_rect(viewport, place, lines.inspection,
                                producer_text(simulation, *content.selected_producer)),
                      "i4sim.hud.producer");
    const auto description = description_lines(viewport, place, content, lines);
    if (!description.empty()) {
        auto area = text_rect(viewport, place, description_top(lines, description), description.front());
        for (const auto &text : description)
            area.size.x = std::max(area.size.x, kinetra::text_width(text) * place.scale);
        area.size.y *= static_cast<float>(description.size());
        frame.explain(area, "i4sim.hud.description");
    }
}

void explain_start_button(kinetra::ui::Frame &frame, Aabb box) {
    frame.explain({box.min, box.max - box.min}, "i4sim.hud.run");
}

kinetra::ui::Rect edit_button_rect(kinetra::GifButton gif, float window_width) {
    return run_toolbar(gif, window_width).edit;
}

bool on_edit_button(Vec2 point, float smallest, kinetra::GifButton gif, float window_width) {
    const auto [report, compare, edit] = run_toolbar(gif, window_width);
    return kinetra::ui::touch_hit(std::array{edit, report, compare}, point, smallest) == 0;
}

void draw_edit_button(Runtime &runtime, bool lit, kinetra::GifButton gif) {
    kinetra::ui::draw_text_button(runtime, kinetra::ui::overlay_theme(runtime),
                                  edit_button_rect(gif, runtime.camera.viewport.x), "EDIT", 1, lit);
}

kinetra::InspectorLayout layout_below_toolbar(const kinetra::DebugMenu &menu, Vec2 viewport,
                                              const kinetra::InspectorView &view,
                                              const kinetra::InspectorSnapshot *snapshot, bool frame_times,
                                              kinetra::GifButton gif) {
    using Overlay = kinetra::SettingsOverlay;
    auto layout = kinetra::inspector_layout(menu, viewport, &view, snapshot, frame_times,
                                            kinetra_lab::statistics_space);
    const float toolbar_right = run_toolbar(gif, viewport.x).edit.right();
    constexpr float top = Overlay::toolbar_height + kinetra::inspector_margin;
    if (layout.inspector && view.bounds(*snapshot, *layout.inspector).min.x < toolbar_right) {
        auto &area = *layout.inspector;
        area.min.y = top;
        area.max.y = std::max(
            area.max.y, std::min(top + least_inspector_height, viewport.y - kinetra_lab::statistics_space));
        if (layout.graph)
            layout.graph->y = view.bounds(*snapshot, area).max.y + graph_gap;
    } else if (!layout.inspector && layout.graph && layout.graph->x < toolbar_right) {
        layout.graph->y = top;
    }
    return layout;
}

void draw_start_button(Runtime &runtime, Aabb box, bool lit) {
    using kinetra::overlay::draw_outline;
    using kinetra::overlay::draw_rectangle;
    using kinetra::overlay::snapped;
    const auto &colors = runtime.theme().colors;
    const Vec2 size = box.max - box.min;
    draw_rectangle(runtime, box.min, size, lit ? colors.accent : colors.surface);
    draw_outline(runtime, box.min, size, 2, lit ? colors.bright : colors.accent);
    const Color mark = lit ? colors.surface : colors.bright;
    constexpr std::string_view hint = "CLICK OR SPACE";
    constexpr float mark_width = 14, run_gap = 8, hint_gap = 12, inset = 14;
    const float run_width = mark_width + run_gap + 2 * text_width("RUN");
    const float full_width = run_width + hint_gap + text_width(hint);
    const bool with_hint = full_width + 2 * inset <= size.x;
    const float left = box.min.x + (size.x - (with_hint ? full_width : run_width)) / 2;
    const Vec2 tip{left + mark_width, box.min.y + size.y / 2};
    const std::array corners{runtime.camera.screen_to_world(tip + Vec2{-14, -8}),
                             runtime.camera.screen_to_world(tip),
                             runtime.camera.screen_to_world(tip + Vec2{-14, 8})};
    runtime.renderer().polygon(corners, mark);
    const float run_left = left + mark_width + run_gap;
    draw_text(runtime, "RUN", snapped(Vec2{run_left, tip.y - 7}), 2, mark);
    if (with_hint)
        draw_text(runtime, hint, snapped(Vec2{left + run_width + hint_gap, tip.y - 3.5f}), 1,
                  lit ? colors.surface : colors.text);
}
}
