#pragma once

#include "evo/application.h"

#include <kinetra/runtime/debug_menu.h>
#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/runtime/sound.h>
#include <kinetra/runtime/ui/frame.h>
#include <kinetra/runtime/ui/minimap.h>
#include <kinetra/runtime/ui/touch_controls.h>
#include <kinetra/runtime/ui/widgets.h>
#include <kinetra/view/accessibility.h>
#include <kinetra/view/actions.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace evo {

/// Evo's own actions, beyond the Lab's move, which pans the free camera, and the Lab's time
/// keys, which the session reads itself (kinetra_lab::read_time_keys()).
enum class PlayAction {
    /// 1 to 5, or the tool buttons on a touch screen: pick FOOD, FIRE, STONE, DROUGHT or
    /// HUNTERS (the digit of hand_tools' index, tool_keys). A tap on the meadow while a finger
    /// holds a tool button uses that tool there, as a right click does.
    food,
    fire,
    stone,
    drought,
    hunters,
    /// G, or the `G` button above the move stick on a touch screen: center the camera on the
    /// next group of creatures, largest first (Commands::next_cluster, #631).
    next_cluster,
    count
};
using PlayActions = kinetra::Actions<PlayAction>;
/// The action that picks `tool`.
PlayAction tool_action(HandTool tool);
/// How a drought shows over the whole world (#694, choice U2), the one switch point of that
/// choice: `frame` draws a band of the drought's color along the window's edges, thin while
/// DROUGHT is selected and ready, wider while a drought runs; `wash` tints the whole view in
/// it, lightly as the preview and more while one runs; `quiet` marks the world not at all, so
/// only the hint, the button's draining bar and the countdown tell. All three keep the
/// countdown at the top right (Application::drought_countdown()) and the bar. `frame`,
/// the user's pick of 2026-12-12: it says "everywhere" without covering the plants a viewer watches dry out.
enum class DroughtLook : std::uint8_t { frame, wash, quiet };
inline constexpr DroughtLook drought_look = DroughtLook::frame;
/// How HUNTERS' preview shows the pack a right click releases (#694, choice U2), the one switch
/// point of that choice: `figures` draws each hunter of the pack (HandPreview::pack) as a hunter
/// is drawn, a ring around a dark core, in a row across the upper half of the preview's ring; `number` writes
/// the pack's size large in the ring's middle; `hint` names it beside the pointer, "RIGHT
/// CLICK: 3 HUNTERS". All three draw the ring the pack lands in, in the hunters' rim color.
/// `figures`, the user's pick of 2026-12-12: the pack reads as creatures before a word is read.
enum class PackLook : std::uint8_t { figures, number, hint };
inline constexpr PackLook pack_look = PackLook::figures;
/// The share of a long press (kinetra::LongPress) from which its ring shows: a quick tap
/// flashes none.
inline constexpr float hold_ring_from = 0.25f;
/// The ring around a finger held on the meadow at `at` (logical window pixels), filled to
/// `share` of the hold that places the hand's tool (#1053), in the accent color.
void draw_hold_ring(kinetra::Runtime &runtime, kinetra::Vec2 at, float share);
/// Whether the screen point `at` lies on a tool's name beside its touch button (#1053), while
/// `controls` show in a window of `viewport` drawn in `theme`: a hold there is no placement.
bool on_tool_name(const kinetra::ui::TouchControls<PlayAction> &controls, const kinetra::ui::Theme &theme,
                  kinetra::Vec2 viewport, kinetra::Vec2 at);
/// Evo's bindings: the Lab's move (WASD or the arrow keys, kinetra_lab::bindings()) and the
/// keys of PlayAction, written out so they do not follow Kinetra's defaults. No mouse button
/// pans (Bindings::pan is empty): the right button places the hand's tool, so a drag pans by
/// one finger only (#1053).
const kinetra::Bindings<PlayAction> &bindings();
/// Evo's on-screen controls for touch: the move stick bottom left, which pans; bottom right
/// FOOD `1` in the corner, then upward FIRE `2`, STONE `3`, DROUGHT `4` and HUNTERS `5` on
/// top; NEXT GROUP `G` above the stick. The pause is the toolbar's (kinetra::SettingsOverlay).
/// explain_screen() gives the controls their cards in this order: keep the two the same.
kinetra::ui::TouchControls<PlayAction> touch_controls();

/// The body color of a creature of `tribe` at full energy; one hue per tribe, the default
/// theme's categories, repeating after eight.
kinetra::Color tribe_color(std::uint8_t tribe);
/// The rim of `creature` in `theme`: a hunter's is the theme's danger color, the census's and the
/// population graph's color for hunters, whatever tribe schooled it; a grazer's is tribe_color().
kinetra::Color rim_color(const kinetra::ui::Theme &theme, const Creature &creature);
/// The color of a creature of `tribe` with `body` at full energy: its tribe's color turned
/// around the color wheel by its hue (evo::Body::hue), with the same saturation and value;
/// exactly its tribe's color at a hue of 0.
kinetra::Color creature_color(std::uint8_t tribe, const Body &body);

/// The points a creature's body is drawn through, from its head to its tail: on its facing
/// for a long body, `core` (the distance from its middle to the center of each round end) each
/// way of its pose, its tail bent sideways by its gait's `phase` up to tail_swing body radii
/// (`radius`); all at its pose for a round body (`core` 0 or less). At phase 0 it is straight.
/// The whole body shifts to its left by its lean (Pose::lean, a share of up to 0.3 radii),
/// into its turn, over limbs that stay; a long body's tail also bends to its right by its
/// swing (Pose::swing, a share of up to 0.8 radii), to the outside of a turn to its left.
inline constexpr std::size_t spine_beads = 5;
std::array<kinetra::Vec2, spine_beads> body_spine(const Pose &pose, float core, float radius, float phase);

/// The centers of a creature's limbs: four legs at the edge of a round body (`core` 0 or less)
/// that swing forward and back by its gait's `phase`, the diagonal pairs together as in a trot,
/// or two fins at the shoulders of a long body that row the same way. At phase 0 they stand in
/// their middle place.
struct Limbs {
    std::array<kinetra::Vec2, 4> at{};
    std::size_t count{};
    const kinetra::Vec2 *begin() const { return at.data(); }
    const kinetra::Vec2 *end() const { return at.data() + count; }
};
Limbs limbs(const Pose &pose, float core, float radius, float phase);

struct BrainPanel {
    kinetra::Aabb bounds, camera_button, name_button;
};

/// Screen rectangles shared by the rendered panel and its pointer controls.
BrainPanel brain_panel(kinetra::Vec2 viewport);

/// The screen center of hidden unit `unit`'s square in the brain panel. A mind's slow unit, of
/// a time constant of two decisions or more, has a frame in slow_unit_color around it and its
/// time constant beside it; a small square right of every mind's unit shows what it leaks
/// toward, the input it trails.
kinetra::Vec2 brain_unit(kinetra::Vec2 viewport, std::size_t unit);
/// The color of a slow unit's frame in the brain panel.
inline constexpr kinetra::Color slow_unit_color{0.35f, 0.95f, 0.75f};

/// Where a mind's attention is listed, below the brain panel: a row per object slot with its
/// kind, its weight as a number and as a bar, the slot with the most attention in
/// attention_color. In the habitat a line of attention_color runs from a selected mind to the
/// object it attends to most, as wide as one pixel plus six times its weight.
kinetra::Aabb attention_panel(kinetra::Vec2 viewport);
/// The color of a mind's attention in the habitat and the panel: white, apart from the blue
/// of a negative weight, which the old magenta matched for protans, and from the gold line to
/// the selected creature's attractor, which starts at the same creature (SMB-M87/Kinetra-Lab#501).
/// It is the white of the selection ring on purpose: the line starts inside that ring and
/// belongs to the selected creature, and a ring and a line do not read as one another.
inline constexpr kinetra::Color attention_color{1, 1, 1};
/// The color of the line from a selected creature to its attractor, and of the panel's
/// locked button and name field.
inline constexpr kinetra::Color attractor_color{0.95f, 0.85f, 0.35f};

/// The colors of a selected creature's brain panel and lines, told apart under normal,
/// protan, deutan and tritan vision (kinetra::find_clash, labs/shared/tests/palette_tests.cpp):
/// a positive value orange, a negative one blue, a slow unit's frame, the attention and the
/// line to the attractor.
namespace brain_color {
inline constexpr kinetra::Color positive{1.00f, 0.60f, 0.15f}, negative{0.25f, 0.55f, 1.00f};
/// Every color of the panel and lines: positive, negative, slow unit, attention, then attractor.
inline constexpr std::array all{positive, negative, slow_unit_color, attention_color, attractor_color};
} // namespace brain_color

/// The brain panel's color of `value`: brain_color::positive for a positive value,
/// brain_color::negative for a negative one, brighter the nearer its size is to one.
kinetra::Color signed_color(float value);

/// In a world with reward (#651 step 3), the brain panel of a selected mind flashes the error
/// of its last expectation (MindState::surprise): a frame three pixels wide around the panel,
/// in surprise_better_color when the decision went better than its critic expected and in
/// surprise_worse_color when worse, as bright as the error's size up to one, and the error as a
/// number below the actions. Under calm mode (kinetra::ui::Motion::flashes off) the frame holds
/// steady: the full color of the error's sign, whatever its size (surprise_color()).
inline constexpr kinetra::Color surprise_better_color{0.30f, 0.95f, 0.35f};
inline constexpr kinetra::Color surprise_worse_color{0.95f, 0.25f, 0.20f};

/// The color of the brain panel's surprise frame and number for the error `surprise`: as bright
/// as its size up to one while `flashes` holds, the full color of its sign otherwise.
kinetra::Color surprise_color(float surprise, bool flashes);

/// The size of a camp's flame at the world's tick `ticks`, as a share of its full size: two
/// sizes in turn, a tenth of a second each, while `flashes` holds; the full size, burning
/// steady, under calm mode.
float flame_flicker(std::uint64_t ticks, bool flashes);

/// The flows panel of a world of flow (#653 step 3), drawn with the statistics at the bottom
/// left, above the lines of the statistics, once a whole simulated minute has run
/// (Application::minute_flows()): a title with the minute, the day and the temperature; a row of four boxes,
/// light, plants, grazers and hunters, with a band between each two as tall as the energy that passed in that
/// minute (the light the plants took, the fruit the grazers took in, the catches the hunters took in); below
/// the last three, bands down to a bar of the litter (what died) and through it to a bar of the heat (what
/// was burnt), and one from the litter to the heat (its decay); a line of the soil's grains with what
/// weathered and was lost; and the trophic efficiency of each level as one in so many. Before its first
/// minute it is a title only.
struct FlowsPanel {
    kinetra::Aabb bounds;
    /// Light, plants, grazers and hunters, and the litter's and the heat's bars.
    std::array<kinetra::Aabb, 4> boxes;
    kinetra::Aabb litter, heat;
};
/// The highest line of the statistics (kinetra::hud::draw_line, counted up from the bottom) that
/// `world` can draw on: 2, 3 with a rift, 4 with tools, 5 when it settles; the census panel keeps
/// above it, whether or not the line is drawn yet, so it does not jump.
int statistics_lines(const World &world);
/// The panel's rectangles, its bottom a few pixels above `bottom`, the top of the
/// census panel below it; nothing when it would reach above `clear_top`: flows_panel_clear_top,
/// the top bar that the window's tools keep, or under the open world's map (map_clear_top()).
inline constexpr float flows_panel_clear_top = 48;
std::optional<FlowsPanel> flows_panel(float bottom, float clear_top = flows_panel_clear_top);
/// The height in pixels of a band for `flow` when the largest of its minute is `largest`: by
/// the square root of their ratio, so the hunters' catches show beside the light, from one
/// flows_band_least up to flows_band_most pixels; none for no flow.
float flows_band(double flow, double largest);
inline constexpr float flows_band_least = 2, flows_band_most = 26;
/// The colors of the panel's boxes, bands and bars.
inline constexpr kinetra::Color light_flow_color{0.95f, 0.85f, 0.35f}, plants_flow_color{0.30f, 0.70f, 0.25f},
    grazers_flow_color{0.40f, 0.75f, 0.95f}, hunters_flow_color{0.90f, 0.12f, 0.16f},
    litter_flow_color{0.55f, 0.36f, 0.18f}, heat_flow_color{1.00f, 0.50f, 0.12f};

/// The name of origin of `tribe` in `world`: in a world of graduates (a grazer founder of a tribe
/// past the three labs', as the open world's) the habitat whose school its founders went to,
/// Meadow, Maze, Rift or Open; otherwise the lab whose school they went to, Demo, Dotio or i4sim;
/// `Tribe <number>` past those.
std::string tribe_origin(const World &world, std::uint8_t tribe);
/// Whom a line of the chronicle is about: in a world of one line once its founder has a name,
/// the line by that name, "Yara's line" (#1050); else tribe_origin().
std::string feed_origin(const Application &application, std::uint8_t tribe);

/// One living tribe in the census panel: its number, its name of origin (tribe_origin()), its
/// living grazers, and the crafts any of them knows, a bit per Craft.
struct CensusTribe {
    std::uint8_t tribe{};
    std::string name;
    std::size_t grazers{};
    std::uint8_t know_how{};
};
/// What the census panel shows: a row per living tribe in the order of their numbers, the
/// hunters (a row only while any live), and the food lying in the world with the births and
/// deaths of the last simulated minute; `crafts` is how many rungs of the ladder each tribe's
/// row shows as icons, zero outside a settling world.
struct CensusPanel {
    std::vector<CensusTribe> tribes;
    std::size_t population{}, hunters{}, food{};
    std::size_t crafts{};
    /// Per simulated minute, over the history's last minute (less while it is younger; zero
    /// before its second sample).
    float births_per_minute{}, deaths_per_minute{};
};
CensusPanel census_panel(const Application &application);
/// The text of the census panel's last three rows, as kinetra::ui::named_bar_text() writes
/// them: `Food 120 pieces`, `Births 4.5 per minute`, `Deaths 3 per minute`.
std::array<std::string, 3> census_rates_text(const CensusPanel &panel);
inline constexpr std::array<std::string_view, 3> census_rate_cards{"evo.hud.food", "evo.hud.births",
                                                                   "evo.hud.deaths"};

/// Where the census panel draws at `scale` (kinetra::DebugMenu::scale()) with `theme`'s metrics:
/// at the left margin, its bottom at `bottom`; a title bar, then one row each for the tribes,
/// the hunters while they live and the three rates. A tribe's row has its swatch, its named bar
/// and, in a settling world, an icon per rung of the ladder.
struct CensusLayout {
    kinetra::ui::Rect bounds;
    std::vector<kinetra::ui::Rect> swatches, bars;
    /// Per tribe, the icon of each rung shown, in the order of the ladder.
    std::vector<std::vector<kinetra::ui::Rect>> crafts;
    std::optional<kinetra::ui::Rect> hunters_swatch, hunters;
    std::array<kinetra::ui::Rect, 3> rates;
};
CensusLayout census_layout(const CensusPanel &panel, const kinetra::ui::Theme &theme, float scale,
                           float bottom);
/// The census panel's width in panel pixels, before the scale.
inline constexpr float census_width = 236;

/// The top, in screen pixels, of what the statistics take at the bottom of `viewport`: the census
/// panel above their highest line (statistics_lines()), the population graph and the flows panel; the bottom
/// of the viewport while Application::statistics is off. While `controls` show, only the
/// statistics' lines, between them (statistics_place()).
float statistics_top(const Application &application, kinetra::Vec2 viewport,
                     const kinetra::ui::TouchControls<PlayAction> *controls = nullptr,
                     const kinetra::ui::Theme &theme = kinetra::ui::default_theme());

/// Where the statistics' lines are drawn: the left edge of their text and its scale. At the
/// left margin at kinetra::hud::text_scale; while `controls` show, centered between the left
/// and the right corner's controls and the tools' names beside them (drawn in `theme`), scaled
/// down where the widest line would not fit there.
struct StatisticsPlace {
    float left{};
    float scale{};
    /// The top of HUD line `line` (1 is the lowest) at this scale in `viewport`: exactly
    /// kinetra::hud::line_top() at text_scale.
    float line_top(kinetra::Vec2 viewport, int line) const;
};
StatisticsPlace statistics_place(const Application &application, kinetra::Vec2 viewport,
                                 const kinetra::ui::TouchControls<PlayAction> *controls = nullptr,
                                 const kinetra::ui::Theme &theme = kinetra::ui::default_theme());

/// The chronicle feed (#629): how many of the newest events it shows, and how its entries fade
/// with age: whole for feed_hold_seconds of simulated time, then over feed_fade_seconds (times
/// the theme's Motion::transition_scale) down to feed_faintest, where they stay.
inline constexpr std::size_t feed_length = 5;
inline constexpr float feed_hold_seconds = 20, feed_fade_seconds = 40, feed_faintest = 0.35f;
/// The alpha of a feed entry `age` simulated seconds old under `motion`; always 1 when
/// transitions end at once (calm motion), so nothing in the feed changes but its entries.
float feed_alpha(float age, const kinetra::ui::Motion &motion);

/// One entry of the chronicle feed: when the event happened in simulated seconds, its alpha
/// (feed_alpha()), its tribe, what the tribe did (`found the wheel`, without the tribe's name),
/// the card that names its kind, and whether it is a discovery, which alone stands out.
struct FeedEntry {
    float seconds{};
    float alpha{1};
    std::uint8_t tribe{};
    std::string words;
    std::string_view card;
    bool discovery{};
};
/// The feed of `chronicle` at simulated second `now`, ticks of `tick_seconds`: its last
/// feed_length events, newest first.
std::vector<FeedEntry> chronicle_feed(std::span<const Event> chronicle, float now, float tick_seconds,
                                      const kinetra::ui::Motion &motion);
/// The card that names events of `kind`: `evo.chronicle.<kind>`.
std::string_view event_card(EventKind kind);
/// The time of a feed entry as the feed writes it: `125 s`.
std::string feed_time(float seconds);

/// The clock of a world with nights as the window says it under the ladder (#1048): NIGHT 1
/// DAWN IN 0:43 by night, DAY 2  NIGHT IN 3:20 by day.
std::string night_clock_text(const World::NightClock &clock);

/// Where the chronicle feed draws `entries` rows at `scale` with `theme`'s metrics: a panel at
/// the right edge, right above the population graph, a row per entry. With `brain_shown` it
/// gives way to the brain and attention panels: nothing when it would reach up into them.
struct FeedLayout {
    kinetra::ui::Rect bounds;
    std::vector<kinetra::ui::Rect> rows;
};
std::optional<FeedLayout> feed_layout(std::size_t entries, const kinetra::ui::Theme &theme, float scale,
                                      kinetra::Vec2 viewport, bool brain_shown);
/// The feed panel's width in panel pixels, before the scale.
inline constexpr float feed_width = 260;

/// The rows of the overlays' legend for what `application` shows over `view` (#629): for
/// each overlay switched on (Application::overlays) a row per color it draws, the colors from
/// `theme`'s categories (`danger` and `on` for energy), `on` unless the row's label is in
/// Application::legend_hidden, and `nothing` saying why while the overlay draws nothing there.
/// Territory has a row per tribe it shows, in the tribe's census color. Empty while
/// Application::debug is off or no overlay is on.
std::vector<kinetra::ui::LegendRow> overlay_legend_rows(const Application &application,
                                                        const kinetra::ui::Theme &theme, kinetra::Aabb view);
/// The width in panel pixels, before the scale, of a legend of `rows` in `theme`: room for its
/// title and for each row's swatch, label, note (kinetra::ui::legend_note()) and check, as
/// kinetra::ui::legend() lays them out, and never less than 160.
float overlay_legend_width(const kinetra::ui::Theme &theme, std::span<const kinetra::ui::LegendRow> rows);
/// Where the overlays' legend of `rows` lies in `viewport`, in screen pixels: at the left edge
/// below the top row, as wide as overlay_legend_width() says, its bottom above the statistics
/// (statistics_top()); rows that do not fit are left out.
kinetra::ui::Rect overlay_legend_rect(const Application &application, const kinetra::ui::Theme &theme,
                                      kinetra::Vec2 viewport, std::span<const kinetra::ui::LegendRow> rows);
/// Gives a press of `input` on the overlays' legend to it, a left click or a finger's tap: folds
/// or opens the legend, or hides or shows a row's colors (Application::legend_hidden). A right click on it is
/// taken and changes nothing, so it drops no food. Returns whether the press was the legend's.
bool press_overlay_legend(Application &application, const kinetra::Input &input,
                          const kinetra::Camera2D &camera, const kinetra::ui::Theme &theme);

/// The open world's map (#631): a panel at the left margin right below the top bar
/// (flows_panel_clear_top), with the map of map_width by map_height panel pixels and the NEXT
/// GROUP button under it, at kinetra::DebugMenu::scale(); in a low window the map is less
/// high (down to 60 panel pixels), so that the panel keeps to the window's upper half. It keeps
/// clear of the touch controls, which take the bottom corners, and of the brain panel at the
/// top right; the
/// overlays' legend and the flows panel start below it (map_clear_top()). None while
/// Application::statistics is off or the world has walls, whose habitat fits the window. The
/// title row holds the button that folds the map (`fold`, `-`, and `+` to open it again):
/// while Application::map_folded the panel keeps its width and only its title row, and `map`
/// and `button` are empty (#1053).
struct MapLayout {
    kinetra::ui::Rect bounds, map, button, fold;
};
inline constexpr float map_width = 200, map_height = 140;
std::optional<MapLayout> map_layout(const Application &application, const kinetra::ui::Theme &theme,
                                    kinetra::Vec2 viewport);
/// The top, in screen pixels, below which the panels of the left column start: a few pixels
/// under the map while it shows (map_layout()), flows_panel_clear_top otherwise.
float map_clear_top(const Application &application, const kinetra::ui::Theme &theme, kinetra::Vec2 viewport);

/// What the map shows of `application` with the camera seeing `view` (camera_view()): the
/// explored squares in `theme`'s band color, merged into runs along each column; each group of
/// Application::clusters() as a dot in its largest tribe's census color (the theme's danger
/// for a group of hunters alone), from 2 to 7 panel pixels by its count against the largest
/// group's, the largest drawn last; and the view. Its world holds the explored squares and the
/// view. Empty spans outside the open world.
struct MapContent {
    kinetra::Aabb world{}, camera{};
    std::vector<kinetra::ui::MinimapArea> areas;
    std::vector<kinetra::ui::MinimapMark> marks;
    /// The view kinetra::ui::minimap() takes, over this content's areas and marks: valid while
    /// the content lives unchanged.
    kinetra::ui::MinimapView view() const { return {world, areas, marks, camera}; }
};
MapContent map_content(const Application &application, const kinetra::ui::Theme &theme, kinetra::Aabb view);
/// Draws the map's panel (map_layout(), map_content()) in the runtime's theme; nothing while
/// map_layout() gives none.
void draw_map(kinetra::Runtime &runtime, const Application &application);

/// What a press of `input` did on the map's panel (map_layout()): a press on the map, and the
/// drag that follows while the button stays down, give the world point to look at; a press on
/// NEXT GROUP asks for the next group. `taken` for any press on the panel and through a drag
/// of the map, so that no creature behind it is selected. `state` is the caller's, kept from
/// frame to frame for the drag. `fold` when the title row's button was pressed: the caller
/// toggles Application::map_folded.
struct MapPress {
    bool taken{};
    std::optional<kinetra::Vec2> look_at;
    bool next_cluster{};
    bool fold{};
};
MapPress press_map(const Application &application, const kinetra::Input &input,
                   const kinetra::Camera2D &camera, const kinetra::ui::Theme &theme,
                   kinetra::ui::FrameState &state);

/// Builds the Evo settings panel, borrowing flags from `application` and the run's `accessibility` and
/// `sound` (its CALM MODE and SOUND rows) for its lifetime, with MY DATA's action rows `my_data`
/// (kinetra_lab::data_rows_of(); none in a test or a capture).
kinetra::SettingsOverlay make_settings(Application &application, kinetra::Accessibility &accessibility,
                                       kinetra::SoundSettings &sound,
                                       std::vector<kinetra::ActionRow> my_data = {});

/// Draws one frame of `application`: the meadow and everything in it, the selected
/// creature's senses and brain, the overlays and their legend while Application::debug is on,
/// the statistics lines, the census panel and the population graph while
/// Application::statistics is on, the hand's toolbar and the habitat's title at the top, the
/// frame times, the debug menu and the settings panel. `name_draft`, when present, is the text
/// being entered in the selected creature's name field. While `explaining` (explain mode is
/// on) the hand's tool shows no ring under the pointer. `on_top`, when given, draws last, over
/// everything, with the camera the frame drew with: the guide's `?` and cards.
/// `controls`, when given, draw over the world and the statistics, under the menu and the
/// settings panel, while touch shows them (kinetra::ui::TouchControls::shown()); the
/// statistics' lines then sit in the bottom middle between them (statistics_place()), and the
/// panels of the bottom corners (census, flows, population graph and chronicle) rest.
void render(kinetra::Runtime &runtime, Application &application, const kinetra::SettingsOverlay &settings,
            const kinetra::DebugMenu &menu, std::optional<std::string_view> name_draft = std::nullopt,
            bool explaining = false, const std::function<void(const kinetra::Camera2D &)> &on_top = {},
            const kinetra::ui::TouchControls<PlayAction> *controls = nullptr);

/// A world object whose explain card shows what it holds now (#629): the index of its entry in
/// the frame's registry, and the creature's id, or the camp's index in World::camps().
struct LiveObject {
    std::size_t entry{};
    bool camp{};
    std::uint32_t object{};
};

/// What `object` holds now, as the first paragraph of its card. A creature: its name when it
/// has one, its role and tribe, its generation, its age and energy with their limits, what it
/// carries and the crafts it knows. A camp: its tribe, its hearth and fire, its store of wood,
/// stone and metal, and the crafts that made something there. Empty once the object is gone.
std::string live_values(const Application &application, const LiveObject &object);

/// Registers with `frame` what render() draws for `application` through `camera`, in the same
/// order, each with its explain card (labs/evo/docs/cards.md): the ground with the
/// card of the world's configuration, what lies on it, the creatures, the statistics as
/// `controls` place them, the hand's toolbar unless `settings` shows or a name is typed
/// (`naming`), the habitat's title, the frame times, the touch controls while they show, the
/// debug `menu` while it shows and the settings overlay. With `live`, it also lists there, in
/// registry order, the creatures' bodies and the camps' pieces.
void explain_screen(kinetra::ui::Frame &frame, Application &application,
                    const kinetra::SettingsOverlay &settings, const kinetra::DebugMenu &menu,
                    const kinetra::Camera2D &camera, bool naming, std::vector<LiveObject> *live = nullptr,
                    const kinetra::ui::TouchControls<PlayAction> *controls = nullptr);

} // namespace evo
