#pragma once

#include "demo/application.h"
#include "demo/debug/layers.h"
#include "demo/input/mapping.h"
#include "demo/presentation/effects.h"
#include <array>
#include <functional>
#include <kinetra/runtime/debug_menu.h>
#include <kinetra/runtime/inspector_view.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/runtime/ui/frame.h>
#include <kinetra/runtime/ui/status_strip.h>
#include <kinetra/runtime/ui/touch_controls.h>
#include <kinetra/view/motion.h>
#include <kinetra/view/particles.h>
#include <kinetra/view/scene_camera.h>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace demo {
namespace motion_color {
inline constexpr kinetra::Color fixed{0.3f, 0.36f, 0.45f}, controlled{0.18f, 0.75f, 0.82f},
    dynamic{0.95f, 0.53f, 0.2f}, player{0.55f, 1, 0.35f}, refused{1, 0.38f, 0.33f};
inline constexpr std::array all{fixed, controlled, dynamic, player};
inline constexpr std::array rings{controlled, player, refused};
}

namespace rule_color {
inline constexpr kinetra::Color open{0.5f, 1, 0.45f}, shut{1, 0.4f, 0.35f}, track{1, 1, 1, 0.25f},
    outline{0.02f, 0.03f, 0.05f};
}

inline constexpr float arrow_reference = 1.5f;
inline constexpr float action_ring_radius = 0.5f;

struct EntranceRing {
    static constexpr float radius = 1.5f, width = 0.24f, number_height = 1.2f;
    static constexpr double seconds = 5;

    kinetra::Vec2 at{};
    float left{};
    std::size_t agents{};
    kinetra::Color color{};
};

kinetra::Color group_color(const RuleRunner &rules, std::size_t rule);
std::vector<EntranceRing> entrance_rings(const Simulation &simulation);

struct FrameOverlays {
    const kinetra::DebugMenu *menu{};
    std::span<const kinetra::DebugEntry> entries{};
    bool statistics{};
    double fps{}, ups{};
    std::uint64_t target_ups{real_time_ups};
    const kinetra::SettingsOverlay *settings{};
    const kinetra::FrameTimes *frame_times{};
    const kinetra::InspectorView *inspector{};
    const kinetra::InspectorSnapshot *inspection{};
    const kinetra::ui::TouchControls<Action> *controls{};
    const kinetra::ParticleField *particles{};
    const kinetra::Shake *shake{};
    std::span<const ActionRing> rings{};
    std::function<void(const kinetra::Camera2D &)> on_top{};
};

kinetra::ui::TouchControls<Action> touch_controls();
struct StatisticsPlace {
    kinetra::ui::StatusStripLayout strip;
    float scale{};
};
std::vector<kinetra::ui::StatusRow> statistics_rows(const Application &application,
                                                    const FrameOverlays &overlays,
                                                    const kinetra::ui::Theme &theme);
StatisticsPlace statistics_place(const kinetra::ui::Theme &theme, kinetra::Vec2 viewport,
                                 const std::vector<kinetra::ui::StatusRow> &rows,
                                 const kinetra::ui::TouchControls<Action> *controls = nullptr);

void render(kinetra::Runtime &runtime, const Application &application, const Layers &layers = {},
            const FrameOverlays &overlays = {}, kinetra::SceneView view = {});
kinetra::Vec2 drawn_camera_shift(const Application &application);
void explain_screen(kinetra::ui::Frame &frame, const Application &application, const FrameOverlays &overlays,
                    const kinetra::Camera2D &camera);
std::string status_text(const Application &application, const Layers &layers);

}
