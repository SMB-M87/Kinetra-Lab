#include "i4sim/presentation/detail/compare_view.h"

#include "i4sim/presentation/detail/world_view.h"
#include "i4sim/presentation/end_report.h"
#include "kinetra_lab/side_by_side_view.h"

#include <kinetra/runtime/settings_view.h>
#include <kinetra/runtime/ui/draw.h>
#include <kinetra/view/actions.h>

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace i4sim {
namespace {
using kinetra::Runtime;
using kinetra::Vec2;
namespace ui = kinetra::ui;
using Overlay = kinetra::SettingsOverlay;

constexpr std::string_view compare_label = "COMPARE", end_label = "END";
constexpr std::string_view chooser_title = "COMPARE WITH THIS RUN",
                           chooser_hint = "BOTH RESTART AT TICK 0 ON THE SAME SEED",
                           start_label = "START SIDE BY SIDE  ENTER";
constexpr float panel_inset = 12, title_top = 10, hint_top = 26, tag_height = 20, tag_inset = 6;

kinetra_lab::PairedColors side_colors(const Runtime &runtime) {
    const auto &categories = ui::overlay_theme(runtime).colors.categories;
    return {.a = categories[0], .b = categories[1]};
}

void draw_tag(Runtime &runtime, Vec2 corner, std::string_view letter, std::string_view text,
              kinetra::Color color) {
    const auto &theme = ui::overlay_theme(runtime);
    const float width =
        ui::drawn_text_width(runtime, theme, ui::TextRole::small, text) + tag_height + 2 * tag_inset;
    ui::draw_frame(runtime, {corner, {width, tag_height}},
                   {.fill = theme.colors.surface, .border = color, .border_width = 1}, 1);
    ui::draw_frame(runtime, {corner, {tag_height, tag_height}}, {.fill = color}, 1);
    ui::draw_text(runtime, theme, ui::TextRole::small, letter, corner + Vec2{7, 6}, 1, theme.colors.surface);
    ui::draw_text(runtime, theme, ui::TextRole::small, text, corner + Vec2{tag_height + tag_inset, 6}, 1,
                  theme.colors.bright);
}
}

ui::Rect compare_button_rect(kinetra::GifButton gif) {
    const auto report = report_button_rect(gif);
    return {{report.right() + 2 * Overlay::toolbar_inset, Overlay::toolbar_inset},
            {compare_button_width - 2 * Overlay::toolbar_inset,
             Overlay::toolbar_height - 2 * Overlay::toolbar_inset}};
}

void draw_compare_button(Runtime &runtime, bool comparing, bool lit, kinetra::GifButton gif) {
    ui::draw_text_button(runtime, ui::overlay_theme(runtime), compare_button_rect(gif),
                         comparing ? end_label : compare_label, 1, lit || comparing);
}

ChooserLayout chooser_layout(Vec2 viewport, kinetra::GifButton gif) {
    const float width = std::max(0.f, std::min(compare_panel_width, viewport.x - 2 * compare_panel_margin));
    const float left = std::clamp(compare_button_rect(gif).left(), compare_panel_margin,
                                  std::max(compare_panel_margin, viewport.x - compare_panel_margin - width));
    const float top = Overlay::toolbar_height + 4;
    const auto count = float(compare_choices.size());
    const float room =
        viewport.y - top - compare_panel_title - compare_start_height - 3 * compare_panel_margin;
    const float pitch = std::clamp(room / count, compare_row_pitch_least, compare_row_pitch);
    ChooserLayout layout;
    const float rows_top = top + compare_panel_title;
    for (std::size_t i = 0; i < compare_choices.size(); ++i)
        layout.rows.push_back({{left + panel_inset, rows_top + pitch * float(i)},
                               {width - 2 * panel_inset, pitch - compare_row_gap}});
    layout.start = {{left + panel_inset, rows_top + pitch * count + compare_panel_margin - compare_row_gap},
                    {width - 2 * panel_inset, compare_start_height}};
    layout.panel = {{left, top}, {width, layout.start.bottom() + compare_panel_margin - top}};
    return layout;
}

void CompareChooser::show(bool shown) {
    shown_ = shown;
    lit_.reset();
    start_lit_ = false;
}

std::optional<CompareChoice> CompareChooser::update(const kinetra::Input &input, Vec2 viewport) {
    if (!shown_)
        return std::nullopt;
    const auto layout = chooser_layout(viewport, gif_);
    const auto count = compare_choices.size();
    lit_.reset();
    for (std::size_t i = 0; i < count; ++i)
        if (layout.rows[i].contains(input.mouse))
            lit_ = i;
    start_lit_ = layout.start.contains(input.mouse);
    if (input.hit(kinetra::Key::escape)) {
        show(false);
        return std::nullopt;
    }
    if (input.hit(kinetra::Key::up))
        selected_ = (selected_ + count - 1) % count;
    if (input.hit(kinetra::Key::down))
        selected_ = (selected_ + 1) % count;
    if (input.hit(kinetra::Key::enter)) {
        show(false);
        return choice();
    }
    const auto point = kinetra::ui_actions(input).point;
    if (!point.started)
        return std::nullopt;
    for (std::size_t i = 0; i < count; ++i)
        if (layout.rows[i].contains(point.position)) {
            selected_ = i;
            return std::nullopt;
        }
    if (layout.start.contains(point.position)) {
        show(false);
        return choice();
    }
    if (!layout.panel.contains(point.position) && !compare_button_rect(gif_).contains(point.position))
        show(false);
    return std::nullopt;
}

bool CompareChooser::covers(Vec2 point, Vec2 viewport) const {
    return shown_ && chooser_layout(viewport, gif_).panel.contains(point);
}

void CompareChooser::draw(Runtime &runtime, const MotionSettings &leader) const {
    if (!shown_)
        return;
    const auto layout = chooser_layout(runtime.camera.viewport, gif_);
    const auto &theme = ui::overlay_theme(runtime);
    ui::draw_frame(runtime, layout.panel,
                   {.fill = theme.colors.surface, .border = theme.colors.accent, .border_width = 1}, 1);
    const float left = layout.panel.left() + panel_inset;
    ui::draw_text(runtime, theme, ui::TextRole::body, chooser_title, {left, layout.panel.top() + title_top},
                  1, theme.colors.bright);
    ui::draw_text(runtime, theme, ui::TextRole::small, chooser_hint, {left, layout.panel.top() + hint_top}, 1,
                  theme.colors.dim);
    for (std::size_t i = 0; i < compare_choices.size(); ++i) {
        const auto choice = compare_choices[i];
        const std::string text = std::string(compare_name(choice)) + "  " +
                                 std::string(compare_value(choice, compared(leader, choice)));
        ui::draw_text_button(runtime, theme, layout.rows[i], text, 1, i == selected_ || lit_ == i);
    }
    ui::draw_text_button(runtime, theme, layout.start, start_label, 1, true);
    if (start_lit_)
        ui::draw_frame(runtime, layout.start, {.border = theme.colors.bright, .border_width = 1}, 1);
}

ui::Rect compare_area(Vec2 viewport) {
    return {{0, Overlay::toolbar_height}, {viewport.x, std::max(1.f, viewport.y - Overlay::toolbar_height)}};
}

std::vector<kinetra_lab::PairedMeasure> compare_measures(const RunReport &a, const RunReport &b) {
    return {{"COMPLETED", double(a.completed), double(b.completed), false},
            {"COLLISIONS", double(a.collisions), double(b.collisions), true},
            {"CONTACT TICKS", double(a.contact_ticks), double(b.contact_ticks), true},
            {"SAFETY STOPS", double(a.safety_stops), double(b.safety_stops), true},
            {"WAITING %", 100 * a.waiting_share, 100 * b.waiting_share, true}};
}

std::string compare_tag(CompareChoice choice, const MotionSettings &settings) {
    return std::string(compare_name(choice)) + "  " + std::string(compare_value(choice, settings));
}

std::string compare_tag(CompareChoice choice, const MotionSettings &shown, const MotionSettings &other) {
    auto tag = compare_tag(choice, shown);
    for (const auto difference : compare_differences(shown, other))
        if (difference != choice)
            tag += "  " + compare_tag(difference, shown);
    return tag;
}

void CompareView::start(const BlueprintSession &leader, CompareChoice choice) {
    run_.emplace(leader, choice);
    chooser_.show(false);
    refresh(leader.simulation());
}

void CompareView::end() {
    run_.reset();
    measures_.clear();
    heading_.clear();
    since_refresh_ = 0;
    refreshed_ticks_ = 0;
}

void CompareView::keep_up(const BlueprintSession &leader) {
    if (!run_ || !leader.loaded())
        return;
    run_->follow(leader);
    kinetra_lab::lockstep(
        leader.simulation().ticks(), [this] { return run_->ticks(); },
        [this, &leader] {
            run_->mirror(leader.simulation());
            run_->step();
        });
}

void CompareView::advance(const BlueprintSession &leader, double elapsed) {
    if (!run_ || !leader.loaded())
        return;
    keep_up(leader);
    const auto &lead = leader.simulation();
    since_refresh_ += elapsed;
    if (since_refresh_ >= compare_refresh_seconds || lead.ticks() < refreshed_ticks_)
        refresh(lead);
}

void CompareView::refresh(const Simulation &leader) {
    const auto a = run_report(leader);
    const auto b = run_report(run_->simulation());
    measures_ = compare_measures(a, b);
    heading_ = "SEED " + std::to_string(leader.seed()) + "  T " + kinetra_lab::measure_text(a.seconds) + " S";
    since_refresh_ = 0;
    refreshed_ticks_ = leader.ticks();
}

void CompareView::draw(Runtime &runtime, const Simulation &leader, const kinetra::Camera2D &half,
                       CompareSelection selection, kinetra::SceneView view) const {
    if (!run_)
        return;
    const auto layout = kinetra_lab::side_by_side(compare_area(runtime.camera.viewport));
    const float blend = float(leader.interpolation());
    const auto draw_half = [&](ui::Rect rect, const Simulation &simulation, CompareSelection shown) {
        kinetra::Camera2D camera = half;
        camera.viewport = rect.size;
        runtime.draw_into(rect, camera, [&] {
            runtime.begin(world_background);
            draw_world(runtime, simulation, ViewLayers::none(), shown.mover, blend, {}, view);
            if (shown.aisle)
                draw_selected_aisle(runtime, simulation, *shown.aisle, view);
        });
    };
    draw_half(layout.a, leader, selection);
    draw_half(layout.b, run_->simulation(), {});
    const auto colors = side_colors(runtime);
    kinetra_lab::draw_paired_measures(runtime, layout.between, layout.upright, measures_, heading_, colors);
    const Vec2 inset{tag_inset, tag_inset};
    const auto &a = leader.motion_settings(), &b = run_->simulation().motion_settings();
    draw_tag(runtime, layout.a.corner + inset, "A", compare_tag(run_->choice(), a, b), colors.a);
    draw_tag(runtime, layout.b.corner + inset, "B", compare_tag(run_->choice(), b, a), colors.b);
}
}
