#pragma once

#include "dotio/presentation/presentation.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/ui/frame.h>
#include <kinetra/view/edge_mark.h>
#include <kinetra/view/scene_camera.h>

#include <array>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace dotio {

inline constexpr kinetra::Color hunter_text_color{1, 0.35f, 0.4f}, hunter_mark_color{1, 1, 1};
inline constexpr std::string_view hunter_text = "A HUNTER IS COMING";
inline constexpr MomentTextStyle hunter_text_style{.scale = 1.35f, .highest_share = 0.222f};
inline constexpr float hunter_mark_size = 13, hunter_mark_inset = 20;

struct WarningLine {
    std::string text;
    kinetra::ui::Rect area{};
    float scale{};
};
struct HunterWarning {
    kinetra::EdgeMark mark;
    float mark_size{};
    std::optional<std::array<WarningLine, 2>> lines;

    std::array<kinetra::Vec2, 3> corners() const;
};

using TextWidth = std::function<float(std::string_view)>;

std::optional<HunterWarning> hunter_warning(Application &application, const kinetra::ui::Theme &theme,
                                            const kinetra::Camera2D &camera, const TextWidth &text_width,
                                            bool inspecting,
                                            const kinetra::ui::TouchControls<Action> *controls,
                                            const HudPlaces &places, kinetra::SceneView view,
                                            const Feedback *feedback);
void draw_hunter_warning(kinetra::Runtime &runtime, const HunterWarning &warning);
void explain_hunter_warning(kinetra::ui::Frame &frame, const HunterWarning &warning);

}
