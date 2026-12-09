#include "evo/application.h"

#include "kinetra_lab/debug.h"

#include <algorithm>
#include <stdexcept>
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

kinetra::Aabb camera_view(const kinetra::Camera2D &camera) {
    return {camera.screen_to_world({0, camera.viewport.y}), camera.screen_to_world({camera.viewport.x, 0})};
}

Application::Application(std::uint32_t seed, std::vector<Founder> founders, const WorldSettings &settings)
    : seed_(seed), founders_(std::move(founders)), settings_(settings), world_(settings_, seed_, founders_) {
    sample();
}

Application::Application(World world)
    : seed_(world.seed()), founders_(world.founders().begin(), world.founders().end()),
      settings_(world.settings()), began_(world), world_(std::move(world)) {
    sample();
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

void Application::select(kinetra::Vec2 point) {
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
    history_.push_back({static_cast<std::uint16_t>(std::min<std::size_t>(count.population, 0xffff)),
                        count.mean_generation,
                        static_cast<std::uint16_t>(std::min<std::size_t>(count.hunters, 0xffff))});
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
    return_to_overview_ = false;
    names_.clear();
    trail_starts_.clear();
    previous_.clear();
    gait_.clear();
    fire_lit_by_hand_.reset();
    history_.clear();
    fitted_ = false;
    sample();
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
/// `creature` drawn between `before`, its pose a tick before the last if it had one, and its
/// pose now, at `share` (Application::drawn()).
Pose blend(const Creature &creature, const Pose *before, float share) {
    const Pose now{creature.position, creature.facing};
    if (!before || share >= 1)
        return now;
    const auto facing = kinetra::normalized(kinetra::lerp(before->facing, now.facing, share));
    // A facing that turned half round in one tick blends through zero: it shows the new one.
    return {kinetra::lerp(before->position, now.position, share),
            facing == kinetra::Vec2{} ? now.facing : facing};
}
} // namespace

Pose Application::drawn(const Creature &creature) const {
    // Creatures are kept oldest first, and a newer one has a higher id.
    const auto found = std::ranges::lower_bound(previous_, creature.id, {},
                                                [](const auto &earlier) { return earlier.first; });
    const bool had = found != previous_.end() && found->first == creature.id;
    return blend(creature, had ? &found->second : nullptr, interpolation());
}

std::optional<float> Application::gait_phase(std::uint32_t id) const {
    const auto found = std::ranges::lower_bound(gait_, id, {}, &Stride::id);
    if (found == gait_.end() || found->id != id)
        return std::nullopt;
    return found->phase;
}

void Application::remember_poses() {
    previous_.clear();
    for (const auto &creature : world_.creatures())
        previous_.emplace_back(creature.id, Pose{creature.position, creature.facing});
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
        while (before != previous_.end() && before->first < creature.id)
            ++before;
        const bool had = before != previous_.end() && before->first == creature.id;
        const auto at = blend(creature, had ? &before->second : nullptr, share).position;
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
    // An enclosed habitat has an overview to return to; the open world has none.
    const bool from_overview =
        !world_.open_terrain() && camera.position == overview_position(fit) && camera.pixels_per_unit == fit;
    const bool was_locked = camera_locked_;
    if (commands.pan != kinetra::Vec2{}) {
        camera_locked_ = false;
        return_to_overview_ = false;
    }
    camera.position +=
        kinetra::normalized(commands.pan) * kinetra::pan_step(camera, elapsed, pan_pixels_per_second);
    if (commands.toggle_pause)
        paused = !paused;
    if (commands.select)
        select(*commands.select);
    if (commands.scatter)
        world_.scatter_food(*commands.scatter);
    if (!light_fires)
        fire_lit_by_hand_.reset();
    if (commands.light_fire)
        fire_lit_by_hand_ = world_.light_camp_fire(*commands.light_fire);
    if (commands.toggle_camera_lock && selected_)
        camera_locked_ = !camera_locked_;
    if (camera_locked_ && !was_locked)
        return_to_overview_ = from_overview;
    // A single tick runs in a paused meadow: exactly one, whatever time has passed.
    const bool single_tick = paused && std::exchange(step_requested_, false);
    const auto mode = !paused       ? kinetra::RunMode::running
                      : single_tick ? kinetra::RunMode::single_tick
                                    : kinetra::RunMode::paused;
    run_.follow_rate(static_cast<double>(ups));
    const auto ticks = run_.advance(elapsed, tick_limit, mode);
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
        if (tick + 1 == ticks)
            remember_poses();
        world_.tick();
        if (world_.ticks() >= next_sample_tick_)
            sample();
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

std::vector<kinetra::DebugEntry> Application::debug_entries() {
    std::vector<kinetra::DebugEntry> entries;
    kinetra_lab::add_run_rows(entries, {.running = [this] { return !paused; },
                                        .toggle = [this] { paused = !paused; },
                                        .single_tick = [this] { request_single_tick(); }});
    entries.push_back(kinetra_lab::ups_entry(ups));
    entries.push_back(frame_rate_setting.entry());
    entries.push_back({.label = "RESTART", .action = [this] { restart(); }, .depth = 1});
    entries.push_back(kinetra_lab::zoom_entry(zoom));
    entries.push_back(folds_.section("LAYERS"));
    if (folds_.section_open("LAYERS")) {
        entries.push_back(kinetra::debug_check("VELOCITY", layers.velocity));
        entries.push_back(kinetra::debug_check("SENSES", layers.senses));
        entries.push_back(kinetra::debug_check("GOALS", layers.goals));
        entries.push_back(kinetra::debug_check("TERRAIN", layers.terrain));
    }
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
           (paused ? " paused" : "");
}

std::string_view Application::fire_feedback() const {
    if (!fire_lit_by_hand_)
        return "RIGHT CLICK A COLD HEARTH";
    return *fire_lit_by_hand_ ? "FIRE LIT" : "FIND A COLD HEARTH";
}

} // namespace evo
