#pragma once

#include "skatepark/build_controls.h"
#include "skatepark/presentation/screen_words.h"

#include <kinetra/runtime/ui/frame.h>
#include <kinetra/runtime/ui/status_strip.h>
#include <kinetra/view/ui/layout.h>
#include <kinetra/view/ui/theme.h>

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace skatepark {

inline constexpr std::array bar_actions{BuildAction::place, BuildAction::turn, BuildAction::remove,
                                        BuildAction::undo,  BuildAction::view, BuildAction::zoom,
                                        BuildAction::parks, BuildAction::ride};

struct Tool {
    std::string label;
    std::string card;
};

std::vector<Tool> build_tools();
std::string_view label(BuildAction action);

struct BarPlace {
    bool on_actions{};
    std::size_t index{};
    friend bool operator==(const BarPlace &, const BarPlace &) = default;
};

struct BarLayout {
    std::size_t first{}, shown{};
    std::vector<kinetra::ui::Rect> tools;
    std::array<kinetra::ui::Rect, bar_actions.size()> actions{};
    std::optional<kinetra::ui::Rect> before, after;
    kinetra::ui::Rect area{};
};

BarLayout bar_layout(const kinetra::ui::Theme &theme, const std::vector<Tool> &tools, kinetra::Vec2 viewport,
                     bool touch, std::size_t first);
std::size_t first_with(const BarLayout &layout, std::size_t tool);

struct BarLook {
    std::size_t chosen{};
    std::optional<BarPlace> focus{};
    bool can_undo{}, can_remove{};
};

struct BarPress {
    std::optional<BarPlace> on{};
    std::optional<std::size_t> scrolled{};
    explicit operator bool() const { return on || scrolled; }
};

BarPress bar_frame(kinetra::ui::Frame &frame, const std::vector<Tool> &tools, const BarLayout &layout,
                   const BarLook &look, ScreenWords &words);

struct BuildTold {
    std::string holding{};
    std::size_t parts{};
    float full{};
    std::string message{};
    bool refused{};
};

std::vector<kinetra::ui::StatusRow> build_rows(const kinetra::ui::Theme &theme, const BuildTold &told,
                                               float width);
kinetra::ui::Rect build_strip_frame(kinetra::ui::Frame &frame, kinetra::Vec2 viewport,
                                    const BarLayout &layout, const BuildTold &told, ScreenWords &words);

}
