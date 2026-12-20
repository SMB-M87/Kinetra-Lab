#include "i4sim/presentation/detail/disruption_view.h"

#include "i4sim/controller.h"
#include "i4sim/presentation/end_report.h"
#include "i4sim/simulation/run_report.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/runtime/ui/draw.h>
#include <kinetra/view/ui/touch_target.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace i4sim {
namespace {
namespace ui = kinetra::ui;
using kinetra::Vec2;

constexpr float edge = 8;
constexpr float gap = 8;
constexpr float padding = 10;
constexpr float panel_line = 20;
constexpr float toolbar_bottom = kinetra::SettingsOverlay::toolbar_height;

std::string percent_text(double share) {
    return std::to_string(static_cast<long long>(std::lround(share * 100))) + "%";
}
}

std::string disruption_chip_label(Disruption next, kinetra::Device device) {
    const bool mover = next.kind == DisruptionKind::mover_failure;
    const std::string action = next.active ? (mover ? "BREAK" : "STOP") : (mover ? "REPAIR" : "START");
    return device == kinetra::Device::touch ? action : "C  " + action;
}

std::vector<std::string> recovery_lines(const Simulation &simulation) {
    const auto all = recoveries(simulation);
    if (all.empty())
        return {};
    const auto &last = all.back();
    const bool mover = last.start.disruption.kind == DisruptionKind::mover_failure;
    std::vector<std::string> lines{"RECOVERY"};
    std::string what =
        last.target + (mover ? " FAILED AT " : " STOPPED AT ") + clock_text(last.start_seconds);
    if (last.ended_seconds)
        what += (mover ? ", REPAIRED AT " : ", STARTED AT ") + clock_text(*last.ended_seconds);
    lines.push_back(std::move(what));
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
        lines.push_back("BACK AFTER " + clock_text(*last.back_after));
    else if (last.before_per_minute && *last.before_per_minute > 0)
        lines.emplace_back("NOT BACK YET");
    if (last.start.delayed > 0)
        lines.push_back("DELAYED " + std::to_string(last.start.delayed));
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

std::optional<DisruptionChip> place_disruption_chip(const Simulation &simulation, Disruption next,
                                                    const kinetra::Camera2D &camera, kinetra::Device device,
                                                    float density, float text_width,
                                                    std::optional<ui::Rect> avoid) {
    const Vec2 viewport = camera.viewport;
    const auto box = target_screen_box(simulation, camera, next.kind, next.target);
    const float height = std::max(toolbar_bottom, ui::touch_minimum(device, density));
    const float width = text_width + 2 * padding;
    if (width + 2 * edge > viewport.x || height + toolbar_bottom + 2 * edge > viewport.y)
        return std::nullopt;
    float left = box.right() + gap;
    if (left + width > viewport.x - edge)
        left = box.left() - gap - width;
    left = std::clamp(left, edge, viewport.x - edge - width);
    const float lowest = std::max(toolbar_bottom + edge, viewport.y - 4 * panel_line - edge - height);
    float top = std::clamp(box.center().y - height / 2, toolbar_bottom + edge, lowest);
    ui::Rect rect{{left, top}, {width, height}};
    const bool covered = avoid && rect.left() < avoid->right() && avoid->left() < rect.right() &&
                         rect.top() < avoid->bottom() && avoid->top() < rect.bottom();
    if (covered)
        rect.corner.y = std::min(avoid->bottom() + gap, lowest);
    return DisruptionChip{rect, disruption_chip_label(next, device), next};
}

bool disruption_chip_hit(const DisruptionChip &chip, Vec2 point, kinetra::Device device, float density) {
    return ui::touch_target(chip.rect, ui::touch_minimum(device, density)).contains(point);
}

std::optional<DisruptionChip> draw_disruption_chip(kinetra::Runtime &runtime, const Simulation &simulation,
                                                   std::optional<Disruption> next, kinetra::Device device,
                                                   float density, std::optional<ui::Rect> avoid, bool lit) {
    if (!next)
        return std::nullopt;
    const auto &theme = ui::overlay_theme(runtime);
    const auto label = disruption_chip_label(*next, device);
    auto chip = place_disruption_chip(simulation, *next, runtime.camera, device, density,
                                      ui::text_width(theme, ui::TextRole::body, label), avoid);
    if (chip)
        ui::draw_text_button(runtime, theme, chip->rect, chip->label, 1, lit);
    return chip;
}

std::optional<ui::Rect> draw_recovery_panel(kinetra::Runtime &runtime, const Simulation &simulation) {
    const auto lines = recovery_lines(simulation);
    if (lines.empty())
        return std::nullopt;
    const auto &theme = ui::overlay_theme(runtime);
    float widest = 0;
    for (const auto &line : lines)
        widest = std::max(widest, ui::text_width(theme, ui::TextRole::body, line));
    const auto panel = recovery_panel_rect(runtime.camera.viewport, lines.size(), panel_line, widest);
    ui::draw_frame(runtime, panel, ui::panel_frame(theme), 1);
    for (std::size_t i = 0; i < lines.size(); ++i)
        ui::draw_text(runtime, theme, ui::TextRole::body, lines[i],
                      {panel.left() + padding, panel.top() + padding + float(i) * panel_line}, 1,
                      i == 0 ? theme.colors.bright : theme.colors.text);
    return panel;
}
}
