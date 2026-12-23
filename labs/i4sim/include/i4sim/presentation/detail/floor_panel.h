#pragma once
#include "i4sim/blueprint/blueprint.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/ui/frame.h>
#include <kinetra/runtime/ui/widgets.h>
#include <kinetra/view/input.h>
#include <kinetra/view/ui/layout.h>

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace i4sim {
enum class PanelRow {
    run,
    edit,
    copy,
    rename,
};

struct FloorPanelLayout {
    FloorPanelLayout(kinetra::Vec2 viewport, std::size_t rows);

    float unit{};
    kinetra::ui::Rect panel, title, close, picture;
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

    const std::vector<PanelRow> &rows() const { return rows_; }
    bool enabled(PanelRow row) const;
    const std::string &name() const { return name_; }
    bool naming() const { return field_.has_value(); }
    void renamed(std::string name);
    void refuse(std::string reason) { refusal_ = std::move(reason); }

    PanelEvent update(const kinetra::Input &input, kinetra::Vec2 viewport);
    void draw(kinetra::Runtime &runtime) const;
    void explain(kinetra::ui::Frame &frame, kinetra::Vec2 viewport) const;

  private:
    PanelEvent press(PanelRow row);
    PanelEvent read_name(const kinetra::Input &input, kinetra::Vec2 viewport);
    std::string note(PanelRow row) const;

    std::string name_;
    Blueprint floor_;
    std::vector<PanelRow> rows_;
    std::string copy_note_;
    std::size_t selected_{};
    std::optional<kinetra::ui::TextFieldState> field_;
    std::string refusal_;
    bool touched_{};
    kinetra::Vec2 pointer_{-1, -1};
    kinetra::ui::FrameState state_;
};
}
