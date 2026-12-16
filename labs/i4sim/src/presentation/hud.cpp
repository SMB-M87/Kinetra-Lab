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

/// HUD lines the statistics keep, shown or not, so the message does not jump when they toggle.
constexpr int statistics_lines = 2;
/// An i4sim message is a sentence, or a path with its parse error, which four lines hold at
/// a common window width. A longer one is cut; its full text is on stderr and in the status.
constexpr int max_message_lines = 4;
/// Empty HUD line between the inspection and the description, as before the message moved here.
constexpr int description_gap = 2;

/// One number of a statistics line with its words, such as `CONTACTS 3`.
template <typename... Parts> std::string counter(const Parts &...parts) {
    std::ostringstream text;
    (text << ... << parts);
    return text.str();
}

/// Run totals, with the counters of the coordination features that are on.
std::vector<HudCounter> totals_counters(const Simulation &simulation, double measured_ups) {
    const auto &motion = simulation.motion_settings();
    // Reached, then asked for, as in Demo.
    // Times show in seconds, never in ticks: the step is a numerical choice, not part of the factory.
    std::vector<HudCounter> counters{
        {counter("TIME ", std::fixed, std::setprecision(2), simulation.time(), " S"), "i4sim.hud.time"},
        {counter("UPS ", std::llround(measured_ups), "/", simulation.updates_per_second()), "i4sim.hud.ups"},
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

/// Run state and motion settings, with the wait counters of the traffic policies that are on.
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

/// The counters as one line, a space between each two.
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

/// Height of a HUD line at `place`'s scale.
float line_height(const HudPlace &place) {
    return hud::line_height * place.scale / hud::text_scale;
}

/// Where HUD text `text` on line `line` lies, its left `before` the text before it on that line.
kinetra::ui::Rect text_rect(Vec2 viewport, const HudPlace &place, int line, std::string_view before,
                            std::string_view text) {
    const float left = place.left + kinetra::text_width(before) * place.scale;
    return {{left, place.line_top(viewport, line)},
            {kinetra::text_width(text) * place.scale, line_height(place)}};
}

/// Draws `text` on HUD line `line` at `place`.
void draw_line(Runtime &runtime, const HudPlace &place, std::string_view text, int line, Color color) {
    draw_text(runtime, text, {place.left, place.line_top(runtime.camera.viewport, line)}, place.scale, color);
}

/// Registers each counter of a statistics line on HUD line `line`.
void explain_counters(kinetra::ui::Frame &frame, Vec2 viewport, const HudPlace &place, int line,
                      const std::vector<HudCounter> &counters) {
    std::string before;
    for (const auto &each : counters) {
        frame.explain(text_rect(viewport, place, line, before, each.text), each.card);
        before += each.text + " ";
    }
}
} // namespace

kinetra::ui::TouchControls<FactoryAction> touch_controls() {
    return kinetra::ui::TouchControls<FactoryAction>{
        {kinetra::ui::move_stick<FactoryAction>(),
         kinetra::ui::action_button(FactoryAction::restart, "R", kinetra::ui::TouchCorner::bottom_right)}};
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
    // Between the inner edges of the left corner's controls and the right corner's.
    float left = 0, right = viewport.x;
    for (const auto &state : content.controls->states())
        if (state.center.x < viewport.x / 2)
            left = std::max(left, state.center.x + state.radius);
        else
            right = std::min(right, state.center.x - state.radius);
    const float room = std::max(0.f, right - left - 2 * hud::margin);
    // A message wraps, so it counts at most as wide as the room holds at full scale: a long
    // one starts at the room's left and wraps at its right, never in a narrow middle.
    if (!content.message.empty())
        widest = std::max(widest, std::min(kinetra::text_width(content.message), room / hud::text_scale));
    const float scale = widest > 0 ? std::clamp(room / widest, 0.f, hud::text_scale) : hud::text_scale;
    // The lines start where the widest is centered; a message wraps at the room's right.
    const float start = std::max(left + hud::margin, (left + right - widest * scale) / 2);
    const float width = scale > 0 ? std::max(0.f, (right - hud::margin - start) / scale) : 0;
    return {start, scale, width};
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
/// The lines `message` takes at `place`: wrapped to its width, at most max_message_lines; none
/// for an empty message or a line too narrow for text.
std::vector<std::string> message_lines(const HudPlace &place, std::string_view message) {
    if (message.empty() || !(place.width > 0) || !(place.scale > 0))
        return {};
    return hud::error_lines(message, place.width, max_message_lines);
}
} // namespace

void draw_hud(Runtime &runtime, const Simulation &simulation, const HudContent &content) {
    const auto place = hud_place(runtime.camera.viewport, simulation, content);
    if (content.statistics) {
        draw_line(runtime, place, line_text(totals_counters(simulation, content.measured_ups)), 2,
                  hud::statistics_color);
        draw_line(runtime, place, line_text(motion_counters(simulation)), 1, hud::statistics_color);
    }
    // The message's line comes from hud_lines(), so its test covers where the message is drawn:
    // its last line directly above the statistics, the lines before it above.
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
        // In the theme's value color: it stands out from the statistics without reading as an error.
        draw_line(runtime, place, content.description, lines.description, runtime.theme().colors.value);
}

float hud_top(Vec2 viewport, const Simulation &simulation, const HudContent &content) {
    const auto place = hud_place(viewport, simulation, content);
    const int message_count = int(message_lines(place, content.message).size());
    const auto lines = hud_lines(message_count);
    const int highest = !content.description.empty() ? lines.description
                        : content.selected_producer  ? lines.inspection
                        : message_count > 0          ? lines.message + message_count - 1
                                                     : statistics_lines;
    return place.line_top(viewport, highest);
}

void explain_hud(kinetra::ui::Frame &frame, Vec2 viewport, const Simulation &simulation,
                 const HudContent &content) {
    const auto place = hud_place(viewport, simulation, content);
    if (content.statistics) {
        explain_counters(frame, viewport, place, 2, totals_counters(simulation, content.measured_ups));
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
    // The touch controls, over the HUD, as the session draws them (touch_controls()).
    if (content.controls && content.controls->shown()) {
        constexpr std::array control_cards{"i4sim.hud.move_stick", "i4sim.hud.restart_button"};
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
    // In the lab's look (i4sim::theme(), which the session gives the Runtime): its accent, surface
    // and text.
    const auto &colors = runtime.theme().colors;
    const Vec2 size = box.max - box.min;
    draw_rectangle(runtime, box.min, size, lit ? colors.accent : colors.surface);
    draw_outline(runtime, box.min, size, 2, lit ? colors.bright : colors.accent);
    const Color mark = lit ? colors.surface : colors.bright;
    // The row: the play mark (14 pixels wide), 8 pixels, RUN at scale 2 and, when the box has
    // room for it with 14 pixels on each side, 12 pixels and the hint at scale 1; a box narrowed
    // for a small viewport shows the mark and RUN alone. The row is centered in the box.
    constexpr std::string_view hint = "CLICK OR SPACE";
    constexpr float mark_width = 14, run_gap = 8, hint_gap = 12, inset = 14;
    const float run_width = mark_width + run_gap + 2 * text_width("RUN");
    const float full_width = run_width + hint_gap + text_width(hint);
    const bool with_hint = full_width + 2 * inset <= size.x;
    const float left = box.min.x + (size.x - (with_hint ? full_width : run_width)) / 2;
    // The play mark: a triangle 16 pixels high, pointing right.
    const Vec2 tip{left + mark_width, box.min.y + size.y / 2};
    const std::array corners{runtime.camera.screen_to_world(tip + Vec2{-14, -8}),
                             runtime.camera.screen_to_world(tip),
                             runtime.camera.screen_to_world(tip + Vec2{-14, 8})};
    runtime.renderer().polygon(corners, mark);
    // RUN at scale 2 (14 pixels high) and the hint at scale 1 beside it, both centered on the
    // mark.
    const float run_left = left + mark_width + run_gap;
    draw_text(runtime, "RUN", snapped(Vec2{run_left, tip.y - 7}), 2, mark);
    if (with_hint)
        draw_text(runtime, hint, snapped(Vec2{left + run_width + hint_gap, tip.y - 3.5f}), 1,
                  lit ? colors.surface : colors.text);
}
} // namespace i4sim
