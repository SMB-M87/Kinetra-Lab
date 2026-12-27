#include "i4sim/presentation/detail/floor_editor.h"

#include "i4sim/presentation/detail/floor_editor_style.h"
#include "i4sim/presentation/end_report.h"
#include "i4sim/presentation/theme.h"
#include "i4sim/simulation/simulation.h"

#include <kinetra/runtime/font.h>
#include <kinetra/runtime/ui/draw.h>
#include <kinetra/runtime/ui/widgets.h>
#include <kinetra/view/actions.h>
#include <kinetra/view/gestures.h>
#include <kinetra/view/scene_camera.h>
#include <kinetra/view/ui/touch_target.h>

#include <algorithm>
#include <cmath>
#include <utility>

namespace i4sim {
namespace {
using namespace kinetra;
using ui::Rect;

constexpr float toolbar_bottom = SettingsOverlay::toolbar_height;
constexpr float edit_width = 46;
constexpr float smallest_width = 900, smallest_height = 526;
constexpr float phone_width = 390, phone_height = 600, largest_phone_unit = 1.4f;
constexpr float largest_cell_pixels = 240, shown_cell_pixels = 60;

Rect scaled(Vec2 from, float unit, Rect rect) {
    return {from + rect.corner * unit, rect.size * unit};
}

std::string counted(std::size_t count, std::string_view one, std::string_view more) {
    return std::to_string(count) + " " + std::string(count == 1 ? one : more);
}

std::string short_clock(double seconds) {
    std::string text = clock_text(seconds);
    if (!text.starts_with("0:"))
        return text;
    text.erase(0, 2);
    return text.starts_with('0') ? text.substr(1) : text;
}

std::size_t orders_under_way(const Simulation &run) {
    return std::size_t(std::ranges::count_if(run.production().products(),
                                             [](const Product &order) { return order.mover.has_value(); }));
}

std::vector<std::string> wrapped(std::string_view text, float width, float scale) {
    return ui::wrap_text(theme(), ui::TextRole::body, text, width / scale);
}
}

std::string_view tool_card(FloorTool tool) {
    static constexpr std::array<std::string_view, floor_tools.size()> cards{
        "i4sim.editor.kuka",   "i4sim.editor.staubli", "i4sim.editor.viper",
        "i4sim.editor.manuel", "i4sim.editor.mover",   "i4sim.editor.wall"};
    return cards.at(std::size_t(tool));
}

std::vector<std::string> editor_help() {
    return {"CLICK  PLACE OR SELECT", "DRAG  MOVE A PIECE", "DRAG WITH WALL  DRAW WALLS",
            "WHEEL / F  ZOOM / FIT",  "RIGHT DRAG  PAN",    "CTRL Z / CTRL Y  UNDO / REDO",
            "DELETE  REMOVE",         "ESC  LET GO"};
}

FloorEditorLayout::FloorEditorLayout(Vec2 viewport, GifButton gif) {
    const float beside =
        gif == GifButton::shown ? SettingsOverlay::gif_cell(gif).right() : SettingsOverlay::help_button_right;
    const float inset = SettingsOverlay::toolbar_inset;
    edit = {{beside + inset, inset}, {edit_width, toolbar_bottom - 2 * inset}};
    wide = viewport.x >= viewport.y;
    if (wide)
        place_wide(viewport);
    else
        place_narrow(viewport);
}

void FloorEditorLayout::place_wide(Vec2 viewport) {
    const float room = std::max(1.f, viewport.y - toolbar_bottom), bottom = toolbar_bottom + room;
    unit = std::min({1.f, viewport.x / smallest_width, room / smallest_height});
    const Vec2 from{0, toolbar_bottom};
    const auto at = [&](float x, float y, float width, float height) {
        return scaled(from, unit, {{x, y}, {width, height}});
    };
    pieces = at(8, 12, 206, 372);
    for (std::size_t i = 0; i < tools.size(); ++i)
        tools[i] = at(14, 44 + 46 * float(i), 194, 42);
    narrower = at(16, 326, 24, 24);
    columns = at(40, 326, 36, 24);
    wider = at(76, 326, 24, 24);
    times = at(100, 326, 22, 24);
    shallower = at(122, 326, 24, 24);
    rows = at(146, 326, 36, 24);
    deeper = at(182, 326, 24, 24);
    size_text = at(16, 356, 190, 20);
    undo = at(8, 394, 99, 34);
    redo = at(115, 394, 99, 34);
    run = at(8, 436, 206, 44);
    name = at(226, 28, 480, 20);
    const float left = 226 * unit, side_width = 246 * unit, margin = 8 * unit;
    side = {{viewport.x - margin - side_width, from.y + 60 * unit}, {side_width, room - 100 * unit}};
    floor = {{left, from.y + 60 * unit}, {side.left() - margin - left, room - 110 * unit}};
    status = {{10 * unit, bottom - 42 * unit}, {viewport.x - 20 * unit, 24 * unit}};
}

void FloorEditorLayout::place_narrow(Vec2 viewport) {
    unit = std::min({largest_phone_unit, viewport.x / phone_width, viewport.y / phone_height});
    const float across = viewport.x / unit, bottom = viewport.y / unit;
    const auto at = [&](float x, float y, float width, float height) {
        return scaled({}, unit, {{x, y}, {width, height}});
    };
    name = at(10, 38, across - 20, 20);
    const float tools_top = bottom - 204;
    constexpr float gap = 3;
    const float tool_width = (across - 16 - gap * float(tools.size() - 1)) / float(tools.size());
    for (std::size_t i = 0; i < tools.size(); ++i)
        tools[i] = at(8 + (tool_width + gap) * float(i), tools_top, tool_width, 66);
    const float size_top = bottom - 128, step = 34;
    size = at(8, size_top, 113, 34);
    size_text = at(130, size_top, across - 138, 34);
    narrower = at(130, size_top, step, 34);
    columns = at(130 + step, size_top, 36, 34);
    wider = at(166 + step, size_top, step, 34);
    times = at(166 + 2 * step, size_top, 16, 34);
    shallower = at(182 + 2 * step, size_top, step, 34);
    rows = at(182 + 3 * step, size_top, 36, 34);
    deeper = at(218 + 3 * step, size_top, step, 34);
    const float buttons_top = bottom - 60, run_left = 200;
    undo = at(8, buttons_top, 90, 48);
    redo = at(104, buttons_top, 90, 48);
    run = at(run_left, buttons_top, across - run_left - 8, 48);
    const float floor_top = 62, room = tools_top - 8 - floor_top;
    const float side_height = std::clamp(0.42f * room, 150.f, 238.f);
    side = at(8, tools_top - 8 - side_height, across - 16, side_height);
    floor = at(0, floor_top, across, room - side_height - 8);
}

void FloorEditorLayout::make_room_for_run_line(float label_width) {
    if (!wide) {
        const float height = 60 * unit;
        run_line = {{8 * unit, name.bottom() + 6 * unit}, {name.size.x + 4 * unit, 53 * unit}};
        floor.corner.y += height;
        floor.size.y -= height;
        return;
    }
    const float beside = std::max(178 * unit, label_width) + 16 * unit;
    const float left = std::min(name.left() + beside, floor.right() - 200 * unit);
    run_line = {{left, name.center().y - 17 * unit}, {floor.right() - left, 34 * unit}};
    name.size.x = left - 8 * unit - name.left();
}

void FloorEditorLayout::make_room_for_continue() {
    const float right = run.right();
    if (wide) {
        from_start = {{run.left(), run.bottom() + 8 * unit}, {run.size.x, undo.size.y}};
        if (from_start->bottom() > status.top())
            status = {{floor.left(), status.top()}, {status.right() - floor.left(), status.size.y}};
        return;
    }
    const float gap = 6 * unit, history = 66 * unit;
    undo.size.x = history;
    redo = {{undo.right() + gap, redo.top()}, {history, redo.size.y}};
    from_start = {{redo.right() + gap, run.top()}, {98 * unit, run.size.y}};
    run.corner.x = from_start->right() + gap;
    run.size.x = right - run.left();
}

std::optional<PieceCard> piece_card(const FloorEditorLayout &layout, const FloorDraft &draft,
                                    const std::optional<PieceNote> &note) {
    if (!draft.selected())
        return std::nullopt;
    const Vec2 from = layout.side.corner;
    const float unit = layout.unit, width = layout.side.size.x / unit;
    PieceCard card;
    float top = layout.wide ? 130 : 96;
    const float below = layout.wide ? 76 : 54;
    if (note) {
        const float box_top = layout.wide ? 36 : 31, lowest = layout.wide ? 84 : 56;
        const float pad = layout.wide ? 9 : 4, gap = layout.wide ? 10 : 5;
        const float room = (width - 16 - 20) * unit, line = editor_style::line;
        const auto fill = [&](const std::string &detail) {
            card.note = NoteBox{{},
                                wrapped(note->title, room, editor_style::body * unit),
                                wrapped(detail, room, editor_style::body * unit),
                                note->warns};
            const auto lines = card.note->title.size() + card.note->detail.size();
            return std::max(lowest, float(lines) * line + 2 * pad);
        };
        const auto buttons_at = [&](float box) { return std::max(top, box_top + box + gap); };
        float box = fill(note->detail);
        if ((buttons_at(box) + below) * unit > layout.side.size.y + 0.01f)
            box = fill(note->shorter);
        card.note->rect = scaled(from, unit, {{8, box_top}, {width - 16, box}});
        top = buttons_at(box);
    }
    const float height = layout.wide ? 33 : 44, gap = 7;
    const float button = (width - 16 - 2 * gap) / 3;
    const auto place = [&](int index) {
        return scaled(from, unit, {{8 + (button + gap) * float(index), top}, {button, height}});
    };
    card.panel = scaled(from, unit, {{0, 0}, {width, top + below}});
    card.close = scaled(from, unit, {{width - 27, 0}, {27, 26}});
    card.turn = place(0);
    card.copy = place(1);
    card.remove = place(2);
    return card;
}

std::optional<ProblemList> problem_list(const FloorEditorLayout &layout, const FloorDraft &draft,
                                        const std::optional<PieceCard> &card) {
    if (draft.problems().empty())
        return std::nullopt;
    const float unit = layout.unit;
    float top = layout.side.top();
    if (card) {
        if (!layout.wide)
            return std::nullopt;
        top = card->panel.bottom() + 8 * unit;
    }
    ProblemList list;
    const float inset = 8 * unit, line = editor_style::line * unit, note = 16 * unit;
    const float bottom = layout.side.bottom();
    float y = top + editor_style::title_bar * unit + inset;
    std::vector<std::pair<std::size_t, ProblemText>> problems;
    for (const auto &problem : draft.problems())
        problems.emplace_back(problems.size(), problem_text(draft.recorded(), problem));
    std::ranges::stable_partition(problems, [](const auto &problem) { return problem.second.stops; });
    for (std::size_t i = 0; i < problems.size(); ++i) {
        const auto &[index, text] = problems[i];
        ProblemRow row;
        row.problem = index;
        row.stops = text.stops;
        const float width = layout.side.size.x - 2 * inset - (layout.wide ? 20 : 80) * unit;
        row.title = wrapped(text.title, width, editor_style::body * unit);
        row.detail = wrapped(text.detail, width, editor_style::small * unit);
        const float height = float(row.title.size() + row.detail.size()) * line + 14 * unit;
        const bool last = i + 1 == problems.size();
        if (y + height + inset + (last ? 0 : note) > bottom) {
            list.hidden = problems.size() - i;
            y += note;
            break;
        }
        row.rect = {{layout.side.left() + inset, y}, {layout.side.size.x - 2 * inset, height}};
        y += height + 6 * unit;
        list.rows.push_back(std::move(row));
    }
    list.panel = {{layout.side.left(), top}, {layout.side.size.x, y + 2 * unit - top}};
    return list;
}

FloorEditor::FloorEditor(Blueprint floor) : draft_(std::move(floor)), label_{.name = draft_.recorded().name} {
}

void FloorEditor::run_stopped(std::optional<double> seconds) {
    let_run_go();
    stopped_at_ = seconds;
}

void FloorEditor::hold_run(std::shared_ptr<const Simulation> run) {
    draft_.edit_run(std::move(run));
    stopped_at_.reset();
    follow_movers();
}

void FloorEditor::let_run_go() {
    draft_.leave_run();
    follow_movers();
}

void FloorEditor::follow_movers() {
    standing_ = holds_run() ? std::optional(draft_.standing()) : std::nullopt;
    follow_selection();
}

void FloorEditor::follow_selection() {
    const NoteAbout about{draft_.selected(), draft_.changes(), draft_.run()};
    if (about == note_about_)
        return;
    note_about_ = about;
    note_.reset();
    if (!about.run || !about.piece)
        return;
    note_ = piece_note(draft_);
    ++notes_asked_;
}

std::optional<PieceCard> FloorEditor::card(const FloorEditorLayout &layout) const {
    return piece_card(layout, draft_, note_);
}

std::optional<ProblemList> FloorEditor::problems(const FloorEditorLayout &layout) const {
    return problem_list(layout, draft_, card(layout));
}

std::string FloorEditor::paused_text() const {
    return holds_run() ? "Paused at " + short_clock(draft_.run()->time()) + "." : std::string();
}

std::string FloorEditor::stopped_text() const {
    return stopped_at_ ? "The run stopped at " + short_clock(*stopped_at_) + "." : std::string();
}

std::string_view FloorEditor::run_label() const {
    if (holds_run())
        return "CONTINUE";
    if (!draft_.problems().empty())
        return "RUN ANYWAY";
    return stopped_at_ ? "RUN FROM 0:00" : "RUN";
}

FloorEditorLayout FloorEditor::layout(Vec2 viewport, GifButton gif) const {
    FloorEditorLayout layout(viewport, gif);
    if (stopped_at_ || holds_run())
        layout.make_room_for_run_line((text_width(label_.name) * editor_style::heading + 10 +
                                       text_width(label_.note) * editor_style::small) *
                                      layout.unit);
    if (holds_run())
        layout.make_room_for_continue();
    return layout;
}

std::string FloorEditor::counts() const {
    const auto &floor = draft_.shown();
    std::string text = counted(floor.producers.size(), "station", "stations") + ", " +
                       counted(floor.movers.size(), "mover", "movers");
    if (!draft_.problems().empty())
        text += ", " + counted(draft_.problems().size(), "problem", "problems");
    return text;
}

std::string FloorEditor::status() const {
    const auto &floor = draft_.shown();
    const auto units = counted(floor.producers.size(), "STATION", "STATIONS") + " " +
                       counted(floor.movers.size(), "MOVER", "MOVERS") + " ";
    std::string text;
    if (const auto *run = draft_.run())
        text = "EDITING, PAUSED AT " + short_clock(run->time()) + " " + units +
               counted(orders_under_way(*run), "ORDER", "ORDERS") + " UNDER WAY";
    else
        text = "EDITING " + units + counted(floor.zones.size(), "WALL", "WALLS");
    if (!draft_.problems().empty())
        text += " " + counted(draft_.problems().size(), "PROBLEM", "PROBLEMS");
    return text;
}

Camera2D FloorEditor::camera(const FloorEditorLayout &layout) const {
    const Vec2 floor = draft_.shown().dimension, window = layout.floor.size;
    Camera2D view;
    view.viewport = window;
    const float margin = (layout.wide ? 3 : 10) * layout.unit;
    Rect room = ui::inset(Rect{{}, window}, margin);
    if (layout.wide)
        room.size.y = std::min(room.size.y, room.size.x * floor.y / floor.x);
    const Camera2D whole = fitted(SceneCamera{view}, {{0, -floor.y}, {floor.x, 0}}, 0, room);
    if (!moved_camera_ || moved_camera_->pixels_per_unit <= whole.pixels_per_unit)
        return whole;
    view = *moved_camera_;
    view.viewport = window;
    view.position = {std::clamp(view.position.x, 0.f, floor.x), std::clamp(view.position.y, -floor.y, 0.f)};
    return view;
}

Vec2 FloorEditor::screen_point(const FloorEditorLayout &layout, Vec2 position) const {
    return layout.floor.corner + camera(layout).world_to_screen(flip_y(position));
}

Vec2 FloorEditor::position(Vec2 screen, const FloorEditorLayout &layout) const {
    return flip_y(camera(layout).screen_to_world(screen - layout.floor.corner));
}

void FloorEditor::zoom_to(float pixels_per_unit, Vec2 at, const FloorEditorLayout &layout) {
    const Vec2 inside = at - layout.floor.corner;
    Camera2D view = camera(layout);
    const Vec2 held = view.screen_to_world(inside);
    moved_camera_.reset();
    const float whole = camera(layout).pixels_per_unit;
    const float closest = std::max(whole, largest_cell_pixels / draft_.recorded().cell_size.x);
    view.pixels_per_unit = std::clamp(pixels_per_unit, whole, closest);
    view.position += held - view.screen_to_world(inside);
    if (view.pixels_per_unit > whole)
        moved_camera_ = view;
}

void FloorEditor::pan(Vec2 pixels, const FloorEditorLayout &layout) {
    if (!moved_camera_)
        return;
    Camera2D view = camera(layout);
    view.position += Vec2{-pixels.x, pixels.y} / view.pixels_per_unit;
    moved_camera_ = view;
}

std::vector<EditorControl> FloorEditor::controls(Vec2 viewport, GifButton gif) const {
    return controls(layout(viewport, gif));
}

std::vector<EditorControl> FloorEditor::controls(const FloorEditorLayout &layout) const {
    std::vector<EditorControl> all;
    const auto add = [&all](EditorButton button, Rect rect, std::string_view card, bool enabled = true,
                            std::size_t index = 0) { all.push_back({button, index, rect, card, enabled}); };
    for (std::size_t i = 0; i < floor_tools.size(); ++i)
        add(EditorButton::tool, layout.tools[i], tool_card(floor_tools[i]), true, i);
    if (!layout.wide)
        add(EditorButton::size, layout.size, "i4sim.editor.size");
    if (layout.wide || size_open_) {
        add(EditorButton::narrower, layout.narrower, "i4sim.editor.columns");
        add(EditorButton::wider, layout.wider, "i4sim.editor.columns");
        add(EditorButton::shallower, layout.shallower, "i4sim.editor.rows");
        add(EditorButton::deeper, layout.deeper, "i4sim.editor.rows");
    }
    add(EditorButton::undo, layout.undo, "i4sim.editor.undo", draft_.can_undo());
    add(EditorButton::redo, layout.redo, "i4sim.editor.redo", draft_.can_redo());
    if (layout.from_start) {
        add(EditorButton::go_on, layout.run, "i4sim.editor.continue");
        add(EditorButton::run, *layout.from_start, "i4sim.editor.from_start");
    } else
        add(EditorButton::run, layout.run, "i4sim.editor.run");
    if (const auto card = this->card(layout)) {
        add(EditorButton::turn, card->turn, "i4sim.editor.turn",
            draft_.selected()->kind == PieceKind::station);
        add(EditorButton::copy, card->copy, "i4sim.editor.copy");
        add(EditorButton::remove, card->remove, "i4sim.editor.delete");
        add(EditorButton::close, card->close, "i4sim.editor.close");
    }
    if (const auto list = problems(layout))
        for (const auto &row : list->rows)
            if (draft_.problems()[row.problem].cell)
                add(EditorButton::show, row.rect, "i4sim.editor.show", true, row.problem);
    return all;
}

void FloorEditor::let_go() {
    hold_.reset();
    panned_from_.reset();
    draft_.cancel();
}

EditorEvent FloorEditor::update(const Input &input, Vec2 viewport, GifButton gif, double elapsed,
                                bool blocked) {
    const double passed = std::isfinite(elapsed) && elapsed > 0 ? elapsed : 0;
    shown_age_ += passed;
    if (draft_.message_revision() != seen_message_) {
        seen_message_ = draft_.message_revision();
        message_age_ = 0;
    } else
        message_age_ += passed;
    const auto event = read(input, layout(viewport, gif), blocked);
    follow_movers();
    return event;
}

EditorEvent FloorEditor::read(const Input &input, const FloorEditorLayout &layout, bool blocked) {
    if (input.focus_lost || blocked) {
        let_go();
        return {};
    }
    read_keys(input);
    return input.fingers.empty() ? read_mouse(input, layout) : read_fingers(input, layout);
}

Input FloorEditor::for_settings(Input input) const {
    if (input.hit(Key::z) || input.hit(Key::y))
        input.held.at(std::size_t(Key::shift)) = true;
    return input;
}

void FloorEditor::read_keys(const Input &input) {
    const bool control = input.down(Key::control) || input.hit(Key::control);
    const bool shift = input.down(Key::shift) || input.hit(Key::shift);
    if (control && (input.hit(Key::y) || (shift && input.hit(Key::z)))) {
        let_go();
        draft_.redo();
    } else if (control && input.hit(Key::z)) {
        let_go();
        draft_.undo();
    }
    if (input.hit(Key::del) || input.hit(Key::backspace)) {
        let_go();
        draft_.remove();
    }
    if (input.hit(Key::f))
        moved_camera_.reset();
    if (input.hit(Key::escape)) {
        if (hold_)
            let_go();
        else if (draft_.selected())
            draft_.select(std::nullopt);
        else
            draft_.choose(std::nullopt);
    }
}

EditorEvent FloorEditor::read_mouse(const Input &input, const FloorEditorLayout &layout) {
    const Vec2 at = input.mouse;
    const bool over_floor = layout.floor.contains(at);
    if (input.clicked) {
        let_go();
        for (const auto &control : controls(layout))
            if (control.rect.contains(at))
                return press(control, layout);
        if (over_floor) {
            hold_ = Hold{at};
            draft_.press(position(at, layout));
        }
    }
    if (hold_) {
        hold_->moved = hold_->moved || distance(at, hold_->start) > GestureThresholds{}.click_slop;
        if (hold_->moved)
            draft_.drag(position(at, layout));
        if (!input.mouse_down) {
            hold_.reset();
            draft_.release();
        }
        return {};
    }
    if (over_floor && input.wheel != 0) {
        Camera2D view = camera(layout);
        const ZoomLimits any{view.pixels_per_unit / largest_cell_pixels,
                             view.pixels_per_unit * largest_cell_pixels};
        kinetra::zoom(view, input.wheel, any);
        zoom_to(view.pixels_per_unit, at, layout);
    }
    if (input.right_mouse_down && (panned_from_ || (input.right_clicked && over_floor))) {
        pan(at - panned_from_.value_or(at), layout);
        panned_from_ = at;
    } else
        panned_from_.reset();
    return {};
}

EditorEvent FloorEditor::read_fingers(const Input &input, const FloorEditorLayout &layout) {
    panned_from_.reset();
    std::vector<const Finger *> down;
    for (const auto &finger : input.fingers)
        if (finger.down)
            down.push_back(&finger);
    if (std::ranges::any_of(input.fingers, [](const Finger &finger) { return finger.company > 0; })) {
        let_go();
        if (down.size() == 2 && layout.floor.contains(down[0]->start) &&
            layout.floor.contains(down[1]->start)) {
            const Vec2 before = (down[0]->previous + down[1]->previous) / 2;
            const Vec2 now = (down[0]->position + down[1]->position) / 2;
            const float was = distance(down[0]->previous, down[1]->previous);
            const float is = distance(down[0]->position, down[1]->position);
            if (was > 0 && is > 0)
                zoom_to(camera(layout).pixels_per_unit * is / was, before, layout);
            pan(now - before, layout);
        }
        return {};
    }
    EditorEvent event;
    for (const Finger &finger : input.fingers) {
        const EditorEvent next = read_finger(finger, input.density, layout);
        event = {event.run || next.run, event.go_on || next.go_on, event.clicked || next.clicked};
        if (event.run || event.go_on) {
            let_go();
            break;
        }
    }
    return event;
}

EditorEvent FloorEditor::read_finger(const Finger &finger, float density, const FloorEditorLayout &layout) {
    const float slop = GestureThresholds{}.tap_slop_at(density);
    if (finger.started && layout.floor.contains(finger.start)) {
        hold_ = Hold{finger.start};
        draft_.press(position(finger.start, layout));
    }
    if (hold_) {
        hold_->moved = hold_->moved || finger.farthest > slop;
        if (hold_->moved)
            draft_.drag(position(finger.position, layout));
        if (!finger.down) {
            hold_.reset();
            draft_.release();
        }
        return {};
    }
    if (!finger.ended || finger.farthest > slop)
        return {};
    const auto all = controls(layout);
    std::vector<Rect> rects;
    for (const auto &control : all)
        rects.push_back(control.rect);
    const auto hit = ui::touch_hit(rects, finger.position, ui::touch_minimum(Device::touch, density));
    return hit ? press(all[*hit], layout) : EditorEvent{};
}

EditorEvent FloorEditor::press(const EditorControl &control, const FloorEditorLayout &layout) {
    const auto size = floor_size(draft_.recorded());
    const auto resize = [&](int columns, int rows) {
        draft_.resize({size.columns + columns, size.rows + rows});
    };
    switch (control.button) {
    case EditorButton::tool:
        draft_.choose(floor_tools[control.index]);
        break;
    case EditorButton::narrower:
        resize(-1, 0);
        break;
    case EditorButton::wider:
        resize(1, 0);
        break;
    case EditorButton::shallower:
        resize(0, -1);
        break;
    case EditorButton::deeper:
        resize(0, 1);
        break;
    case EditorButton::size:
        size_open_ = !size_open_;
        break;
    case EditorButton::undo:
        draft_.undo();
        break;
    case EditorButton::redo:
        draft_.redo();
        break;
    case EditorButton::run:
        draft_.say({});
        return {.run = true, .clicked = true};
    case EditorButton::go_on:
        draft_.say({});
        return {.go_on = true, .clicked = true};
    case EditorButton::turn:
        draft_.turn();
        break;
    case EditorButton::copy:
        draft_.copy();
        break;
    case EditorButton::remove:
        draft_.remove();
        break;
    case EditorButton::close:
        draft_.select(std::nullopt);
        break;
    case EditorButton::show:
        show_problem(control.index, layout);
        break;
    }
    return {.clicked = control.enabled};
}

void FloorEditor::show_problem(std::size_t index, const FloorEditorLayout &layout) {
    shown_cell_ = draft_.problems().at(index).cell;
    shown_age_ = 0;
    if (!shown_cell_)
        return;
    const auto &floor = draft_.recorded();
    const Vec2 center = cell_center(floor, *shown_cell_);
    const float close = shown_cell_pixels * layout.unit / floor.cell_size.x;
    if (close > camera(layout).pixels_per_unit)
        zoom_to(close, layout.floor.center(), layout);
    if (moved_camera_)
        moved_camera_->position = flip_y(center);
}
}
