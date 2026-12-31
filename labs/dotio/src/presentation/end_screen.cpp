#include "dotio/presentation/end_screen.h"
#include "dotio/application.h"
#include "dotio/difficulty.h"
#include "dotio/killcam.h"
#include "dotio/presentation/presentation.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/ui/draw.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace dotio {

kinetra::Slowdown end_slowdown(bool calm) {
    return kinetra::Slowdown{calm ? 0.0 : end_slowdown_seconds, end_hold_seconds};
}

kinetra::ui::EndScreenState end_screen_state() {
    kinetra::ui::EndScreenState state;
    state.lock = end_lock_seconds;
    return state;
}

std::string hit_side(kinetra::Vec2 from) {
    if (from.x == 0 && from.y == 0)
        return {};
    if (std::abs(from.x) >= std::abs(from.y))
        return from.x < 0 ? "the left" : "the right";
    return from.y < 0 ? "above" : "below";
}

namespace {
long whole_seconds(float seconds) {
    constexpr float most = 3.6e8f;
    return std::isfinite(seconds) && seconds > 0 ? static_cast<long>(std::min(seconds, most)) : 0;
}
}

std::string survival_time(float seconds) {
    const long whole = whole_seconds(seconds);
    char text[32];
    std::snprintf(text, sizeof text, "%ld:%02ld", whole / 60, whole % 60);
    return text;
}

std::vector<std::string> not_counted_reasons(const RoundEnd &end, RoundTime time) {
    std::vector<std::string> reasons;
    if (end.invulnerable_used)
        reasons.emplace_back("INVULNERABLE was on.");
    if (end.balance_changed)
        reasons.emplace_back("The balance left its difficulty's preset.");
    if (time.slowed)
        reasons.emplace_back("Time ran slower than real time.");
    if (time.stepped)
        reasons.emplace_back("Time was stepped one tick at a time.");
    return reasons;
}

bool counts(const RoundEnd &end, RoundTime time) {
    return end.counts() && !time.slowed && !time.stepped;
}

namespace {

std::string span(long seconds) {
    return seconds < 60 ? std::to_string(seconds) + " s" : survival_time(static_cast<float>(seconds));
}

std::string speed_text(float speed) {
    char text[32];
    std::snprintf(text, sizeof text, "%.1f", double(speed));
    return text;
}

void compare_time(kinetra::ui::EndFigure &figure, float seconds, const Record &before, bool new_record) {
    using kinetra::ui::Trend;
    const long now = whole_seconds(seconds), was = whole_seconds(before.seconds_survived);
    if (now == was) {
        figure.comparison = "ties " + survival_time(before.seconds_survived);
    } else if (new_record || now > was) {
        figure.comparison = "+" + span(now - was);
        figure.trend = Trend::better;
    } else {
        figure.comparison = span(was - now) + " short of " + survival_time(before.seconds_survived);
        figure.trend = Trend::worse;
    }
}

}

SeedEntry parse_seed_entry(std::string_view text) {
    const auto first = text.find_first_not_of(' ');
    if (first == std::string_view::npos)
        return {};
    text = text.substr(first, text.find_last_not_of(' ') - first + 1);
    if (text.size() > seed_digits ||
        !std::all_of(text.begin(), text.end(), [](char c) { return c >= '0' && c <= '9'; }))
        return {SeedEntry::Kind::refused};
    std::uint64_t value = 0;
    for (const char c : text)
        value = value * 10 + std::uint64_t(c - '0');
    if (value > std::numeric_limits<std::uint32_t>::max())
        return {SeedEntry::Kind::refused};
    return {SeedEntry::Kind::seed, static_cast<std::uint32_t>(value)};
}

std::optional<std::size_t> killcam_section(const kinetra::ui::EndScreen &screen) {
    for (std::size_t index = 0; index < screen.sections.size(); ++index)
        if (std::holds_alternative<kinetra::ui::EndSeries>(screen.sections[index]))
            return index;
    return std::nullopt;
}

void show_killcam(kinetra::ui::EndScreen &screen, double window_seconds) {
    const auto index = killcam_section(screen);
    if (!index)
        return;
    auto &series = std::get<kinetra::ui::EndSeries>(screen.sections[*index]);
    const bool whole = window_seconds < killcam_seconds;
    series.view = kinetra::ui::EndView{std::string(whole ? killcam_whole_label : killcam_label),
                                       killcam_view_share, 16.f / 9.f};
    series.label = std::string(killcam_health_label);
    series.marker = killcam_marker(0, window_seconds);
}

float killcam_marker(double progress, double window_seconds) {
    const double window =
        std::clamp(std::isfinite(window_seconds) ? window_seconds : 0.0, 0.0, killcam_seconds);
    const double done = std::clamp(std::isfinite(progress) ? progress : 0.0, 0.0, 1.0);
    return static_cast<float>(1 - window * (1 - done) / killcam_seconds);
}

void show_killcam_at(kinetra::ui::EndScreen &screen, double progress, double window_seconds) {
    if (const auto index = killcam_section(screen))
        if (auto &series = std::get<kinetra::ui::EndSeries>(screen.sections[*index]); series.view)
            series.marker = killcam_marker(progress, window_seconds);
}

std::optional<kinetra::ui::Rect> killcam_view(const kinetra::ui::Frame &frame, kinetra::ui::Rect area,
                                              const kinetra::ui::EndScreen &screen) {
    const auto index = killcam_section(screen);
    if (!index || !std::get<kinetra::ui::EndSeries>(screen.sections[*index]).view)
        return std::nullopt;
    const auto layout = kinetra::ui::end_screen_layout(frame, area, screen);
    const kinetra::ui::Rect view = layout.views[*index];
    if (view.size.x < 1 || view.size.y < 1)
        return std::nullopt;
    return view;
}

kinetra::Camera2D killcam_camera(Application &shown, kinetra::ui::Rect view, const kinetra::Camera2D &live) {
    kinetra::Camera2D camera;
    camera.viewport = view.size;
    const float shown_width = killcam_screen_share * live.viewport.x;
    camera.pixels_per_unit =
        shown_width > 0 ? live.pixels_per_unit * view.size.x / shown_width : live.pixels_per_unit;
    camera.position = to_world(shown.simulation().get_player().body.position);
    return camera;
}

void draw_killcam(kinetra::ui::Frame &frame, kinetra::ui::Rect view, Application &shown,
                  const kinetra::Camera2D &live, double progress, kinetra::SceneView scene) {
    kinetra::Runtime *runtime = frame.runtime();
    if (!runtime)
        return;
    kinetra::Camera2D camera = killcam_camera(shown, view, live);
    runtime->draw_into(view, camera, [&] { render_world(*runtime, shown, scene); });
    const auto &theme = frame.theme();
    const float scale = frame.scale();
    const float pad = theme.metrics.padding * scale;
    const float text = kinetra::ui::text_height(theme, kinetra::ui::TextRole::small) * scale;
    const float chip_width =
        kinetra::ui::drawn_text_width(*runtime, theme, kinetra::ui::TextRole::small, killcam_chip) * scale +
        2 * pad;
    const kinetra::ui::Rect chip{view.corner + kinetra::Vec2{pad, pad}, {chip_width, text + pad}};
    kinetra::ui::draw_frame(*runtime, chip,
                            {.fill = theme.colors.danger, .radius = theme.metrics.corner_radius}, scale);
    kinetra::ui::draw_text(*runtime, theme, kinetra::ui::TextRole::small, killcam_chip,
                           chip.corner + kinetra::Vec2{pad, pad / 2}, scale, theme.colors.bright);
    const float bar = std::max(2.f, 3 * scale);
    const float done = static_cast<float>(std::clamp(std::isfinite(progress) ? progress : 0.0, 0.0, 1.0));
    kinetra::ui::draw_frame(*runtime, {{view.left(), view.bottom() - bar}, {view.size.x * done, bar}},
                            {.fill = theme.colors.value}, scale);
}

void show_seed_refused(kinetra::ui::EndScreen &screen, bool refused) {
    if (screen.title_control)
        screen.title_control->refusal = refused;
}

namespace {

float seed_label_width(const kinetra::ui::Frame &frame) {
    const auto &theme = frame.theme();
    return (kinetra::ui::text_width(theme, kinetra::ui::TextRole::small, seed_label) +
            2 * theme.metrics.gap) *
           frame.scale();
}

kinetra::Vec2 seed_control_size(const kinetra::ui::Frame &frame) {
    const auto &theme = frame.theme();
    const float digits =
        kinetra::ui::text_width(theme, kinetra::ui::TextRole::body, "0000000000") + 4 * theme.metrics.padding;
    return {seed_label_width(frame) + digits * frame.scale(),
            (theme.metrics.row_height + theme.metrics.padding) * frame.scale()};
}

float new_button_width(const kinetra::ui::Frame &frame) {
    const auto &theme = frame.theme();
    return (kinetra::ui::text_width(theme, kinetra::ui::TextRole::body, new_button_label) +
            4 * theme.metrics.padding) *
           frame.scale();
}

kinetra::ui::Rect new_button_layout(const kinetra::ui::Frame &frame, const kinetra::ui::EndScreen &screen,
                                    const kinetra::ui::EndScreenLayout &layout) {
    if (screen.row && screen.row->widths.size() > screen.row->action)
        return layout.row.back();
    const auto &metrics = frame.theme().metrics;
    const float scale = frame.scale();
    const float left = layout.action.right() + 2 * metrics.gap * scale;
    const float room = std::max(0.f, layout.card.right() - 2 * metrics.padding * scale - left);
    return {{left, layout.action.top()}, {std::min(new_button_width(frame), room), layout.action.size.y}};
}

}

std::optional<SeedEntryLayout> seed_entry_layout(const kinetra::ui::Frame &frame, kinetra::ui::Rect area,
                                                 const kinetra::ui::EndScreen &screen) {
    if (!screen.title_control)
        return std::nullopt;
    const auto layout = kinetra::ui::end_screen_layout(frame, area, screen);
    const kinetra::ui::Rect control = layout.title_control;
    const float label = std::min(control.size.x, seed_label_width(frame));
    return SeedEntryLayout{
        control,
        {control.corner + kinetra::Vec2{label, 0}, {control.size.x - label, control.size.y}},
        new_button_layout(frame, screen, layout),
        layout.refusal};
}

void draw_seed_texts(kinetra::ui::Frame &frame, const SeedEntryLayout &layout) {
    if (!frame.runtime())
        return;
    const auto &theme = frame.theme();
    const float text = kinetra::ui::text_height(theme, kinetra::ui::TextRole::small) * frame.scale();
    if (layout.control.size.y > 0)
        kinetra::ui::draw_text(*frame.runtime(), theme, kinetra::ui::TextRole::small, seed_label,
                               {layout.control.left(), layout.control.center().y - text / 2}, frame.scale(),
                               theme.colors.dim);
    if (layout.refusal.size.y > 0)
        kinetra::ui::draw_text(*frame.runtime(), theme, kinetra::ui::TextRole::small, seed_refusal,
                               layout.refusal.corner, frame.scale(), theme.colors.danger);
}

namespace {

std::vector<std::string_view> row_labels(bool watch) {
    if (watch)
        return {replays_button_label, watch_button_label, launcher_label};
    return {replays_button_label, launcher_label};
}

std::optional<kinetra::ui::EndRow> centred_row(const kinetra::ui::Frame &frame, kinetra::ui::Rect area,
                                               const kinetra::ui::EndScreen &screen, bool watch) {
    namespace ui = kinetra::ui;
    const ui::EndScreenLayout layout = ui::end_screen_layout(frame, area, screen);
    const auto &theme = frame.theme();
    const float scale = frame.scale();
    const float pad = theme.metrics.padding * scale;
    const auto labels = row_labels(watch);
    const float fresh = screen.title_control ? new_button_width(frame) : 0.f;
    const auto count = static_cast<float>(labels.size());
    float taken = layout.action.size.x + count * theme.metrics.gap * scale;
    if (fresh > 0)
        taken += fresh + theme.metrics.gap * scale;
    for (const std::string_view label : labels)
        taken += ui::text_width(theme, ui::TextRole::body, label) * scale;
    const float room = layout.card.size.x - 4 * pad;
    const float padding = std::min(2 * pad, (room - taken) / (2 * count));
    if (padding < pad / 2)
        return std::nullopt;
    ui::EndRow row;
    for (const std::string_view label : labels)
        row.widths.push_back(ui::text_width(theme, ui::TextRole::body, label) * scale + 2 * padding);
    row.action = labels.size();
    if (fresh > 0)
        row.widths.push_back(fresh);
    return row;
}

}

kinetra::ui::Rect launcher_layout(const kinetra::ui::Frame &frame, kinetra::ui::Rect area,
                                  const kinetra::ui::EndScreen &screen) {
    namespace ui = kinetra::ui;
    const ui::EndScreenLayout layout = ui::end_screen_layout(frame, area, screen);
    if (screen.row && screen.row->action > 0 && screen.row->action <= layout.row.size())
        return layout.row[screen.row->action - 1];
    const auto &metrics = frame.theme().metrics;
    const float scale = frame.scale();
    const float left = layout.card.left() + 2 * metrics.padding * scale;
    const float gap = 2 * metrics.gap * scale;
    const float wanted =
        (ui::text_width(frame.theme(), ui::TextRole::body, launcher_label) + 4 * metrics.padding) * scale;
    const float room = std::max(0.f, layout.action.left() - gap - left);
    const float width = std::min(wanted, room);
    return {{layout.action.left() - gap - width, layout.action.top()}, {width, layout.action.size.y}};
}

namespace {

bool blank_notes(const kinetra::ui::EndSection &section) {
    const auto *notes = std::get_if<kinetra::ui::EndNotes>(&section);
    return notes && !notes->lines.empty() &&
           std::all_of(notes->lines.begin(), notes->lines.end(),
                       [](const std::string &line) { return line.empty(); });
}

}

std::optional<std::size_t> button_row_section(const kinetra::ui::EndScreen &screen) {
    const auto row = std::find_if(screen.sections.begin(), screen.sections.end(), blank_notes);
    if (row == screen.sections.end())
        return std::nullopt;
    return static_cast<std::size_t>(row - screen.sections.begin());
}

ReplayButtons replay_buttons_layout(const kinetra::ui::Frame &frame, kinetra::ui::Rect area,
                                    const kinetra::ui::EndScreen &screen, kinetra::ui::Rect launcher,
                                    bool watch) {
    namespace ui = kinetra::ui;
    const ui::EndScreenLayout layout = ui::end_screen_layout(frame, area, screen);
    if (screen.row && screen.row->action == row_labels(watch).size())
        return watch ? ReplayButtons{layout.row[1], layout.row[0]} : ReplayButtons{{}, layout.row[0]};
    const auto &metrics = frame.theme().metrics;
    const float scale = frame.scale();
    const float gap = metrics.gap * scale;
    const auto wanted = [&](std::string_view label) {
        return (ui::text_width(frame.theme(), ui::TextRole::body, label) + 4 * metrics.padding) * scale;
    };
    ReplayButtons buttons;
    std::vector<std::pair<ui::Rect *, std::string_view>> shown;
    if (watch)
        shown.emplace_back(&buttons.watch, watch_button_label);
    shown.emplace_back(&buttons.list, replays_button_label);

    const float inner = 2 * metrics.padding * scale;
    float right = (launcher.size.x > 0 ? launcher.left() : layout.action.left()) - 2 * gap;
    const ui::Rect last = screen.title_control ? new_button_layout(frame, screen, layout) : layout.action;
    float after = last.right() + 2 * gap;
    bool all = true;
    for (const auto &[rect, label] : shown) {
        const float width = wanted(label);
        if (right - width >= layout.card.left() + inner) {
            *rect = {{right - width, layout.action.top()}, {width, layout.action.size.y}};
            right -= width + gap;
        } else if (after + width <= layout.card.right() - inner) {
            *rect = {{after, layout.action.top()}, {width, layout.action.size.y}};
            after += width + gap;
        } else {
            all = false;
        }
    }
    const auto row = button_row_section(screen);
    if (all || !row)
        return buttons;
    const ui::Rect section = layout.sections[*row];
    float total = -gap;
    for (const auto &[rect, label] : shown)
        total += wanted(label) + gap;
    if (section.size.y < layout.action.size.y || total > section.size.x)
        return buttons;
    const bool lowest = std::all_of(layout.sections.begin() + static_cast<std::ptrdiff_t>(*row) + 1,
                                    layout.sections.end(), [](ui::Rect rect) { return rect.size.y <= 0; });
    const float bottom = lowest ? layout.action.top() - 2 * gap : section.bottom();
    right = section.center().x + total / 2;
    for (const auto &[rect, label] : shown) {
        const float width = wanted(label);
        *rect = {{right - width, bottom - layout.action.size.y}, {width, layout.action.size.y}};
        right -= width + gap;
    }
    return buttons;
}

void fit_end_screen(kinetra::ui::EndScreen &screen, const kinetra::ui::Frame &frame, kinetra::ui::Rect area,
                    bool watch) {
    namespace ui = kinetra::ui;
    screen.narrow_width = end_narrow_width * frame.scale();
    if (const auto row = button_row_section(screen))
        screen.sections.erase(screen.sections.begin() + static_cast<std::ptrdiff_t>(*row));
    if (screen.title_control)
        screen.title_control->size = seed_control_size(frame);
    screen.row.reset();
    screen.row = centred_row(frame, area, screen, watch);
    if (screen.row)
        return;
    const ReplayButtons buttons =
        replay_buttons_layout(frame, area, screen, launcher_layout(frame, area, screen), watch);
    if ((!watch || buttons.watch.size.x > 0) && buttons.list.size.x > 0)
        return;
    const auto &theme = frame.theme();
    const float line = (ui::text_height(theme, ui::TextRole::small) + theme.metrics.gap) * frame.scale();
    const float button = ui::end_screen_layout(frame, area, screen).action.size.y;
    ui::EndNotes blank{{std::string()}};
    while (line > 0 && static_cast<float>(blank.lines.size()) * line < button)
        blank.lines.emplace_back();
    std::size_t at = screen.sections.size();
    while (at > 0 && std::holds_alternative<ui::EndNotes>(screen.sections[at - 1]))
        --at;
    for (std::size_t place = screen.sections.size(); place > 0; --place) {
        auto tried = screen;
        tried.sections.insert(tried.sections.begin() + static_cast<std::ptrdiff_t>(place), blank);
        if (ui::end_screen_layout(frame, area, tried).sections[place].size.y >= button) {
            screen = std::move(tried);
            return;
        }
    }
    screen.sections.insert(screen.sections.begin() + static_cast<std::ptrdiff_t>(at), std::move(blank));
}

kinetra::ui::EndScreen end_screen_of(const RoundEnd &end, RoundTime time, const RecordShown &record,
                                     std::optional<std::uint32_t> seed) {
    namespace ui = kinetra::ui;
    ui::EndScreen screen;
    screen.title = "ROUND OVER";
    const std::string side = hit_side(end.from);
    const std::string from = side.empty() ? "" : " from " + side;
    switch (end.cause) {
    case DeathCause::arrow:
        screen.subtitle = "An arrow" + from + " took your last health.";
        break;
    case DeathCause::kamikaze:
        screen.subtitle = "A kamikaze" + from + " blew up beside you.";
        break;
    case DeathCause::hunter:
        screen.subtitle = "The hunter" + from + " caught you.";
        break;
    }
    const auto figure = [](std::string label, std::string value) {
        ui::EndFigure shown;
        shown.label = std::move(label);
        shown.value = std::move(value);
        return shown;
    };
    ui::EndFigures figures;
    figures.figures = {figure("SURVIVED", survival_time(end.numbers.seconds_survived)),
                       figure("KILLS", std::to_string(end.numbers.kills)),
                       figure("TOP BULLET SPEED", speed_text(end.numbers.highest_bolt_speed)),
                       figure("DIFFICULTY", std::string(settings_for(end.numbers.difficulty).name))};
    if (record.before) {
        const Record &before = *record.before;
        compare_time(figures.figures[0], end.numbers.seconds_survived, before, record.new_record);
        figures.figures[1].comparison = "record " + std::to_string(before.kills);
        if (end.numbers.kills > before.kills)
            figures.figures[1].trend = ui::Trend::better;
        figures.figures[2].comparison = "record " + speed_text(before.highest_bolt_speed);
        if (end.numbers.highest_bolt_speed > before.highest_bolt_speed)
            figures.figures[2].trend = ui::Trend::better;
    }
    if (record.new_record)
        screen.badge = "NEW RECORD";
    screen.sections.emplace_back(std::move(figures));
    screen.sections.emplace_back(
        ui::EndSeries{"HEALTH, LAST 5 SECONDS",
                      std::vector<float>(end.health_trace.begin(), end.health_trace.end()), 0, 1});
    if (seed)
        screen.title_control.emplace();
    if (auto reasons = not_counted_reasons(end, time); !reasons.empty()) {
        reasons.insert(reasons.begin(), "Not counted for the record:");
        screen.sections.emplace_back(ui::EndNotes{std::move(reasons)});
    }
    if (record.save_failed)
        screen.sections.emplace_back(ui::EndNotes{{"The new record could not be saved."}});
    screen.action = "PLAY AGAIN";
    screen.hint = "Space, Enter, click or tap";
    screen.card = std::string(end_screen_card);
    return screen;
}

}
