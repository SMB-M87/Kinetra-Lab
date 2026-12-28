#include "i4sim/presentation/detail/floor_editor.h"

#include "i4sim/presentation/detail/floor_editor_style.h"
#include "i4sim/presentation/detail/pen.h"
#include "i4sim/presentation/detail/world_view.h"

#include <kinetra/runtime/bitmap_text.h>
#include <kinetra/runtime/font.h>
#include <kinetra/runtime/ui/draw.h>
#include <kinetra/runtime/ui/status_strip.h>
#include <kinetra/runtime/ui/widgets.h>

#include <algorithm>
#include <array>
#include <string>

namespace i4sim {
namespace {
using namespace kinetra;
using editor_style::stop_share;
using ui::Rect;

constexpr Color grid_color{0.215f, 0.24f, 0.275f};
constexpr Color note_fill{0.172f, 0.145f, 0.086f};
constexpr Color piece_selection = mover_color::selection;
constexpr int dashes = 7;
constexpr std::array hatch{0.25f, 0.5f, 0.75f, 1.f};
constexpr std::array hatch_beyond{0.25f, 0.5f, 0.75f};
constexpr float smallest_label = 0.7f, smallest_drawn_cell = 10;
constexpr double shown_seconds = 1.5;

FloorTool tool_of(const Blueprint &floor, Piece piece) {
    if (piece.kind == PieceKind::wall)
        return FloorTool::wall;
    if (piece.kind == PieceKind::mover)
        return FloorTool::mover;
    switch (floor.producers.at(piece.index).model) {
    case Model::kuka:
        return FloorTool::kuka;
    case Model::staubli:
        return FloorTool::staubli;
    case Model::viper:
        return FloorTool::viper;
    default:
        return FloorTool::manuel;
    }
}

struct ToolText {
    std::string_view name, does, sentence;
};
ToolText tool_text(FloorTool tool) {
    switch (tool) {
    case FloorTool::kuka:
        return {"KUKA", "housing, trimmer", "Places housing and trimmer."};
    case FloorTool::staubli:
        return {"STAUBLI", "lever, card", "Places lever and card."};
    case FloorTool::viper:
        return {"VIPER", "personalize", "Personalizes the card."};
    case FloorTool::manuel:
        return {"MANUEL", "lever, remove", "Places the lever and removes the product."};
    case FloorTool::mover:
        return {"MOVER", "carries orders", "Carries orders from station to station."};
    case FloorTool::wall:
        break;
    }
    return {"WALL", "drag to draw", "Movers drive around it."};
}

std::string upper(std::string text) {
    for (char &c : text)
        if (c >= 'a' && c <= 'z')
            c = char(c - 'a' + 'A');
    return text;
}

struct Brush {
    Runtime &runtime;

    void line(Vec2 from, Vec2 to, float pixels, Color color) const {
        runtime.renderer().line(flip_y(from), flip_y(to), runtime.camera.world_length(pixels), color);
    }
    void box(Vec2 center, Vec2 half, Color color) const {
        runtime.renderer().box(flip_y(center), half, 0, color);
    }
    void outline(Vec2 center, Vec2 half, float pixels, Color color) const {
        const float inset = runtime.camera.world_length(pixels) / 2;
        const Vec2 in{half.x - inset, half.y - inset};
        line(center + Vec2{-half.x, -in.y}, center + Vec2{half.x, -in.y}, pixels, color);
        line(center + Vec2{-half.x, in.y}, center + Vec2{half.x, in.y}, pixels, color);
        line(center + Vec2{-in.x, -half.y}, center + Vec2{-in.x, half.y}, pixels, color);
        line(center + Vec2{in.x, -half.y}, center + Vec2{in.x, half.y}, pixels, color);
    }
    void dashed(Vec2 center, Vec2 half, float pixels, Color color) const {
        const std::array corners{center - half, center + Vec2{half.x, -half.y}, center + half,
                                 center + Vec2{-half.x, half.y}};
        const float parts = float(2 * dashes - 1);
        for (std::size_t side = 0; side < corners.size(); ++side)
            for (int dash = 0; dash < dashes; ++dash)
                line(lerp(corners[side], corners[(side + 1) % corners.size()], float(2 * dash) / parts),
                     lerp(corners[side], corners[(side + 1) % corners.size()], float(2 * dash + 1) / parts),
                     pixels, color);
    }
    void wall(Vec2 center, Vec2 half) const {
        const float pixels = half.x * 2 * runtime.camera.pixels_per_unit;
        if (pixels < smallest_drawn_cell) {
            box(center, half * 0.8f, disruption_color::closed);
            return;
        }
        box(center, half, plan_color::blocked_cell);
        const Vec2 corner = center - half, size = half * 2;
        const auto at = [&](float x, float y) { return corner + Vec2{size.x * x, size.y * y}; };
        for (const float part : hatch)
            line(at(0, part), at(part, 0), 1, disruption_color::closed);
        for (const float part : hatch_beyond)
            line(at(part, 1), at(1, part), 1, disruption_color::closed);
        outline(center, half, 2, disruption_color::closed);
    }
};

Vec2 stop_center(const Blueprint &floor, const ProducerDefinition &station) {
    return station.processing_position + Vec2{floor.mover_max_extent, floor.mover_max_extent} / 2;
}

struct Footprint {
    Vec2 center, half;
};
Footprint footprint(const Blueprint &floor, Piece piece) {
    const Vec2 half = floor.cell_size / 2;
    switch (piece.kind) {
    case PieceKind::station:
        return {floor.producers.at(piece.index).position, half};
    case PieceKind::mover: {
        const auto &mover = floor.movers.at(piece.index);
        return {mover.position + mover_spec(mover.model).dimension / 2, half};
    }
    case PieceKind::wall:
        break;
    }
    const auto &zone = floor.zones.at(piece.index);
    return {zone.position + zone.dimension / 2, zone.dimension / 2};
}

}

void draw_plan(Runtime &runtime, const Blueprint &floor, PlanLook look, float unit) {
    const Brush brush{runtime};
    const Vec2 size = floor.dimension, cell = floor.cell_size;
    brush.box(size / 2, size / 2, plan_color::floor);
    const auto cells = look == PlanLook::editor ? floor_size(floor) : FloorSize{};
    for (int column = 1; column < cells.columns; ++column)
        brush.line({cell.x * float(column), 0}, {cell.x * float(column), size.y}, 1, grid_color);
    for (int row = 1; row < cells.rows; ++row)
        brush.line({0, cell.y * float(row)}, {size.x, cell.y * float(row)}, 1, grid_color);
    for (std::size_t i = 0; i < floor.zones.size(); ++i) {
        const auto [center, half] = footprint(floor, {PieceKind::wall, i});
        brush.wall(center, half);
    }
    for (const auto &station : floor.producers)
        brush.box(stop_center(floor, station),
                  Vec2{floor.mover_max_extent, floor.mover_max_extent} * (stop_share / 2),
                  stop_color(station_color(station.model)));
    for (const auto &station : floor.producers) {
        const float radius = std::max(cell.x, cell.y) / 2;
        brush.box(station.position, cell / 2, plan_color::blocked_cell);
        if (station.rectangular)
            brush.box(station.position, {radius, radius}, station_color(station.model));
        else
            runtime.renderer().circle(flip_y(station.position), radius, station_color(station.model));
    }
    for (const auto &mover : floor.movers) {
        const Vec2 half = mover_spec(mover.model).dimension / 2;
        brush.box(mover.position + half, half, mover_color::normal);
    }
    brush.outline(size / 2, size / 2 + Vec2{1, 1} * runtime.camera.world_length(1), 2, plan_color::border);
    if (look == PlanLook::picture)
        return;
    const float room = cell.x * runtime.camera.pixels_per_unit;
    for (const auto &station : floor.producers) {
        const float width = drawn_text_width(runtime, station.id);
        const float scale = std::min(editor_style::label * unit, room / width);
        if (scale < smallest_label)
            continue;
        const Vec2 text{width * scale, font::cap_height * scale};
        const Vec2 pixel = runtime.camera.world_to_screen(flip_y(station.position));
        const float pad = 3 * unit;
        ui::draw_frame(runtime, {pixel - text / 2 - Vec2{pad, pad}, text + Vec2{pad, pad} * 2},
                       {.fill = world_background}, 1);
        draw_text(runtime, station.id, pixel - text / 2, scale, runtime.theme().colors.bright);
    }
}

namespace {
void draw_swatch(Runtime &runtime, FloorTool tool, Vec2 center, float radius) {
    const auto square = [&](float half, Color color) {
        ui::draw_frame(runtime, {center - Vec2{half, half}, Vec2{half, half} * 2}, {.fill = color}, 1);
    };
    const auto world = [&](Vec2 pixel) { return runtime.camera.screen_to_world(pixel); };
    if (tool == FloorTool::mover) {
        square(radius * 0.6f, mover_color::normal);
        return;
    }
    if (tool == FloorTool::wall) {
        const float inner = radius - 2;
        square(radius, disruption_color::closed);
        square(inner, plan_color::blocked_cell);
        const Vec2 corner = center - Vec2{inner, inner};
        const auto at = [&](float x, float y) { return world(corner + Vec2{x, y} * (2 * inner)); };
        const float width = runtime.camera.world_length(1);
        for (const float part : hatch)
            runtime.renderer().line(at(0, part), at(part, 0), width, disruption_color::closed);
        for (const float part : hatch_beyond)
            runtime.renderer().line(at(part, 1), at(1, part), width, disruption_color::closed);
        return;
    }
    const Color color = station_color(tool_model(tool).value());
    if (tool == FloorTool::manuel)
        square(radius, color);
    else
        runtime.renderer().circle(world(center), runtime.camera.world_length(radius), color);
}

struct Look {
    const Pen &pen;
    Runtime &runtime;
    const FloorEditorLayout &layout;
    const FloorDraft &draft;
    float unit;
    Vec2 pointer;

    bool lit(Rect rect) const { return rect.contains(pointer); }
    const ui::Palette &colors() const { return pen.theme().colors; }
};

void draw_tools(const Look &look) {
    const auto &[pen, runtime, layout, draft, unit, pointer] = look;
    const auto &colors = look.colors();
    if (layout.wide)
        pen.panel(layout.pieces, "PIECES", unit);
    for (std::size_t i = 0; i < floor_tools.size(); ++i) {
        const Rect rect = layout.tools[i];
        const auto text = tool_text(floor_tools[i]);
        const bool chosen = draft.tool() == floor_tools[i];
        if (chosen)
            pen.chosen(rect);
        else
            pen.frame(rect, colors.button, look.lit(rect) ? colors.accent : colors.border);
        const Color name = chosen ? colors.accent : colors.bright;
        if (layout.wide) {
            draw_swatch(runtime, floor_tools[i], rect.corner + Vec2{22, 21} * unit, 13 * unit);
            const Rect words{rect.corner + Vec2{46 * unit, 0}, {rect.size.x - 50 * unit, 24 * unit}};
            pen.text(text.name, {words.corner + Vec2{0, 2 * unit}, words.size}, editor_style::body * unit,
                     name);
            pen.text(text.does, {words.corner + Vec2{0, 18 * unit}, words.size}, editor_style::small * unit,
                     colors.dim);
        } else {
            draw_swatch(runtime, floor_tools[i], {rect.center().x, rect.top() + 24 * unit}, 14 * unit);
            pen.text(text.name,
                     {{rect.left() + 3 * unit, rect.top() + 44 * unit}, {rect.size.x - 6 * unit, 20 * unit}},
                     editor_style::small * unit, chosen ? colors.accent : colors.text, Align::middle);
        }
    }
}

void draw_size(const Look &look, bool open, const std::string &counts) {
    const auto &[pen, runtime, layout, draft, unit, pointer] = look;
    const auto &colors = look.colors();
    const auto size = floor_size(draft.shown());
    const float body = editor_style::body * unit;
    if (!layout.wide)
        pen.button(layout.size, "FLOOR " + std::to_string(size.columns) + " × " + std::to_string(size.rows),
                   body, look.lit(layout.size) || open, colors.bright);
    if (layout.wide || open) {
        const float sign = std::max(1.f, unit);
        for (const Rect rect : {layout.narrower, layout.shallower})
            ui::draw_sign_button(runtime, pen.theme(), rect, glyph('-'), sign, look.lit(rect));
        for (const Rect rect : {layout.wider, layout.deeper})
            ui::draw_sign_button(runtime, pen.theme(), rect, glyph('+'), sign, look.lit(rect));
        pen.text(std::to_string(size.columns), layout.columns, body, colors.bright, Align::middle);
        pen.text("×", layout.times, body, colors.dim, Align::middle);
        pen.text(std::to_string(size.rows), layout.rows, body, colors.bright, Align::middle);
    }
    if (layout.wide)
        pen.text("FLOOR " + std::to_string(int(draft.shown().dimension.x)) + " × " +
                     std::to_string(int(draft.shown().dimension.y)) + " MM",
                 layout.size_text, editor_style::small * unit, colors.dim);
    else if (!open)
        pen.text(counts, layout.size_text, editor_style::small * unit, colors.dim);
}

void draw_commands(const Look &look, std::string_view run) {
    const auto &[pen, runtime, layout, draft, unit, pointer] = look;
    const auto &colors = look.colors();
    const float body = editor_style::body * unit;
    pen.button(layout.undo, "UNDO", body, draft.can_undo() && look.lit(layout.undo),
               draft.can_undo() ? colors.bright : colors.dim);
    pen.button(layout.redo, "REDO", body, draft.can_redo() && look.lit(layout.redo),
               draft.can_redo() ? colors.bright : colors.dim);
    pen.chosen(layout.run);
    pen.text(run, ui::inset(layout.run, {6 * unit, 0}), editor_style::large * unit,
             look.lit(layout.run) ? colors.bright : colors.accent, Align::middle);
    if (layout.from_start)
        pen.button(*layout.from_start, "FROM 0:00", body, look.lit(*layout.from_start), colors.bright);
}

struct RunLine {
    std::string_view what, then;
    Color color;
};
void draw_run_line(const Look &look, Rect box, const RunLine &words) {
    const auto &[what, then, color] = words;
    const auto &pen = look.pen;
    const auto &colors = look.colors();
    const float unit = look.unit, body = editor_style::body * unit;
    pen.frame(box, colors.surface, color, 1.5f);
    const Rect inside = ui::inset(box, {11 * unit, 0});
    const float beside = (drawn_text_width(look.runtime, what) + drawn_text_width(look.runtime, then)) * body;
    if (look.layout.wide && beside + 24 * unit <= inside.size.x) {
        pen.text(what, inside, body, color);
        pen.text(then, inside, body, colors.text, Align::right);
        return;
    }
    const float scale = look.layout.wide ? editor_style::small * unit : body;
    const float line = (look.layout.wide ? 14 : 19) * unit, top = box.center().y - line;
    pen.text(what, {{inside.left(), top}, {inside.size.x, line}}, scale, color);
    pen.text(then, {{inside.left(), top + line}, {inside.size.x, line}}, scale, colors.text);
}

void draw_piece_sentence(const Look &look, const PieceCard &card, FloorTool tool, bool station) {
    const auto &[pen, runtime, layout, draft, unit, pointer] = look;
    const auto &colors = look.colors();
    const Vec2 from = card.panel.corner;
    const float right = card.panel.right() - 8 * unit, line = editor_style::line * unit;
    const auto row = [&](float x, float y) {
        const float left = from.x + x * unit;
        return Rect{{left, from.y + y * unit}, {right - left, line}};
    };
    const float swatch = (layout.wide ? 16 : 18) * unit;
    draw_swatch(runtime, tool, from + (layout.wide ? Vec2{28, 56} : Vec2{30, 62}) * unit, swatch);
    const float body = editor_style::body * unit, words = layout.wide ? 54 : 60;
    const Rect first = row(words, layout.wide ? 39 : 43);
    const auto lines =
        ui::wrap_text(pen.theme(), ui::TextRole::body, tool_text(tool).sentence, first.size.x / body);
    for (std::size_t i = 0; i < lines.size(); ++i)
        pen.text(lines[i], {first.corner + Vec2{0, line * float(i)}, first.size}, body, colors.text);
    if (station)
        pen.text("Dashed square: here the mover stops.",
                 layout.wide ? row(10, 85) : row(words, 43 + editor_style::line * float(lines.size())),
                 editor_style::small * unit * 1.05f, colors.dim);
    if (layout.wide)
        pen.text("Drag it to move it.", row(10, 177), editor_style::small * unit * 1.05f, colors.dim);
}

void draw_note(const Look &look, const NoteBox &note) {
    const auto &pen = look.pen;
    const auto &colors = look.colors();
    const float unit = look.unit, line = editor_style::line * unit, body = editor_style::body * unit;
    pen.frame(note.rect, note.warns ? note_fill : colors.surface,
              note.warns ? colors.warning : colors.border);
    const Rect inside = ui::inset(note.rect, {10 * unit, look.layout.wide ? 9 * unit : 4 * unit});
    Rect at{inside.corner, {inside.size.x, line}};
    if (!look.layout.wide)
        at.corner.y = note.rect.center().y - line * float(note.title.size() + note.detail.size()) / 2;
    const auto write = [&](const std::vector<std::string> &lines, Color color) {
        for (const auto &text : lines) {
            pen.text(text, at, body, color);
            at.corner.y += line;
        }
    };
    write(note.title, note.warns ? colors.warning : colors.bright);
    write(note.detail, colors.text);
}

void draw_piece_card(const Look &look, const PieceCard &card) {
    const auto &[pen, runtime, layout, draft, unit, pointer] = look;
    const auto &colors = look.colors();
    const Piece piece = draft.selected().value();
    const auto tool = tool_of(draft.shown(), piece);
    const bool station = piece.kind == PieceKind::station;
    pen.panel(card.panel, {}, unit);
    const float name_left = card.panel.left() + 10 * unit;
    pen.name(upper(piece_id(draft.shown(), piece)),
             {{name_left, card.panel.top()}, {card.close.left() - name_left, editor_style::title_bar * unit}},
             editor_style::body * unit, editor_style::body * unit, colors.bright);
    pen.text("×", card.close, editor_style::large * unit, look.lit(card.close) ? colors.bright : colors.dim,
             Align::middle);
    if (card.note)
        draw_note(look, *card.note);
    else
        draw_piece_sentence(look, card, tool, station);
    const float label = (layout.wide ? editor_style::small : editor_style::body) * unit;
    pen.button(card.turn, "TURN", label, station && look.lit(card.turn),
               station ? colors.bright : colors.dim);
    pen.button(card.copy, "COPY", label, look.lit(card.copy), colors.bright);
    pen.button(card.remove, "DELETE", label, look.lit(card.remove), colors.danger);
}

void draw_problems(const Look &look, const ProblemList &list) {
    const auto &[pen, runtime, layout, draft, unit, pointer] = look;
    const auto &colors = look.colors();
    const std::size_t count = draft.problems().size();
    pen.panel(list.panel, std::to_string(count) + (count == 1 ? " PROBLEM" : " PROBLEMS"), unit);
    const float line = editor_style::line * unit;
    for (const auto &row : list.rows) {
        const Color color = row.stops ? colors.danger : colors.warning;
        const bool shows = draft.problems()[row.problem].cell.has_value();
        pen.frame(row.rect, shows && look.lit(row.rect) ? colors.band : colors.button, color);
        Rect at{row.rect.corner + Vec2{10, 7} * unit, {row.rect.size.x - 20 * unit, line}};
        for (const auto &text : row.title) {
            pen.text(text, at, editor_style::body * unit, color);
            at.corner.y += line;
        }
        for (const auto &text : row.detail) {
            pen.text(text, at, editor_style::small * unit, colors.text);
            at.corner.y += line;
        }
        if (shows && !layout.wide)
            pen.text("SHOW", {{row.rect.right() - 66 * unit, row.rect.top()}, {56 * unit, row.rect.size.y}},
                     editor_style::small * unit, colors.accent, Align::middle);
    }
    if (list.hidden > 0)
        pen.text("and " + std::to_string(list.hidden) + " more",
                 {{list.panel.left() + 10 * unit, list.panel.bottom() - 22 * unit},
                  {list.panel.size.x - 20 * unit, 18 * unit}},
                 editor_style::small * unit, colors.dim);
}

Color note_color(const ui::Palette &colors, FloorKept kept) {
    switch (kept) {
    case FloorKept::untouched:
        return colors.dim;
    case FloorKept::saved:
        return colors.on;
    case FloorKept::lost:
        break;
    }
    return colors.warning;
}

Rect clipped(Rect rect, Rect area) {
    const Vec2 low{std::max(rect.left(), area.left()), std::max(rect.top(), area.top())};
    const Vec2 high{std::min(rect.right(), area.right()), std::min(rect.bottom(), area.bottom())};
    return {low, {std::max(0.f, high.x - low.x), std::max(0.f, high.y - low.y)}};
}
}

void FloorEditor::explain(ui::Frame &frame, Vec2 viewport, GifButton gif) const {
    const auto layout = this->layout(viewport, gif);
    frame.explain(layout.edit, "i4sim.editor.edit");
    frame.explain(layout.name, "i4sim.editor.name");
    if (layout.run_line)
        frame.explain(*layout.run_line, holds_run() ? "i4sim.editor.paused" : "i4sim.editor.stopped");
    frame.explain(layout.floor, "i4sim.editor.floor");
    const auto &floor = floor_now();
    const Camera2D view = camera(layout);
    const auto place = [&](Footprint print, std::string_view card) {
        const Vec2 size = print.half * (2 * view.pixels_per_unit);
        const Vec2 center = layout.floor.corner + view.world_to_screen(flip_y(print.center));
        const Rect seen = clipped({center - size / 2, size}, layout.floor);
        if (seen.size.x > 0 && seen.size.y > 0)
            frame.explain(seen, card);
    };
    const bool readable = floor.cell_size.x * view.pixels_per_unit >= smallest_drawn_cell;
    for (std::size_t i = 0; readable && i < floor.zones.size(); ++i)
        place(footprint(floor, {PieceKind::wall, i}), tool_card(FloorTool::wall));
    for (const auto &station : floor.producers)
        place({stop_center(floor, station), floor.cell_size / 2}, "i4sim.editor.stop");
    for (std::size_t i = 0; i < floor.producers.size(); ++i) {
        const Piece piece{PieceKind::station, i};
        place(footprint(floor, piece), tool_card(tool_of(floor, piece)));
    }
    for (std::size_t i = 0; i < floor.movers.size(); ++i)
        place(footprint(floor, {PieceKind::mover, i}), tool_card(FloorTool::mover));
    for (const auto &problem : draft_.problems())
        if (problem.cell)
            place({cell_center(draft_.recorded(), *problem.cell), floor.cell_size / 2}, "i4sim.editor.mark");
    if (layout.wide) {
        frame.explain(layout.pieces, "i4sim.editor.pieces");
        frame.explain(layout.status, "i4sim.editor.status");
        frame.explain(layout.size_text, "i4sim.editor.size");
    } else if (!size_open_)
        frame.explain(layout.size_text, "i4sim.editor.status");
    if (const auto card = this->card(layout)) {
        frame.explain(card->panel, "i4sim.editor.piece");
        if (card->note)
            frame.explain(card->note->rect, "i4sim.editor.deletion");
    }
    if (const auto list = problems(layout))
        frame.explain(list->panel, "i4sim.editor.problems");
    for (const auto &control : controls(layout))
        frame.explain(control.rect, control.card);
}

void FloorEditor::draw(Runtime &runtime, GifButton gif, std::optional<Vec2> pointer) const {
    const auto layout = this->layout(runtime.camera.viewport, gif);
    const Pen pen(runtime);
    const float unit = layout.unit;
    const auto &colors = pen.theme().colors;
    const Look look{pen, runtime, layout, draft_, unit, pointer.value_or(Vec2{-1, -1})};
    Camera2D view = camera(layout);
    runtime.draw_into(layout.floor, view, [&] {
        runtime.begin(world_background);
        const Brush brush{runtime};
        const auto &floor = floor_now();
        draw_plan(runtime, floor, PlanLook::editor, unit);
        const Vec2 half = floor.cell_size / 2;
        const Vec2 shrink = Vec2{1, 1} * runtime.camera.world_length(2.5f);
        for (const auto &problem : draft_.problems())
            if (problem.cell) {
                const Vec2 center = cell_center(floor, *problem.cell);
                const bool shown = shown_cell_ == problem.cell && shown_age_ < shown_seconds;
                brush.outline(center, half, shown ? 7.f : 3.f, colors.danger);
                const Vec2 pixel = runtime.camera.world_to_screen(flip_y(center + Vec2{half.x, -half.y})) +
                                   Vec2{-3, 3} * unit;
                const float radius = 9 * unit;
                runtime.renderer().circle(runtime.camera.screen_to_world(pixel),
                                          runtime.camera.world_length(radius), colors.danger);
                pen.text("!", {pixel - Vec2{radius, radius}, Vec2{radius, radius} * 2},
                         editor_style::body * unit, colors.bright, Align::middle);
            }
        if (const auto piece = draft_.selected()) {
            const auto print = footprint(floor, *piece);
            brush.outline(print.center, print.half, 2.5f, piece_selection);
            if (piece->kind == PieceKind::station)
                brush.dashed(stop_center(floor, floor.producers.at(piece->index)), half - shrink, 2,
                             piece_selection);
        }
        if (const auto cell = draft_.refused_cell())
            brush.outline(cell_center(floor, *cell), half, 3, colors.danger);
    });
    if (pointer) {
        pen.frame(layout.edit, colors.band, colors.accent);
        pen.text("EDIT", layout.edit, 1, colors.accent, Align::middle);
    }
    const float gap = 10 * unit, note_scale = editor_style::small * unit;
    const float note_width =
        std::min(layout.name.size.x, drawn_text_width(runtime, label_.note) * note_scale);
    const Rect name_box{layout.name.corner, {layout.name.size.x - note_width - gap, layout.name.size.y}};
    const float name_right =
        pen.name(label_.name, name_box, editor_style::heading * unit, note_scale, colors.bright);
    const float note_left = std::min(name_right + gap, layout.name.right() - note_width);
    pen.text(label_.note, {{note_left, layout.name.top() + unit}, {note_width, layout.name.size.y}},
             note_scale, note_color(colors, label_.kept));
    if (layout.run_line && holds_run())
        draw_run_line(look, *layout.run_line, {paused_text(), "Everything stays where it is.", colors.on});
    else if (layout.run_line)
        draw_run_line(look, *layout.run_line,
                      {stopped_text(), "Movers are back at their start.", colors.accent});
    draw_tools(look);
    draw_size(look, size_open_, counts());
    draw_commands(look, run_label());
    if (const auto card = this->card(layout))
        draw_piece_card(look, *card);
    if (const auto list = problems(layout))
        draw_problems(look, *list);
    if (layout.wide)
        pen.text(status(), layout.status, editor_style::large * unit, mover_color::selection);
    const float opacity = ui::message_opacity(message_age_, pen.theme().motion);
    if (!draft_.message().empty() && opacity > 0) {
        const ScopedOpacity fade(runtime.renderer(), opacity);
        const float scale = editor_style::body * unit;
        const float width = std::min(layout.floor.size.x - 8 * unit,
                                     drawn_text_width(runtime, draft_.message()) * scale + 24 * unit);
        const Rect box{{layout.floor.center().x - width / 2, layout.floor.bottom() - 32 * unit},
                       {width, 28 * unit}};
        pen.frame(box, colors.title_bar, colors.warning);
        pen.text(draft_.message(), ui::inset(box, {10 * unit, 0}), scale, colors.bright, Align::middle);
    }
}
}
