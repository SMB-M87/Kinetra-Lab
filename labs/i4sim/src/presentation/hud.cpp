#include "i4sim/presentation/detail/hud.h"

#include <kinetra/runtime/bitmap_text.h>
#include <kinetra/runtime/font.h>
#include <kinetra/runtime/hud_text.h>
#include <kinetra/runtime/overlay_style.h>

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

/// Where HUD text `text` on line `line` lies, its left `before` the text before it on that line.
kinetra::ui::Rect text_rect(Vec2 viewport, int line, std::string_view before, std::string_view text) {
    const float left = hud::margin + kinetra::text_width(before) * hud::text_scale;
    return {{left, hud::line_top(viewport, line)},
            {kinetra::text_width(text) * hud::text_scale, hud::line_height}};
}

/// Registers each counter of a statistics line on HUD line `line`.
void explain_counters(kinetra::ui::Frame &frame, Vec2 viewport, int line,
                      const std::vector<HudCounter> &counters) {
    std::string before;
    for (const auto &each : counters) {
        frame.explain(text_rect(viewport, line, before, each.text), each.card);
        before += each.text + " ";
    }
}
} // namespace

HudLines hud_lines(int message_lines) {
    if (message_lines < 0)
        throw std::invalid_argument("A message cannot have a negative number of lines");
    HudLines lines;
    lines.message = statistics_lines + 1;
    lines.inspection = lines.message + message_lines;
    lines.description = lines.inspection + description_gap;
    return lines;
}

void draw_hud(Runtime &runtime, const Simulation &simulation, const HudContent &content) {
    if (content.statistics) {
        hud::draw_line(runtime, line_text(totals_counters(simulation, content.measured_ups)), 2,
                       hud::statistics_color);
        hud::draw_line(runtime, line_text(motion_counters(simulation)), 1, hud::statistics_color);
    }
    // The message's line comes from hud_lines(), so its test covers where the message is drawn.
    const auto lines =
        hud_lines(hud::draw_error(runtime, content.message, hud_lines(0).message, max_message_lines));
    if (content.selected_producer)
        hud::draw_line(runtime, producer_text(simulation, *content.selected_producer), lines.inspection,
                       hud::statistics_color);
    if (!content.description.empty())
        // In the theme's value color: it stands out from the statistics without reading as an error.
        hud::draw_line(runtime, content.description, lines.description, runtime.theme().colors.value);
}

namespace {
/// The lines draw_error() gives `message` in a viewport `viewport` wide; zero for none.
int message_line_count(Vec2 viewport, std::string_view message) {
    const float width = hud::line_width(viewport.x);
    return message.empty() || width <= 0 ? 0
                                         : int(hud::error_lines(message, width, max_message_lines).size());
}
} // namespace

float hud_top(Vec2 viewport, const HudContent &content) {
    const int message_lines = message_line_count(viewport, content.message);
    const auto lines = hud_lines(message_lines);
    const int highest = !content.description.empty() ? lines.description
                        : content.selected_producer  ? lines.inspection
                        : message_lines > 0          ? lines.message + message_lines - 1
                                                     : statistics_lines;
    return hud::line_top(viewport, highest);
}

void explain_hud(kinetra::ui::Frame &frame, Vec2 viewport, const Simulation &simulation,
                 const HudContent &content) {
    if (content.statistics) {
        explain_counters(frame, viewport, 2, totals_counters(simulation, content.measured_ups));
        explain_counters(frame, viewport, 1, motion_counters(simulation));
    }
    const float width = hud::line_width(viewport.x);
    const int message_lines = message_line_count(viewport, content.message);
    const auto lines = hud_lines(message_lines);
    if (message_lines > 0) {
        const float top = hud::line_top(viewport, lines.message + message_lines - 1);
        frame.explain(
            {{hud::margin, top},
             {width * hud::text_scale, hud::line_top(viewport, lines.message) + hud::line_height - top}},
            "i4sim.hud.message");
    }
    if (content.selected_producer)
        frame.explain(
            text_rect(viewport, lines.inspection, {}, producer_text(simulation, *content.selected_producer)),
            "i4sim.hud.producer");
    if (!content.description.empty())
        frame.explain(text_rect(viewport, lines.description, {}, content.description),
                      "i4sim.hud.description");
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
    // The play mark: a triangle 16 pixels high, pointing right.
    const Vec2 tip = box.min + Vec2{28, size.y / 2};
    const std::array corners{runtime.camera.screen_to_world(tip + Vec2{-14, -8}),
                             runtime.camera.screen_to_world(tip),
                             runtime.camera.screen_to_world(tip + Vec2{-14, 8})};
    runtime.renderer().polygon(corners, mark);
    // RUN at scale 2 (14 pixels high) and the hint at scale 1 beside it, both centered on the
    // mark.
    draw_text(runtime, "RUN", snapped(box.min + Vec2{36, size.y / 2 - 7}), 2, mark);
    // The hint starts 12 pixels after RUN and ends about 30 inside the full width; a box
    // narrowed for a small viewport shows RUN alone.
    constexpr std::string_view hint = "CLICK OR SPACE";
    const float hint_left = 36 + 2 * text_width("RUN") + 12;
    if (hint_left + text_width(hint) <= size.x)
        draw_text(runtime, hint, snapped(box.min + Vec2{hint_left, size.y / 2 - 3.5f}), 1,
                  lit ? colors.surface : colors.text);
}
} // namespace i4sim
