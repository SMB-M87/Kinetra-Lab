#include "i4sim/presentation/end_report.h"
#include "i4sim/presentation/detail/world_view.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/runtime/ui/draw.h>
#include <kinetra/runtime/ui/frame.h>
#include <kinetra/view/gestures.h>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace i4sim {
namespace {

namespace ui = kinetra::ui;

constexpr float report_button_width = 50, compare_button_width = 70, edit_button_width = 46;
constexpr float tight_report_width = 44, tight_compare_width = 54, tight_gap = 2;

std::string number(double value) {
    char text[32];
    std::snprintf(text, sizeof text, "%.0f", value);
    return text;
}

std::string seconds_text(double seconds) {
    if (seconds < 60)
        return number(seconds) + " s";
    return clock_text(seconds);
}

std::string bin_text(unsigned seconds) {
    if (seconds < 60)
        return std::to_string(seconds) + " S";
    if (seconds < 3600)
        return std::to_string(seconds / 60) + " MIN";
    return std::to_string(seconds / 3600) + " H";
}

std::string subtitle(const RunReport &report) {
    std::string text = report.blueprint + " · " + clock_text(report.seconds);
    if (!report.finished && std::isfinite(report.time_cap))
        text += " of " + clock_text(report.time_cap);
    return text + " simulated";
}

std::string floor_changed(const RunReport &report) {
    const auto &times = report.floor_changed_at;
    if (times.size() == 1)
        return "Floor changed at " + short_clock(times.front()) + ".";
    return "Floor changed " + std::to_string(times.size()) + " times, last at " + short_clock(times.back()) +
           ".";
}

ui::EndFigure figure(std::string label, std::string value) {
    ui::EndFigure shown;
    shown.label = std::move(label);
    shown.value = std::move(value);
    return shown;
}

ui::EndFigures figures(const RunReport &report) {
    const std::string per_hour =
        report.seconds > 0 ? number(double(report.completed) * 3600 / report.seconds) : std::string("-");
    const std::string longest =
        report.stalls.empty() ? std::string("-") : seconds_text(report.stalls.front().seconds);
    ui::EndFigures shown;
    shown.figures = {figure("FINISHED", std::to_string(report.completed)),
                     figure("PER HOUR", per_hour),
                     figure("CONTACTS", std::to_string(report.collisions)),
                     figure("SAFETY STOPS", std::to_string(report.safety_stops)),
                     figure("STALLS", std::to_string(report.stall_count)),
                     figure("LONGEST STALL", longest),
                     figure("WAITING", number(report.waiting_share * 100) + " %"),
                     figure("MOVERS", std::to_string(report.movers.size()))};
    shown.columns = 4;
    return shown;
}

ui::EndSeries throughput(const RunReport &report) {
    ui::EndSeries series;
    series.label = "THROUGHPUT · FINISHED PER " + bin_text(report.throughput.bin_seconds);
    std::uint32_t most = 1;
    for (const auto count : report.throughput.finished) {
        series.samples.push_back(float(count));
        most = std::max(most, count);
    }
    series.high = float(most);
    const auto &presence = report.presence;
    const float width = float(presence.width) * presence.cell_size.x;
    const float height = float(presence.height) * presence.cell_size.y;
    ui::EndView view;
    view.label = "BUSIEST PLACES · SUMMED OVER THE RUN";
    view.share = 0.5f;
    view.aspect = width > 0 && height > 0 ? width / height : 16.f / 9.f;
    series.view = view;
    return series;
}

ui::EndNotes movers(const RunReport &report) {
    ui::EndNotes notes{{"MOVERS THAT WAITED MOST · WAITING · CONTACT TICKS"}};
    for (const auto index : most_waiting(report)) {
        const auto &mover = report.movers[index];
        notes.lines.push_back(mover.id + "   " + clock_text(mover.waiting_seconds) + " · " +
                              std::to_string(mover.contact_ticks));
    }
    return notes;
}

std::string cause(const RunReport &report, const ReportStall &stall) {
    const bool known = stall.blocker && *stall.blocker < report.movers.size();
    const std::string blocker = known ? report.movers[*stall.blocker].id : std::string{};
    const std::string when = stall.ongoing ? "first " : "";
    switch (stall.reason) {
    case StallReason::stationary_blocker:
        return when + (known ? "blocked by " + blocker : "blocked");
    case StallReason::opposing_mover:
        return when + (known ? "head-on with " + blocker : "head-on");
    case StallReason::pushed_back:
        return when + (known ? "pushed back by " + blocker : "pushed back");
    case StallReason::oscillating:
        return "back and forth";
    case StallReason::unknown:
        break;
    }
    return {};
}

ui::EndNotes stalls(const RunReport &report, bool causes) {
    ui::EndNotes notes{{"STALLS · " + std::to_string(report.stall_count) + ", LONGEST FIRST"}};
    if (report.stalls.empty())
        notes.lines.emplace_back(report.stall_count == 0 ? "No stall so far."
                                                         : "Only deleted movers have stalled.");
    for (std::size_t i = 0; i < std::min(report_stall_count, report.stalls.size()); ++i) {
        const auto &stall = report.stalls[i];
        std::string line = clock_text(stall.started_seconds) + "  " + report.movers[stall.mover].id;
        if (!stall.near.empty())
            line += " near " + stall.near;
        line += " · " + seconds_text(stall.seconds);
        if (stall.ongoing)
            line += ", still on";
        if (const auto why = causes ? cause(report, stall) : std::string{}; !why.empty())
            line += " · " + why;
        notes.lines.push_back(std::move(line));
    }
    return notes;
}

struct DisruptionWords {
    std::string_view started, ended;
};

DisruptionWords disruption_words(DisruptionKind kind) {
    switch (kind) {
    case DisruptionKind::mover_failure:
        return {" failed", ", repaired at "};
    case DisruptionKind::producer_stop:
        return {" stopped", ", started at "};
    case DisruptionKind::aisle_block:
        return {" closed", ", opened at "};
    case DisruptionKind::rush_order:
        break;
    }
    return {" rushed", ", finished at "};
}

ui::EndNotes disruptions(const RunReport &report) {
    ui::EndNotes notes{{"DISRUPTIONS · " + std::to_string(report.disruptions.size()) + ", LATEST FIRST"}};
    const auto shown = std::min(report_stall_count, report.disruptions.size());
    for (std::size_t i = 0; i < shown; ++i) {
        const auto &recovery = report.disruptions[report.disruptions.size() - 1 - i];
        const auto words = disruption_words(recovery.start.disruption.kind);
        std::string line =
            clock_text(recovery.start_seconds) + "  " + recovery.target + std::string(words.started);
        if (recovery.ended_seconds)
            line += std::string(recovery.deleted ? ", deleted at " : words.ended) +
                    clock_text(*recovery.ended_seconds);
        if (recovery.lead_seconds) {
            line += " · lead " + clock_text(*recovery.lead_seconds);
            if (recovery.usual_lead_seconds)
                line += ", usual " + clock_text(*recovery.usual_lead_seconds);
        }
        if (recovery.back_after)
            line += (*recovery.back_after <= recovery.window_seconds ? " · back within " : " · back after ") +
                    clock_text(*recovery.back_after);
        else if (recovery.before_per_minute && *recovery.before_per_minute > 0)
            line += " · not back";
        notes.lines.push_back(std::move(line));
    }
    return notes;
}

}

std::string clock_text(double seconds) {
    const auto whole =
        std::isfinite(seconds) && seconds > 0 ? static_cast<long long>(std::min(seconds, 3.6e9)) : 0LL;
    char text[40];
    std::snprintf(text, sizeof text, "%lld:%02lld:%02lld", whole / 3600, whole / 60 % 60, whole % 60);
    return text;
}

std::string short_clock(double seconds) {
    std::string text = clock_text(seconds);
    if (!text.starts_with("0:"))
        return text;
    text.erase(0, 2);
    return text.starts_with('0') ? text.substr(1) : text;
}

ui::EndScreen end_report_screen(const RunReport &report, bool stall_causes) {
    ui::EndScreen screen;
    screen.title = report.finished ? "RUN COMPLETE" : "REPORT SO FAR";
    screen.badge = report.finished ? "TIME CAP" : "PAUSED";
    screen.subtitle = subtitle(report);
    if (!report.floor_changed_at.empty())
        screen.subtitle += "\n" + floor_changed(report);
    screen.sections = {figures(report), throughput(report), movers(report), stalls(report, stall_causes)};
    if (!report.disruptions.empty())
        screen.sections.emplace_back(disruptions(report));
    screen.action = report.finished ? "CLOSE" : "CONTINUE";
    screen.hint =
        report.finished ? "ONCE CLOSED: P REOPENS IT, R RESTARTS" : "P OR ESC CLOSES · THE RUN WAITS";
    screen.card = std::string(report_screen_card);
    screen.max_width = 640;
    return screen;
}

ui::EndScreen fitted_report_screen(const ui::Frame &frame, ui::Rect area, const RunReport &report) {
    auto full = end_report_screen(report);
    auto brief = end_report_screen(report, false);
    const auto shown = ui::end_screen_layout(frame, area, full).sections;
    const auto possible = ui::end_screen_layout(frame, area, brief).sections;
    for (std::size_t i = 0; i < shown.size() && i < possible.size(); ++i)
        if (shown[i].size.y <= 0 && possible[i].size.y > 0)
            return brief;
    return full;
}

RunToolbar run_toolbar(kinetra::GifButton gif, float window_width) {
    using Overlay = kinetra::SettingsOverlay;
    constexpr float inset = Overlay::toolbar_inset;
    const auto row = [gif](float lead, float gap, float report, float compare, float edit) {
        const auto button = [](float left, float width) {
            return ui::Rect{{left, inset}, {width, Overlay::toolbar_height - 2 * inset}};
        };
        RunToolbar toolbar;
        toolbar.report = button(Overlay::debug_cell(gif).right() + lead, report);
        toolbar.compare = button(toolbar.report.right() + gap, compare);
        toolbar.edit = button(toolbar.compare.right() + gap, edit);
        return toolbar;
    };
    const auto roomy = row(inset, 2 * inset, report_button_width, compare_button_width, edit_button_width);
    if (roomy.edit.right() + inset <= window_width)
        return roomy;
    return row(tight_gap, tight_gap, tight_report_width, tight_compare_width, kinetra::min_touch_target);
}

ui::Rect report_button_rect(kinetra::GifButton gif, float window_width) {
    return run_toolbar(gif, window_width).report;
}

std::optional<ui::Rect> busiest_view(const ui::Frame &frame, ui::Rect area, const ui::EndScreen &screen) {
    const auto layout = ui::end_screen_layout(frame, area, screen);
    for (std::size_t i = 0; i < screen.sections.size() && i < layout.views.size(); ++i) {
        const auto *series = std::get_if<ui::EndSeries>(&screen.sections[i]);
        if (series && series->view && layout.views[i].size.x >= 1 && layout.views[i].size.y >= 1)
            return layout.views[i];
    }
    return std::nullopt;
}

void draw_report_button(kinetra::Runtime &runtime, bool lit, kinetra::GifButton gif) {
    ui::draw_text_button(runtime, ui::overlay_theme(runtime),
                         report_button_rect(gif, runtime.camera.viewport.x), report_button_label, 1, lit);
}

void draw_busiest(ui::Frame &frame, ui::Rect view, const Presence &presence, float opacity) {
    auto *runtime = frame.runtime();
    if (!runtime || presence.width <= 0 || presence.height <= 0 ||
        presence.ticks.size() != std::size_t(presence.width) * std::size_t(presence.height))
        return;
    kinetra::ScopedOpacity fade(runtime->renderer(), opacity);
    const float scale = frame.scale();
    ui::draw_frame(*runtime, view, {.fill = heatmap_color(0)}, scale);
    const std::uint64_t most = std::max<std::uint64_t>(1, *std::ranges::max_element(presence.ticks));
    const kinetra::Vec2 cell{view.size.x / float(presence.width), view.size.y / float(presence.height)};
    for (int y = 0; y < presence.height; ++y)
        for (int x = 0; x < presence.width; ++x) {
            const auto ticks = presence.ticks[std::size_t(y) * std::size_t(presence.width) + std::size_t(x)];
            if (ticks == 0)
                continue;
            ui::draw_frame(*runtime,
                           {view.corner + kinetra::Vec2{float(x) * cell.x, float(y) * cell.y}, cell},
                           {.fill = heatmap_color(float(double(ticks) / double(most)))}, scale);
        }
}

}
