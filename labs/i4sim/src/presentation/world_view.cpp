#include "i4sim/presentation/detail/world_view.h"
#include "kinetra_lab/route.h"

#include <kinetra/runtime/debug_shapes.h>
#include <kinetra/view/inspector.h>

#include <algorithm>
#include <array>
#include <span>
#include <string_view>

namespace i4sim {
namespace {
using namespace kinetra;

constexpr Color floor_color{0.13f, 0.15f, 0.18f};
constexpr Color blocked_cell_color{0.065f, 0.075f, 0.09f};
constexpr Color grid_line_color{0.3f, 0.35f, 0.4f};
/// Heatmap weight that tints a cell fully; a large mover adds 16 per corner.
constexpr float full_heat_weight = 16;
constexpr Color mover_color{.7f, .7f, .7f};
/// Held movers and movers in contact.
constexpr Color mover_alert_color{1, 0, 0};
constexpr Color selection_color{1, 1, 0};
constexpr Color blocked_producer_color{0.8f, 0.15f, 0.2f};
constexpr Color route_color{0.7f, 0.4f, 1};
constexpr Color retreat_target_color{1, 0.3f, 0.7f};
constexpr Color passing_target_color{0.3f, 1, 0.7f};
constexpr Color junction_color{0, 0.8f, 1};
constexpr Color corridor_color{0.2f, 0.5f, 1};
constexpr Color exit_reservation_color{0.6f, 1, 0};
constexpr Color border_color{1, 0.4f, 0.1f};
constexpr Color detection_color{0.25f, 0.4f, 0.6f};
/// The steering components of the FORCES layer and their result, white as in every lab, and
/// the VELOCITY layer.
constexpr Color seek_force_color{0, 1, 0}, collision_force_color{1, 0, 0}, border_force_color{1, .5f, 0},
    predictive_force_color{1, 0, 1}, result_force_color{1, 1, 1}, velocity_color{0, 1, 1};
/// The ring around the selected mover that shows where an arrow at its limit ends.
constexpr Color limit_ring_color{1, 1, 1, 0.35f};
/// The parts of AIDS, as in Demo where the colors allow: the encounter pink, the wanted
/// velocity teal, the trail light gray and what steering took pale amber.
constexpr Color encounter_color{1, 0.25f, 0.6f}, wanted_color{0.2f, 0.95f, 0.8f},
    trail_color{0.8f, 0.8f, 0.8f}, sensing_color{1, 0.85f, 0.5f};

/// Color of a producer by model: the robots have their brand colors, the manual station
/// is blue-gray.
Color producer_color(Model model) {
    switch (model) {
    case Model::kuka:
        return {.75f, .375f, 0};
    case Model::staubli:
        return {.8f, .7f, .1f};
    case Model::viper:
        return {1, 1, 1};
    default:
        return {.35f, .5f, .65f};
    }
}

/// Half the larger cell side: the radius of a producer's symbol.
float producer_radius(const Blueprint &blueprint) {
    return std::max(blueprint.cell_size.x, blueprint.cell_size.y) / 2;
}

void draw_floor(Runtime &runtime, const Simulation &simulation, const ViewLayers &layers) {
    const auto &blueprint = simulation.blueprint();
    const auto &grid = simulation.floor_plan().grid();
    const float line_width = runtime.camera.world_length(1);
    runtime.renderer().box(flip_y(blueprint.dimension / 2), blueprint.dimension / 2, 0, floor_color);
    for (int id = 0; id < grid.width() * grid.height(); ++id) {
        const auto center = flip_y(grid.center(id));
        if (grid.blocked(id))
            runtime.renderer().box(center, blueprint.cell_size / 2, 0, blocked_cell_color);
        else if (layers.shows(Layer::heatmap)) {
            const float weight = std::min(1.f, grid.weight(id) / full_heat_weight);
            runtime.renderer().box(center, blueprint.cell_size / 2, 0, {0.13f + weight * 0.6f, 0.15f, 0.2f});
        }
        if (layers.shows(Layer::grid)) {
            // The top and left edge of every cell make the grid; the floor's far edges
            // stay open.
            const auto corner = grid.center(id) - blueprint.cell_size / 2,
                       opposite = corner + blueprint.cell_size;
            runtime.renderer().line(flip_y(corner), flip_y({opposite.x, corner.y}), line_width,
                                    grid_line_color);
            runtime.renderer().line(flip_y(corner), flip_y({corner.x, opposite.y}), line_width,
                                    grid_line_color);
        }
    }
}

void draw_producers(Runtime &runtime, const Simulation &simulation) {
    const auto &blueprint = simulation.blueprint();
    const float radius = producer_radius(blueprint);
    const Vec2 extent{blueprint.mover_max_extent, blueprint.mover_max_extent};
    for (const auto &producer : simulation.production().producers()) {
        const auto &definition = producer.definition;
        const Color color = producer.blocked ? blocked_producer_color : producer_color(definition.model);
        if (definition.rectangular)
            runtime.renderer().box(flip_y(definition.position), {radius, radius}, 0, color);
        else
            runtime.renderer().circle(flip_y(definition.position), radius, color);
        // The processing place, darker, with a dot while a product is being processed.
        const auto processing = flip_y(definition.processing_position + extent / 2);
        runtime.renderer().box(processing, extent / 2, 0, {color.r * 0.4f, color.g * 0.4f, color.b * 0.4f});
        if (producer.product)
            runtime.renderer().circle(processing, radius / 4, color);
    }
}

/// Which arrows of a mover draw_mover_arrows() draws: the target arrows of PATHS, which go
/// under the movers as routes do, or the arrows of its motion, which go over them.
enum class MoverArrows { targets, motion };

/// The arrows of one mover's debug layers, from `position` (factory space). The targets: the
/// arrows of PATHS, which end at their target. The motion: the velocity as its share of SPEED,
/// the parts of FORCES as their shares of FORCE, the result widest and first, so its parts are
/// drawn inside it, and the velocity AIDS says it wants. With `start` set, only the part of
/// each that lies within `start` of the mover's center, which draw_movers() draws again over
/// the mover.
void draw_mover_arrows(Runtime &runtime, const Simulation &simulation, std::size_t index, Vec2 position,
                       const ViewLayers &layers, std::optional<float> start, MoverArrows which) {
    const auto &mover = simulation.fleet().movers[index];
    const auto &motion = simulation.motion_settings();
    const auto center = flip_y(position);
    const float reference = arrow_reference(simulation);
    const auto arrow = [&](Vec2 vector, Color color, const kinetra::ArrowStyle &style) {
        if (start)
            kinetra::draw_debug_arrow_within(runtime, center, vector, reference, *start, color, style);
        else
            kinetra::draw_debug_arrow(runtime, center, vector, reference, color, style);
    };
    // A target arrow shows a place, not a share of a limit: it is as long as the way there.
    if (which == MoverArrows::targets) {
        if (const auto target = simulation.traffic().retreat_target(index);
            target && layers.shows(Layer::retreat_targets))
            arrow(flip_y(*target - position), retreat_target_color, kinetra::velocity_arrow);
        if (const auto target = simulation.passing().target(index);
            target && layers.shows(Layer::passing_targets))
            arrow(flip_y(*target - position), passing_target_color, kinetra::velocity_arrow);
        return;
    }
    if (layers.shows(Layer::velocity))
        arrow(flip_y(kinetra::arrow_vector(mover.body.velocity, speed_per_step(motion), reference)),
              velocity_color, kinetra::velocity_arrow);
    const auto &forces = mover.forces;
    struct SteeringArrow {
        Layer layer;
        Vec2 force;
        Color color;
        const kinetra::ArrowStyle &style;
    };
    const SteeringArrow steering_arrows[]{
        {Layer::result_force, forces.acceleration, result_force_color, kinetra::result_arrow},
        {Layer::border_force, forces.border, border_force_color, kinetra::force_arrow},
        {Layer::collision_force, forces.collision, collision_force_color, kinetra::force_arrow},
        {Layer::predictive_force, forces.predictive, predictive_force_color, kinetra::force_arrow},
        {Layer::seek_force, forces.seek, seek_force_color, kinetra::force_arrow}};
    for (const auto &steering : steering_arrows)
        if (layers.shows(steering.layer))
            arrow(
                flip_y(kinetra::arrow_vector(steering.force, acceleration_limit_per_step(motion), reference)),
                steering.color, steering.style);
    if (const auto *aids = layers.shows(Layer::wanted) ? simulation.motion().aids(index) : nullptr)
        arrow(flip_y(kinetra::arrow_vector(aids->wanted, speed_per_step(motion), reference)), wanted_color,
              kinetra::velocity_arrow);
}

/// Where a mover is drawn: between its last two ticks, so motion stays even when a frame
/// runs three ticks and the next one four.
Vec2 shown_position(const Mover &mover, float blend) {
    return lerp(mover.previous_position, mover.body.position, blend);
}

/// Lines from `start` through `route` (factory space) in the route color.
void draw_route(Runtime &runtime, Vec2 start, std::span<const Vec2> route) {
    kinetra_lab::draw_route(runtime, start, route, route_color, [](Vec2 point) { return flip_y(point); });
}

/// What AIDS draws under the movers for every aided mover: its trail, what its steering
/// took, and the line to the neighbor its steering answers.
void draw_aids_under(Runtime &runtime, const Simulation &simulation, const ViewLayers &layers,
                     const MoverTrails &trails, float blend) {
    if (!layers.selected(Layer::aids))
        return;
    const auto &movers = simulation.fleet().movers;
    const float width = runtime.camera.world_length(2);
    for (std::size_t i = 0; i < movers.size(); ++i) {
        if (layers.shows(Layer::trail) && trails)
            if (const auto *trail = trails(i))
                kinetra::draw_debug_trail(runtime, *trail, trail_color, 2,
                                          [](Vec2 point) { return flip_y(point); });
        const auto *aids = simulation.motion().aids(i);
        if (!aids)
            continue;
        if (layers.shows(Layer::sensing)) {
            draw_debug_box(runtime, flip_y(aids->position), {aids->range, aids->range}, 0, sensing_color);
            draw_debug_circle(runtime, flip_y(aids->position), aids->border_range, sensing_color);
            for (const auto other : aids->movers)
                draw_debug_box(runtime, flip_y(shown_position(movers[other], blend)),
                               movers[other].body.half_extents, 0, sensing_color);
            const auto borders = simulation.floor_plan().borders();
            for (const auto border : aids->borders)
                runtime.renderer().line(flip_y(borders[border].start), flip_y(borders[border].end), 2 * width,
                                        sensing_color);
        }
        if (layers.shows(Layer::encounter) && aids->encounter)
            runtime.renderer().line(flip_y(shown_position(movers[i], blend)),
                                    flip_y(shown_position(movers[aids->encounter->neighbor], blend)), width,
                                    encounter_color);
    }
}

/// What AIDS draws over the movers: both movers of each encounter where they are predicted
/// to touch, and the seconds until then beside the aided one.
void draw_aids_over(Runtime &runtime, const Simulation &simulation, const ViewLayers &layers) {
    if (!layers.shows(Layer::encounter))
        return;
    const auto &movers = simulation.fleet().movers;
    const double steps_per_second = simulation.motion_settings().steps_per_second;
    for (std::size_t i = 0; i < movers.size(); ++i) {
        const auto *aids = simulation.motion().aids(i);
        if (!aids || !aids->encounter)
            continue;
        const auto &encounter = *aids->encounter;
        const auto half = movers[i].body.half_extents;
        draw_debug_box(runtime, flip_y(encounter.mover), half, 0, encounter_color);
        draw_debug_box(runtime, flip_y(encounter.other), movers[encounter.neighbor].body.half_extents, 0,
                       encounter_color);
        // Beside the aided mover's outline, above and to the right of it.
        const auto corner = half * runtime.camera.pixels_per_unit;
        kinetra::draw_debug_label(runtime, flip_y(encounter.mover),
                                  kinetra::inspector_number(encounter.steps / steps_per_second, 2) + " S",
                                  encounter_color, {corner.x + 3, -corner.y - 9});
    }
}

void draw_movers(Runtime &runtime, const Simulation &simulation, const ViewLayers &layers,
                 std::optional<std::size_t> selected, float blend, const MoverTrails &trails) {
    // The detection ranges, every route and the target arrows go under the movers, so none hides
    // a mover; the start of a mover's own route and target arrows is drawn over that mover
    // alone, right after it, so the movers drawn later cover it again where they overlap.
    if (layers.shows(Layer::detection)) {
        const auto &motion = simulation.motion_settings();
        for (const auto &mover : simulation.fleet().movers)
            draw_debug_circle(runtime, flip_y(shown_position(mover, blend)),
                              length(mover.body.half_extents) +
                                  speed_per_step(motion) * horizon_steps(motion),
                              detection_color);
    }
    const bool routes = layers.shows(Layer::routes);
    if (routes)
        for (const auto &mover : simulation.fleet().movers)
            draw_route(runtime, shown_position(mover, blend), mover.route.route());
    draw_aids_under(runtime, simulation, layers, trails, blend);
    for (std::size_t i = 0; i < simulation.fleet().movers.size(); ++i)
        draw_mover_arrows(runtime, simulation, i, shown_position(simulation.fleet().movers[i], blend), layers,
                          std::nullopt, MoverArrows::targets);
    for (std::size_t i = 0; i < simulation.fleet().movers.size(); ++i) {
        const auto &mover = simulation.fleet().movers[i];
        const Vec2 position = shown_position(mover, blend);
        runtime.renderer().box(flip_y(position), mover.body.half_extents, 0,
                               (mover.operator_held || mover.contacting) ? mover_alert_color : mover_color);
        const float inner = std::min(mover.body.half_extents.x, mover.body.half_extents.y);
        if (routes) {
            // Less half the line's width, so the line's edge stays on the mover.
            const auto start = kinetra::polyline_within(
                position, mover.route.route(),
                inner - runtime.camera.world_length(kinetra_lab::route_line_pixels / 2));
            draw_route(runtime, start.front(), std::span(start).subspan(1));
        }
        draw_mover_arrows(runtime, simulation, i, position, layers, inner, MoverArrows::targets);
        if (selected == i) {
            runtime.renderer().circle(flip_y(position), runtime.camera.world_length(6), selection_color);
            // Where an arrow of the selected mover ends at its limit, while one shows.
            if (layers.shows(Layer::velocity) || layers.shows(Layer::forces) || layers.shows(Layer::wanted))
                draw_debug_circle(runtime, flip_y(position), arrow_reference(simulation), limit_ring_color);
        }
        if (layers.shows(Layer::contact_shapes))
            draw_debug_box(runtime, flip_y(position), mover.body.half_extents, 0, mover_alert_color);
    }
    // The arrows of the motion go over every mover: they are short, and one that ends under a
    // neighbor would not say how it ends. Routes and target arrows stay under.
    for (std::size_t i = 0; i < simulation.fleet().movers.size(); ++i)
        draw_mover_arrows(runtime, simulation, i, shown_position(simulation.fleet().movers[i], blend), layers,
                          std::nullopt, MoverArrows::motion);
    draw_aids_over(runtime, simulation, layers);
}

void draw_zone(Runtime &runtime, const Aabb &area, Color color) {
    draw_debug_box(runtime, flip_y(area.center()), area.half_extents(), 0, color);
}

/// Junctions and corridors under traffic control, each with the exit space it reserved.
void draw_traffic_zones(Runtime &runtime, const Simulation &simulation) {
    const auto &motion = simulation.motion_settings();
    if (motion.junction_traffic)
        for (std::size_t i = 0; i < simulation.floor_plan().junction_count(); ++i) {
            draw_debug_box(runtime, flip_y(simulation.floor_plan().junction_center(i)),
                           simulation.blueprint().cell_size / 2, 0, junction_color);
            if (const auto exit = simulation.traffic().junction_exit_reservation(i))
                draw_zone(runtime, *exit, exit_reservation_color);
        }
    if (motion.corridor_traffic)
        for (std::size_t i = 0; i < simulation.floor_plan().corridor_count(); ++i) {
            draw_zone(runtime, simulation.floor_plan().corridor_bounds(i), corridor_color);
            if (const auto exit = simulation.traffic().corridor_exit_reservation(i))
                draw_zone(runtime, *exit, exit_reservation_color);
        }
}
} // namespace

std::optional<Color> layer_color(Layer layer) {
    switch (layer) {
    case Layer::grid:
        return grid_line_color;
    case Layer::detection:
        return detection_color;
    case Layer::contact_shapes:
        return mover_alert_color;
    case Layer::routes:
        return route_color;
    case Layer::retreat_targets:
        return retreat_target_color;
    case Layer::passing_targets:
        return passing_target_color;
    case Layer::seek_force:
        return seek_force_color;
    case Layer::collision_force:
        return collision_force_color;
    case Layer::border_force:
        return border_force_color;
    case Layer::predictive_force:
        return predictive_force_color;
    case Layer::velocity:
        return velocity_color;
    case Layer::result_force:
        return result_force_color;
    case Layer::walls:
        return border_color;
    case Layer::encounter:
        return encounter_color;
    case Layer::wanted:
        return wanted_color;
    case Layer::trail:
        return trail_color;
    case Layer::sensing:
        return sensing_color;
    default:
        // A tint, or several colors: the heatmap, the layers with parts and the traffic zones.
        return std::nullopt;
    }
}

namespace {
/// Registers the box around `center` (camera space) with half extents `half` as a world object.
void explain_box(kinetra::ui::Frame &frame, Vec2 center, Vec2 half, std::string_view card) {
    const std::array corners{center - half, Vec2{center.x + half.x, center.y - half.y}, center + half,
                             Vec2{center.x - half.x, center.y + half.y}};
    frame.explain_world(corners, 0, card);
}

/// The card of a mover by who chose its goal (labs/i4sim/README.md, "The objects").
std::string_view mover_card(const Mover &mover) {
    switch (mover.goal_source) {
    case GoalKind::manual:
        return "i4sim.object.mover_manual";
    case GoalKind::parking_staging:
        return "i4sim.object.mover_staging";
    case GoalKind::making_way:
        return "i4sim.object.mover_making_way";
    case GoalKind::automatic:
        break;
    }
    return "i4sim.object.mover";
}
} // namespace

void explain_world(kinetra::ui::Frame &frame, const Simulation &simulation) {
    const auto &blueprint = simulation.blueprint();
    const auto &grid = simulation.floor_plan().grid();
    explain_box(frame, flip_y(blueprint.dimension / 2), blueprint.dimension / 2, "i4sim.object.floor");
    for (int id = 0; id < grid.width() * grid.height(); ++id)
        if (grid.blocked(id))
            explain_box(frame, flip_y(grid.center(id)), blueprint.cell_size / 2, "i4sim.object.blocked_cell");
    const float radius = producer_radius(blueprint);
    const Vec2 extent{blueprint.mover_max_extent, blueprint.mover_max_extent};
    for (const auto &producer : simulation.production().producers()) {
        const auto &definition = producer.definition;
        // Drawn after the symbol, so it lies on top where they overlap.
        if (definition.rectangular)
            explain_box(frame, flip_y(definition.position), {radius, radius}, "i4sim.object.producer");
        else {
            const std::array center{flip_y(definition.position)};
            frame.explain_world(center, radius, "i4sim.object.producer");
        }
        explain_box(frame, flip_y(definition.processing_position + extent / 2), extent / 2,
                    "i4sim.object.processing");
    }
    const float blend = float(simulation.interpolation());
    for (const auto &mover : simulation.fleet().movers)
        explain_box(frame, flip_y(shown_position(mover, blend)), mover.body.half_extents, mover_card(mover));
}

void draw_world(Runtime &runtime, const Simulation &simulation, const ViewLayers &layers,
                std::optional<std::size_t> selected_mover, const MoverTrails &trails) {
    const float blend = float(simulation.interpolation());
    draw_floor(runtime, simulation, layers);
    draw_producers(runtime, simulation);
    draw_movers(runtime, simulation, layers, selected_mover, blend, trails);
    if (layers.shows(Layer::traffic_zones))
        draw_traffic_zones(runtime, simulation);
    if (layers.shows(Layer::walls))
        for (const auto &segment : simulation.floor_plan().borders())
            runtime.renderer().line(flip_y(segment.start), flip_y(segment.end),
                                    runtime.camera.world_length(2), border_color);
    // Names in screen space above their bodies, each moved up until it is clear of the
    // earlier ones, so dense parking rows stay readable. Kinetra's defaults are i4sim's look.
    DebugLabels labels(runtime);
    for (const auto &mover : simulation.fleet().movers)
        labels.add(mover.definition.id, flip_y(shown_position(mover, blend)));
    for (const auto &producer : simulation.production().producers())
        labels.add(producer.definition.id, flip_y(producer.definition.position));
}
} // namespace i4sim
