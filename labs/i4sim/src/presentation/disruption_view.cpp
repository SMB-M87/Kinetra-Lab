#include "i4sim/presentation/detail/disruption_view.h"

#include "i4sim/controller.h"
#include "i4sim/presentation/end_report.h"
#include "i4sim/simulation/run_report.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/runtime/ui/draw.h>
#include <kinetra/simulation/math3.h>
#include <kinetra/view/ui/touch_target.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace i4sim {
namespace {
namespace ui = kinetra::ui;
using kinetra::Vec2;

constexpr float edge = 8;
constexpr float gap = 8;
constexpr float padding = 10;
constexpr float panel_line = 20;
constexpr float reach_boxes = 3;
constexpr float toolbar_bottom = kinetra::SettingsOverlay::toolbar_height;

bool overlapping(const ui::Rect &a, const ui::Rect &b) {
    return a.left() < b.right() && b.left() < a.right() && a.top() < b.bottom() && b.top() < a.bottom();
}

std::string percent_text(double share) {
    char text[32];
    std::snprintf(text, sizeof text, "%.0f%%", share * 100);
    return text;
}
}

std::string disruption_chip_label(Disruption next, kinetra::Device device) {
    std::string_view action;
    switch (next.kind) {
    case DisruptionKind::mover_failure:
        action = next.active ? "BREAK" : "REPAIR";
        break;
    case DisruptionKind::producer_stop:
        action = next.active ? "STOP" : "START";
        break;
    case DisruptionKind::aisle_block:
        action = next.active ? "BLOCK AISLE" : "OPEN AISLE";
        break;
    case DisruptionKind::rush_order:
        action = "RUSH";
        break;
    }
    if (device == kinetra::Device::touch)
        return std::string(action);
    return std::string(next.kind == DisruptionKind::rush_order ? "U  " : "B  ") + std::string(action);
}

namespace {
struct RecoveryWords {
    std::string_view started, ended, delayed{"DELAYED "};
};

RecoveryWords recovery_words(DisruptionKind kind) {
    switch (kind) {
    case DisruptionKind::mover_failure:
        return {" FAILED AT ", ", REPAIRED AT "};
    case DisruptionKind::producer_stop:
        return {" STOPPED AT ", ", STARTED AT "};
    case DisruptionKind::aisle_block:
        return {" CLOSED AT ", ", OPENED AT ", "REROUTED "};
    case DisruptionKind::rush_order:
        break;
    }
    return {" RUSHED AT ", ", FINISHED AT ", "OVERTOOK "};
}
}

std::vector<std::string> recovery_lines(const Simulation &simulation) {
    const auto all = recoveries(simulation);
    if (all.empty())
        return {};
    const auto &last = all.back();
    const auto words = recovery_words(last.start.disruption.kind);
    std::vector<std::string> lines{"RECOVERY"};
    std::string what = last.target + std::string(words.started) + clock_text(last.start_seconds);
    if (last.ended_seconds)
        what += std::string(last.deleted ? ", DELETED AT " : words.ended) + clock_text(*last.ended_seconds);
    lines.push_back(std::move(what));
    if (last.lead_seconds)
        lines.push_back("LEAD TIME " + clock_text(*last.lead_seconds) +
                        (last.usual_lead_seconds ? ", USUAL " + clock_text(*last.usual_lead_seconds) : ""));
    if (!last.before_per_minute)
        lines.emplace_back("THROUGHPUT: TOO EARLY TO COMPARE");
    else if (!last.now_per_minute)
        lines.emplace_back("THROUGHPUT: MEASURING");
    else if (*last.before_per_minute <= 0)
        lines.emplace_back("THROUGHPUT: NOTHING FINISHED BEFORE");
    else
        lines.push_back("THROUGHPUT " + percent_text(*last.now_per_minute / *last.before_per_minute) +
                        " OF BEFORE");
    if (last.back_after)
        lines.push_back((*last.back_after <= last.window_seconds ? "BACK WITHIN " : "BACK AFTER ") +
                        clock_text(*last.back_after));
    else if (last.before_per_minute && *last.before_per_minute > 0)
        lines.emplace_back("NOT BACK YET");
    if (last.start.delayed > 0)
        lines.push_back(std::string(words.delayed) + std::to_string(last.start.delayed));
    return lines;
}

ui::Rect recovery_panel_rect(Vec2 viewport, std::size_t lines, float line_height, float widest) {
    const float height = float(lines) * line_height + 2 * padding;
    const bool portrait = viewport.x < viewport.y;
    const float width =
        portrait ? viewport.x - 2 * edge : std::min(widest + 2 * padding, viewport.x - 2 * edge);
    return {{portrait ? edge : viewport.x - width - edge, toolbar_bottom + edge},
            {std::max(0.f, width), height}};
}

std::vector<DisruptionChip> place_disruption_chips(const Simulation &simulation,
                                                   std::span<const Disruption> all,
                                                   const kinetra::Camera2D &camera, kinetra::Device device,
                                                   float density, float text_width,
                                                   std::optional<ui::Rect> avoid, kinetra::SceneView view) {
    if (all.empty())
        return {};
    const auto next = all.front();
    const Vec2 viewport = camera.viewport;
    const kinetra::SceneCamera eye{camera, view};
    const auto box = target_screen_box(simulation, eye, next.kind, next.target);
    const float chip_height = std::max(toolbar_bottom, ui::touch_minimum(device, density));
    const float height = float(all.size()) * chip_height + float(all.size() - 1) * gap;
    const float width = text_width + 2 * padding;
    if (width + 2 * edge > viewport.x || height + toolbar_bottom + 2 * edge > viewport.y)
        return {};
    const float lowest = std::max(toolbar_bottom + edge, viewport.y - 4 * panel_line - edge - height);
    const auto fit = [&](Vec2 corner) {
        return ui::Rect{{std::clamp(corner.x, edge, viewport.x - edge - width),
                         std::clamp(corner.y, toolbar_bottom + edge, lowest)},
                        {width, height}};
    };
    const float middle = box.center().y - height / 2, centered = box.center().x - width / 2;
    const std::array<ui::Rect, 4> candidates{
        fit({box.right() + gap, middle}), fit({box.left() - gap - width, middle}),
        fit({centered, box.top() - gap - height}), fit({centered, box.bottom() + gap})};
    const auto &movers = simulation.fleet().movers;
    const auto &producers = simulation.production().producers();
    const auto covered = [&](const ui::Rect &rect) {
        std::size_t count = avoid && overlapping(rect, *avoid) ? movers.size() + producers.size() + 1 : 0;
        const auto add = [&](DisruptionKind kind, std::size_t total) {
            for (std::size_t i = 0; i < total; ++i)
                if ((kind != next.kind || i != next.target) &&
                    overlapping(rect, target_screen_box(simulation, eye, kind, i)))
                    ++count;
        };
        add(DisruptionKind::mover_failure, movers.size());
        add(DisruptionKind::producer_stop, producers.size());
        if (next.kind == DisruptionKind::mover_failure) {
            const auto &mover = movers[next.target];
            const Vec2 center = box.center(), half = box.size / 2;
            const float reach = reach_boxes * std::max(box.size.x, box.size.y);
            const auto heading = [&](Vec2 world_toward) {
                const auto shown = eye.screen(kinetra::at_height(kinetra::flip_y(world_toward), 0));
                if (!shown)
                    return;
                const Vec2 toward = *shown - center;
                const float length = kinetra::length(toward);
                if (!(length > 0))
                    return;
                const Vec2 tip = center + toward * (std::min(length, reach) / length);
                const ui::Rect path{
                    {std::min(tip.x, center.x) - half.x, std::min(tip.y, center.y) - half.y},
                    {std::abs(tip.x - center.x) + box.size.x, std::abs(tip.y - center.y) + box.size.y}};
                if (overlapping(rect, path))
                    ++count;
            };
            heading(mover.body.position + mover.body.velocity);
            heading(mover.destination);
            if (const auto target = simulation.traffic().retreat_target(next.target))
                heading(*target);
        }
        return count;
    };
    auto rect = candidates[0];
    std::size_t least = covered(rect);
    for (std::size_t i = 1; i < candidates.size() && least > 0; ++i)
        if (const auto count = covered(candidates[i]); count < least) {
            least = count;
            rect = candidates[i];
        }
    std::vector<DisruptionChip> chips;
    for (std::size_t i = 0; i < all.size(); ++i)
        chips.push_back({{{rect.left(), rect.top() + float(i) * (chip_height + gap)}, {width, chip_height}},
                         disruption_chip_label(all[i], device),
                         all[i]});
    return chips;
}

std::optional<DisruptionChip> place_disruption_chip(const Simulation &simulation, Disruption next,
                                                    const kinetra::Camera2D &camera, kinetra::Device device,
                                                    float density, float text_width,
                                                    std::optional<ui::Rect> avoid, kinetra::SceneView view) {
    const std::array one{next};
    auto chips = place_disruption_chips(simulation, one, camera, device, density, text_width, avoid, view);
    if (chips.empty())
        return std::nullopt;
    return chips.front();
}

bool disruption_chip_hit(const DisruptionChip &chip, Vec2 point, kinetra::Device device, float density) {
    return ui::touch_target(chip.rect, ui::touch_minimum(device, density)).contains(point);
}

std::optional<RecoveryPanel> recovery_panel(const ui::Theme &theme, Vec2 viewport,
                                            const Simulation &simulation) {
    auto lines = recovery_lines(simulation);
    if (lines.empty())
        return std::nullopt;
    float widest = 0;
    for (const auto &line : lines)
        widest = std::max(widest, ui::text_width(theme, ui::TextRole::body, line));
    const auto rect = recovery_panel_rect(viewport, lines.size(), panel_line, widest);
    return RecoveryPanel{rect, std::move(lines)};
}

std::optional<DisruptionChip> disruption_chip(const ui::Theme &theme, const Simulation &simulation,
                                              std::optional<Disruption> next, const kinetra::Camera2D &camera,
                                              kinetra::Device device, float density,
                                              std::optional<ui::Rect> avoid, kinetra::SceneView view) {
    if (!next)
        return std::nullopt;
    return place_disruption_chip(
        simulation, *next, camera, device, density,
        ui::text_width(theme, ui::TextRole::body, disruption_chip_label(*next, device)), avoid, view);
}

std::vector<DisruptionChip> disruption_chips(const ui::Theme &theme, const Simulation &simulation,
                                             std::span<const Disruption> next,
                                             const kinetra::Camera2D &camera, kinetra::Device device,
                                             float density, std::optional<ui::Rect> avoid,
                                             kinetra::SceneView view) {
    float widest = 0;
    for (const auto &disruption : next)
        widest = std::max(
            widest, ui::text_width(theme, ui::TextRole::body, disruption_chip_label(disruption, device)));
    return place_disruption_chips(simulation, next, camera, device, density, widest, avoid, view);
}

void draw_disruption_chip(kinetra::Runtime &runtime, const DisruptionChip &chip, bool lit) {
    ui::draw_text_button(runtime, ui::overlay_theme(runtime), chip.rect, chip.label, 1, lit);
}

void draw_recovery_panel(kinetra::Runtime &runtime, const RecoveryPanel &panel) {
    const auto &theme = ui::overlay_theme(runtime);
    ui::draw_frame(runtime, panel.rect, ui::panel_frame(theme), 1);
    for (std::size_t i = 0; i < panel.lines.size(); ++i)
        ui::draw_text(runtime, theme, ui::TextRole::body, panel.lines[i],
                      {panel.rect.left() + padding, panel.rect.top() + padding + float(i) * panel_line}, 1,
                      i == 0 ? theme.colors.bright : theme.colors.text);
}
}
