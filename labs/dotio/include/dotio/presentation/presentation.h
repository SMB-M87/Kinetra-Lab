#pragma once
#include "dotio/application.h"
#include "dotio/presentation/hud_file.h"
#include <kinetra/runtime/bitmap_text.h>
#include <kinetra/runtime/debug_menu.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/runtime/ui/frame.h>
#include <kinetra/runtime/ui/minimap.h>
#include <kinetra/runtime/ui/touch_controls.h>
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
/// The player's color: it moves among the enemies, so it stays kinetra::distinct_distance
/// from every state color (state_color) under every color vision (palette_tests).
inline constexpr kinetra::Color player_color{0.4f, 0, 1};
/// The HUD's bar colors, in the order of HudLayout::bars: health, mana, bullet speed. Each bar
/// carries its label, so the colors only have to stay apart (palette_tests).
inline constexpr std::array hud_bar_colors{kinetra::Color{0.8f, 0, 0}, kinetra::Color{0, 0.3f, 1},
                                           kinetra::Color{0.3f, 0.9f, 0}};

/// Simulation length of a debug arrow at its limit, three times the radius of an enemy or the
/// player (20 legacy pixels, 0.8 world units): a velocity at the body's top speed and a
/// force at the enemy's steering limit are this long, and half of either is half as long
/// (kinetra::arrow_vector).
inline constexpr float arrow_reference = 2.4f;

/// Smooth, bounded wall gradient in absolute cell coordinates; stable across rebasing.
kinetra::Color wall_color(int absolute_row, int absolute_column);

/// Dotio's own actions, beyond the Lab's move.
enum class Action {
    /// Shoot a bolt where the player aims: the left mouse button, or the FIRE stick while it
    /// points.
    fire,
    /// Open or close the large map (#489): M.
    map,
    count
};
using Actions = kinetra::Actions<Action>;
/// Dotio's bindings: the Lab's move (WASD or the arrow keys, kinetra_lab::bindings()) and fire
/// on the left mouse button, written out so they do not follow Kinetra's defaults.
const kinetra::Bindings<Action> &bindings();
/// Dotio's on-screen controls for touch: the move stick bottom left, the FIRE stick bottom
/// right, which fires along its direction while it points.
kinetra::ui::TouchControls<Action> touch_controls();
/// The commands of a frame whose actions are `actions` (read through bindings(), with the
/// touch controls or without), over `input` for the mouse and the wheel and `camera` for the
/// mouse's world point. The player aims at the mouse, or along the FIRE stick from `player`,
/// the player's world position, while the stick points: at a point far along it, so the
/// player's own movement in the frame's ticks does not turn the shot. Teleport and the
/// wheel's zoom stay the mouse's: Debug Mode is mouse and keyboard.
Commands read_commands(const Actions &actions, const kinetra::Input &input, const kinetra::Camera2D &camera,
                       kinetra::Vec2 player);
/// The commands of `input` alone: read_commands() over its actions through bindings().
Commands read_commands(const kinetra::Input &input, const kinetra::Camera2D &camera);
/// Moves the player, enemies, arrows and bolts to their interpolated positions for one
/// frame's drawing, and puts the simulated positions back when destroyed. The ported logic
/// draws itself from `Position`, so the positions are swapped in rather than passed down.
/// An object whose current position differs from its snapshot after the last tick (a
/// teleport, a respawn into the slot) keeps its exact position. `application` is borrowed
/// and must outlive the object.
class PresentedPositions {
  public:
    explicit PresentedPositions(Application &application);
    ~PresentedPositions();
    PresentedPositions(const PresentedPositions &) = delete;
    PresentedPositions &operator=(const PresentedPositions &) = delete;

  private:
    std::vector<std::pair<dotio::StaticObject *, kinetra::Vec2>> simulated_;
};
/// How far the camera is moved for drawing, in world units: by how far the body it follows,
/// the player or the enemy it is locked on, is drawn from where it is simulated, so that body
/// does not jitter on screen; zero for the ghost camera, which moves per frame.
kinetra::Vec2 drawn_camera_shift(Application &application);
/// Draws the world, the HUD, `menu` with the application's debug rows while it is visible,
/// the settings overlay and, last, `on_top` with the camera the world was drawn with, when
/// given. `controls`, when given, are drawn over the world and the HUD, under the menu and
/// the overlays, while touch shows them. Moving objects are drawn between their last two ticks
/// (PresentedPositions).
void render(kinetra::Runtime &runtime, Application &application, const kinetra::SettingsOverlay &settings,
            const kinetra::DebugMenu &menu, const kinetra::InspectorView *inspector = nullptr,
            const std::function<void(const kinetra::Camera2D &)> &on_top = {},
            const kinetra::ui::TouchControls<Action> *controls = nullptr, const HudPlaces &places = {});

/// Where the minimap shows (#489): a small map of the cells around the camera in the top right
/// corner, always; a large map of everything explored in this life, opened with M or a press on
/// the small map; or both.
enum class MapPlacement { corner, large, corner_and_large };
/// Which enemies the minimap shows: none, those the camera shows, or every simulated one.
enum class MapEnemies { none, on_screen, simulated };
/// How the minimap shows what was seen: walls and floor in two shades over the dark unseen
/// cells; the same, with the cells out of the player's view dimmed; or the walls in the maze's own
/// colors (wall_color) over black floor.
enum class MapFog { dark, fading, maze_colors };
/// What the minimap shows and where: the user's picks from the mockups of #489.
struct MapStyle {
    MapPlacement placement{};
    MapEnemies enemies{};
    MapFog fog{};
};
/// The minimap Dotio plays with. One line per pick, each the switch for it; the values are the
/// advised ones from the mockups, kept until the user picks (#489).
inline constexpr MapStyle map_style{
    .placement = MapPlacement::corner_and_large,
    .enemies = MapEnemies::on_screen,
    .fog = MapFog::dark,
};
/// Where the minimap's panels go in a window of `viewport` logical pixels.
struct MapLayout {
    /// The small map's panel and the map in it; none where the style has no small map, while the
    /// large map is open, and while the inspector shows, which takes a corner of its own. At its
    /// HudPlaces::map placement, else top right, below the frame-time graph while FRAME TIMES
    /// shows it. Minimized, the panel is its title row and the map has no size.
    std::optional<kinetra::ui::Rect> corner{};
    kinetra::ui::Rect corner_map{};
    /// Whether the small map is minimized (HudPlaces::map_minimized), and its button at the
    /// right of its title row (title-row slot 0): - minimizes, + restores. Minimized, the title
    /// row slides against the window's side edge nearest the map's center, and its name stands
    /// on that side (`name_right`), so the bar stays in the corner the map was in.
    bool minimized{};
    bool name_right{};
    kinetra::ui::Rect minimize{};
    /// The opacity button beside the minimize button (title-row slot 1): 100, 70, 40 percent
    /// (next_hud_opacity()).
    kinetra::ui::Rect opacity{};
    /// The large map's panel and the map in it, in the middle of the window, while it is open.
    std::optional<kinetra::ui::Rect> large{};
    kinetra::ui::Rect large_map{};
};
/// The layout of the minimap for `application` in `viewport`, with its large map open or not
/// (Application::large_map) and the inspector showing or not, at `theme`'s sizes and
/// DebugMenu::scale(). A small map at a placement (`places`) is tied to the window
/// (kinetra::ui::placed()) and kept inside it below the settings toolbar.
MapLayout map_layout(const Application &application, const kinetra::ui::Theme &theme, kinetra::Vec2 viewport,
                     bool inspecting, const HudPlaces &places = {}, const MapStyle &style = map_style);
/// What a map shows, in world units, as the UI kit's minimap takes it: the explored cells of
/// this life (Application::explored()) as runs of wall and floor, the enemies the style shows in
/// the color of their state, the player last, and the camera's view.
struct MapContent {
    kinetra::Aabb world{};
    std::vector<kinetra::ui::MinimapArea> areas;
    std::vector<kinetra::ui::MinimapMark> marks;
    std::optional<kinetra::Aabb> camera;
    /// The kit's view over these vectors; valid while this content lives and is not changed.
    kinetra::ui::MinimapView view() const { return {world, areas, marks, camera}; }
};
/// The content of the small map (`large` false): corner_columns x corner_rows cells around
/// `camera`'s center; or of the large map: every explored cell and the camera's view. `camera`
/// is the one render() draws with.
MapContent map_content(Application &application, const kinetra::ui::Theme &theme,
                       const kinetra::Camera2D &camera, bool large, const MapStyle &style = map_style);
/// Cells the small map shows across and down: about two windows of 1920 x 1080.
inline constexpr int corner_columns = 40, corner_rows = 28;
/// What the pointer did to the minimap this frame.
struct MapPress {
    /// A press on the small map, or anywhere while the large map is open: open or close it.
    bool toggle{};
    /// Whether the press lay on a map's panel or the large map was open, so the world does not
    /// take it as a shot.
    bool taken{};
    /// A press on the small map's - or + button, or on a minimized map's title: minimize or
    /// restore it (HudPlaces::map_minimized). Never with `toggle`.
    bool minimize{};
    /// A press on the small map's opacity button: step HudPlaces::map's opacity
    /// (next_hud_opacity()). Never with `toggle`.
    bool fade{};
};
/// The minimap's answer to `input` (the session's, before the world's) with `camera` as render()
/// draws and `theme` as the runtime has it; `state` is the session's, so a press held across
/// frames stays one press.
MapPress press_map(Application &application, const kinetra::ui::Theme &theme, const kinetra::Input &input,
                   const kinetra::Camera2D &camera, bool inspecting, kinetra::ui::FrameState &state,
                   const HudPlaces &places = {}, const MapStyle &style = map_style);
/// Draws the minimap where map_layout() puts it, the large one over a dimmed world; the small
/// one at its HudPlaces::map opacity (kinetra::ScopedOpacity), its title-row buttons at full
/// opacity so a faded map can always be brought back.
void draw_map(kinetra::Runtime &runtime, Application &application, bool inspecting,
              const HudPlaces &places = {}, const MapStyle &style = map_style);
/// Where render() draws the HUD in a window of `viewport` logical pixels, with text as wide as
/// `width` measures it at scale 1: the HEALTH, MANA and BULLET SPEED bars, and the statistics'
/// rows while STATISTICS is on (the population row in Debug Mode only).
struct HudLayout {
    /// The bars' scale; the statistics have their own (statistics_scale).
    float scale{};
    std::array<kinetra::ui::Rect, 3> bars{};
    /// The rectangle around the three bars, which HudPlaces::bars places.
    kinetra::ui::Rect bars_group{};
    /// The rows' text, empty for a row not shown, and where each is drawn.
    std::string rates{}, population{};
    float statistics_scale{};
    kinetra::Vec2 rates_origin{}, population_origin{};
    /// The rectangles around the rows' text, for explain mode.
    kinetra::ui::Rect rates_rect{}, population_rect{};
};
/// The window of `viewport` logical pixels, which a moved HUD element is tied to, and the part
/// of it the element is kept inside: all of it below the settings toolbar.
kinetra::ui::Rect hud_area(kinetra::Vec2 viewport);
kinetra::ui::Rect hud_bounds(kinetra::Vec2 viewport);
/// The side of a HUD grip in a window of `viewport` (kinetra::ui::grip_rect()): Dotio's row
/// height at DebugMenu::scale().
float hud_grip_size(kinetra::Vec2 viewport);
/// Width of `text` in the HUD's font at scale 1, in screen pixels, without a window: Dotio's
/// theme (dotio::theme(), the pixel font). The `width` hud_layout() measures with where no
/// Runtime is at hand; render() measures as it draws.
float hud_text_width(std::string_view text);
/// While `controls` show (kinetra::ui::TouchControls::shown()), the bars sit in the bottom
/// middle between the sticks, scaled down where the window leaves too little room, the
/// statistics stand above the FIRE stick at the window's scale; centered together with their grip
/// (hud_grip_size()), which stands left of them and never reaches a stick. Keyboard and mouse players see the
/// bars bottom left, one grip right of the margin, so the grip stands beside them. Bars at a placement
/// (HudPlaces::bars) sit there in both input modes, tied to the window with offsets in DebugMenu::scale()'s
/// panel pixels and kept inside it below the settings toolbar.
HudLayout hud_layout(Application &application, kinetra::Vec2 viewport,
                     const std::function<float(std::string_view)> &width,
                     const kinetra::ui::TouchControls<Action> *controls = nullptr,
                     const HudPlaces &places = {});

/// The card of `enemy`'s AI state (labs/dotio/docs/cards.md, "AI states").
std::string_view state_card(const Enemy &enemy);
/// Registers with `frame`, for explain mode, what render() draws for the same arguments with
/// `camera` (the camera moved by drawn_camera_shift()), in its drawing order: the walls in
/// view, the crates, the enemies by their state, the arrows, the bolts and the player, the
/// HUD, the debug menu, the inspector, the frame-time graph and the settings panel or its
/// toolbar, each with its card from labs/dotio/docs/cards.md. Draws nothing. The HUD
/// is where render() draws it beside `controls`.
void explain_screen(kinetra::ui::Frame &frame, Application &application,
                    const kinetra::SettingsOverlay &settings, const kinetra::DebugMenu &menu,
                    const kinetra::InspectorView *inspector, const kinetra::Camera2D &camera,
                    const kinetra::ui::TouchControls<Action> *controls = nullptr,
                    const HudPlaces &places = {});
/// State summary for DotioSession::status(): difficulty, pause, health, mana, kills, the
/// debug and ghost modes and, while a system of the game tick is off, the `systems off` line
/// (kinetra_lab::systems_off_line).
std::string status_text(Application &application);
} // namespace dotio
