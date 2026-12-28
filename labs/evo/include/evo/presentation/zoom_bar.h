#pragma once

#include "evo/application.h"
#include "evo/hand_menu.h"
#include "evo/presentation/hand_controls.h"
#include "evo/zoom_levels.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/ui/frame.h>
#include <kinetra/view/scene_camera.h>
#include <kinetra/view/ui/layout.h>
#include <kinetra/view/ui/theme.h>

#include <array>
#include <optional>

namespace evo {

struct ZoomBar {
    kinetra::ui::Rect bounds;
    std::array<kinetra::ui::Rect, zoom_levels.size()> cells{};
};
std::optional<ZoomBar> zoom_bar(const Application &application, const kinetra::SceneCamera &eye,
                                const HandControls *controls, const kinetra::ui::Theme &theme,
                                const HandMenu *hand = nullptr);

struct ZoomPress {
    bool taken{};
    std::optional<ZoomLevel> level{};
};
ZoomPress press_zoom_bar(const Application &application, kinetra::Vec2 at, float minimum,
                         const kinetra::SceneCamera &eye, const HandControls *controls,
                         const kinetra::ui::Theme &theme, const HandMenu *hand);
void draw_zoom_bar(kinetra::Runtime &runtime, const Application &application, const kinetra::SceneCamera &eye,
                   const HandControls *controls, const HandMenu *hand);
void explain_zoom_bar(kinetra::ui::Frame &frame, const Application &application,
                      const kinetra::SceneCamera &eye, const HandControls *controls, const HandMenu *hand);

}
