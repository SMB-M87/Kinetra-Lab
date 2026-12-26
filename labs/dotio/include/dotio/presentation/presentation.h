#pragma once
#include "dotio/application.h"
#include "dotio/picking.h"
#include "dotio/presentation/hud_file.h"
#include <kinetra/runtime/bitmap_text.h>
#include <kinetra/runtime/debug_menu.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/runtime/ui/frame.h>
#include <kinetra/runtime/ui/minimap.h>
#include <kinetra/runtime/ui/status_strip.h>
#include <kinetra/runtime/ui/touch_controls.h>
#include <kinetra/view/scene_camera.h>
#include <kinetra/view/ui/layout.h>

#include <array>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace kinetra {
class InspectorView;
}

namespace dotio {
class Feedback;
class Ghost;
inline constexpr kinetra::Color player_color{0.4f, 0, 1};
inline constexpr std::array hud_bar_colors{kinetra::Color{0.8f, 0, 0}, kinetra::Color{0, 0.3f, 1},
                                           kinetra::Color{0.3f, 0.9f, 0}};

inline constexpr float arrow_reference = 2.4f;

kinetra::Color wall_color(int absolute_row, int absolute_column);

enum class Action { fire, map, count };
using Actions = kinetra::Actions<Action>;
const kinetra::Bindings<Action> &bindings();
kinetra::ui::TouchControls<Action> touch_controls();
Commands read_commands(const Actions &actions, const kinetra::Input &input, const Pointed &pointed,
                       kinetra::Vec2 player);
Commands read_commands(const kinetra::Input &input, const kinetra::Camera2D &camera);
class PresentedPositions {
  public:
    explicit PresentedPositions(Application &application);
    ~PresentedPositions();
    PresentedPositions(const PresentedPositions &) = delete;
    PresentedPositions &operator=(const PresentedPositions &) = delete;

  private:
    std::vector<std::pair<dotio::StaticObject *, kinetra::Vec2>> simulated_;
};
kinetra::Vec2 drawn_camera_shift(Application &application);
Pointed pointed_at(Application &application, const kinetra::Camera2D &camera, kinetra::SceneView view,
                   kinetra::Vec2 pixel);
void render_world(kinetra::Runtime &runtime, Application &application, kinetra::SceneView view);
void render(kinetra::Runtime &runtime, Application &application, const kinetra::SettingsOverlay &settings,
            const kinetra::DebugMenu &menu, const kinetra::InspectorView *inspector = nullptr,
            const std::function<void(const kinetra::Camera2D &)> &on_top = {},
            const kinetra::ui::TouchControls<Action> *controls = nullptr, const HudPlaces &places = {},
            const Feedback *feedback = nullptr, kinetra::SceneView view = {}, const Ghost *ghost = nullptr);

enum class MapPlacement { corner, large, corner_and_large };
enum class MapEnemies { none, on_screen, simulated };
enum class MapFog { dark, fading, maze_colors };
struct MapStyle {
    MapPlacement placement{};
    MapEnemies enemies{};
    MapFog fog{};
};
inline constexpr MapStyle map_style{
    .placement = MapPlacement::corner_and_large,
    .enemies = MapEnemies::on_screen,
    .fog = MapFog::dark,
};
struct MapLayout {
    std::optional<kinetra::ui::Rect> corner{};
    kinetra::ui::Rect corner_map{};
    bool minimized{};
    bool name_right{};
    kinetra::ui::Rect minimize{};
    kinetra::ui::Rect opacity{};
    std::optional<kinetra::ui::Rect> large{};
    kinetra::ui::Rect large_map{};
};
MapLayout map_layout(const Application &application, const kinetra::ui::Theme &theme, kinetra::Vec2 viewport,
                     bool inspecting, const HudPlaces &places = {}, const MapStyle &style = map_style);
struct MapContent {
    kinetra::Aabb world{};
    std::vector<kinetra::ui::MinimapArea> areas;
    std::vector<kinetra::ui::MinimapMark> marks;
    std::optional<kinetra::Aabb> camera;
    kinetra::ui::MinimapView view() const { return {world, areas, marks, camera}; }
};
MapContent map_content(Application &application, const kinetra::ui::Theme &theme,
                       const kinetra::Camera2D &camera, bool large, const MapStyle &style = map_style,
                       kinetra::SceneView view = {});
inline constexpr int corner_columns = 40, corner_rows = 28;
struct MapPress {
    bool toggle{};
    bool taken{};
    bool minimize{};
    bool fade{};
};
MapPress press_map(Application &application, const kinetra::ui::Theme &theme, const kinetra::Input &input,
                   const kinetra::Camera2D &camera, bool inspecting, kinetra::ui::FrameState &state,
                   const HudPlaces &places = {}, const MapStyle &style = map_style);
void draw_map(kinetra::Runtime &runtime, Application &application, bool inspecting, const HudPlaces &places,
              const MapStyle &style, kinetra::SceneView view);
struct HudLayout {
    float scale{};
    std::array<kinetra::ui::Rect, 3> bars{};
    kinetra::ui::Rect bars_group{};
    std::vector<kinetra::ui::StatusRow> statistics{};
    kinetra::ui::StatusStripLayout strip{};
    float statistics_scale{};
};
kinetra::ui::Rect hud_area(kinetra::Vec2 viewport);
kinetra::ui::Rect hud_bounds(kinetra::Vec2 viewport);
float hud_grip_size(kinetra::Vec2 viewport);
HudLayout hud_layout(Application &application, kinetra::Vec2 viewport,
                     const kinetra::ui::TouchControls<Action> *controls = nullptr,
                     const HudPlaces &places = {});

struct MomentTextStyle {
    float scale{2};
    float highest_share{};
};
struct MomentTextLayout {
    kinetra::Vec2 center{};
    float scale{};
};
MomentTextLayout moment_text_layout(Application &application, const kinetra::ui::Theme &theme,
                                    const kinetra::Camera2D &camera, float text_width, bool inspecting,
                                    const kinetra::ui::TouchControls<Action> *controls = nullptr,
                                    const HudPlaces &places = {}, kinetra::SceneView view = {},
                                    MomentTextStyle style = {});

std::string_view state_card(const Enemy &enemy);
void explain_screen(kinetra::ui::Frame &frame, Application &application,
                    const kinetra::SettingsOverlay &settings, const kinetra::DebugMenu &menu,
                    const kinetra::InspectorView *inspector, const kinetra::Camera2D &camera,
                    const kinetra::ui::TouchControls<Action> *controls, const HudPlaces &places,
                    kinetra::SceneView view, const Ghost *ghost = nullptr,
                    const Feedback *feedback = nullptr);
std::string status_text(Application &application);
}
