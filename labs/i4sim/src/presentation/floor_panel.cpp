#include "i4sim/presentation/detail/floor_panel.h"

#include "i4sim/presentation/detail/floor_editor.h"
#include "i4sim/presentation/detail/pen.h"
#include "i4sim/presentation/detail/world_view.h"
#include "i4sim/presentation/floor_files.h"
#include "i4sim/presentation/theme.h"

#include <kinetra/view/actions.h>
#include <kinetra/view/scene_camera.h>
#include <kinetra/view/ui/touch_target.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <utility>

namespace i4sim {
namespace {
using namespace kinetra;
using ui::Rect;

constexpr float wide_width = 1280, wide_height = 720, narrow_width = 390, narrow_height = 600;
constexpr float largest_unit = 2, least_height = 300;
constexpr float wide_panel = 420, narrow_side = 14, inset = 16, title_height = 44, edge = 8;
constexpr float wide_row = 44, narrow_row = 50, row_gap = 4, picture_gap = 14, foot = 18;
constexpr float panel_corner = 4, smallest_picture = 60, field_scale = 1.6f;
constexpr Color shade{0, 0, 0, 0.6f};
constexpr std::string_view question = "Delete this floor? It is gone for good.";
constexpr std::array asked_rows{PanelRow::confirm_remove, PanelRow::keep};

bool deletes(PanelRow row) {
    return row == PanelRow::remove || row == PanelRow::confirm_remove;
}

std::string_view row_label(PanelRow row) {
    switch (row) {
    case PanelRow::run:
        return "RUN";
    case PanelRow::edit:
        return "EDIT";
    case PanelRow::copy:
        return "EDIT A COPY";
    case PanelRow::save_file:
        return "SAVE AS FILE";
    case PanelRow::remove:
        return "DELETE";
    case PanelRow::confirm_remove:
        return "DELETE IT";
    case PanelRow::keep:
        return "KEEP IT";
    case PanelRow::rename:
        break;
    }
    return "RENAME";
}

std::string_view row_card(PanelRow row) {
    switch (row) {
    case PanelRow::run:
        return "i4sim.floor.run";
    case PanelRow::edit:
        return "i4sim.floor.edit";
    case PanelRow::copy:
        return "i4sim.floor.copy";
    case PanelRow::save_file:
        return "i4sim.floor.save_file";
    case PanelRow::remove:
        return "i4sim.floor.delete";
    case PanelRow::confirm_remove:
        return "i4sim.floor.delete_it";
    case PanelRow::keep:
        return "i4sim.floor.keep";
    case PanelRow::rename:
        break;
    }
    return "i4sim.floor.rename";
}

Rect field_rect(const FloorPanelLayout &layout) {
    return {{layout.title.left(), layout.title.top() + 6 * layout.unit},
            {layout.title.size.x, layout.title.size.y - 10 * layout.unit}};
}
}

FloorPanelLayout::FloorPanelLayout(Vec2 viewport, std::size_t count) {
    const bool wide = viewport.x >= viewport.y;
    unit = std::min({largest_unit, viewport.x / (wide ? wide_width : narrow_width),
                     viewport.y / (wide ? wide_height : narrow_height)});
    unit = std::max(unit, std::min(1.f, viewport.y / least_height));
    const float width =
        std::min(viewport.x - 2 * edge, wide ? wide_panel * unit : viewport.x - 2 * narrow_side * unit);
    const float row = (wide ? wide_row : narrow_row) * unit, gap = row_gap * unit, side = inset * unit;
    const float list = float(count) * (row + gap) - gap;
    const float around = title_height * unit + picture_gap * unit + list + foot * unit;
    const float inner = width - 2 * side;
    const float shown = std::clamp(viewport.y - 2 * edge - around, 0.f, inner * 9 / 16);
    const float picture_height = shown < smallest_picture ? 0 : shown;
    const Vec2 size{width, around + picture_height};
    panel = {(viewport - size) / 2, size};
    const float left = panel.left() + side;
    close = {{panel.right() - title_height * unit, panel.top()}, Vec2{1, 1} * (title_height * unit)};
    title = {{left, panel.top()}, {close.left() - left, title_height * unit}};
    picture = {{left, title.bottom()}, {inner, picture_height}};
    const float top = picture.bottom() + picture_gap * unit;
    for (std::size_t i = 0; i < count; ++i)
        rows.push_back({{left, top + float(i) * (row + gap)}, {inner, row}});
}

void FloorPanelLayout::ask() {
    const auto kept = rows.end() - std::ptrdiff_t(asked_rows.size());
    question = {rows.front().corner, {rows.front().size.x, kept->top() - rows.front().top()}};
    rows.erase(rows.begin(), kept);
}

FloorPanel::FloorPanel(std::string name, Blueprint floor, std::vector<PanelRow> rows, std::string copy_note,
                       Vec2 mouse, bool touched)
    : name_(std::move(name)), floor_(std::move(floor)), rows_(std::move(rows)),
      copy_note_(std::move(copy_note)), touched_(touched), pointer_(mouse) {
}

std::span<const PanelRow> FloorPanel::rows() const {
    if (asking_)
        return asked_rows;
    return rows_;
}

FloorPanelLayout FloorPanel::layout(Vec2 viewport) const {
    FloorPanelLayout result(viewport, rows_.size());
    if (asking_)
        result.ask();
    return result;
}

void FloorPanel::ask(bool asking) {
    asking_ = asking;
    selected_ = rows().size() - 1;
}

void FloorPanel::say(PanelRow row, std::string text, bool warning) {
    said_on_ = row;
    said_ = std::move(text);
    warning_ = warning;
}

void FloorPanel::changed_elsewhere(std::string name, Blueprint floor, std::string reason) {
    name_ = std::move(name);
    floor_ = std::move(floor);
    say(PanelRow::rename, std::move(reason), true);
}

void FloorPanel::still_there(std::string name, Blueprint floor, std::string reason) {
    name_ = std::move(name);
    floor_ = std::move(floor);
    say(PanelRow::remove, std::move(reason), true);
    ask(false);
}

bool FloorPanel::enabled(PanelRow row) const {
    return row != PanelRow::rename || !touched_;
}

void FloorPanel::renamed(std::string name) {
    name_ = std::move(name);
    field_.reset();
    said_.clear();
}

std::string FloorPanel::note(PanelRow row) const {
    if (row == PanelRow::copy)
        return copy_note_;
    if (!said_.empty() && row == said_on_)
        return said_;
    if (row == PanelRow::save_file)
        return "to share it";
    if (row != PanelRow::rename)
        return {};
    if (!enabled(row))
        return "needs a keyboard";
    return field_ ? "Enter keeps it, Esc does not" : std::string{};
}

PanelEvent FloorPanel::press(PanelRow row) {
    if (!enabled(row))
        return {};
    if (row == PanelRow::remove || row == PanelRow::keep) {
        ask(row == PanelRow::remove);
        said_.clear();
        return {.clicked = true};
    }
    if (row != PanelRow::rename)
        return {.pressed = row, .clicked = true};
    field_ = ui::TextFieldState{
        .text = name_, .caret = name_.size(), .max_length = longest_floor_name, .focused = true};
    said_.clear();
    return {.clicked = true};
}

PanelEvent FloorPanel::read_name(const Input &input, Vec2 viewport) {
    const auto layout = this->layout(viewport);
    const ui::Theme theme = i4sim::theme();
    ui::Frame frame(input, theme, field_scale * layout.unit, state_);
    const auto edit = ui::text_field(frame, field_rect(layout), "NAME", *field_, "i4sim.floor.name");
    if (edit == ui::TextFieldEvent::changed)
        said_.clear();
    const auto point = ui_actions(input).point;
    bool keep = edit == ui::TextFieldEvent::submitted;
    if (point.started)
        for (std::size_t i = 0; i < rows_.size(); ++i)
            keep = keep || (rows_[i] == PanelRow::rename && layout.rows[i].contains(point.position));
    if (keep) {
        field_->focused = true;
        return {.name = field_->text, .clicked = point.started};
    }
    if (edit == ui::TextFieldEvent::cancelled || !field_->focused) {
        field_.reset();
        said_.clear();
    }
    return {.clicked = point.started};
}

PanelEvent FloorPanel::update(const Input &input, Vec2 viewport) {
    const auto actions = ui_actions(input);
    const bool moved = std::exchange(pointer_, input.mouse) != input.mouse;
    if (!input.fingers.empty())
        touched_ = true;
    else if (input.clicked || typed(input) || moved)
        touched_ = false;
    if (field_)
        return read_name(input, viewport);
    const auto rows = this->rows();
    if (actions[UiAction::back].started || actions[UiAction::menu].started) {
        if (!asking_)
            return {.closed = true};
        ask(false);
        return {};
    }
    if (actions[UiAction::down].started)
        selected_ = (selected_ + 1) % rows.size();
    if (actions[UiAction::up].started)
        selected_ = (selected_ + rows.size() - 1) % rows.size();
    const auto layout = this->layout(viewport);
    if (moved)
        for (std::size_t i = 0; i < rows.size(); ++i)
            if (layout.rows[i].contains(pointer_))
                selected_ = i;
    if (actions.point.started) {
        auto targets = layout.rows;
        targets.push_back(layout.close);
        const auto hit =
            ui::touch_hit(targets, actions.point.position, ui::touch_minimum(actions.device, input.density));
        if (hit && *hit < rows.size()) {
            selected_ = *hit;
            return press(rows[*hit]);
        }
        const bool outside = !layout.panel.contains(actions.point.position);
        return {.closed = hit.has_value() || outside, .clicked = true};
    }
    if (actions[UiAction::confirm].started)
        return press(rows[selected_]);
    return {};
}

void FloorPanel::explain(ui::Frame &frame, Vec2 viewport) const {
    const auto layout = this->layout(viewport);
    const auto rows = this->rows();
    frame.explain(layout.panel, "i4sim.floor.panel");
    if (field_)
        frame.explain(field_rect(layout), "i4sim.floor.name");
    for (std::size_t i = 0; i < rows.size(); ++i)
        frame.explain(layout.rows[i], row_card(rows[i]));
    frame.explain(layout.close, "i4sim.floor.close");
}

void FloorPanel::draw(Runtime &runtime) const {
    const Vec2 viewport = runtime.camera.viewport;
    const auto layout = this->layout(viewport);
    const auto rows = this->rows();
    const Pen pen(runtime);
    const float unit = layout.unit;
    const auto &colors = pen.theme().colors;
    ui::draw_frame(runtime, {{0, 0}, viewport}, {.fill = shade}, 1);
    Color surface = colors.surface;
    surface.a = 1;
    const float corner = panel_corner * unit;
    pen.frame(layout.panel, surface, colors.border, 1, corner);
    if (field_) {
        auto text = *field_;
        const Input idle;
        ui::FrameState state;
        ui::Frame frame(idle, pen.theme(), field_scale * unit, state, &runtime);
        ui::text_field(frame, field_rect(layout), "NAME", text, "i4sim.floor.name");
    } else
        pen.text(name_, layout.title, editor_style::heading * 1.1f * unit, colors.bright);
    pen.text("×", layout.close, editor_style::heading * 1.2f * unit,
             layout.close.contains(pointer_) ? colors.bright : colors.dim, Align::middle);
    if (layout.picture.size.y > 0) {
        Camera2D view;
        view.viewport = layout.picture.size;
        const Vec2 floor = floor_.dimension;
        view = fitted(SceneCamera{view}, {{0, -floor.y}, {floor.x, 0}}, 0,
                      ui::inset(Rect{{}, layout.picture.size}, 6 * unit));
        runtime.draw_into(layout.picture, view, [&] {
            runtime.begin(world_background);
            draw_plan(runtime, floor_, PlanLook::picture, unit);
        });
    }
    if (asking_)
        pen.text(question, ui::inset(layout.question, {14 * unit, 0}), editor_style::large * unit,
                 colors.bright, Align::middle);
    for (std::size_t i = 0; i < rows.size(); ++i) {
        const Rect row = layout.rows[i];
        const bool lit = i == selected_;
        pen.frame(row, lit ? colors.band : colors.button, lit ? colors.accent : colors.border, 1, corner);
        const Rect words = ui::inset(row, {14 * unit, 0});
        const float right = pen.text(row_label(rows[i]), words, editor_style::large * unit,
                                     deletes(rows[i])   ? colors.danger
                                     : enabled(rows[i]) ? colors.bright
                                                        : colors.dim);
        const Rect rest{{right + 12 * unit, row.top()}, {words.right() - right - 12 * unit, row.size.y}};
        const bool said = rows[i] == said_on_ && !said_.empty();
        pen.lines(note(rows[i]), rest, editor_style::small * unit,
                  !said      ? colors.dim
                  : warning_ ? colors.warning
                             : colors.text);
    }
}
}
