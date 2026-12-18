#include "dotio/presentation/end_screen.h"
#include "dotio/difficulty.h"

#include <kinetra/runtime/ui/draw.h>

#include <algorithm>
#include <cmath>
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

kinetra::ui::EndScreenState end_screen_state(bool calm) {
    kinetra::ui::EndScreenState state;
    state.lock = end_lock_seconds;
    if (calm)
        state.fade = 0;
    return state;
}

std::string hit_side(kinetra::Vec2 from) {
    if (from.x == 0 && from.y == 0)
        return {};
    if (std::abs(from.x) >= std::abs(from.y))
        return from.x < 0 ? "the left" : "the right";
    // Legacy coordinates: +Y points down the screen.
    return from.y < 0 ? "above" : "below";
}

namespace {
/// Whole seconds of `seconds`, rounded down; negative and non-finite read as zero. Capped at
/// 100 000 hours, so the cast stays in range for any float.
long whole_seconds(float seconds) {
    constexpr float most = 3.6e8f;
    return std::isfinite(seconds) && seconds > 0 ? static_cast<long>(std::min(seconds, most)) : 0;
}
} // namespace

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

/// A span of whole seconds: `39 s` under a minute, `m:ss` from one.
std::string span(long seconds) {
    return seconds < 60 ? std::to_string(seconds) + " s" : survival_time(static_cast<float>(seconds));
}

/// A bullet speed as the card shows it, one decimal.
std::string speed_text(float speed) {
    char text[32];
    std::snprintf(text, sizeof text, "%.1f", double(speed));
    return text;
}

/// The comparison of the time survived with the record before the round: `+11 s` for a new
/// record, `39 s short of 4:21` otherwise, `ties 4:21` at the same whole second.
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

} // namespace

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

std::optional<std::size_t> seed_section(const kinetra::ui::EndScreen &screen) {
    for (std::size_t index = 0; index < screen.sections.size(); ++index)
        if (const auto *figures = std::get_if<kinetra::ui::EndFigures>(&screen.sections[index]))
            if (figures->figures.size() == 1 && figures->figures.front().label == seed_label)
                return index;
    return std::nullopt;
}

void show_seed_refused(kinetra::ui::EndScreen &screen, bool refused) {
    const auto index = seed_section(screen);
    if (!index)
        return;
    auto &figure = std::get<kinetra::ui::EndFigures>(screen.sections[*index]).figures.front();
    figure.comparison = std::string(refused ? seed_refusal : seed_tip);
    figure.trend = refused ? kinetra::ui::Trend::worse : kinetra::ui::Trend::none;
}

std::optional<SeedEntryLayout> seed_entry_layout(const kinetra::ui::Frame &frame, kinetra::ui::Rect area,
                                                 const kinetra::ui::EndScreen &screen) {
    namespace ui = kinetra::ui;
    const auto index = seed_section(screen);
    if (!index)
        return std::nullopt;
    const ui::Rect section = ui::end_screen_layout(frame, area, screen).sections.at(*index);
    const auto &theme = frame.theme();
    const float scale = frame.scale();
    // The figure's lines as the end screen stacks them: the label, then the value.
    const float label = (ui::text_height(theme, ui::TextRole::small) + theme.metrics.gap) * scale;
    const float value = (ui::text_height(theme, ui::TextRole::heading) + theme.metrics.gap) * scale;
    const float fresh =
        (ui::text_width(theme, ui::TextRole::body, "NEW") + 4 * theme.metrics.padding) * scale;
    // The field as wide as the longest seed, NEW beside it; the row no wider than both.
    const float digits =
        (ui::text_width(theme, ui::TextRole::body, "0000000000") + 4 * theme.metrics.padding) * scale;
    const float gap = theme.metrics.gap * scale;
    if (section.size.y < label + value || section.size.x < 3 * fresh)
        return std::nullopt;
    const float field = std::min(digits, section.size.x - fresh - gap);
    const ui::Rect row{{section.left(), section.top() + label}, {field + gap + fresh, value - gap}};
    return SeedEntryLayout{
        row, {row.corner, {field, row.size.y}}, {{row.right() - fresh, row.top()}, {fresh, row.size.y}}};
}

kinetra::ui::Rect launcher_layout(const kinetra::ui::Frame &frame, kinetra::ui::Rect area,
                                  const kinetra::ui::EndScreen &screen) {
    namespace ui = kinetra::ui;
    const ui::EndScreenLayout layout = ui::end_screen_layout(frame, area, screen);
    const auto &metrics = frame.theme().metrics;
    const float scale = frame.scale();
    // The card's padding and the space between its parts, as ui::end_screen() lays them out.
    const float left = layout.card.left() + 2 * metrics.padding * scale;
    const float gap = 2 * metrics.gap * scale;
    const float wanted =
        (ui::text_width(frame.theme(), ui::TextRole::body, launcher_label) + 4 * metrics.padding) * scale;
    const float room = std::max(0.f, layout.action.left() - gap - left);
    const float width = std::min(wanted, room);
    return {{layout.action.left() - gap - width, layout.action.top()}, {width, layout.action.size.y}};
}

kinetra::ui::EndScreen end_screen_of(const RoundEnd &end, RoundTime time, const RecordShown &record,
                                     std::optional<std::uint32_t> seed) {
    namespace ui = kinetra::ui;
    ui::EndScreen screen;
    screen.title = "ROUND OVER";
    const std::string side = hit_side(end.from);
    const std::string from = side.empty() ? "" : " from " + side;
    screen.subtitle = end.cause == DeathCause::arrow ? "An arrow" + from + " took your last health."
                                                     : "A kamikaze" + from + " blew up beside you.";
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
    if (seed) {
        // One column: the field the session draws over the value takes the card's width.
        ui::EndFigures shown{{figure(std::string(seed_label), std::to_string(*seed))}, 1};
        shown.figures.front().comparison = std::string(seed_tip);
        screen.sections.emplace_back(std::move(shown));
    }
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

} // namespace dotio
