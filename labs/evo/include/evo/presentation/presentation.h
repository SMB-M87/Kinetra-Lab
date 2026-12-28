#pragma once

#include "evo/application.h"
#include "evo/picking.h"
#include "evo/presentation/hand_controls.h"
#include "evo/presentation/statistics.h"

#include <kinetra/runtime/debug_menu.h>
#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/runtime/sound.h>
#include <kinetra/runtime/ui/frame.h>
#include <kinetra/runtime/ui/minimap.h>
#include <kinetra/runtime/ui/status_strip.h>
#include <kinetra/runtime/ui/touch_controls.h>
#include <kinetra/runtime/ui/widgets.h>
#include <kinetra/view/accessibility.h>
#include <kinetra/view/actions.h>
#include <kinetra/view/scene_camera.h>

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

struct Caption;

PlayAction tool_action(HandTool tool);
enum class DroughtLook : std::uint8_t { frame, wash, quiet };
inline constexpr DroughtLook drought_look = DroughtLook::frame;
enum class PackLook : std::uint8_t { figures, number, hint };
inline constexpr PackLook pack_look = PackLook::figures;
inline constexpr float hold_ring_from = 0.25f;
void draw_hold_ring(kinetra::Runtime &runtime, kinetra::Vec2 at, float share);
bool on_tool_name(const HandControls &controls, const kinetra::ui::Theme &theme, kinetra::Vec2 viewport,
                  kinetra::Vec2 at);
const kinetra::Bindings<PlayAction> &bindings();
HandControls touch_controls();

kinetra::Color tribe_color(std::uint8_t tribe);
kinetra::Color rim_color(const kinetra::ui::Theme &theme, const Creature &creature);
kinetra::Color creature_color(std::uint8_t tribe, const Body &body);

struct BrainPanel {
    kinetra::Aabb bounds, camera_button, name_button;
};

float brain_lowered(const Application &application, kinetra::Vec2 viewport);
BrainPanel brain_panel(kinetra::Vec2 viewport, float lowered = 0);

kinetra::Vec2 brain_unit(kinetra::Vec2 viewport, std::size_t unit, float lowered = 0);
inline constexpr kinetra::Color slow_unit_color{0.35f, 0.95f, 0.75f};

kinetra::Aabb attention_panel(kinetra::Vec2 viewport, float lowered = 0);
inline constexpr kinetra::Color attention_color{1, 1, 1};
inline constexpr kinetra::Color attractor_color{0.95f, 0.85f, 0.35f};
inline constexpr kinetra::Color bond_color{1.00f, 0.62f, 0.77f}, kin_color{1.00f, 0.83f, 0.30f};

namespace brain_color {
inline constexpr kinetra::Color positive{1.00f, 0.60f, 0.15f}, negative{0.25f, 0.55f, 1.00f};
inline constexpr std::array all{positive, negative, slow_unit_color, attention_color, attractor_color};
}

kinetra::Color signed_color(float value);

inline constexpr kinetra::Color surprise_better_color{0.30f, 0.95f, 0.35f};
inline constexpr kinetra::Color surprise_worse_color{0.95f, 0.25f, 0.20f};

kinetra::Color surprise_color(float surprise, bool flashes);

float flame_flicker(std::uint64_t ticks, bool flashes);

struct FlowsPanel {
    kinetra::Aabb bounds;
    std::array<kinetra::Aabb, 4> boxes;
    kinetra::Aabb litter, heat;
};
inline constexpr float flows_panel_clear_top = 48;
inline constexpr kinetra::Vec2 flows_panel_size{380, 190};
FlowsPanel flows_panel(kinetra::Vec2 bottom_left);
float flows_band(double flow, double largest);
inline constexpr float flows_band_least = 2, flows_band_most = 26;
inline constexpr kinetra::Color light_flow_color{0.95f, 0.85f, 0.35f}, plants_flow_color{0.30f, 0.70f, 0.25f},
    grazers_flow_color{0.40f, 0.75f, 0.95f}, hunters_flow_color{0.90f, 0.12f, 0.16f},
    litter_flow_color{0.55f, 0.36f, 0.18f}, heat_flow_color{1.00f, 0.50f, 0.12f};

std::string tribe_origin(const World &world, std::uint8_t tribe);
std::string feed_origin(const Application &application, std::uint8_t tribe);
std::string land_name(const Application &application, std::uint8_t tribe);

struct CensusTribe {
    std::uint8_t tribe{};
    std::string name;
    std::size_t grazers{};
    std::uint8_t know_how{};
};
struct CensusPanel {
    std::vector<CensusTribe> tribes;
    std::size_t population{}, hunters{}, food{};
    std::size_t crafts{};
    float births_per_minute{}, deaths_per_minute{};
    std::array<float, 3> ends_per_minute{};
};
CensusPanel census_panel(const Application &application);
std::array<std::string, 3> census_rates_text(const CensusPanel &panel);
inline constexpr std::array<LifeEnd, 3> census_ends{LifeEnd::starved, LifeEnd::aged, LifeEnd::caught};
inline constexpr std::array<std::string_view, 3> census_rate_cards{"evo.hud.food", "evo.hud.births",
                                                                   "evo.hud.deaths"};

struct CensusLayout {
    kinetra::ui::Rect bounds;
    std::vector<kinetra::ui::Rect> swatches, bars;
    std::vector<std::vector<kinetra::ui::Rect>> crafts;
    std::optional<kinetra::ui::Rect> hunters_swatch, hunters;
    std::array<kinetra::ui::Rect, 3> rates;
    std::array<kinetra::ui::Rect, 3> ends;
};
CensusLayout census_layout(const CensusPanel &panel, const kinetra::ui::Theme &theme, float scale,
                           kinetra::Vec2 bottom_left);
inline constexpr float census_width = 236;
void draw_census(kinetra::Runtime &runtime, const Application &application, const CensusLayout &layout,
                 kinetra::ui::FrameState &state);

struct StatisticsStrip {
    std::vector<kinetra::ui::StatusRow> rows;
    std::vector<std::vector<std::string_view>> cards;
    kinetra::ui::StatusStripLayout layout;
    float scale{1};
};
struct FeedLayout {
    kinetra::ui::Rect bounds;
    std::vector<kinetra::ui::Rect> rows;
};
FeedLayout feed_layout(std::size_t entries, const kinetra::ui::Theme &theme, float scale,
                       kinetra::Vec2 bottom_right);

struct StatisticsSheet {
    kinetra::ui::Rect bounds, close;
    StatisticsPicture picture;
    std::optional<StatisticsStrip> strip;
    std::optional<CensusLayout> census;
    std::optional<FeedLayout> chronicle;
    std::optional<FlowsPanel> flows;
};
inline constexpr float statistics_sheet_share = 1.f / 3;
std::optional<StatisticsSheet>
statistics_sheet(const Application &application, kinetra::Vec2 viewport, const HandControls *controls,
                 const kinetra::ui::Theme &theme = kinetra::ui::default_theme());
HandToolbar placed_hand(const Application &application, kinetra::Vec2 viewport,
                        const HandControls *controls = nullptr,
                        const kinetra::ui::Theme &theme = kinetra::ui::default_theme());
HandToolbar placed_hand(const Application &application, kinetra::Vec2 viewport, const HandControls *controls,
                        const kinetra::ui::Theme &theme, const std::optional<StatisticsSheet> &sheet);
inline constexpr float stats_button_width = 48;
kinetra::ui::Rect stats_button(bool debug, kinetra::GifButton gif = kinetra::GifButton::hidden);
kinetra::ui::Rect stats_button(const Application &application);
struct StatisticsPress {
    bool taken{}, toggle{};
};
StatisticsPress press_statistics(const Application &application, const kinetra::Input &input,
                                 kinetra::Vec2 viewport, const HandControls *controls,
                                 const kinetra::ui::Theme &theme);

inline constexpr std::size_t feed_length = 5;
inline constexpr float feed_hold_seconds = 20, feed_fade_seconds = 40, feed_faintest = 0.35f;
float feed_alpha(float age, const kinetra::ui::Motion &motion);

struct FeedEntry {
    float seconds{};
    float alpha{1};
    std::uint8_t tribe{};
    std::string teller{};
    std::string words;
    std::string_view card;
    bool discovery{};
};
std::vector<FeedEntry> chronicle_feed(std::span<const Event> chronicle, float now, float tick_seconds,
                                      const kinetra::ui::Motion &motion);
std::vector<FeedEntry> chronicle_feed(const Application &application, const kinetra::ui::Motion &motion);
std::string life_words(const LifeEvent &event);
std::string_view event_card(EventKind kind);
std::string_view rung_card(Rung rung);
std::string feed_time(float seconds);

std::string night_clock_text(const World::NightClock &clock);
kinetra::Aabb night_clock_rect(const Application &application, kinetra::Vec2 viewport, std::string_view text);
float clock_bottom(const Application &application, kinetra::Vec2 viewport);
float top_right_bottom(const Application &application, kinetra::Vec2 viewport);

inline constexpr float feed_width = 260;

std::vector<kinetra::ui::LegendRow> overlay_legend_rows(const Application &application,
                                                        const kinetra::ui::Theme &theme, kinetra::Aabb view);
float overlay_legend_width(const kinetra::ui::Theme &theme, std::span<const kinetra::ui::LegendRow> rows);
kinetra::ui::Rect overlay_legend_rect(const Application &application, const kinetra::ui::Theme &theme,
                                      kinetra::Vec2 viewport, std::span<const kinetra::ui::LegendRow> rows,
                                      const HandControls *controls = nullptr);
bool press_overlay_legend(Application &application, const kinetra::Input &input,
                          const kinetra::SceneCamera &eye, const kinetra::ui::Theme &theme,
                          const HandControls *controls = nullptr);

struct MapLayout {
    kinetra::ui::Rect bounds, map, button, fold;
    bool folded{};
};
inline constexpr float map_width = 200, map_height = 140;
float map_scale(const kinetra::ui::Theme &theme, kinetra::Vec2 viewport);
std::optional<MapLayout> map_layout(const Application &application, const kinetra::ui::Theme &theme,
                                    kinetra::Vec2 viewport);
float map_clear_top(const Application &application, const kinetra::ui::Theme &theme, kinetra::Vec2 viewport);

struct MapPlace {
    std::string_view name;
    kinetra::Aabb area{};
    kinetra::Color color{};
    bool reached{};
};
struct MapName {
    std::size_t place{};
    kinetra::ui::Rect rect;
};
inline constexpr float map_place_reach = 22;

struct MapContent {
    kinetra::Aabb world{}, camera{};
    std::vector<kinetra::ui::MinimapArea> areas;
    std::vector<kinetra::ui::MinimapMark> marks;
    std::vector<MapPlace> places;
    kinetra::ui::MinimapView view() const { return {world, areas, marks, camera}; }
};
MapContent map_content(const Application &application, const kinetra::ui::Theme &theme, kinetra::Aabb view);
float map_name_scale(const kinetra::ui::Theme &theme, kinetra::Vec2 viewport);
std::vector<MapName> map_names(const kinetra::ui::Theme &theme, float scale,
                               const kinetra::ui::MinimapFit &fit, std::span<const MapPlace> places);
void draw_map(kinetra::Runtime &runtime, const Application &application, const kinetra::SceneCamera &eye);

struct MapPress {
    bool taken{};
    std::optional<kinetra::Vec2> look_at;
    bool next_cluster{};
    bool fold{};
};
struct MapState {
    kinetra::ui::FrameState frame;
    kinetra::Vec2 pressed_at{};
    std::optional<kinetra::Vec2> place;
};
MapPress press_map(const Application &application, const kinetra::Input &input,
                   const kinetra::Camera2D &camera, const kinetra::ui::Theme &theme, MapState &state);

std::vector<kinetra::SettingsRow> settings_panel_rows(Application &application,
                                                      kinetra::Accessibility &accessibility,
                                                      kinetra::SoundSettings &sound,
                                                      std::vector<kinetra::ActionRow> my_data = {},
                                                      std::optional<kinetra::ChoiceRow> view = std::nullopt,
                                                      std::function<void()> let_one_in = {});
kinetra::SettingsOverlay make_settings(Application &application, kinetra::Accessibility &accessibility,
                                       kinetra::SoundSettings &sound,
                                       std::vector<kinetra::ActionRow> my_data = {},
                                       std::optional<kinetra::ChoiceRow> view = std::nullopt,
                                       std::function<void()> let_one_in = {});

void render(kinetra::Runtime &runtime, Application &application, kinetra::SceneView view, TerrainLook &look,
            const kinetra::SettingsOverlay &settings, const kinetra::DebugMenu &menu,
            kinetra::ui::FrameState &census, const kinetra::Input &input,
            std::optional<std::string_view> name_draft = std::nullopt, bool explaining = false,
            const std::function<void(const kinetra::Camera2D &)> &on_top = {},
            const HandControls *controls = nullptr, std::optional<LiveRule> chosen_rule = std::nullopt,
            const Caption *caption = nullptr);

struct LiveObject {
    std::size_t entry{};
    bool camp{};
    std::uint32_t object{};
};

std::string live_values(const Application &application, const LiveObject &object);

void explain_settings(kinetra::ui::Frame &frame, const kinetra::SettingsOverlay &settings,
                      kinetra::Vec2 viewport);
void explain_screen(kinetra::ui::Frame &frame, Application &application,
                    const kinetra::SettingsOverlay &settings, const kinetra::DebugMenu &menu,
                    const kinetra::SceneCamera &eye, TerrainLook &look, bool naming,
                    std::vector<LiveObject> *live = nullptr, const HandControls *controls = nullptr,
                    const Caption *caption = nullptr);

}
