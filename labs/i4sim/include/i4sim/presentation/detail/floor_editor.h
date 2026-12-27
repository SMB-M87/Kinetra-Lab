#pragma once
#include "i4sim/control/floor_draft.h"
#include "i4sim/control/piece_note.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/runtime/ui/frame.h>
#include <kinetra/view/camera.h>
#include <kinetra/view/input.h>
#include <kinetra/view/ui/layout.h>
#include <kinetra/view/ui/theme.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace i4sim {
enum class FloorKept {
    untouched,
    saved,
    lost,
};
struct FloorLabel {
    std::string name{}, note{};
    FloorKept kept{FloorKept::untouched};
};

enum class EditorButton {
    tool,
    narrower,
    wider,
    shallower,
    deeper,
    size,
    undo,
    redo,
    run,
    go_on,
    turn,
    copy,
    remove,
    close,
    show,
};
struct EditorControl {
    EditorButton button{};
    std::size_t index{};
    kinetra::ui::Rect rect;
    std::string_view card;
    bool enabled{true};
};

struct FloorEditorLayout {
    FloorEditorLayout(kinetra::Vec2 viewport, kinetra::GifButton gif);
    void make_room_for_run_line(float label_width);
    void make_room_for_continue();

    bool wide{};
    float unit{};
    kinetra::ui::Rect edit, name, floor, side, status;
    kinetra::ui::Rect pieces, size, size_text;
    std::array<kinetra::ui::Rect, floor_tools.size()> tools;
    kinetra::ui::Rect narrower, columns, wider, times, shallower, rows, deeper;
    kinetra::ui::Rect undo, redo, run;
    std::optional<kinetra::ui::Rect> run_line, from_start;

  private:
    void place_wide(kinetra::Vec2 viewport);
    void place_narrow(kinetra::Vec2 viewport);
};

struct ProblemRow {
    kinetra::ui::Rect rect;
    std::size_t problem{};
    std::vector<std::string> title, detail;
    bool stops{};
};
struct NoteBox {
    kinetra::ui::Rect rect;
    std::vector<std::string> title, detail;
    bool warns{};
};
struct PieceCard {
    kinetra::ui::Rect panel, close, turn, copy, remove;
    std::optional<NoteBox> note{};
};
struct ProblemList {
    kinetra::ui::Rect panel;
    std::vector<ProblemRow> rows;
    std::size_t hidden{};
};
std::optional<PieceCard> piece_card(const FloorEditorLayout &layout, const FloorDraft &draft,
                                    const std::optional<PieceNote> &note);
std::optional<ProblemList> problem_list(const FloorEditorLayout &layout, const FloorDraft &draft,
                                        const std::optional<PieceCard> &card);

std::string_view tool_card(FloorTool tool);
std::vector<std::string> editor_help();

enum class PlanLook {
    editor,
    picture,
};
void draw_plan(kinetra::Runtime &runtime, const Blueprint &floor, PlanLook look, float unit);

struct EditorEvent {
    bool run{}, go_on{}, clicked{};
};

class FloorEditor {
  public:
    explicit FloorEditor(Blueprint floor);

    const FloorDraft &draft() const { return draft_; }
    const FloorLabel &label() const { return label_; }
    void label(FloorLabel label) { label_ = std::move(label); }
    void say(std::string message) { draft_.say(std::move(message)); }
    void run_stopped(std::optional<double> seconds);
    void hold_run(std::shared_ptr<const Simulation> run);
    void let_run_go();
    bool holds_run() const { return draft_.run() != nullptr; }
    std::string stopped_text() const;
    std::string paused_text() const;
    std::string_view run_label() const;
    FloorEditorLayout layout(kinetra::Vec2 viewport, kinetra::GifButton gif) const;

    EditorEvent update(const kinetra::Input &input, kinetra::Vec2 viewport, kinetra::GifButton gif,
                       double elapsed, bool blocked = false);
    kinetra::Input for_settings(kinetra::Input input) const;

    std::vector<EditorControl> controls(kinetra::Vec2 viewport, kinetra::GifButton gif) const;
    std::optional<PieceCard> card(const FloorEditorLayout &layout) const;
    std::optional<ProblemList> problems(const FloorEditorLayout &layout) const;
    const std::optional<PieceNote> &note() const { return note_; }
    std::uint64_t notes_asked() const { return notes_asked_; }
    kinetra::Camera2D camera(const FloorEditorLayout &layout) const;
    kinetra::Vec2 screen_point(const FloorEditorLayout &layout, kinetra::Vec2 position) const;
    void draw(kinetra::Runtime &runtime, kinetra::GifButton gif, std::optional<kinetra::Vec2> pointer) const;
    void explain(kinetra::ui::Frame &frame, kinetra::Vec2 viewport, kinetra::GifButton gif) const;
    std::string counts() const;
    std::string status() const;

  private:
    struct Hold {
        kinetra::Vec2 start;
        bool moved{};
    };

    const Blueprint &floor_now() const { return standing_ ? *standing_ : draft_.shown(); }
    void follow_movers();
    void follow_selection();
    EditorEvent read(const kinetra::Input &input, const FloorEditorLayout &layout, bool blocked);
    void let_go();
    void read_keys(const kinetra::Input &input);
    EditorEvent read_mouse(const kinetra::Input &input, const FloorEditorLayout &layout);
    EditorEvent read_fingers(const kinetra::Input &input, const FloorEditorLayout &layout);
    EditorEvent read_finger(const kinetra::Finger &finger, float density, const FloorEditorLayout &layout);
    EditorEvent press(const EditorControl &control, const FloorEditorLayout &layout);
    void show_problem(std::size_t index, const FloorEditorLayout &layout);
    void zoom_to(float pixels_per_unit, kinetra::Vec2 at, const FloorEditorLayout &layout);
    void pan(kinetra::Vec2 pixels, const FloorEditorLayout &layout);
    kinetra::Vec2 position(kinetra::Vec2 screen, const FloorEditorLayout &layout) const;
    std::vector<EditorControl> controls(const FloorEditorLayout &layout) const;

    FloorDraft draft_;
    std::optional<Blueprint> standing_;
    struct NoteAbout {
        std::optional<Piece> piece;
        std::uint64_t changes{};
        const Simulation *run{};
        bool operator==(const NoteAbout &) const = default;
    };
    NoteAbout note_about_;
    std::optional<PieceNote> note_;
    std::uint64_t notes_asked_{};
    FloorLabel label_;
    std::optional<double> stopped_at_;
    std::optional<kinetra::Camera2D> moved_camera_;
    std::optional<Hold> hold_;
    std::optional<kinetra::Vec2> panned_from_;
    bool size_open_{};
    std::uint64_t seen_message_{};
    double message_age_{};
    std::optional<int> shown_cell_;
    double shown_age_{};
};
}
