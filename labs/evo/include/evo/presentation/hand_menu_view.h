#pragma once

#include "evo/application.h"
#include "evo/hand_menu.h"
#include "evo/presentation/hand_controls.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/ui/frame.h>
#include <kinetra/view/scene_camera.h>
#include <kinetra/view/ui/theme.h>

#include <optional>
#include <string>
#include <string_view>

namespace evo {

inline constexpr kinetra::Color drought_color{0.86f, 0.74f, 0.42f}, flood_color{0.45f, 0.72f, 0.90f};
kinetra::Color hand_tool_color(const kinetra::ui::Theme &theme, HandTool tool);
std::string_view hand_tool_card(HandTool tool, bool offered);

float hand_menu_room(kinetra::Vec2 viewport);
std::string hand_menu_title(const Application &application, const HandThing &thing);
std::optional<kinetra::Vec2> hand_menu_anchor(const Application &application, const kinetra::SceneCamera &eye,
                                              const HandMenu &menu);
bool place_hand_menu(const Application &application, const kinetra::SceneCamera &eye,
                     const HandControls &controls, const kinetra::ui::Theme &theme, float density,
                     const std::optional<kinetra::ui::Rect> &above, HandMenu &menu);
std::optional<HandTool> hand_menu_line(const HandMenu &menu, kinetra::Vec2 at);
bool on_hand_menu(const HandMenu &menu, kinetra::Vec2 at);

void draw_hand_reach(kinetra::Runtime &runtime, const Application &application,
                     const kinetra::SceneCamera &eye, const HandMenu &menu);
void draw_hand_menu(kinetra::Runtime &runtime, const Application &application, const HandMenu &menu);
void explain_hand_menu(kinetra::ui::Frame &frame, const Application &application, const HandMenu &menu);

}
