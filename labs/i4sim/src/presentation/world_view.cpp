#include "i4sim/presentation/detail/world_view.h"
#include "i4sim/control/picking.h"
#include "kinetra_lab/route.h"

#include <kinetra/runtime/debug_shapes.h>
#include <kinetra/runtime/effects.h>
#include <kinetra/runtime/scene.h>
#include <kinetra/runtime/solids.h>
#include <kinetra/simulation/math3.h>
#include <kinetra/view/color_vision.h>
#include <kinetra/view/inspector.h>

#include <algorithm>
#include <array>
#include <ranges>
#include <span>
#include <string_view>

namespace i4sim {
namespace {
using namespace kinetra;

constexpr Color floor_color = plan_color::floor, blocked_cell_color = plan_color::blocked_cell,
                grid_line_color = plan_color::grid_line;
constexpr int fade_steps = 32;
constexpr float soonest_strength = 0.8f, latest_strength = 0.2f;
constexpr float stop_shade = 0.4f;
constexpr Color mover_alert_color = mover_color::alert;
constexpr Color selection_color = mover_color::selection;
constexpr Color blocked_producer_color = producer_color::blocked;
constexpr Color route_color = target_color::route, retreat_target_color = target_color::retreat,
                passing_target_color = target_color::passing;
constexpr Color junction_color = traffic_color::junction, corridor_color = traffic_color::corridor,
                exit_reservation_color = traffic_color::exit_reservation;
constexpr Color border_color = plan_color::border;
constexpr Color detection_color{0.25f, 0.4f, 0.6f};
constexpr Color seek_force_color = force_color::seek, collision_force_color = force_color::collision,
                border_force_color = force_color::border, predictive_force_color = force_color::predictive,
                result_force_color = force_color::result, velocity_color = force_color::velocity;
constexpr Color limit_ring_color{1, 1, 1, 0.35f};
constexpr Color encounter_color = aid_color::encounter, wanted_color = aid_color::wanted,
                trail_color = aid_color::trail, sensing_color = aid_color::sensing;
constexpr Color heat_color = force_color::categories[0];

float producer_radius(const Blueprint &blueprint) {
    return std::max(blueprint.cell_size.x, blueprint.cell_size.y) / 2;
}

struct Run {
    bool floor, solids, over;
    bool all() const { return floor && solids && over; }
};

std::span<const Run> drawing_runs(SceneView view) {
    static constexpr std::array in_order{Run{true, true, true}};
    static constexpr std::array by_height{Run{true, false, false}, Run{false, true, false},
                                          Run{false, false, true}};
    if (view.mode == ViewMode::flat)
        return in_order;
    return by_height;
}

SolidHeight standing(const Simulation &simulation, float share) {
    return {0, solid_height(simulation.blueprint(), share)};
}

SolidHeight on_blocked_cell(const Simulation &simulation, float share) {
    const float base = standing(simulation, solid_share::blocked_cell).height;
    return {base, standing(simulation, share).height - base};
}

void draw_floor(Runtime &runtime, const Simulation &simulation, const ViewLayers &layers, Run run) {
    if (!run.floor && !run.solids)
        return;
    const auto &blueprint = simulation.blueprint();
    const auto &grid = simulation.floor_plan().grid();
    const float line_width = runtime.camera.world_length(1);
    if (run.floor)
        runtime.renderer().box(flip_y(blueprint.dimension / 2), blueprint.dimension / 2, 0, floor_color);
    for (int id = 0; id < grid.width() * grid.height(); ++id) {
        const auto center = flip_y(grid.center(id));
        if (run.solids && grid.blocked(id))
            runtime.solids().box(center, blueprint.cell_size / 2, 0,
                                 standing(simulation, solid_share::blocked_cell), blocked_cell_color);
        if (!run.floor)
            continue;
        if (layers.shows(Layer::grid)) {
            const auto corner = grid.center(id) - blueprint.cell_size / 2,
                       opposite = corner + blueprint.cell_size;
            runtime.renderer().line(flip_y(corner), flip_y({opposite.x, corner.y}), line_width,
                                    grid_line_color);
            runtime.renderer().line(flip_y(corner), flip_y({corner.x, opposite.y}), line_width,
                                    grid_line_color);
        }
    }
}

constexpr int barrier_stripes = 5;
constexpr float hatch_pixels = 2;
constexpr float rush_frame_pixels = 4;
constexpr float chevron_pixels = 7;

void draw_barrier(Runtime &runtime, const Simulation &simulation, const Barrier &barrier, Run run) {
    const Vec2 from = barrier.from, to = barrier.to;
    const float width = runtime.camera.world_length(barrier_pixels);
    const auto rise = standing(simulation, solid_share::barrier);
    const Vec2 stripe = (to - from) / float(barrier_stripes);
    const auto stand = [&](int i, Color color) {
        runtime.solids().line(flip_y(from + stripe * float(i)), flip_y(from + stripe * float(i + 1)), width,
                              rise, color);
    };
    if (run.all())
        runtime.renderer().line(flip_y(from), flip_y(to), width, world_background);
    else
        for (int i = 1; i < barrier_stripes; i += 2)
            stand(i, world_background);
    for (int i = 0; i < barrier_stripes; i += 2)
        stand(i, disruption_color::barrier);
}

void draw_closed_aisles(Runtime &runtime, const Simulation &simulation, Run run) {
    if (!run.floor && !run.solids)
        return;
    const auto &floor = simulation.floor_plan();
    const auto &grid = floor.grid();
    const Vec2 half = simulation.blueprint().cell_size / 2;
    const float hatch = runtime.camera.world_length(hatch_pixels);
    for (const int origin : floor.closed_aisles()) {
        for (const int cell : floor.aisle_cells(origin)) {
            if (!run.floor)
                break;
            const Vec2 center = grid.center(cell);
            runtime.renderer().box(flip_y(center), half, 0, blocked_cell_color);
            runtime.renderer().line(flip_y(center - half), flip_y(center + half), hatch,
                                    disruption_color::closed);
            runtime.renderer().line(flip_y({center.x - half.x, center.y}),
                                    flip_y({center.x, center.y + half.y}), hatch, disruption_color::closed);
            runtime.renderer().line(flip_y({center.x, center.y - half.y}),
                                    flip_y({center.x + half.x, center.y}), hatch, disruption_color::closed);
        }
        if (run.solids)
            for (const auto &barrier : aisle_barriers(floor, origin))
                draw_barrier(runtime, simulation, barrier, run);
    }
}

void draw_rush(Runtime &runtime, Vec2 position, Vec2 half_extents) {
    const float frame = runtime.camera.world_length(rush_frame_pixels);
    const Vec2 outer = half_extents + Vec2{frame, frame} * 1.5f;
    draw_debug_box(runtime, flip_y(position), outer, 0, disruption_color::rush);
    draw_debug_box(runtime, flip_y(position), outer - Vec2{frame, frame} / 2, 0, disruption_color::rush);
    const float size = runtime.camera.world_length(chevron_pixels);
    for (const float step : {0.f, 1.f}) {
        const Vec2 tip{position.x, position.y - outer.y - size * (1 + step)};
        const std::array chevron{flip_y(tip), flip_y(tip + Vec2{-size, size}),
                                 flip_y(tip + Vec2{size, size})};
        runtime.renderer().polygon(chevron, disruption_color::rush);
    }
}

void draw_producers(Runtime &runtime, const Simulation &simulation, Run run) {
    if (!run.floor && !run.solids)
        return;
    const auto &blueprint = simulation.blueprint();
    const float radius = producer_radius(blueprint);
    const Vec2 extent{blueprint.mover_max_extent, blueprint.mover_max_extent};
    for (const auto &producer : simulation.production().producers()) {
        const auto &definition = producer.definition;
        const Color color = producer.blocked ? blocked_producer_color : station_color(definition.model);
        const auto rise = on_blocked_cell(simulation, solid_share::producer);
        if (run.solids && definition.rectangular)
            runtime.solids().box(flip_y(definition.position), {radius, radius}, 0, rise, color);
        else if (run.solids)
            runtime.solids().circle(flip_y(definition.position), radius, rise, color);
        const auto processing = flip_y(definition.processing_position + extent / 2);
        if (run.floor)
            runtime.renderer().box(processing, extent / 2, 0, stop_color(color));
        if (run.solids && producer.product)
            runtime.solids().circle(processing, radius / 4, standing(simulation, solid_share::product),
                                    color);
    }
}

enum class MoverArrows { targets, motion };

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

Color moment_color(FeedbackMoment moment) {
    switch (moment) {
    case FeedbackMoment::blocked:
        return feedback_color::blocked;
    case FeedbackMoment::freed:
        return feedback_color::freed;
    case FeedbackMoment::order_done:
        break;
    }
    return feedback_color::order_done;
}

Vec2 shown_position(const Mover &mover, float blend) {
    return lerp(mover.previous_position, mover.body.position, blend);
}

void draw_route(Runtime &runtime, Vec2 start, std::span<const Vec2> route) {
    kinetra_lab::draw_route(runtime, start, route, route_color, [](Vec2 point) { return flip_y(point); });
}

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

void draw_encounters(Runtime &runtime, const Simulation &simulation, const SceneCamera &eye) {
    const auto &movers = simulation.fleet().movers;
    const double steps_per_second = simulation.motion_settings().steps_per_second;
    for (std::size_t i = 0; i < movers.size(); ++i) {
        const auto *aids = simulation.motion().aids(i);
        if (!aids || !aids->encounter)
            continue;
        const auto &encounter = *aids->encounter;
        const auto half = movers[i].body.half_extents;
        {
            const auto scene = runtime.scene(eye.view());
            draw_debug_box(runtime, flip_y(encounter.mover), half, 0, encounter_color);
            draw_debug_box(runtime, flip_y(encounter.other), movers[encounter.neighbor].body.half_extents, 0,
                           encounter_color);
        }
        const Vec3 met = at_height(flip_y(encounter.mover), 0);
        const auto corner = half * eye.pixels_per_unit(met);
        kinetra::draw_debug_label(runtime, eye, met,
                                  kinetra::inspector_number(encounter.steps / steps_per_second, 2) + " S",
                                  encounter_color, {corner.x + 3, -corner.y - 9});
    }
}

bool alerted(const Mover &mover) {
    return mover.operator_held || mover.contacting;
}

SolidHeight mover_rise(const Runtime &runtime, const Simulation &simulation, const Mover &mover) {
    auto rise = standing(simulation, solid_share::mover);
    if (alerted(mover))
        rise.height +=
            distinct_height_in_view_heights * runtime.camera.world_length(runtime.camera.viewport.y);
    return rise;
}

void draw_mover(Runtime &runtime, const Simulation &simulation, const Mover &mover, Vec2 position) {
    runtime.solids().box(flip_y(position), mover.body.half_extents, 0, mover_rise(runtime, simulation, mover),
                         alerted(mover) ? mover_alert_color : mover_color::normal);
}

void draw_over_mover(Runtime &runtime, const Simulation &simulation, const ViewLayers &layers,
                     std::size_t index, bool selected, Vec2 position, bool flat) {
    const auto &mover = simulation.fleet().movers[index];
    const auto on_top = runtime.raised(mover_rise(runtime, simulation, mover).top());
    const float inner = std::min(mover.body.half_extents.x, mover.body.half_extents.y);
    if (layers.shows(Layer::routes)) {
        const auto start =
            kinetra::polyline_within(position, mover.route.route(),
                                     inner - runtime.camera.world_length(kinetra_lab::route_line_pixels / 2));
        draw_route(runtime, start.front(), std::span(start).subspan(1));
    }
    draw_mover_arrows(runtime, simulation, index, position, layers,
                      flat ? std::optional{inner} : std::nullopt, MoverArrows::targets);
    if (selected) {
        runtime.renderer().circle(flip_y(position), runtime.camera.world_length(6), selection_color);
        if (layers.shows(Layer::velocity) || layers.shows(Layer::forces) || layers.shows(Layer::wanted))
            draw_debug_circle(runtime, flip_y(position), arrow_reference(simulation), limit_ring_color);
    }
    if (mover.product && simulation.production().rushed(*mover.product))
        draw_rush(runtime, position, mover.body.half_extents);
    if (layers.shows(Layer::contact_shapes))
        draw_debug_box(runtime, flip_y(position), mover.body.half_extents, 0, mover_alert_color);
}

void draw_reservations(Runtime &runtime, const Simulation &simulation) {
    const auto bands = reservation_bands(simulation);
    for (const auto &stretch : bands.stretches) {
        auto outline = reserved_outline(simulation, stretch);
        for (Vec2 &point : std::span(outline.points).first(outline.count))
            point = flip_y(point);
        runtime.renderer().polygon(outline.core(), reservation_color(stretch.mover, stretch.ahead));
    }
    for (const auto &end : bands.ends)
        draw_debug_box(runtime, flip_y(end.position), simulation.fleet().movers[end.mover].body.half_extents,
                       0, reservation_color(end.mover));
}

void draw_under_movers(Runtime &runtime, const Simulation &simulation, const ViewLayers &layers, float blend,
                       const MoverTrails &trails, bool flat) {
    const auto &movers = simulation.fleet().movers;
    if (layers.shows(Layer::reservations))
        draw_reservations(runtime, simulation);
    if (layers.shows(Layer::detection)) {
        const auto &motion = simulation.motion_settings();
        for (const auto &mover : movers)
            draw_debug_circle(runtime, flip_y(shown_position(mover, blend)),
                              length(mover.body.half_extents) +
                                  speed_per_step(motion) * horizon_steps(motion),
                              detection_color);
    }
    if (layers.shows(Layer::routes))
        for (const auto &mover : movers)
            draw_route(runtime, shown_position(mover, blend), mover.route.route());
    draw_aids_under(runtime, simulation, layers, trails, blend);
    if (flat)
        for (std::size_t i = 0; i < movers.size(); ++i)
            draw_mover_arrows(runtime, simulation, i, shown_position(movers[i], blend), layers, std::nullopt,
                              MoverArrows::targets);
}

void draw_movers(Runtime &runtime, const Simulation &simulation, const ViewLayers &layers,
                 std::optional<std::size_t> selected, float blend, const MoverTrails &trails, Run run) {
    const auto &movers = simulation.fleet().movers;
    if (run.floor)
        draw_under_movers(runtime, simulation, layers, blend, trails, run.all());
    for (std::size_t i = 0; i < movers.size(); ++i) {
        const Vec2 position = shown_position(movers[i], blend);
        if (run.solids)
            draw_mover(runtime, simulation, movers[i], position);
        if (run.over)
            draw_over_mover(runtime, simulation, layers, i, selected == i, position, run.all());
    }
    if (run.over)
        for (std::size_t i = 0; i < movers.size(); ++i) {
            const auto on_top = runtime.raised(mover_rise(runtime, simulation, movers[i]).top());
            draw_mover_arrows(runtime, simulation, i, shown_position(movers[i], blend), layers, std::nullopt,
                              MoverArrows::motion);
        }
}

void draw_zone(Runtime &runtime, const Aabb &area, Color color) {
    draw_debug_box(runtime, flip_y(area.center()), area.half_extents(), 0, color);
}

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
}

Color station_color(Model model) {
    switch (model) {
    case Model::kuka:
        return producer_color::kuka;
    case Model::staubli:
        return producer_color::staubli;
    case Model::viper:
        return producer_color::viper;
    default:
        return producer_color::manual;
    }
}

Color stop_color(Color station) {
    return {station.r * stop_shade, station.g * stop_shade, station.b * stop_shade};
}

void draw_selected_aisle(Runtime &runtime, const Simulation &simulation, int origin, SceneView view) {
    const auto scene = runtime.scene(view);
    const auto bounds = simulation.floor_plan().aisle_bounds(origin);
    const float ring = runtime.camera.world_length(3);
    draw_debug_box(runtime, flip_y(bounds.center()), bounds.half_extents() + Vec2{ring, ring}, 0,
                   selection_color);
}

ReservationBands reservation_bands(const Simulation &simulation) {
    ReservationBands bands;
    if (!plans_drive(simulation.motion_settings()))
        return bands;
    const auto &planning = simulation.planning();
    const auto plans = planning.plans();
    const double now = simulation.shown_time(), fade_step = planning.times().horizon / fade_steps;
    for (int step = fade_steps - 1; step >= 0; --step) {
        const double begin = now + step * fade_step, end = begin + fade_step;
        for (std::size_t mover = 0; mover < plans.size(); ++mover) {
            if (!plans[mover].moving)
                continue;
            for (const auto &segment : plans[mover].claimed | std::views::reverse) {
                const double from = std::max(begin, segment.start), to = std::min(end, segment.end);
                if (segment.from != segment.to && from < to)
                    bands.stretches.push_back({mover, float(step) / (fade_steps - 1),
                                               position_at(segment, from), position_at(segment, to)});
            }
        }
    }
    for (std::size_t mover = 0; mover < plans.size(); ++mover)
        if (plans[mover].moving)
            bands.ends.push_back({mover, plans[mover].claimed.back().to});
    return bands;
}

ConvexShape reserved_outline(const Simulation &simulation, const ReservedStretch &stretch) {
    const auto &shape = simulation.planning().plans()[stretch.mover].shape.shape;
    std::vector<Vec2> corners;
    for (const Vec2 place : {stretch.from, stretch.to})
        for (const Vec2 corner : shape.core())
            corners.push_back(place + corner);
    return convex_hull(corners);
}

Color reservation_color(std::size_t mover) {
    constexpr auto colors = ui::default_theme().colors.categories;
    return colors[mover % colors.size()];
}

Color reservation_color(std::size_t mover, float ahead) {
    return mix_perceptual(floor_color, reservation_color(mover),
                          lerp(soonest_strength, latest_strength, ahead));
}

Color heatmap_color(float share) {
    return kinetra::mix_perceptual(floor_color, heat_color, share);
}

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
        return std::nullopt;
    }
}

namespace {
void explain_box(kinetra::ui::Frame &frame, Vec2 center, Vec2 half, std::string_view card,
                 SolidHeight rise = {}) {
    const std::array corners{center - half, Vec2{center.x + half.x, center.y - half.y}, center + half,
                             Vec2{center.x - half.x, center.y + half.y}};
    frame.explain_world(corners, 0, rise, card);
}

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
}

void explain_world(kinetra::ui::Frame &frame, const Simulation &simulation, const SceneCamera &eye) {
    const auto &blueprint = simulation.blueprint();
    const auto &grid = simulation.floor_plan().grid();
    explain_box(frame, flip_y(blueprint.dimension / 2), blueprint.dimension / 2, "i4sim.object.floor");
    for (int id = 0; id < grid.width() * grid.height(); ++id)
        if (grid.blocked(id))
            explain_box(frame, flip_y(grid.center(id)), blueprint.cell_size / 2, "i4sim.object.blocked_cell",
                        standing(simulation, solid_share::blocked_cell));
    const float half_barrier = eye.camera().world_length(barrier_pixels) / 2;
    for (const int origin : simulation.floor_plan().closed_aisles()) {
        const auto bounds = simulation.floor_plan().aisle_bounds(origin);
        explain_box(frame, flip_y(bounds.center()), bounds.half_extents(), "i4sim.object.closed_aisle");
        if (eye.view().mode == ViewMode::flat)
            continue;
        for (const auto &[from, to] : aisle_barriers(simulation.floor_plan(), origin)) {
            const Vec2 rim = to.x > from.x ? Vec2{0, half_barrier} : Vec2{half_barrier, 0};
            explain_box(frame, flip_y((from + to) / 2), (to - from) / 2 + rim, "i4sim.object.closed_aisle",
                        standing(simulation, solid_share::barrier));
        }
    }
    const float radius = producer_radius(blueprint);
    const Vec2 extent{blueprint.mover_max_extent, blueprint.mover_max_extent};
    for (const auto &producer : simulation.production().producers()) {
        const auto &definition = producer.definition;
        const auto rise = on_blocked_cell(simulation, solid_share::producer);
        if (definition.rectangular)
            explain_box(frame, flip_y(definition.position), {radius, radius}, "i4sim.object.producer", rise);
        else {
            const std::array center{flip_y(definition.position)};
            frame.explain_world(center, radius, rise, "i4sim.object.producer");
        }
        explain_box(frame, flip_y(definition.processing_position + extent / 2), extent / 2,
                    "i4sim.object.processing");
    }
    const float blend = float(simulation.interpolation());
    for (const auto &mover : simulation.fleet().movers)
        explain_box(frame, flip_y(shown_position(mover, blend)), mover.body.half_extents,
                    mover.product && simulation.production().rushed(*mover.product)
                        ? "i4sim.object.mover_rush"
                        : mover_card(mover),
                    standing(simulation, solid_share::mover));
}

void draw_world(Runtime &runtime, const Simulation &simulation, const ViewLayers &layers,
                std::optional<std::size_t> selected_mover, const MoverTrails &trails, SceneView view) {
    draw_world(runtime, simulation, layers, selected_mover, float(simulation.interpolation()), trails, view);
}

void draw_world(Runtime &runtime, const Simulation &simulation, const ViewLayers &layers,
                std::optional<std::size_t> selected_mover, float blend, const MoverTrails &trails,
                SceneView view) {
    const SceneCamera eye{runtime.camera, view};
    {
        const auto scene = runtime.scene(view);
        for (const Run run : drawing_runs(view)) {
            draw_floor(runtime, simulation, layers, run);
            draw_closed_aisles(runtime, simulation, run);
            draw_producers(runtime, simulation, run);
            draw_movers(runtime, simulation, layers, selected_mover, blend, trails, run);
        }
    }
    if (layers.shows(Layer::encounter))
        draw_encounters(runtime, simulation, eye);
    if (layers.shows(Layer::traffic_zones) || layers.shows(Layer::walls)) {
        const auto scene = runtime.scene(view);
        if (layers.shows(Layer::traffic_zones))
            draw_traffic_zones(runtime, simulation);
        if (layers.shows(Layer::walls)) {
            const auto on_top =
                runtime.raised(solid_height(simulation.blueprint(), solid_share::blocked_cell));
            for (const auto &segment : simulation.floor_plan().borders())
                runtime.renderer().line(flip_y(segment.start), flip_y(segment.end),
                                        runtime.camera.world_length(2), border_color);
        }
    }
    const float mover_top = solid_height(simulation.blueprint(), solid_share::mover),
                producer_top = solid_height(simulation.blueprint(), solid_share::producer);
    DebugLabels labels(runtime);
    for (const auto &mover : simulation.fleet().movers)
        labels.add(mover.definition.id, eye, at_height(flip_y(shown_position(mover, blend)), mover_top));
    for (const auto &producer : simulation.production().producers())
        labels.add(producer.definition.id, eye,
                   at_height(flip_y(producer.definition.position), producer_top));
}

void draw_feedback(Runtime &runtime, const Simulation &simulation, const Feedback &feedback, SceneView view) {
    const auto scene = runtime.scene(view);
    const auto &movers = simulation.fleet().movers;
    const auto blend = float(simulation.interpolation());
    for (const auto &ring : feedback.rings()) {
        if (ring.mover >= movers.size())
            continue;
        const auto &mover = movers[ring.mover];
        const auto on_top = runtime.raised(mover_rise(runtime, simulation, mover).top());
        draw_pulse_ring(runtime, flip_y(shown_position(mover, blend)), length(mover.body.half_extents),
                        ring.pulse, moment_color(ring.moment));
    }
}
}
