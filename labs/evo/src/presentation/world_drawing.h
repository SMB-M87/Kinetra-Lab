#pragma once

#include "drawing.h"
#include "evo/application.h"
#include "evo/overlays.h"
#include "evo/picking.h"
#include "evo/presentation/brain_in_place.h"
#include "evo/presentation/creature_plate.h"
#include "evo/presentation/presentation.h"
#include "evo/relations.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/simulation/math.h>
#include <kinetra/view/scene_camera.h>
#include <kinetra/view/ui/theme.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace evo {

inline constexpr kinetra::Color background{0.02f, 0.03f, 0.04f}, floor_color{0.07f, 0.11f, 0.08f},
    food_color{0.45f, 0.85f, 0.30f}, selection_color{1, 1, 1}, call_color{0.80f, 0.95f, 1.00f},
    wood_color{0.66f, 0.44f, 0.24f}, cobble_color{0.72f, 0.74f, 0.78f}, flame_color{1.00f, 0.55f, 0.10f},
    flame_core{1.00f, 0.90f, 0.45f};
inline constexpr float listener_ring = 1.65f, listener_arrow = 2.5f;
inline constexpr float call_circle = 1.6f, call_spread = 1.6f;
inline constexpr float trail_width = 0.5f;
inline constexpr kinetra::Vec2 name_offset{8, -20};
inline constexpr kinetra::Color eye_color{0.96f, 0.97f, 0.92f};
inline constexpr std::string_view first_child_words = "FIRST CHILD";
inline constexpr float line_ring_radii = 1.9f, line_ring_pixels = 3;

namespace parts = footprint_in_radii;

inline kinetra::Color census_color(const kinetra::ui::Theme &theme, std::uint8_t tribe) {
    return theme.colors.categories[tribe % theme.colors.categories.size()];
}

DebugLayers shown_layers(const Application &application);

struct CampLight {
    kinetra::Vec2 at;
    bool burns{};
};
std::vector<CampLight> camp_lights(const World &world);

enum class CampSignKind : std::uint8_t { fire, field, mine };
struct CampSign {
    CampSignKind kind{};
    kinetra::Vec2 at;
    std::size_t camp{};
};
std::vector<CampSign> camp_signs(const World &world);
inline constexpr float camp_sign_pixels = 8;

struct TribeName {
    std::string words;
    kinetra::Aabb box;
};
std::vector<TribeName> tribe_names(const Application &application, const kinetra::SceneCamera &eye);

struct MigrationArrow {
    kinetra::Vec2 from, to;
    std::uint8_t tribe{};
    std::size_t grazers{};
    float strength{};
};
std::vector<MigrationArrow> migration_arrows(const Application &application, const kinetra::SceneCamera &eye);

struct RayWord {
    std::string word;
    SenseRayKind kind{};
    kinetra::Aabb box;
};
struct CreatureRays {
    std::vector<SenseRay> rays;
    std::vector<RayWord> words;
    std::string caller{};
    float loud{};
};
std::optional<CreatureRays> creature_rays(const Application &application, const kinetra::SceneCamera &eye,
                                          const HandControls *controls);
inline constexpr float ray_pixels = 4, still_ray_pixels = 1.5f;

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

template <class Each> void each_link(const Application &application, Each each) {
    if (!application.lab())
        return;
    const auto links =
        links_shown(application.world(), application.inspected(), application.sees(SeeLayer::bonds));
    if (links.empty())
        return;
    std::unordered_map<std::uint32_t, kinetra::Vec2> drawn;
    for (const auto &creature : application.world().creatures())
        drawn.emplace(creature.id, application.drawn(creature).position);
    for (const auto &link : links)
        if (link.kind != LinkKind::family || !application.sees(SeeLayer::family))
            each(drawn.at(link.from), drawn.at(link.to), link);
}

struct OverlayView {
    float cell{overlay_cell};
    std::optional<TerritoryGrid> territory;
    std::optional<Grid> food, light, smoke, density;
    std::vector<HeardCall> calls;
};
OverlayView overlay_view(const Application &application, kinetra::Aabb view);

struct SoilParts {
    int across{}, up{};
};
SoilParts soil_parts(const kinetra::SceneCamera &eye, const kinetra::Aabb &area,
                     const std::array<float, 4> &pallor);

struct RoadPart {
    RoadPoint from, to;
    kinetra::Vec2 from_side, to_side;
    bool starts{}, ends{};
};
struct ShownRoad {
    std::vector<RoadPart> parts;
};
std::vector<ShownRoad> shown_roads(const Application &application, kinetra::Aabb floor);

struct OverlayColors {
    kinetra::Color food, light, smoke, hearing, low, full;
};
OverlayColors overlay_colors(const kinetra::ui::Theme &theme);
bool overlays_shown(const Application &application);

inline constexpr std::string_view food_row = "Food", light_row = "Fire light", smoke_row = "Kiln smoke",
                                  hearing_row = "Heard calls", low_row = "Energy low",
                                  full_row = "Energy full", territory_row = "Territory";
bool hidden(const Application &application, std::string_view label);

std::optional<kinetra::Aabb> line_name_box(const kinetra::SceneCamera &eye, const WorldSettings &settings,
                                           kinetra::Vec2 at, const Creature &creature, std::string_view name,
                                           bool followed);
template <class Each>
void each_newcomer_name(const Application &application, const kinetra::SceneCamera &eye, Each each) {
    const auto &world = application.world();
    const auto *chosen = application.selected();
    const auto names = loose_names(application, eye);
    for (std::size_t slot = 0; slot < newcomer_lines; ++slot) {
        if (!world.arrivals()[slot])
            continue;
        const auto *bearer = name_bearer(world, static_cast<std::uint8_t>(first_newcomer_tribe + slot));
        if (!bearer || names.share(bearer->id) <= 0)
            continue;
        const auto name = application.name_of(bearer->id);
        const bool followed = chosen && chosen->id == bearer->id;
        if (const auto box = line_name_box(eye, world.settings(), application.drawn(*bearer).position,
                                           *bearer, name, followed))
            each(name, *box, followed, bearer->id);
    }
}
std::optional<float> first_child_age(const Application &application);
float first_child_height(const Application &application);
std::optional<kinetra::Aabb> first_child_text(const kinetra::SceneCamera &eye, const Application &application,
                                              float age);

using WaterCorners = std::array<kinetra::Vec2, 72>;
WaterCorners water_corners(const World &world, kinetra::Vec2 center, float radius);

void draw_world(kinetra::Runtime &runtime, const Application &application, const kinetra::SceneCamera &eye,
                TerrainLook &look, const OverlayView *overlays, const HandControls *controls);

}
