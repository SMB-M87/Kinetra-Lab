#include "evo/application.h"
#include "evo/configuration.h"

#include "kinetra_lab/debug.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>
#include <string>
#include <utility>

namespace evo {
namespace {
/// Logical pixels kept free around the meadow, and below it for the statistics and the graph.
constexpr float fit_margin = 24, fit_footer = 96;
/// The camera zooms out to half the fit and in to this many pixels per unit.
constexpr float closest_zoom = 120;
/// A click selects the nearest creature within this many body radii.
constexpr float select_radii = 3;
/// The gait's wheel, in body radii: a stride of 2 pi times this, near four radii.
constexpr float gait_radii = 0.6f;
} // namespace

float gait_radius(const Body &body, float creature_radius) {
    return gait_radii * creature_radius * body.size;
}

float gait_advance(float phase, float distance, float radius) {
    // A body at rest keeps its phase, and a paused frame costs no wrap.
    if (distance == 0)
        return phase;
    return kinetra::wrapped_angle(phase + distance / radius);
}

float lean_of(float lateral_acceleration, float largest_push) {
    return std::clamp(lateral_acceleration / largest_push, -1.f, 1.f);
}

float swing_of(float angular_velocity, float turn_rate) {
    return std::clamp(angular_velocity / turn_rate, -1.f, 1.f);
}

Pose posed(const Creature &creature, const WorldSettings &settings, const Pose *tick_before,
           kinetra::Vec2 velocity_before) {
    Pose pose{creature.position, creature.facing};
    const auto scale = scale_of(creature.body);
    // Its largest push and its turn rate at rest, as World::move_body() takes them.
    const float push = settings.max_acceleration * scale.forward, rate = settings.turn_rate * scale.turn_rate;
    float lateral = 0, angular = 0;
    if (settings.movement == Movement::body) {
        angular = creature.angular_velocity;
        lateral = kinetra::length(creature.velocity) * angular;
    } else if (tick_before) {
        const auto left = kinetra::perpendicular(creature.facing);
        lateral = kinetra::dot(creature.velocity - velocity_before, left) / settings.tick_seconds;
        // The sine of the angle it turned, which is the angle for the small turns of one tick.
        angular = kinetra::cross(tick_before->facing, creature.facing) / settings.tick_seconds;
    }
    pose.lean = lean_of(lateral, push);
    pose.swing = swing_of(angular, rate);
    return pose;
}

kinetra::Aabb camera_view(const kinetra::Camera2D &camera) {
    return {camera.screen_to_world({0, camera.viewport.y}), camera.screen_to_world({camera.viewport.x, 0})};
}

Application::Application(std::uint32_t seed, std::vector<Founder> founders, const WorldSettings &settings)
    : seed_(seed), founders_(std::move(founders)), settings_(settings), world_(settings_, seed_, founders_) {
    sample();
    turn_minute();
}

Application::Application(World world)
    : seed_(world.seed()), founders_(world.founders().begin(), world.founders().end()),
      settings_(world.settings()), began_(world), world_(std::move(world)) {
    sample();
    turn_minute();
}

float Application::fit_zoom(kinetra::Vec2 viewport) const {
    const auto bounds = world_.bounds();
    const auto size = bounds.max - bounds.min;
    const float across = std::max(1.f, viewport.x - 2 * fit_margin) / size.x;
    const float down = std::max(1.f, viewport.y - fit_margin - fit_footer) / size.y;
    return std::min(across, down);
}

std::string creature_name(std::string_view text) {
    constexpr std::size_t limit = 24;
    std::string name;
    name.reserve(std::min(text.size(), limit));
    for (const char c : text) {
        if (name.size() == limit)
            break;
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == ' ' ||
            c == '-')
            name.push_back(c);
    }
    return name;
}

const Creature *Application::selected() const {
    if (!selected_)
        return nullptr;
    for (const auto &creature : world_.creatures())
        if (creature.id == *selected_)
            return &creature;
    return nullptr;
}

std::string_view Application::name_of(std::uint32_t id) const {
    const auto found = names_.find(id);
    return found == names_.end() ? std::string_view{} : std::string_view{found->second};
}

std::string_view Application::selected_name() const {
    if (selected_) {
        const auto found = names_.find(*selected_);
        if (found != names_.end())
            return found->second;
    }
    return {};
}

void Application::rename_selected(std::string_view text) {
    const auto *creature = selected();
    if (!creature)
        return;
    const auto name = creature_name(text);
    const auto start = name.find_first_not_of(' ');
    if (start == std::string::npos)
        names_.erase(creature->id);
    else
        names_.insert_or_assign(creature->id, name.substr(start, name.find_last_not_of(' ') - start + 1));
}

void Application::follow(std::uint32_t id) {
    following_line_ = false;
    selected_.reset();
    for (const auto &creature : world_.creatures())
        if (creature.id == id)
            selected_ = id;
    camera_locked_ = selected_.has_value();
}

namespace {
/// The names the camera gives at a hand-over (Application::one_line()), in turn; past the
/// last, they start again with a number: TOLA 2.
constexpr std::array<std::string_view, 8> hand_over_names{"TOLA", "KAI", "MIRA", "ODE",
                                                          "SAGE", "IVO", "LUMA", "REN"};
} // namespace

bool Application::one_line() const {
    return configuration_of(world_.settings()) == Configuration::one_line;
}

void Application::take_up_line(kinetra::Camera2D &camera) {
    if (line_taken_ || !one_line() || world_.creatures().empty())
        return;
    line_taken_ = true;
    const auto &founder = world_.creatures().front();
    line_founder_ = founder.id;
    follow(founder.id);
    following_line_ = true;
    line_name_ = evo::line_name(seed_);
    names_.insert_or_assign(founder.id, std::string(line_name_));
    camera.pixels_per_unit = line_zoom;
    camera.position = founder.position;
    zoom.observe(camera);
}

void Application::find_first_child() {
    if (first_child_ || world_.tally().births == 0)
        return;
    for (const auto &creature : world_.creatures())
        if (creature.parent == line_founder_ && creature.id != line_founder_) {
            first_child_ = Birth{creature.id, creature.position, world_.ticks()};
            names_.try_emplace(creature.id, "BO");
            return;
        }
}

void Application::follow_line() {
    if (!line_taken_)
        return;
    if (!following_line_ || selected())
        return;
    // The followed creature died: the oldest living grazer takes the camera, the first born
    // among equals.
    const Creature *oldest = nullptr;
    for (const auto &creature : world_.creatures())
        if (creature.role == Role::grazer && (!oldest || creature.age > oldest->age))
            oldest = &creature;
    if (!oldest) {
        following_line_ = false;
        return;
    }
    selected_ = oldest->id;
    camera_locked_ = true;
    if (!names_.contains(oldest->id)) {
        const auto round = hand_overs_ / hand_over_names.size();
        std::string name(hand_over_names[hand_overs_ % hand_over_names.size()]);
        if (round > 0)
            name += " " + std::to_string(round + 1);
        names_.emplace(oldest->id, std::move(name));
        ++hand_overs_;
    }
}

void Application::select(kinetra::Vec2 point) {
    following_line_ = false;
    selected_.reset();
    float nearest = settings_.creature_radius * select_radii;
    for (const auto &creature : world_.creatures()) {
        const float away = kinetra::distance(creature.position, point);
        if (away < nearest) {
            nearest = away;
            selected_ = creature.id;
        }
    }
    camera_locked_ = selected_.has_value();
}

void Application::sample() {
    const auto count = census(world_);
    if (history_.size() == history_limit)
        history_.erase(history_.begin());
    history_.push_back(
        {static_cast<std::uint16_t>(std::min<std::size_t>(count.population, 0xffff)), count.mean_generation,
         static_cast<std::uint16_t>(std::min<std::size_t>(count.hunters, 0xffff)), world_.tally().births,
         world_.tally().starved + world_.tally().aged + world_.tally().caught});
    next_sample_tick_ = world_.ticks() + real_time_ups;
}

void Application::restart() {
    if (began_) {
        world_ = *began_;
    } else {
        ++seed_;
        world_ = World(settings_, seed_, founders_);
    }
    clear_selection();
    territory_.clear();
    return_to_overview_ = false;
    names_.clear();
    ladder_.clear();
    line_taken_ = false;
    line_name_ = {};
    following_line_ = false;
    first_child_.reset();
    hand_overs_ = 0;
    trail_starts_.clear();
    previous_.clear();
    older_.clear();
    previous_tick_.reset();
    older_tick_.reset();
    gait_.clear();
    fire_lit_by_hand_.reset();
    history_.clear();
    minute_start_.reset();
    minute_flows_.reset();
    fitted_ = false;
    clusters_.clear();
    next_cluster_tick_ = 0;
    next_cluster_ = 0;
    sample();
    turn_minute();
}

std::optional<kinetra::Vec2> Application::jump_target(const Commands &commands) {
    // The map's point wins over a jump in the same frame: it is where the user pointed.
    if (commands.look_at)
        return commands.look_at;
    if (!commands.next_cluster || clusters_.empty())
        return std::nullopt;
    // The place walks on through recomputations, so repeated jumps visit the groups in turn
    // instead of returning to the largest whenever the groups are found again.
    const auto &cluster = clusters_[next_cluster_ % clusters_.size()];
    next_cluster_ = next_cluster_ % clusters_.size() + 1;
    return cluster.center;
}

void Application::turn_minute() {
    const auto *plants = world_.plants();
    const auto minute = std::uint64_t{60} * static_cast<std::uint64_t>(ticks_per_second(world_.settings()));
    if (!plants || minute == 0 || world_.ticks() % minute != 0)
        return;
    if (minute_start_) {
        MinuteFlows flows{.minute = world_.ticks() / minute,
                          .flows = flows_between(*minute_start_, plants->ledger())};
        for (const auto &creature : world_.creatures())
            (creature.role == Role::hunter ? flows.hunters : flows.grazers) += creature.energy;
        minute_flows_ = flows;
    }
    minute_start_ = plants->ledger();
}

std::optional<kinetra::Vec2> Application::trail_start(std::uint32_t id) const {
    // Creatures are kept oldest first, and a newer one has a higher id.
    const auto found =
        std::ranges::lower_bound(trail_starts_, id, {}, [](const auto &start) { return start.first; });
    if (found == trail_starts_.end() || found->first != id)
        return std::nullopt;
    return found->second;
}

namespace {
/// `creature` drawn between `before`, its pose a tick before the last if it had one, and `now`,
/// its pose with its lean and swing (posed()), at `share` (Application::drawn()).
Pose blend(const Pose &now, const Pose *before, float share) {
    if (!before || share >= 1)
        return now;
    const auto facing = kinetra::normalized(kinetra::lerp(before->facing, now.facing, share));
    // Lean and swing blend together, as the two parts of one vector.
    const auto turning = kinetra::lerp({before->lean, before->swing}, {now.lean, now.swing}, share);
    // A facing that turned half round in one tick blends through zero: it shows the new one.
    return {kinetra::lerp(before->position, now.position, share),
            facing == kinetra::Vec2{} ? now.facing : facing, turning.x, turning.y};
}

/// The entry of `id` in `list`, ordered by id, or none.
template <typename List> auto *entry_of(List &list, std::uint32_t id) {
    const auto found = std::ranges::lower_bound(list, id, {}, [](const auto &earlier) { return earlier.id; });
    return found != list.end() && found->id == id ? &*found : nullptr;
}
} // namespace

Pose Application::drawn(const Creature &creature) const {
    // Creatures are kept oldest first, and a newer one has a higher id.
    const auto *earlier = entry_of(previous_, creature.id);
    // Glide's lean and swing need its pose exactly a tick before.
    const bool tick_before = earlier && previous_tick_ && *previous_tick_ + 1 == world_.ticks();
    const auto now = posed(creature, world_.settings(), tick_before ? &earlier->pose : nullptr,
                           tick_before ? earlier->velocity : kinetra::Vec2{});
    return blend(now, earlier ? &earlier->pose : nullptr, interpolation());
}

std::optional<float> Application::gait_phase(std::uint32_t id) const {
    const auto found = std::ranges::lower_bound(gait_, id, {}, &Stride::id);
    if (found == gait_.end() || found->id != id)
        return std::nullopt;
    return found->phase;
}

void Application::remember_older() {
    older_.clear();
    for (const auto &creature : world_.creatures())
        older_.push_back({creature.id, Pose{creature.position, creature.facing}, creature.velocity});
    older_tick_ = world_.ticks();
}

void Application::remember_poses() {
    const auto now = world_.ticks();
    // With one tick in this frame, the poses a tick before are the earlier poses of the last.
    if (!(older_tick_ && *older_tick_ + 1 == now)) {
        older_.swap(previous_);
        older_tick_ = previous_tick_;
    }
    const bool tick_before = older_tick_ && *older_tick_ + 1 == now;
    previous_.clear();
    // Both are in the order of their ids: one walk pairs them all.
    auto older = older_.begin();
    for (const auto &creature : world_.creatures()) {
        while (older != older_.end() && older->id < creature.id)
            ++older;
        const bool had = tick_before && older != older_.end() && older->id == creature.id;
        previous_.push_back({creature.id,
                             posed(creature, world_.settings(), had ? &older->pose : nullptr,
                                   had ? older->velocity : kinetra::Vec2{}),
                             creature.velocity});
    }
    previous_tick_ = now;
}

void Application::follow_gait() {
    gait_spare_.clear();
    // Both lists and the living are in the order of their ids: one walk pairs them all.
    auto earlier = gait_.begin();
    auto before = previous_.begin();
    const float radius = settings_.creature_radius, share = interpolation();
    for (const auto &creature : world_.creatures()) {
        while (earlier != gait_.end() && earlier->id < creature.id)
            ++earlier;
        while (before != previous_.end() && before->id < creature.id)
            ++before;
        const bool had = before != previous_.end() && before->id == creature.id;
        const auto at =
            blend(Pose{creature.position, creature.facing}, had ? &before->pose : nullptr, share).position;
        float phase = 0;
        if (earlier != gait_.end() && earlier->id == creature.id)
            phase = gait_advance(earlier->phase, kinetra::distance(earlier->at, at),
                                 gait_radius(creature.body, radius));
        gait_spare_.push_back({creature.id, at, phase});
    }
    // The dead are not carried over.
    gait_.swap(gait_spare_);
}

void Application::advance(double elapsed, const Commands &commands, kinetra::Camera2D &camera) {
    if (ups == 0)
        throw std::invalid_argument("UPS must be at least one");
    // Before anything changes, so a bad frame leaves the camera and a queued tick alone.
    if (!std::isfinite(elapsed) || elapsed < 0)
        throw std::invalid_argument("Frame time must be finite and not negative");
    const auto overview_position = [&](float zoom_level) {
        return world_.bounds().center() + kinetra::Vec2{0, -(fit_footer - fit_margin) / (2 * zoom_level)};
    };
    const float fit = fit_zoom(camera.viewport);
    if (!std::exchange(fitted_, true)) {
        camera.position = overview_position(fit);
        camera.pixels_per_unit = fit;
    }
    kinetra::zoom(camera, commands.zoom_steps + zoom.take_steps(),
                  {std::min(fit / 2, closest_zoom), std::max(fit, closest_zoom)});
    zoom.observe(camera);
    take_up_line(camera);
    // An enclosed habitat has an overview to return to; the open world has none.
    const bool from_overview =
        !world_.open_terrain() && camera.position == overview_position(fit) && camera.pixels_per_unit == fit;
    const bool was_locked = camera_locked_;
    if (commands.pan != kinetra::Vec2{} || commands.drag != kinetra::Vec2{}) {
        camera_locked_ = false;
        following_line_ = false;
        return_to_overview_ = false;
    }
    camera.position +=
        kinetra::normalized(commands.pan) * kinetra::pan_step(camera, elapsed, pan_pixels_per_second);
    // The ground under the finger moves with it: the camera moves by the world distance the
    // drag spans, the other way.
    if (commands.drag != kinetra::Vec2{})
        camera.position += camera.screen_to_world({}) - camera.screen_to_world(commands.drag);
    if (const auto target = jump_target(commands)) {
        camera_locked_ = false;
        following_line_ = false;
        return_to_overview_ = false;
        camera.position = *target;
    }
    if (commands.select)
        select(*commands.select);
    if (commands.pick && tool_available(*commands.pick))
        hand_tool = *commands.pick;
    if (hand_tool != HandTool::fire)
        fire_lit_by_hand_.reset();
    if (commands.hand) {
        switch (hand_tool) {
        case HandTool::food:
            world_.scatter_food(*commands.hand);
            break;
        case HandTool::fire:
            fire_lit_by_hand_ = world_.light_camp_fire(*commands.hand);
            break;
        case HandTool::stone:
            world_.give_stone(*commands.hand);
            break;
        case HandTool::drought:
            world_.start_drought();
            break;
        case HandTool::hunters:
            if (hunter_founder_)
                world_.release_hunters(*commands.hand, *hunter_founder_);
            break;
        }
    }
    if (commands.toggle_camera_lock && selected_) {
        camera_locked_ = !camera_locked_;
        following_line_ = false;
    }
    if (camera_locked_ && !was_locked)
        return_to_overview_ = from_overview;
    // A queued single tick runs in a paused meadow: exactly one, whatever time has passed. Slow
    // motion lowers the rate, not the length of a tick.
    run_.follow_rate(time_.rate(static_cast<double>(ups)));
    // A run to a tick (the agent channel's run-to) stops there: no frame runs past it.
    const auto ticks = run_.advance(elapsed, time_.limit(tick_limit), time_.mode());
    time_.ran(ticks);
    const bool overview = camera.position == overview_position(fit) && camera.pixels_per_unit == fit;
    const bool gate_was_closed = world_.rift_gate().has_value();
    if (ticks > 0) {
        trail_starts_.clear();
        for (const auto &creature : world_.creatures())
            trail_starts_.emplace_back(creature.id, creature.position);
    }
    // A run that resumes blends from where it stands, not from before the pause.
    if (run_.resumed())
        remember_poses();
    for (std::uint64_t tick = 0; tick < ticks; ++tick) {
        if (tick + 2 == ticks)
            remember_older();
        if (tick + 1 == ticks)
            remember_poses();
        world_.tick();
        if (line_taken_) {
            ladder_.observe(world_);
            find_first_child();
        }
        territory_.observe(world_);
        if (world_.ticks() >= next_sample_tick_)
            sample();
        turn_minute();
    }
    if (world_.ticks() >= next_cluster_tick_) {
        clusters_ = creature_clusters(world_);
        next_cluster_tick_ =
            world_.ticks() +
            std::max<std::uint64_t>(1, static_cast<std::uint64_t>(ticks_per_second(world_.settings())));
    }
    if (ticks > 0) {
        std::erase_if(names_, [&](const auto &entry) {
            return std::ranges::none_of(world_.creatures(),
                                        [&](const Creature &creature) { return creature.id == entry.first; });
        });
    }
    if (!camera_locked_ && overview && gate_was_closed && world_.beyond_rift()) {
        camera.pixels_per_unit = fit_zoom(camera.viewport);
        camera.position = overview_position(camera.pixels_per_unit);
        zoom.observe(camera);
    }
    follow_line();
    follow_gait();
    if (const auto *creature = selected()) {
        if (camera_locked_)
            camera.position = drawn(*creature).position;
    } else {
        clear_selection();
    }
    // Unlocked in the brain panel, by a click beside every creature or by its death.
    if (!camera_locked_ && std::exchange(return_to_overview_, false)) {
        camera.pixels_per_unit = fit_zoom(camera.viewport);
        camera.position = overview_position(camera.pixels_per_unit);
        zoom.observe(camera);
    }
    if (world_.open_terrain()) {
        constexpr float limit = OpenTerrain::coordinate_limit - OpenTerrain::tile_size;
        camera.position.x = std::clamp(camera.position.x, -limit, limit);
        camera.position.y = std::clamp(camera.position.y, -limit, limit);
        world_.explore(camera_view(camera));
    }
}

namespace {
/// The cards of the debug menu's rows (labs/evo/docs/cards.md, "The debug menu"), by section.
constexpr kinetra_lab::RowCard simulation_cards[]{
    {"RUNNING", "evo.menu.running"}, {"SINGLE TICK", "evo.menu.single_tick"}, {"UPS", "evo.menu.ups"},
    {"FPS", "evo.menu.fps"},         {"RESTART", "evo.menu.restart"},         {"ZOOM", "evo.menu.zoom"},
    {"LAYERS", "evo.menu.layers"}};
constexpr kinetra_lab::RowCard layer_cards[]{{"VELOCITY", "evo.layer.velocity"},
                                             {"SENSES", "evo.layer.senses"},
                                             {"GOALS", "evo.layer.goals"},
                                             {"TERRAIN", "evo.layer.terrain"}};
constexpr kinetra_lab::RowCard overlay_cards[]{
    {"OVERLAYS", "evo.menu.overlays"},   {"TERRITORY", "evo.overlay.territory"},
    {"FOOD", "evo.overlay.food"},        {"FIRE LIGHT", "evo.overlay.light"},
    {"KILN SMOKE", "evo.overlay.smoke"}, {"HEARING", "evo.overlay.hearing"},
    {"ENERGY", "evo.overlay.energy"}};
} // namespace

std::vector<kinetra::DebugEntry> Application::debug_entries() {
    std::vector<kinetra::DebugEntry> entries;
    kinetra_lab::add_run_rows(entries, time_);
    entries.push_back(kinetra_lab::ups_entry(ups));
    entries.push_back(frame_rate_setting.entry());
    entries.push_back({.label = "RESTART", .action = [this] { restart(); }, .depth = 1});
    entries.push_back(kinetra_lab::zoom_entry(zoom));
    entries.push_back(folds_.section("LAYERS"));
    kinetra_lab::name_cards(entries, 0, simulation_cards);
    const auto layers_first = entries.size();
    if (folds_.section_open("LAYERS")) {
        entries.push_back(kinetra::debug_check("VELOCITY", layers.velocity));
        entries.push_back(kinetra::debug_check("SENSES", layers.senses));
        entries.push_back(kinetra::debug_check("GOALS", layers.goals));
        entries.push_back(kinetra::debug_check("TERRAIN", layers.terrain));
    }
    kinetra_lab::name_cards(entries, layers_first, layer_cards);
    const auto overlays_first = entries.size();
    entries.push_back(folds_.section("OVERLAYS"));
    if (folds_.section_open("OVERLAYS")) {
        entries.push_back(kinetra::debug_check("TERRITORY", overlays.territory));
        entries.push_back(kinetra::debug_check("FOOD", overlays.food));
        entries.push_back(kinetra::debug_check("FIRE LIGHT", overlays.light));
        entries.push_back(kinetra::debug_check("KILN SMOKE", overlays.smoke));
        entries.push_back(kinetra::debug_check("HEARING", overlays.hearing));
        entries.push_back(kinetra::debug_check("ENERGY", overlays.energy));
    }
    kinetra_lab::name_cards(entries, overlays_first, overlay_cards);
    kinetra_lab::name_rows(entries, "evo");
    return entries;
}

std::string Application::status() const {
    const auto count = census(world_);
    return "evo seed " + std::to_string(seed_) + " tick " + std::to_string(world_.ticks()) + " creatures " +
           std::to_string(count.population) + " food " + std::to_string(count.food) + " births " +
           std::to_string(world_.tally().births) +
           (world_.tally().scattered > 0 ? " scattered " + std::to_string(world_.tally().scattered) : "") +
           (world_.tally().hand_fires > 0 ? " fires by hand " + std::to_string(world_.tally().hand_fires)
                                          : "") +
           (world_.tally().hand_stones > 0 ? " stones by hand " + std::to_string(world_.tally().hand_stones)
                                           : "") +
           (world_.tally().droughts > 0 ? " droughts " + std::to_string(world_.tally().droughts) : "") +
           (world_.tally().hand_hunters > 0
                ? " hunters by hand " + std::to_string(world_.tally().hand_hunters)
                : "") +
           (time_.paused() ? " paused" : "");
}

void Application::give_hunter_founder(Founder founder) {
    if (founder.role != Role::hunter)
        throw std::invalid_argument("The hand's hunter founder must be a hunter");
    if (founder.brain.kind() == BrainKind::mind && world_.settings().brain_kind == BrainKind::reflex)
        throw std::invalid_argument("A mind cannot found a world of reflex brains: pass --brain-kind mind");
    hunter_founder_ = std::move(founder);
}

bool Application::tool_available(HandTool tool) const {
    switch (tool) {
    case HandTool::food:
    case HandTool::drought:
        return true;
    case HandTool::fire:
    case HandTool::stone:
        return world_.settings().settling;
    case HandTool::hunters:
        return hunter_founder_.has_value();
    }
    return false;
}

HandToolFlags Application::available_tools() const {
    HandToolFlags available{};
    for (std::size_t index = 0; index < hand_tools.size(); ++index)
        available[index] = tool_available(hand_tools[index]);
    return available;
}

HandPreview Application::hand_preview(kinetra::Vec2 point) const {
    const auto &settings = world_.settings();
    switch (hand_tool) {
    case HandTool::food:
        break;
    case HandTool::fire:
        if (const auto *camp = world_.hearth_to_light(point))
            return {camp->center, settings.camp_radius, true, "RIGHT CLICK: LIGHT FIRE"};
        return {point, settings.hand_radius / 2, false, "NO COLD HEARTH HERE"};
    case HandTool::stone:
        if (const auto *camp = world_.camp_for_stone(point))
            return {camp->center, settings.camp_radius, true, "RIGHT CLICK: GIVE STONE"};
        return {point, settings.hand_radius / 2, false, "NO CAMP HERE"};
    case HandTool::drought:
        if (world_.drought_ticks() > 0)
            return {point, 0, false, "A DROUGHT RUNS"};
        return {point, 0, true, "RIGHT CLICK: DROUGHT"};
    case HandTool::hunters:
        if (const int pack = hunter_founder_ ? world_.pack_size(point, *hunter_founder_) : 0; pack > 0)
            return {point, settings.hand_radius, true, "RIGHT CLICK: HUNTERS", pack};
        return {point, settings.hand_radius / 2, false, "NO ROOM HERE"};
    }
    return {point, settings.hand_radius, true, {}};
}

std::string Application::touched() const {
    const auto &tally = world_.tally();
    if (!tally.touched())
        return {};
    std::string text;
    for (const auto tool : hand_tools) {
        const auto used = tool == HandTool::fire      ? tally.hand_fires
                          : tool == HandTool::stone   ? tally.hand_stones
                          : tool == HandTool::drought ? tally.droughts
                          : tool == HandTool::hunters ? tally.hand_hunters
                                                      : tally.scattered;
        if (used == 0)
            continue;
        text += text.empty() ? "TOUCHED BY HAND: " : "  ";
        text += std::string(hand_tool_label(tool)) + " " + std::to_string(used);
    }
    return text;
}

std::string_view Application::fire_feedback() const {
    if (!fire_lit_by_hand_)
        return {};
    return *fire_lit_by_hand_ ? "FIRE LIT" : "FIND A COLD HEARTH";
}

std::string Application::drought_countdown() const {
    const auto ticks = world_.drought_ticks();
    if (ticks == 0)
        return {};
    const auto per_second = static_cast<std::uint64_t>(ticks_per_second(world_.settings()));
    // A tick of a whole number of them to the second counts whole seconds; any other, its own.
    // Rounded up without ticks + per_second - 1, which wraps near the largest count.
    const auto seconds = per_second > 0 ? ticks / per_second + (ticks % per_second != 0 ? 1U : 0U)
                                        : static_cast<std::uint64_t>(std::ceil(world_.drought_left()));
    return "DROUGHT " + std::to_string(seconds) + " S";
}

} // namespace evo
