#pragma once

#include "drawing.h"
#include "evo/application.h"
#include "evo/presentation/presentation.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/simulation/math.h>
#include <kinetra/view/camera.h>
#include <kinetra/view/ui/theme.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace evo {

inline constexpr kinetra::Color background{0.02f, 0.03f, 0.04f}, food_color{0.45f, 0.85f, 0.30f},
    selection_color{1, 1, 1}, call_color{0.80f, 0.95f, 1.00f}, wood_color{0.66f, 0.44f, 0.24f},
    cobble_color{0.72f, 0.74f, 0.78f}, flame_color{1.00f, 0.55f, 0.10f}, flame_core{1.00f, 0.90f, 0.45f};
inline constexpr float listener_ring = 1.65f, listener_arrow = 2.5f;
inline constexpr float call_circle = 1.6f, call_spread = 1.6f;
inline constexpr float hunter_ring = 1.4f, hunter_hollow = 0.85f;
inline constexpr float trail_width = 0.5f;
inline constexpr float line_ring_radii = 1.9f, line_ring_pixels = 3;

namespace parts {
constexpr int shown = 12;
constexpr float hearth_ring = 1.1f, hearth_stone = .26f;
constexpr float flame = .80f;
constexpr kinetra::Vec2 hut_walls{1.5f, 1.2f}, hut_roof{1.7f, .7f};
constexpr float roof_rise = .5f;
constexpr kinetra::Vec2 kiln{.9f, 1.1f}, mine{1.7f, 1.25f}, engine{.9f, .7f};
constexpr float cart_bed = .40f, wheel = .20f, wheels = .42f;
constexpr float spark_behind = .45f, spark = .22f, cart_behind = 1.7f, carried_above = 1.4f;
constexpr kinetra::Vec2 wedge{.65f, .22f}, carried{.65f, .24f};
constexpr float stone = .24f, stone_side = .3f;
constexpr float load_start = .3f, load_step = .6f, load_reach = .37f;
constexpr kinetra::Vec2 load_wood{.34f, .14f}, load_stone{.22f, .22f};
constexpr kinetra::Vec2 loose_wood{.50f, .16f}, loose_stone{.28f, .28f};
}

inline kinetra::Color see_through(kinetra::Color color, float alpha) {
    return {color.r, color.g, color.b, alpha};
}

inline kinetra::Color census_color(const kinetra::ui::Theme &theme, std::uint8_t tribe) {
    return theme.colors.categories[tribe % theme.colors.categories.size()];
}

void draw_circle_line(kinetra::Runtime &runtime, kinetra::Vec2 center, float radius, kinetra::Color color);

std::optional<kinetra::Aabb> pile_box(const Camp &camp, const WorldSettings &settings);
std::optional<kinetra::Vec2> engine_center(const Camp &camp, const WorldSettings &settings);
kinetra::Vec2 cart_center(const Camp &camp, const WorldSettings &settings, int cart);

struct Back {
    kinetra::Vec2 at, behind;
};
Back back_of(const std::array<kinetra::Vec2, spine_beads> &spine, float core, kinetra::Vec2 facing);

DebugLayers shown_layers(const Application &application);

template <class Each> void each_walk(const Application &application, kinetra::Aabb view, Each each) {
    const float body = 2 * application.world().settings().creature_radius * size_range[1];
    const auto visible = view.expanded({body, body});
    for (const auto &creature : application.world().creatures()) {
        const auto at = application.drawn(creature).position;
        if (!visible.overlaps({at, at}))
            continue;
        auto path = application.walks().of(creature.id);
        path.push_back(at);
        each(creature, path);
    }
}

template <class Each> void each_family(const Application &application, Each each) {
    std::unordered_map<std::uint32_t, kinetra::Vec2> drawn;
    for (const auto &creature : application.world().creatures())
        drawn.emplace(creature.id, application.drawn(creature).position);
    const auto *inspected = application.inspected();
    for (const bool own : {false, true})
        for (const auto &link : family_links(application.world()))
            if (own == (inspected && (link.parent == inspected->id || link.child == inspected->id)))
                each(drawn.at(link.parent), drawn.at(link.child), own);
}

struct OverlayView {
    float cell{overlay_cell};
    std::optional<TerritoryGrid> territory;
    std::optional<Grid> food, light, smoke, density;
    std::vector<HeardCall> calls;
};
OverlayView overlay_view(const Application &application, kinetra::Aabb view);

struct OverlayColors {
    kinetra::Color food, light, smoke, hearing, low, full;
};
OverlayColors overlay_colors(const kinetra::ui::Theme &theme);
bool overlays_shown(const Application &application);

inline constexpr std::string_view food_row = "Food", light_row = "Fire light", smoke_row = "Kiln smoke",
                                  hearing_row = "Heard calls", low_row = "Energy low",
                                  full_row = "Energy full", territory_row = "Territory";
bool hidden(const Application &application, std::string_view label);

kinetra::Aabb line_name_box(const kinetra::Camera2D &camera, const WorldSettings &settings, kinetra::Vec2 at,
                            float body_size, std::string_view name, bool followed);
kinetra::Aabb first_child_text(const kinetra::Camera2D &camera, kinetra::Vec2 at, float age);
std::optional<float> first_child_age(const Application &application);

void draw_meadow(kinetra::Runtime &runtime, const Application &application);
void draw_debug_layers(kinetra::Runtime &runtime, const Application &application);
void draw_walks(kinetra::Runtime &runtime, const Application &application);
void draw_family(kinetra::Runtime &runtime, const Application &application);
void draw_overlays(kinetra::Runtime &runtime, const Application &application, const OverlayView &shown);
std::size_t draw_call_listeners(kinetra::Runtime &runtime, const World &world, const Creature &caller);
void draw_inspected(kinetra::Runtime &runtime, const World &world, const Creature &creature,
                    kinetra::Vec2 at);
void draw_line(kinetra::Runtime &runtime, const Application &application);

}
