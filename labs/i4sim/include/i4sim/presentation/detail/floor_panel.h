#pragma once
#include "i4sim/blueprint/blueprint.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/ui/frame.h>
#include <kinetra/runtime/ui/widgets.h>
#include <kinetra/view/input.h>
#include <kinetra/view/ui/layout.h>

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace i4sim {
enum class PanelRow {
    run,
    edit,
    copy,
    rename,
    save_file,
    remove,
    confirm_remove,
    keep,
};

struct FloorPanelLayout {
    FloorPanelLayout(kinetra::Vec2 viewport, std::size_t rows);

    void ask();

    float unit{};
    kinetra::ui::Rect panel, title, close, picture, question;
    std::vector<kinetra::ui::Rect> rows;
};

struct PanelEvent {
    std::optional<PanelRow> pressed{};
    std::optional<std::string> name{};
    bool closed{}, clicked{};
};

class FloorPanel {
  public:
    FloorPanel(std::string name, Blueprint floor, std::vector<PanelRow> rows, std::string copy_note,
               kinetra::Vec2 mouse, bool touched);

    std::span<const PanelRow> rows() const;
    FloorPanelLayout layout(kinetra::Vec2 viewport) const;
    bool enabled(PanelRow row) const;
    const std::string &name() const { return name_; }
    bool naming() const { return field_.has_value(); }
    void renamed(std::string name);
    bool asking() const { return asking_; }
    void say(PanelRow row, std::string text, bool warning);
    void changed_elsewhere(std::string name, Blueprint floor, std::string reason);
    void still_there(std::string name, Blueprint floor, std::string reason);

    PanelEvent update(const kinetra::Input &input, kinetra::Vec2 viewport);
    void draw(kinetra::Runtime &runtime) const;
    void explain(kinetra::ui::Frame &frame, kinetra::Vec2 viewport) const;

  private:
    PanelEvent press(PanelRow row);
    void ask(bool asking);
    PanelEvent read_name(const kinetra::Input &input, kinetra::Vec2 viewport);
    std::string note(PanelRow row) const;

    std::string name_;
    Blueprint floor_;
    std::vector<PanelRow> rows_;
    std::string copy_note_;
    std::size_t selected_{};
    std::optional<kinetra::ui::TextFieldState> field_;
    PanelRow said_on_{PanelRow::rename};
    std::string said_;
    bool warning_{};
    bool asking_{};
    bool touched_{};
    kinetra::Vec2 pointer_{-1, -1};
    kinetra::ui::FrameState state_;
};
}
