#include "dotio/presentation/replay_studio.h"

#include "dotio/presentation/end_screen.h"
#include "dotio/presentation/presentation.h"
#include "dotio/zoom.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/ui/draw.h>
#include <kinetra/runtime/ui/status_strip.h>

#include <algorithm>
#include <cstdio>
#include <string>
#include <utility>

namespace dotio {

namespace ui = kinetra::ui;

namespace {

float seconds_of(std::uint64_t ticks) {
    return static_cast<float>(double(ticks) / double(Application::real_time_ups));
}

float share(std::uint64_t tick, const OpenedReplay &replay) {
    if (replay.last_tick <= replay.first_tick)
        return 0;
    const auto clamped = std::clamp(tick, replay.first_tick, replay.last_tick);
    return static_cast<float>(double(clamped - replay.first_tick) /
                              double(replay.last_tick - replay.first_tick));
}

struct StudioLayout {
    ui::Rect card, bar, buttons;
};

float card_line(const ui::Theme &theme, float scale) {
    return (ui::text_height(theme, ui::TextRole::body) + 2 * theme.metrics.gap) * scale;
}

StudioLayout studio_layout(const ui::Frame &frame, ui::Rect area, float text_width) {
    const auto &metrics = frame.theme().metrics;
    const float scale = frame.scale();
    const float pad = 2 * metrics.padding * scale;
    const float row = (ui::text_height(frame.theme(), ui::TextRole::body) + 2 * metrics.padding) * scale;
    const float width = std::max(0.f, area.size.x - 2 * pad);
    const ui::Rect buttons{{area.left() + pad, area.bottom() - pad - row}, {width, row}};
    const ui::Rect bar{{area.left() + pad, buttons.top() - metrics.gap * scale - row}, {width, row}};
    const float inner = metrics.padding * scale;
    const float card_height = 3 * card_line(frame.theme(), scale) + 2 * inner;
    const ui::Rect card{{area.left() + pad, area.top() + pad + row},
                        {std::min(width, text_width * scale + 2 * inner), card_height}};
    return {card, bar, buttons};
}

std::vector<ui::Rect> button_row(ui::Rect row, std::size_t count, float gap) {
    std::vector<ui::Rect> rects;
    const float width = count > 0 ? (row.size.x - gap * float(count - 1)) / float(count) : 0;
    for (std::size_t index = 0; index < count; ++index)
        rects.push_back(
            {{row.left() + float(index) * (width + gap), row.top()}, {std::max(0.f, width), row.size.y}});
    return rects;
}

void draw_marks(kinetra::Runtime &runtime, ui::Rect bar, const std::vector<std::uint64_t> &ticks,
                const OpenedReplay &replay, kinetra::Color color, float width, float height, float scale) {
    for (const auto tick : ticks) {
        const float x = bar.left() + bar.size.x * share(tick, replay);
        ui::draw_frame(runtime, {{x - width / 2, bar.top()}, {width, height}}, {.fill = color}, scale);
    }
}

void two_line_list(ui::Frame &frame, ui::Rect rect, const std::vector<std::array<std::string, 2>> &items,
                   ui::ListState &state, ui::FrameState &frame_state, std::string_view card) {
    const auto &theme = frame.theme();
    const float scale = frame.scale();
    const float padding = theme.metrics.padding * scale;
    const float height = ui::text_height(theme, ui::TextRole::body);
    const float line = height + theme.metrics.gap;
    ui::Theme tall = theme;
    tall.metrics.row_height += line;
    ui::Frame rows(frame.input(), tall, scale, frame_state, frame.runtime());
    if (frame.covered(kinetra::ui_actions(frame.input()).point.position))
        rows.cover(rect);
    frame.explain(rect, card);
    ui::list(rows, rect, std::vector<std::string>(items.size()), state, card);
    auto *runtime = frame.runtime();
    if (!runtime)
        return;
    const auto measure = [&](std::string_view text) {
        return ui::drawn_text_width(*runtime, theme, ui::TextRole::body, text) * scale;
    };
    for (std::size_t item = 0; item < items.size(); ++item) {
        const ui::Rect at = ui::list_row(rows, rect, state, item);
        if (at.size.y <= 0)
            continue;
        kinetra::Vec2 origin{at.left() + padding, at.center().y - (height + line) * scale / 2};
        for (const auto &text : items[item]) {
            ui::draw_text(*runtime, theme, ui::TextRole::body,
                          ui::elided(text, at.size.x - 2 * padding, measure), origin, scale,
                          item == state.selected ? theme.colors.bright
                                                 : theme.style(ui::TextRole::body).color);
            origin.y += line * scale;
        }
    }
}

}

std::string speed_text(double speed) {
    char text[16];
    if (speed < 1)
        std::snprintf(text, sizeof text, "%.2gx", speed);
    else
        std::snprintf(text, sizeof text, "%.0fx", speed);
    return text;
}

double next_speed(double speed) {
    const auto found = std::ranges::find_if(studio_speeds, [speed](double each) { return each > speed; });
    return found == studio_speeds.end() ? studio_speeds.front() : *found;
}

std::string replay_length(std::uint64_t ticks) {
    return survival_time(seconds_of(ticks));
}

std::string replay_card_text(const OpenedReplay &replay) {
    std::string text = "SEED " + std::to_string(replay.seed) + "  " +
                       std::string(difficulty_presets[static_cast<std::size_t>(replay.difficulty)].name) +
                       "  " + replay_length(replay.last_tick - replay.first_tick) + "  " +
                       std::to_string(replay.kills) + (replay.kills == 1 ? " KILL" : " KILLS");
    text += "\nREPLAY VERSION " + std::to_string(replay.record.version);
    if (!replay.date.empty())
        text += "  " + replay.date;
    return text;
}

std::string divergence_text(const OpenedReplay &replay, const kinetra::RunDivergence &divergence) {
    const auto at = divergence.frame ? divergence.actual.tick : replay.first_tick;
    return "This build plays the run differently from " +
           replay_length(at - std::min(at, replay.first_tick)) + " on; it is shown up to there.";
}

std::array<std::string, 2> listed_lines(const ListedReplay &listed) {
    std::string run = listed.best ? "BEST  " : "";
    run += std::string(difficulty_presets[static_cast<std::size_t>(listed.difficulty)].name) + "  " +
           replay_length(listed.ticks) + "  " + std::to_string(listed.kills) +
           (listed.kills == 1 ? " KILL" : " KILLS");
    std::string origin = "SEED " + std::to_string(listed.seed);
    if (!listed.date.empty())
        origin += "  " + listed.date;
    return {std::move(run), std::move(origin)};
}

std::string listed_text(const ListedReplay &listed) {
    const auto lines = listed_lines(listed);
    return lines[0] + "  " + lines[1];
}

ReplayStudio::ReplayStudio(OpenedReplay replay) : player_(std::move(replay)) {
    if (const auto divergence = player_.divergence())
        note_ = {divergence_text(player_.replay(), *divergence), true};
    else
        player_.set_playing(true);
}

void ReplayStudio::advance(double elapsed, const kinetra::Input &input, kinetra::Camera2D &camera) {
    using kinetra::Key;
    if (input.hit(Key::space))
        player_.set_playing(!player_.playing());
    if (input.hit(Key::right))
        player_.step();
    if (input.hit(Key::left))
        player_.step_back();
    if (input.hit(Key::f))
        follow_ = !follow_;
    const bool had_divergence = player_.divergence().has_value();
    player_.advance(elapsed);
    if (!had_divergence)
        if (const auto divergence = player_.divergence())
            note_ = {divergence_text(player_.replay(), *divergence), true};
    auto &shown = player_.shown();
    shown.debug = layers_;
    if (follow_) {
        free_offset_ = {};
        free_zoom_ = 0;
        camera.pixels_per_unit = initial_zoom;
    } else {
        if (free_zoom_ <= 0)
            free_zoom_ = camera.pixels_per_unit;
        camera.pixels_per_unit = free_zoom_;
        kinetra::zoom(camera, input.wheel, debug_zoom_limits);
        free_zoom_ = camera.pixels_per_unit;
        const kinetra::Vec2 pan{float(input.down(Key::d)) - float(input.down(Key::a)),
                                float(input.down(Key::w)) - float(input.down(Key::s))};
        free_offset_ += pan * kinetra::pan_step(camera, elapsed, free_pan_pixels_per_second);
    }
    camera.position = to_world(shown.simulation().get_player().body.position) + free_offset_;
}

StudioChoice ReplayStudio::frame(ui::Frame &frame, ui::Rect area, bool drawn_only) {
    const auto &theme = frame.theme();
    const auto text = replay_card_text(player_.replay());
    const auto split = text.find('\n');
    const auto title = text.substr(0, split), details = text.substr(split + 1);
    const float text_width = std::max({ui::text_width(theme, ui::TextRole::body, title),
                                       ui::text_width(theme, ui::TextRole::small, details),
                                       ui::text_width(theme, ui::TextRole::small, note_.text)});
    const auto layout = studio_layout(frame, area, text_width);
    const float scale = frame.scale();
    const float gap = theme.metrics.gap * scale;
    const auto &replay = player_.replay();
    if (auto *runtime = frame.runtime()) {
        ui::draw_frame(*runtime, layout.card,
                       {.fill = theme.colors.surface, .radius = theme.metrics.corner_radius}, scale);
        const float pad = theme.metrics.padding * scale;
        float y = layout.card.top() + pad;
        const float line = card_line(theme, scale);
        ui::draw_text(*runtime, theme, ui::TextRole::body, title, {layout.card.left() + pad, y}, scale,
                      theme.colors.bright);
        y += line;
        ui::draw_text(*runtime, theme, ui::TextRole::small, details, {layout.card.left() + pad, y}, scale,
                      theme.colors.dim);
        y += line;
        if (!note_.text.empty())
            ui::draw_text(*runtime, theme, ui::TextRole::small, note_.text, {layout.card.left() + pad, y},
                          scale, note_.bad ? theme.colors.danger : theme.colors.value);

        const auto &bar = layout.bar;
        ui::draw_frame(*runtime, bar, {.fill = theme.colors.surface, .radius = theme.metrics.corner_radius},
                       scale);
        const float done = share(player_.tick(), replay);
        ui::draw_frame(*runtime, {bar.corner, {bar.size.x * done, bar.size.y}}, {.fill = theme.colors.band},
                       scale);
        const float mark = std::max(2.f, 2 * scale);
        draw_marks(*runtime, bar, replay.marks.kills, replay, theme.colors.value, mark, bar.size.y / 2,
                   scale);
        draw_marks(*runtime, {{bar.left(), bar.top() + bar.size.y / 2}, {bar.size.x, bar.size.y / 2}},
                   replay.marks.hits, replay, theme.colors.danger, mark, bar.size.y / 2, scale);
        if (const auto divergence = player_.divergence())
            draw_marks(*runtime, bar, {divergence->frame ? divergence->actual.tick : replay.first_tick},
                       replay, theme.colors.warning, 2 * mark, bar.size.y, scale);
        ui::draw_frame(*runtime, {{bar.left() + bar.size.x * done - mark, bar.top()}, {2 * mark, bar.size.y}},
                       {.fill = theme.colors.bright}, scale);
        const std::string time = replay_length(player_.tick() - std::min(player_.tick(), replay.first_tick)) +
                                 " / " + replay_length(replay.last_tick - replay.first_tick);
        ui::draw_text(*runtime, theme, ui::TextRole::small, time, bar.corner + kinetra::Vec2{pad, pad / 2},
                      scale, theme.colors.bright);
    }
    frame.explain(layout.bar, studio_bar_card);
    frame.explain(layout.card, studio_card);
    const auto id = frame.id("replay bar", studio_bar_card);
    const auto point = kinetra::ui_actions(frame.input()).point;
    if (!drawn_only) {
        if (point.started && frame.hovered(layout.bar, id))
            frame.activate(id);
        if (frame.active() == id) {
            if (point.held && layout.bar.size.x > 0) {
                const double at = std::clamp(
                    double(point.position.x - layout.bar.left()) / double(layout.bar.size.x), 0.0, 1.0);
                player_.seek(replay.first_tick +
                             std::uint64_t(at * double(replay.last_tick - replay.first_tick)));
            } else {
                frame.activate(0);
            }
        }
    }
    const auto rects = button_row(layout.buttons, 8, gap);
    StudioChoice choice = StudioChoice::none;
    if (ui::button(frame, rects[0], "BACK", studio_card) && !drawn_only)
        choice = StudioChoice::back;
    if (ui::button(frame, rects[1], "< STEP", studio_card) && !drawn_only)
        player_.step_back();
    if (ui::button(frame, rects[2], player_.playing() ? "PAUSE" : "PLAY", studio_card) && !drawn_only)
        player_.set_playing(!player_.playing());
    if (ui::button(frame, rects[3], "STEP >", studio_card) && !drawn_only)
        player_.step();
    if (ui::button(frame, rects[4], speed_text(player_.speed()), studio_card) && !drawn_only)
        player_.set_speed(next_speed(player_.speed()));
    if (ui::button(frame, rects[5], follow_ ? "FOLLOW" : "FREE", studio_card) && !drawn_only)
        follow_ = !follow_;
    if (ui::button(frame, rects[6], layers_ ? "LAYERS ON" : "LAYERS", studio_card) && !drawn_only)
        layers_ = !layers_;
    if (ui::button(frame, rects[7], "DOWNLOAD", studio_card) && !drawn_only)
        choice = StudioChoice::download;
    if (!drawn_only && frame.input().hit(kinetra::Key::escape))
        choice = StudioChoice::back;
    return choice;
}

void ReplayStudio::render(kinetra::Runtime &runtime) {
    render_world(runtime, player_.shown());
}

ListChoice ReplayList::frame(ui::Frame &frame, ui::Rect area, bool drawn_only) {
    const auto &theme = frame.theme();
    const float scale = frame.scale();
    const float pad = 2 * theme.metrics.padding * scale;
    const float row = (ui::text_height(theme, ui::TextRole::body) + 2 * theme.metrics.padding) * scale;
    const float width = std::min(area.size.x - 2 * pad, 640 * scale);
    const float height = std::min(area.size.y - 2 * pad, 480 * scale);
    const ui::Rect bounds{area.center() - kinetra::Vec2{width, height} / 2, {width, height}};
    const auto content = ui::panel(frame, bounds, "REPLAYS", replays_card);
    const float gap = theme.metrics.gap * scale;
    const ui::Rect buttons{{content.left(), content.bottom() - row}, {content.size.x, row}};
    const ui::Rect note{{content.left(), buttons.top() - gap - row}, {content.size.x, row}};
    const ui::Rect rows{content.corner, {content.size.x, std::max(0.f, note.top() - gap - content.top())}};
    std::vector<std::string> items;
    std::vector<std::array<std::string, 2>> lines;
    for (const auto &listed : replays_) {
        items.push_back(listed_text(listed));
        lines.push_back(listed_lines(listed));
    }
    if (items.empty()) {
        lines.push_back({"No replay kept yet: every run that", "counts for the record keeps one."});
        items.push_back(lines.front()[0] + " " + lines.front()[1]);
    }
    const float across = rows.size.x - 2 * theme.metrics.padding * scale;
    const bool one_line = std::ranges::all_of(items, [&](const std::string &item) {
        return ui::text_width(theme, ui::TextRole::body, item) * scale <= across;
    });
    if (one_line)
        ui::list(frame, rows, items, state_, replays_card);
    else
        two_line_list(frame, rows, lines, state_, rows_state_, replays_card);
    if (auto *runtime = frame.runtime()) {
        const std::string text = !note_.text.empty() ? note_.text
                                 : can_open_         ? "OPEN A FILE adds a replay someone sent you."
                                                     : "Drop a replay file on the window to open it.";
        ui::draw_text(*runtime, theme, ui::TextRole::small, text, note.corner + kinetra::Vec2{0, gap}, scale,
                      note_.bad ? theme.colors.danger : theme.colors.dim);
    }
    const auto rects = button_row(buttons, can_open_ ? 4 : 3, gap);
    ListChoice choice;
    const bool any = !replays_.empty();
    const std::size_t selected = std::min(state_.selected, any ? replays_.size() - 1 : 0);
    if (ui::button(frame, rects[0], "BACK", replays_card) && !drawn_only)
        choice = {ListAction::back, 0};
    if (ui::button(frame, rects[1], "PLAY", replays_card) && !drawn_only && any)
        choice = {ListAction::play, selected};
    if (ui::button(frame, rects[2], "DOWNLOAD", replays_card) && !drawn_only && any)
        choice = {ListAction::download, selected};
    if (can_open_ && ui::button(frame, rects[3], "OPEN A FILE", replays_card) && !drawn_only)
        choice = {ListAction::open, 0};
    if (!drawn_only && frame.input().hit(kinetra::Key::escape))
        choice = {ListAction::back, 0};
    if (!drawn_only && any && frame.input().hit(kinetra::Key::enter))
        choice = {ListAction::play, selected};
    return choice;
}

}
