#include "i4sim/presentation/detail/hud.h"

#include <kinetra/runtime/bitmap_text.h>
#include <kinetra/runtime/font.h>
#include <kinetra/runtime/hud_text.h>
#include <kinetra/runtime/overlay_style.h>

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

constexpr int statistics_lines = 2;
constexpr int max_message_lines = 4;
constexpr int description_gap = 2;
constexpr int totals_line = 2;
constexpr std::string_view ups_card = "i4sim.hud.ups";
constexpr std::string_view ups_name = "UPS ";
constexpr float meter_gap = 2;
constexpr float meter_height = 2;
constexpr float meter_least = 2;

template <typename... Parts> std::string counter(const Parts &...parts) {
    std::ostringstream text;
    (text << ... << parts);
    return text.str();
}

std::vector<HudCounter> totals_counters(const Simulation &simulation, double measured_ups) {
    const auto &motion = simulation.motion_settings();
    std::vector<HudCounter> counters{
        {counter("TIME ", std::fixed, std::setprecision(2), simulation.time(), " S"), "i4sim.hud.time"},
        {counter(ups_name, std::llround(measured_ups), "/", simulation.updates_per_second()), ups_card},
        {counter("CONTACTS ", simulation.motion().collisions()), "i4sim.hud.contacts"},
        {counter("DURATION ", std::fixed, std::setprecision(2),
                 double(simulation.motion().contact_ticks()) / motion.steps_per_second, " S"),
         "i4sim.hud.duration"}};
    if (motion.predictive_passing && supports_predictive_passing(motion.profile))
        counters.push_back({counter("PASS ", simulation.passing().pairs()), "i4sim.hud.pass"});
    if (motion.corridor_traffic)
        counters.push_back(
            {counter("RETREAT ", simulation.traffic().corridor_recoveries()), "i4sim.hud.retreat"});
    return counters;
}

std::vector<HudCounter> motion_counters(const Simulation &simulation) {
    const auto &motion = simulation.motion_settings();
    std::vector<HudCounter> counters{{simulation.running() ? "RUNNING" : "PAUSED", "i4sim.hud.running"},
                                     {counter("SPEED ", motion.speed), "i4sim.hud.speed"},
                                     {counter("FORCE ", motion.acceleration_limit), "i4sim.hud.force"},
                                     {counter("HORIZON ", motion.horizon), "i4sim.hud.horizon"},
                                     {counter("STEP ", motion.steps_per_second), "i4sim.hud.step"}};
    if (motion.profile == SteeringProfile::reciprocal)
        counters.push_back(
            {counter("AVOID LIMIT ", simulation.motion().avoidance_limited()), "i4sim.hud.avoid_limit"});
    if (motion.parking_traffic)
        counters.push_back(
            {counter("PARK WAIT ", simulation.fleet().parking_waiting()), "i4sim.hud.park_wait"});
    if (motion.junction_traffic)
        counters.push_back({counter("CROSS WAIT ", simulation.fleet().junction_waiting(), "/",
                                    simulation.floor_plan().junction_count()),
                            "i4sim.hud.cross_wait"});
    if (motion.corridor_traffic)
        counters.push_back({counter("LANE WAIT ", simulation.fleet().corridor_waiting(), "/",
                                    simulation.floor_plan().corridor_count()),
                            "i4sim.hud.lane_wait"});
    if (motion.junction_traffic || motion.corridor_traffic)
        counters.push_back({counter("EXIT ", simulation.fleet().exit_waiting()), "i4sim.hud.exit"});
    return counters;
}

std::string line_text(const std::vector<HudCounter> &counters) {
    std::string text;
    for (const auto &each : counters)
        text += (text.empty() ? "" : " ") + each.text;
    return text;
}

std::string producer_text(const Simulation &simulation, std::size_t index) {
    const auto &producer = simulation.production().producers().at(index);
    return producer.definition.id + " | QUEUE " + std::to_string(producer.queue.size()) + " | REMAINING " +
           std::to_string(producer.remaining) + " | TASKS " + std::to_string(producer.interactions) +
           (producer.blocked ? " | BLOCKED" : "");
}

float line_height(const HudPlace &place) {
    return hud::line_height * place.scale / hud::text_scale;
}

kinetra::ui::Rect text_rect(Vec2 viewport, const HudPlace &place, int line, std::string_view before,
                            std::string_view text) {
    const float left = place.left + kinetra::text_width(before) * place.scale;
    return {{left, place.line_top(viewport, line)},
            {kinetra::text_width(text) * place.scale, line_height(place)}};
}

void draw_line(Runtime &runtime, const HudPlace &place, std::string_view text, int line, Color color) {
    draw_text(runtime, text, {place.left, place.line_top(runtime.camera.viewport, line)}, place.scale, color);
}

void explain_counters(kinetra::ui::Frame &frame, Vec2 viewport, const HudPlace &place, int line,
                      const std::vector<HudCounter> &counters) {
    std::string before;
    for (const auto &each : counters) {
        frame.explain(text_rect(viewport, place, line, before, each.text), each.card);
        before += each.text + " ";
    }
}
}

kinetra::ui::TouchControls<FactoryAction> touch_controls() {
    return kinetra::ui::TouchControls<FactoryAction>{
        {kinetra::ui::action_button(FactoryAction::restart, "R", kinetra::ui::TouchCorner::bottom_right)}};
}

float HudPlace::line_top(Vec2 viewport, int line) const {
    if (scale == hud::text_scale)
        return hud::line_top(viewport, line);
    return viewport.y - static_cast<float>(line) * hud::line_height * scale / hud::text_scale;
}

HudPlace hud_place(Vec2 viewport, const Simulation &simulation, const HudContent &content) {
    if (!content.controls || !content.controls->shown())
        return {hud::margin, hud::text_scale, hud::line_width(viewport.x)};
    float widest = 0;
    const auto widen = [&widest](std::string_view text) {
        widest = std::max(widest, kinetra::text_width(text));
    };
    if (content.statistics) {
        widen(line_text(totals_counters(simulation, content.measured_ups)));
        widen(line_text(motion_counters(simulation)));
    }
    if (content.selected_producer)
        widen(producer_text(simulation, *content.selected_producer));
    widen(content.description);
    float left = 0, right = viewport.x;
    for (const auto &state : content.controls->states())
        if (state.center.x < viewport.x / 2)
            left = std::max(left, state.center.x + state.radius);
        else
            right = std::min(right, state.center.x - state.radius);
    const float room = std::max(0.f, right - left - 2 * hud::margin);
    if (!content.message.empty())
        widest = std::max(widest, std::min(kinetra::text_width(content.message), room / hud::text_scale));
    const float scale = widest > 0 ? std::clamp(room / widest, 0.f, hud::text_scale) : hud::text_scale;
    const float start = left + hud::margin;
    const float width = scale > 0 ? std::max(0.f, (right - hud::margin - start) / scale) : 0;
    return {start, scale, width};
}

std::optional<UpsMeter> ups_meter(Vec2 viewport, const Simulation &simulation, const HudContent &content) {
    if (!content.statistics)
        return std::nullopt;
    const auto place = hud_place(viewport, simulation, content);
    std::string before;
    for (const auto &each : totals_counters(simulation, content.measured_ups)) {
        if (each.card != ups_card) {
            before += each.text + " ";
            continue;
        }
        const auto number = text_rect(viewport, place, totals_line, before + std::string(ups_name),
                                      std::string_view(each.text).substr(ups_name.size()));
        const kinetra::ui::Rect track{
            {number.corner.x, number.corner.y + (font::cap_height + meter_gap) * place.scale},
            {number.size.x, std::max(meter_least, meter_height * place.scale)}};
        const double reached = content.measured_ups / double(simulation.updates_per_second());
        return UpsMeter{track, track.size.x * float(std::clamp(reached, 0.0, 1.0))};
    }
    return std::nullopt;
}

HudLines hud_lines(int message_lines) {
    if (message_lines < 0)
        throw std::invalid_argument("A message cannot have a negative number of lines");
    HudLines lines;
    lines.message = statistics_lines + 1;
    lines.inspection = lines.message + message_lines;
    lines.description = lines.inspection + description_gap;
    return lines;
}

namespace {
std::vector<std::string> message_lines(const HudPlace &place, std::string_view message) {
    if (message.empty() || !(place.width > 0) || !(place.scale > 0))
        return {};
    return hud::error_lines(message, place.width, max_message_lines);
}
}

void draw_hud(Runtime &runtime, const Simulation &simulation, const HudContent &content) {
    const auto place = hud_place(runtime.camera.viewport, simulation, content);
    if (content.statistics) {
        draw_line(runtime, place, line_text(totals_counters(simulation, content.measured_ups)), totals_line,
                  hud::statistics_color);
        if (const auto meter = ups_meter(runtime.camera.viewport, simulation, content)) {
            const auto &colors = runtime.theme().colors;
            kinetra::overlay::draw_rectangle(runtime, meter->track.corner, meter->track.size, colors.border);
            kinetra::overlay::draw_rectangle(runtime, meter->track.corner,
                                             {meter->filled, meter->track.size.y}, colors.accent);
        }
        draw_line(runtime, place, line_text(motion_counters(simulation)), 1, hud::statistics_color);
    }
    const auto message = message_lines(place, content.message);
    const int count = int(message.size());
    const int lowest = hud_lines(0).message;
    for (int i = 0; i < count; ++i)
        draw_line(runtime, place, message[std::size_t(i)], lowest + count - 1 - i, hud::error_color);
    const auto lines = hud_lines(count);
    if (content.selected_producer)
        draw_line(runtime, place, producer_text(simulation, *content.selected_producer), lines.inspection,
                  hud::statistics_color);
    if (!content.description.empty())
        draw_line(runtime, place, content.description, lines.description, runtime.theme().colors.value);
}

void explain_hud(kinetra::ui::Frame &frame, Vec2 viewport, const Simulation &simulation,
                 const HudContent &content) {
    const auto place = hud_place(viewport, simulation, content);
    if (content.statistics) {
        explain_counters(frame, viewport, place, totals_line,
                         totals_counters(simulation, content.measured_ups));
        explain_counters(frame, viewport, place, 1, motion_counters(simulation));
    }
    const int message_count = int(message_lines(place, content.message).size());
    const auto lines = hud_lines(message_count);
    if (message_count > 0) {
        const float top = place.line_top(viewport, lines.message + message_count - 1);
        frame.explain(
            {{place.left, top},
             {place.width * place.scale, place.line_top(viewport, lines.message) + line_height(place) - top}},
            "i4sim.hud.message");
    }
    if (content.selected_producer)
        frame.explain(text_rect(viewport, place, lines.inspection, {},
                                producer_text(simulation, *content.selected_producer)),
                      "i4sim.hud.producer");
    if (!content.description.empty())
        frame.explain(text_rect(viewport, place, lines.description, {}, content.description),
                      "i4sim.hud.description");
    if (content.controls && content.controls->shown()) {
        constexpr std::array control_cards{"i4sim.hud.restart_button"};
        const auto states = content.controls->states();
        for (std::size_t i = 0; i < states.size() && i < control_cards.size(); ++i)
            frame.explain({states[i].center - Vec2{states[i].radius, states[i].radius},
                           Vec2{2 * states[i].radius, 2 * states[i].radius}},
                          control_cards[i]);
    }
}

void explain_start_button(kinetra::ui::Frame &frame, Aabb box) {
    frame.explain({box.min, box.max - box.min}, "i4sim.hud.run");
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
