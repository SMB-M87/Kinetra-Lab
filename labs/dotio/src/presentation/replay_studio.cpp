#include "dotio/presentation/replay_studio.h"

#include "dotio/debug/menu.h"
#include "dotio/presentation/end_screen.h"
#include "dotio/presentation/presentation.h"
#include "dotio/zoom.h"
#include "kinetra_lab/debug.h"
#include "kinetra_lab/storage.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/runtime/ui/draw.h>
#include <kinetra/runtime/ui/status_strip.h>
#include <kinetra/view/scene_camera.h>
#include <kinetra/view/ui/density.h>

#include <algorithm>
#include <cstdio>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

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

constexpr std::array<std::string_view, 8> studio_buttons{"BACK",  "< STEP", "PAUSE", "STEP >",
                                                         "0.25x", "FOLLOW", "DEBUG", "DOWNLOAD"};
constexpr std::array<std::string_view, 4> list_buttons{"BACK", "PLAY", "DOWNLOAD", "OPEN A FILE"};
constexpr std::size_t most_debug_rows() {
    std::size_t groups = 0, most_parts = 0;
    for (std::size_t group = 0; group < layer_count; ++group) {
        std::size_t parts = 0;
        for (std::size_t each = 0; each < layer_count; ++each)
            parts += each != group && parent_layer(static_cast<Layer>(each)) == static_cast<Layer>(group);
        groups += parent_layer(static_cast<Layer>(group)) == static_cast<Layer>(group);
        most_parts = std::max(most_parts, parts);
    }
    return 2 + groups + most_parts;
}

float scene_zoom(kinetra::Vec2 viewport, kinetra::Vec2 recorded, kinetra::SceneView scene) {
    if (viewport.x <= 0 || viewport.y <= 0)
        return debug_zoom_limits.minimum;
    const auto view = recorded.x > 0 && recorded.y > 0 ? recorded : viewport;
    const auto reach = [](float pixels, float watched) {
        const float widest = std::max(watched, studio_widest_view);
        return world_length(2 * Application::active_view * std::min(pixels, widest));
    };
    const kinetra::Vec2 whole{reach(view.x, viewport.x), reach(view.y, viewport.y)}, middle = viewport / 2;
    kinetra::Camera2D camera;
    camera.viewport = viewport;
    camera.pixels_per_unit = ui::fit_scale(viewport, whole, debug_zoom_limits.maximum);
    if (scene.mode == kinetra::ViewMode::flat)
        return camera.pixels_per_unit;
    constexpr int rounds = 12;
    for (int round = 0; round < rounds; ++round) {
        const auto seen = screen_bounds(kinetra::SceneCamera{camera, scene}, {whole / -2, whole / 2}, 0, 0);
        if (!seen)
            break;
        const kinetra::Vec2 farthest{std::max(middle.x - seen->left(), seen->right() - middle.x),
                                     std::max(middle.y - seen->top(), seen->bottom() - middle.y)};
        camera.pixels_per_unit *= ui::fit_scale(middle, farthest, debug_zoom_limits.maximum);
    }
    return std::min(camera.pixels_per_unit, debug_zoom_limits.maximum);
}

constexpr kinetra_lab::RowCard view_cards[]{{"DEBUG VIEW", "dotio.replay.debug_view"},
                                            {"ZOOM", "dotio.replay.zoom"},
                                            {"GHOST CAMERA", "dotio.replay.ghost_camera"},
                                            {"FRAME SCENE", "dotio.replay.frame_scene"}};

Layers replay_layers() {
    Layers layers = starting_layers;
    for (const auto layer : {Layer::ai_states, Layer::paths, Layer::pursue_paths, Layer::kamikaze_paths,
                             Layer::recover_paths, Layer::all_bodies})
        layers.select(layer);
    return layers;
}

const kinetra::Bindings<> &view_bindings() {
    static const kinetra::Bindings<> view = [] {
        kinetra::Bindings<> bindings;
        bindings.move = {};
        bindings.pan = {};
        bindings.point = {};
        bindings.drag = {{}, {kinetra::MouseButton::left}};
        return bindings;
    }();
    return view;
}

struct StudioLayout {
    ui::Rect card, bar, buttons, debug;
    std::size_t button_rows{1};
};

float card_line(const ui::Theme &theme, float scale) {
    return (ui::text_height(theme, ui::TextRole::body) + 2 * theme.metrics.gap) * scale;
}

std::size_t rows_for(const ui::Frame &frame, std::span<const std::string_view> labels, float across) {
    const auto &metrics = frame.theme().metrics;
    float widest = 0;
    for (const auto label : labels)
        widest = std::max(widest, ui::text_width(frame.theme(), ui::TextRole::body, label));
    const float least_button = (widest + 2 * metrics.padding) * frame.scale();
    const float gaps = metrics.gap * frame.scale() * float(labels.size() - 1);
    return least_button * float(labels.size()) + gaps > across ? 2 : 1;
}

StudioLayout studio_layout(const ui::Frame &frame, ui::Rect area, float text_width, bool debug_open) {
    const auto &metrics = frame.theme().metrics;
    const float scale = frame.scale();
    const float pad = 2 * metrics.padding * scale;
    const float row = (ui::text_height(frame.theme(), ui::TextRole::body) + 2 * metrics.padding) * scale;
    const float gap = metrics.gap * scale;
    const float whole = std::max(0.f, area.size.x - 2 * pad);
    const float inner = metrics.padding * scale;
    const float card_height = 3 * card_line(frame.theme(), scale) + 2 * inner;
    const ui::Rect card{{area.left() + pad, area.top() + pad + row},
                        {std::min(whole, text_width * scale + 2 * inner), card_height}};
    const std::size_t rows = rows_for(frame, studio_buttons, whole);
    const float height = row * float(rows) + gap * float(rows - 1);
    const ui::Rect buttons{{area.left() + pad, area.bottom() - pad - height}, {whole, height}};
    const ui::Rect bar{{area.left() + pad, buttons.top() - gap - row}, {whole, row}};
    StudioLayout layout{card, bar, buttons, {}, rows};
    if (!debug_open)
        return layout;
    const kinetra::Vec2 panel =
        kinetra::Vec2{kinetra::DebugMenu::panel_width, kinetra::DebugMenu::height(most_debug_rows())} *
        kinetra::DebugMenu::scale(area.size, frame.input().density);
    const float left = area.right() - pad - panel.x;
    const float high = area.top() + kinetra::SettingsOverlay::toolbar_height + gap;
    const float under_card = card.bottom() + gap;
    const bool beside_card = card.right() + gap <= left;
    const bool fits_under = under_card + panel.y + gap <= layout.bar.top();
    const float top = beside_card || !fits_under ? high : under_card;
    layout.debug = {{left, top}, panel};
    return layout;
}

std::vector<std::string> wrapped_within(const ui::Theme &theme, std::string_view text, float width,
                                        std::size_t most) {
    auto lines = ui::wrap_text(theme, ui::TextRole::small, text, width);
    if (lines.size() > most) {
        lines.resize(most);
        lines.back() = ui::elided(lines.back() + "...", width, [&theme](std::string_view line) {
            return ui::text_width(theme, ui::TextRole::small, line);
        });
    }
    return lines;
}

std::vector<ui::Rect> button_row(ui::Rect row, std::size_t count, float gap) {
    std::vector<ui::Rect> rects;
    const float width = count > 0 ? (row.size.x - gap * float(count - 1)) / float(count) : 0;
    for (std::size_t index = 0; index < count; ++index)
        rects.push_back(
            {{row.left() + float(index) * (width + gap), row.top()}, {std::max(0.f, width), row.size.y}});
    return rects;
}

std::vector<ui::Rect> button_rows(ui::Rect area, std::size_t count, std::size_t rows, float gap) {
    std::vector<ui::Rect> rects;
    const std::size_t each = count / rows;
    const float height = (area.size.y - gap * float(rows - 1)) / float(rows);
    for (std::size_t row = 0; row < rows; ++row)
        for (const auto &rect : button_row(
                 {{area.left(), area.top() + float(row) * (height + gap)}, {area.size.x, height}}, each, gap))
            rects.push_back(rect);
    return rects;
}

void draw_marks(kinetra::Runtime &runtime, ui::Rect bar, const std::vector<std::uint64_t> &ticks,
                const OpenedReplay &replay, kinetra::Color color, float width, float height, float scale) {
    for (const auto tick : ticks) {
        const float x = bar.left() + bar.size.x * share(tick, replay);
        ui::draw_frame(runtime, {{x - width / 2, bar.top()}, {width, height}}, {.fill = color}, scale);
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

ReplayStudio::ReplayStudio(OpenedReplay replay) : player_(std::move(replay)), pixels_per_unit_(initial_zoom) {
    player_.shown().layers = replay_layers();
    if (const auto divergence = player_.divergence())
        note_ = {divergence_text(player_.replay(), *divergence), true};
    else
        player_.set_playing(true);
}

void ReplayStudio::advance(double elapsed, const kinetra::Input &input, kinetra::Camera2D &camera,
                           kinetra::SceneView view, std::optional<kinetra::SceneView> settled) {
    using kinetra::Key;
    if (input.hit(Key::space))
        player_.set_playing(!player_.playing());
    if (input.hit(Key::right))
        player_.step();
    if (input.hit(Key::left))
        player_.step_back();
    if (input.hit(Key::f))
        press_follow();
    if (kinetra::debug_chord(input))
        toggle_debug_panel();
    const bool had_divergence = player_.divergence().has_value();
    const auto pointed = std::exchange(bar_tick_, std::nullopt);
    if (pointed && (pointed != sought_tick_ || player_.tick() < *pointed))
        player_.seek(*pointed);
    sought_tick_ = pointed;
    player_.advance(pointed ? 0 : elapsed);
    if (!had_divergence)
        if (const auto divergence = player_.divergence())
            note_ = {divergence_text(player_.replay(), *divergence), true};
    player_.shown().mark_aided();
    move_camera(elapsed, input, camera, view, settled.value_or(view));
}

void ReplayStudio::toggle_debug_panel() {
    menu_.visible = !menu_.visible;
    if (menu_.visible)
        player_.shown().debug = true;
}

void ReplayStudio::toggle_ghost() {
    ghost_ = !ghost_;
    if (!ghost_)
        pixels_per_unit_ = initial_zoom;
}

void ReplayStudio::press_follow() {
    if (!ghost_ && pixels_per_unit_ != initial_zoom)
        pixels_per_unit_ = initial_zoom;
    else
        toggle_ghost();
}

std::vector<kinetra::DebugEntry> ReplayStudio::debug_entries() {
    auto &shown = player_.shown();
    std::vector<kinetra::DebugEntry> entries;
    const auto view_rows = [this, &shown](std::vector<kinetra::DebugEntry> &rows) {
        const auto first = rows.size();
        rows.push_back(kinetra::debug_check("DEBUG VIEW", shown.debug));
        rows.push_back(kinetra_lab::zoom_entry(zoom_));
        rows.push_back({.label = "GHOST CAMERA",
                        .action = [this] { toggle_ghost(); },
                        .kind = kinetra::DebugEntryKind::check,
                        .active = [this] { return ghost_; },
                        .depth = 1});
        rows.push_back({.label = "FRAME SCENE", .action = [this] { frame_scene_ = true; }, .depth = 1});
        kinetra_lab::name_cards(rows, first, view_cards);
    };
    folds_.sections(
        entries,
        {{"VIEW", view_rows, std::string(studio_debug_card)},
         {"LAYERS", [this, &shown](auto &rows) { add_layer_entries(shown.layers, open_layer_, rows); },
          "dotio.menu.layers"}});
    kinetra_lab::name_rows(entries, "dotio");
    return entries;
}

bool ReplayStudio::on_controls(kinetra::Vec2 point) const {
    return std::ranges::any_of(controls_, [point](ui::Rect rect) { return rect.contains(point); });
}

kinetra::Vec2 ReplayStudio::dragged(const kinetra::Input &input) const {
    const bool by_mouse = actions_.dragging && !on_controls(*actions_.drag_from);
    const bool by_finger = std::ranges::any_of(input.fingers, [this](const kinetra::Finger &finger) {
        return finger.down && (ghost_ || finger.company == 0);
    });
    return actions_.panning && (by_mouse || by_finger) ? actions_.pan : kinetra::Vec2{};
}

void ReplayStudio::move_camera(double elapsed, const kinetra::Input &input, kinetra::Camera2D &camera,
                               kinetra::SceneView view, kinetra::SceneView settled) {
    using kinetra::Key;
    kinetra::Input on_view = input;
    std::erase_if(on_view.fingers,
                  [this](const kinetra::Finger &finger) { return on_controls(finger.start); });
    if (on_controls(input.mouse))
        on_view.wheel = 0;
    actions_ = kinetra::read_actions(on_view, view_bindings(), actions_);
    const kinetra::Vec2 drag = dragged(on_view);
    const kinetra::Vec2 pan{float(input.down(Key::d)) - float(input.down(Key::a)),
                            float(input.down(Key::w)) - float(input.down(Key::s))};
    const bool moved = drag != kinetra::Vec2{} || pan != kinetra::Vec2{};

    auto &world = player_.shown().simulation();
    const auto offset = world.world_offset();
    const auto fit = [&](kinetra::SceneView in) {
        return scene_zoom(camera.viewport, player_.recorded_view(), in);
    };
    const float scene = fit(settled);
    if (std::exchange(frame_scene_, false)) {
        ghost_ = false;
        pixels_per_unit_ = scene;
    }
    if (!ghost_)
        center_ = world.get_player().body.position + offset;
    ghost_ = ghost_ || moved;
    camera.position = to_world(center_ - offset);
    camera.pixels_per_unit = pixels_per_unit_;
    kinetra::zoom(camera, actions_.zoom + zoom_.take_steps(),
                  {std::min({scene, fit(view), debug_zoom_limits.minimum}), debug_zoom_limits.maximum});
    zoom_.observe(camera);
    pixels_per_unit_ = camera.pixels_per_unit;
    if (!moved)
        return;
    camera.position += pan * kinetra::pan_step(camera, elapsed, ghost_pan_pixels_per_second);
    const kinetra::SceneCamera eye{camera, view};
    const kinetra::Vec2 at = on_view.fingers.empty() ? on_view.mouse : on_view.fingers.front().position;
    const kinetra::Vec2 from = view.mode == kinetra::ViewMode::flat ? kinetra::Vec2{} : at - drag;
    camera.position += eye.ground(from) - eye.ground(from + drag);
    center_ = from_world(camera.position) + offset;
}

void ReplayStudio::seek_on_bar(ui::Frame &frame, ui::Rect bar) {
    const auto id = frame.id("replay bar", studio_bar_card);
    const auto point = kinetra::ui_actions(frame.input()).point;
    const auto &fingers = frame.input().fingers;
    const auto finger = std::ranges::find_if(fingers, [&](const kinetra::Finger &each) {
        return bar.contains(each.start) && !frame.covered(each.start);
    });
    if (finger == fingers.end() && point.started && frame.hovered(bar, id))
        frame.activate(id);
    const bool by_mouse = frame.active() == id && point.held;
    if (frame.active() == id && !by_mouse)
        frame.activate(0);
    if (bar.size.x <= 0 || (finger == fingers.end() && !by_mouse))
        return;
    const float x = by_mouse ? point.position.x : finger->position.x;
    const auto &replay = player_.replay();
    const double at = std::clamp(double(x - bar.left()) / double(bar.size.x), 0.0, 1.0);
    bar_tick_ = replay.first_tick + std::uint64_t(at * double(replay.last_tick - replay.first_tick));
}

StudioChoice ReplayStudio::frame(ui::Frame &frame, ui::Rect area, bool drawn_only) {
    const auto &theme = frame.theme();
    const auto text = replay_card_text(player_.replay());
    const auto split = text.find('\n');
    const auto title = text.substr(0, split), details = text.substr(split + 1);
    const float text_width = std::max({ui::text_width(theme, ui::TextRole::body, title),
                                       ui::text_width(theme, ui::TextRole::small, details),
                                       ui::text_width(theme, ui::TextRole::small, note_.text)});
    const auto layout = studio_layout(frame, area, text_width, menu_.visible);
    menu_.density = frame.input().density;
    menu_.screen_origin = layout.debug.corner;
    if (!drawn_only) {
        const auto entries = kinetra::entries_while_visible(menu_, [this] { return debug_entries(); });
        menu_.update(frame.input(), area.size, entries);
        controls_ = {layout.bar, layout.buttons};
        if (menu_.visible)
            controls_.push_back(menu_.panel_rect(area.size, entries.size()));
    }
    const auto rows = kinetra::entries_while_visible(menu_, [this] { return debug_entries(); });
    if (menu_.visible)
        frame.cover(menu_.panel_rect(area.size, rows.size()));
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
    if (!drawn_only)
        seek_on_bar(frame, layout.bar);
    const auto rects = button_rows(layout.buttons, studio_buttons.size(), layout.button_rows, gap);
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
    if (ui::button(frame, rects[5], ghost_ ? "FREE" : "FOLLOW", studio_card) && !drawn_only)
        press_follow();
    if (ui::button(frame, rects[6], "DEBUG", studio_card) && !drawn_only)
        toggle_debug_panel();
    if (ui::button(frame, rects[7], "DOWNLOAD", studio_card) && !drawn_only)
        choice = StudioChoice::download;
    frame.cover({});
    if (auto *runtime = frame.runtime())
        menu_.draw(*runtime, rows);
    menu_.explain(frame, area.size, rows, studio_debug_card);
    if (!drawn_only && frame.input().hit(kinetra::Key::escape))
        choice = StudioChoice::back;
    return choice;
}

void ReplayStudio::render(kinetra::Runtime &runtime, kinetra::SceneView view) {
    render_world(runtime, player_.shown(), view);
}

void ReplayList::set_note(const StudioNote &note) {
    note_ = {kinetra_lab::shortened(note.text, longest_list_note), note.bad};
}

std::string ReplayList::hint() const {
    if (!note_.text.empty())
        return note_.text;
    if (!can_open_)
        return "Drop a replay file on the window to open it.";
    return dialog_ ? "OPEN A FILE opens your computer's file dialog; dropping a file still works."
                   : "OPEN A FILE adds a replay someone sent you.";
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
    const std::size_t button_count = can_open_ ? list_buttons.size() : list_buttons.size() - 1;
    const std::size_t rows_of_buttons = can_open_ ? rows_for(frame, list_buttons, content.size.x) : 1;
    const float buttons_height = row * float(rows_of_buttons) + gap * float(rows_of_buttons - 1);
    const ui::Rect buttons{{content.left(), content.bottom() - buttons_height},
                           {content.size.x, buttons_height}};
    const float line = ui::text_height(theme, ui::TextRole::small) * scale + gap;
    const float half = (buttons.top() - gap - content.top()) / 2;
    const auto hint_lines = wrapped_within(theme, hint(), content.size.x / scale,
                                           static_cast<std::size_t>(std::max(1.f, (half - gap) / line)));
    const float note_height = std::max(row, gap + static_cast<float>(hint_lines.size()) * line);
    const ui::Rect note{{content.left(), buttons.top() - gap - note_height}, {content.size.x, note_height}};
    const ui::Rect rows{content.corner, {content.size.x, std::max(0.f, note.top() - gap - content.top())}};
    const float across = rows.size.x - 2 * theme.metrics.padding * scale;
    const auto fits = [&](const std::string &text) {
        return ui::text_width(theme, ui::TextRole::body, text) * scale <= across;
    };
    std::vector<std::string> items;
    for (const auto &listed : replays_)
        items.push_back(listed_text(listed));
    if (items.empty())
        items.emplace_back("No replay kept yet: every run that counts for the record keeps one.");
    const std::size_t lines = std::ranges::all_of(items, fits) ? 1 : 2;
    if (lines == 2) {
        const auto measure = [&](std::string_view text) {
            return ui::text_width(theme, ui::TextRole::body, text) * scale;
        };
        for (std::size_t index = 0; index < replays_.size(); ++index) {
            const auto parts = listed_lines(replays_[index]);
            items[index] =
                ui::elided(parts[0], across, measure) + "\n" + ui::elided(parts[1], across, measure);
        }
        if (replays_.empty())
            items = {"No replay kept yet: every run that\ncounts for the record keeps one."};
    }
    ui::list(frame, rows, items, state_, replays_card, lines);
    if (auto *runtime = frame.runtime()) {
        kinetra::Vec2 at = note.corner + kinetra::Vec2{0, gap};
        for (const auto &text : hint_lines) {
            ui::draw_text(*runtime, theme, ui::TextRole::small, text, at, scale,
                          note_.bad ? theme.colors.danger : theme.colors.dim);
            at.y += line;
        }
    }
    const auto rects = button_rows(buttons, button_count, rows_of_buttons, gap);
    ListChoice choice;
    const bool any = !replays_.empty();
    const std::size_t selected = std::min(state_.selected, any ? replays_.size() - 1 : 0);
    if (ui::button(frame, rects[0], list_buttons[0], replays_card) && !drawn_only)
        choice = {ListAction::back, 0};
    if (ui::button(frame, rects[1], list_buttons[1], replays_card) && !drawn_only && any)
        choice = {ListAction::play, selected};
    if (ui::button(frame, rects[2], list_buttons[2], replays_card) && !drawn_only && any)
        choice = {ListAction::download, selected};
    if (can_open_ && ui::button(frame, rects[3], list_buttons[3], replays_card) && !drawn_only)
        choice = {ListAction::open, 0};
    if (!drawn_only && frame.input().hit(kinetra::Key::escape))
        choice = {ListAction::back, 0};
    if (!drawn_only && any && frame.input().hit(kinetra::Key::enter))
        choice = {ListAction::play, selected};
    return choice;
}

}
