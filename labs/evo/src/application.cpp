#include "evo/application.h"
#include "evo/configuration.h"
#include "evo/relations.h"
#include "evo/tick_systems.h"

#include "kinetra_lab/debug.h"

#include <kinetra/view/motion.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <iterator>
#include <stdexcept>
#include <string>
#include <utility>

namespace evo {
namespace {

std::uint64_t whole_seconds(double left) {
    return static_cast<std::uint64_t>(std::ceil(left));
}

constexpr float fit_margin = 24, fit_footer = 96;
constexpr float select_radii = 3;
constexpr float gait_radii = 0.6f;
constexpr double least_level_seconds = 0.5, level_seconds_per_step = 0.025;
constexpr int steps_that_lead = 3;
constexpr double tribe_lands_seconds = 0.1;

float fit_of(kinetra::Aabb area, kinetra::Vec2 viewport) {
    const auto size = area.max - area.min;
    const float across = std::max(1.f, viewport.x - 2 * fit_margin) / size.x;
    const float down = std::max(1.f, viewport.y - fit_margin - fit_footer) / size.y;
    return std::min(across, down);
}

kinetra::Vec2 middle_of(kinetra::Aabb area, float zoom_level) {
    return area.center() + kinetra::Vec2{0, -(fit_footer - fit_margin) / (2 * zoom_level)};
}
}

std::string_view see_label(SeeLayer layer) {
    switch (layer) {
    case SeeLayer::senses:
        break;
    case SeeLayer::goals:
        return "GOALS";
    case SeeLayer::trails:
        return "TRAILS";
    case SeeLayer::family:
        return "FAMILY";
    case SeeLayer::density:
        return "DENSITY";
    case SeeLayer::bonds:
        return "BONDS";
    case SeeLayer::ground:
        return "GROUND";
    }
    return "SENSES";
}

float gait_radius(const Body &body, float creature_radius) {
    return gait_radii * creature_radius * body.size;
}

float gait_advance(float phase, float distance, float radius) {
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
    const float push = settings.max_acceleration * scale.forward, rate = settings.turn_rate * scale.turn_rate;
    float lateral = 0, angular = 0;
    if (settings.movement == Movement::body) {
        angular = creature.angular_velocity;
        lateral = kinetra::length(creature.velocity) * angular;
    } else if (tick_before) {
        const auto left = kinetra::perpendicular(creature.facing);
        lateral = kinetra::dot(creature.velocity - velocity_before, left) / settings.tick_seconds;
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
    : seed_(seed), founders_(std::move(founders)), settings_(settings), world_(settings_, seed_, founders_),
      births_deaths_(world_) {
    walks_.observe(world_);
    migrations_.observe(world_);
    road_lines_.observe(world_);
    sample();
    turn_minute();
}

Application::Application(World world)
    : seed_(world.seed()), founders_(world.founders().begin(), world.founders().end()),
      settings_(world.settings()), began_(world), world_(std::move(world)), births_deaths_(world_) {
    walks_.observe(world_);
    migrations_.observe(world_);
    road_lines_.observe(world_);
    newcomers_.observe(world_);
    sample();
    turn_minute();
}

Application::~Application() {
    if (watcher_)
        watcher_->end(world_);
}

void Application::watch(std::shared_ptr<WorldWatcher> watcher) {
    if (watcher_)
        watcher_->end(world_);
    watcher_ = std::move(watcher);
    if (watcher_)
        watcher_->begin(world_);
}

void Application::set_view(View view) {
    if (view == View::lab && view_ != View::lab)
        panel_open_ = true;
    view_ = view;
}

bool Application::sees(SeeLayer layer) const {
    switch (layer) {
    case SeeLayer::senses:
        return (lab() || debug) && layers.senses;
    case SeeLayer::goals:
        return (lab() || debug) && layers.goals;
    case SeeLayer::trails:
        return lab() && trails_;
    case SeeLayer::family:
        return lab() && family_;
    case SeeLayer::density:
        return lab() && density_;
    case SeeLayer::bonds:
        return lab() && bonds_ && world_.settings().bonds.on;
    case SeeLayer::ground:
        return lab() && ground_ && world_.settings().ground.mode == GroundMode::on;
    }
    return false;
}

void Application::toggle(SeeLayer layer) {
    switch (layer) {
    case SeeLayer::senses:
        layers.senses = !layers.senses;
        break;
    case SeeLayer::goals:
        layers.goals = !layers.goals;
        break;
    case SeeLayer::trails:
        trails_ = !trails_;
        break;
    case SeeLayer::family:
        family_ = !family_;
        break;
    case SeeLayer::density:
        density_ = !density_;
        break;
    case SeeLayer::bonds:
        bonds_ = !bonds_;
        break;
    case SeeLayer::ground:
        ground_ = !ground_;
        break;
    }
}

float Application::fit_zoom(kinetra::Vec2 viewport) const {
    return fit_of(world_.bounds(), viewport);
}

float Application::world_zoom(kinetra::Vec2 viewport) const {
    return std::min(fit_of(land(), viewport), creatures_gone_zoom);
}

kinetra::ZoomLimits Application::zoom_limits(kinetra::Vec2 viewport) const {
    const float fit = fit_zoom(viewport), closest = closest_zoom(world_.settings(), viewport);
    const float farthest = std::min(fit / 2, closest);
    return {world_.open_terrain() ? std::min(farthest, world_zoom(viewport)) : farthest,
            std::max(fit, closest)};
}

const Creature *Application::nearest_creature(kinetra::Vec2 point) const {
    const Creature *nearest = nullptr;
    for (const auto &creature : world_.creatures())
        if (!nearest ||
            kinetra::distance(creature.position, point) < kinetra::distance(nearest->position, point))
            nearest = &creature;
    return nearest;
}

const Creature *Application::creature_up_close(const kinetra::Camera2D &camera) const {
    if (zoom_shares(camera.pixels_per_unit).rays <= 0)
        return nullptr;
    const auto view = camera_view(camera);
    const auto seen = [&](const Creature *creature) {
        const auto at = creature ? drawn(*creature).position : kinetra::Vec2{};
        return creature && view.overlaps({at, at});
    };
    if (const auto *followed = selected(); seen(followed))
        return followed;
    const auto *nearest = nearest_creature(camera.position);
    return seen(nearest) ? nearest : nullptr;
}

void Application::glide_to(ZoomLevel level, const kinetra::Camera2D &camera) {
    give_camera_back();
    return_to_overview_ = false;
    LevelGlide next{.level = level, .from = camera, .to = 0, .steps = 0, .place = camera.position};
    const auto &settings = world_.settings();
    if (level == ZoomLevel::creature) {
        if (!selected())
            if (const auto *nearest = nearest_creature(camera.position))
                follow(nearest->id);
        const auto *creature = selected();
        if (!creature)
            return;
        camera_locked_ = true;
        next.to = creature_zoom(settings, *creature, camera.viewport);
    } else {
        camera_locked_ = false;
        line_camera_ = LineCamera::released;
        next.to = level == ZoomLevel::world    ? world_zoom(camera.viewport)
                  : level == ZoomLevel::region ? region_zoom
                                               : camp_zoom(settings, camera.viewport);
    }
    if (level == ZoomLevel::world)
        next.place = middle_of(land(), next.to);
    if (level == ZoomLevel::region || level == ZoomLevel::camp) {
        const Camp *nearest = nullptr;
        for (const auto &camp : world_.camps())
            if (!nearest || kinetra::distance(camp.center, camera.position) <
                                kinetra::distance(nearest->center, camera.position))
                nearest = &camp;
        if (nearest)
            next.place = nearest->center;
        else if (const auto *creature = nearest_creature(camera.position))
            next.place = creature->position;
    }
    const auto limits = zoom_limits(camera.viewport);
    next.to = std::clamp(next.to, limits.minimum, limits.maximum);
    for (float far = std::min(camera.pixels_per_unit, next.to),
               near = std::max(camera.pixels_per_unit, next.to);
         far < near; far *= kinetra::zoom_factor)
        ++next.steps;
    next.passed = kinetra::Transition(least_level_seconds + level_seconds_per_step * next.steps);
    next.passed.open();
    level_glide_ = next;
}

void Application::glide(double elapsed, kinetra::Camera2D &camera) {
    if (!level_glide_)
        return;
    auto &[level, from, to, steps, place, passed] = *level_glide_;
    if (level == ZoomLevel::creature) {
        const auto *creature = selected();
        if (!creature) {
            level_glide_.reset();
            return;
        }
        place = drawn(*creature).position;
    }
    passed.advance(elapsed, calm ? kinetra::ui::calm_motion : kinetra::ui::Motion{});
    const float share = kinetra::ease_in_out_cubic(passed.progress());
    const bool closer = to > from.pixels_per_unit;
    camera.pixels_per_unit = from.pixels_per_unit;
    kinetra::zoom(camera, static_cast<float>(closer ? steps : -steps) * share,
                  {std::min(from.pixels_per_unit, to), std::max(from.pixels_per_unit, to)});
    if (passed.settled())
        camera.pixels_per_unit = to;
    const float whole = from.world_length(1) - 1 / to;
    camera.position = kinetra::lerp(
        from.position, place,
        steps < steps_that_lead ? share : (from.world_length(1) - camera.world_length(1)) / whole);
    if (passed.settled())
        level_glide_.reset();
    zoom.observe(camera);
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
    return found == names_.end() ? carried_name(world_, id) : std::string_view{found->second};
}

std::string_view Application::selected_name() const {
    return selected_ ? name_of(*selected_) : std::string_view{};
}

void Application::rename_selected(std::string_view text) {
    const auto *creature = selected();
    if (!creature)
        return;
    give_camera_back();
    const auto name = creature_name(text);
    const auto start = name.find_first_not_of(' ');
    if (start == std::string::npos)
        names_.erase(creature->id);
    else
        names_.insert_or_assign(creature->id, name.substr(start, name.find_last_not_of(' ') - start + 1));
}

void Application::follow(std::uint32_t id) {
    give_camera_back();
    level_glide_.reset();
    line_camera_ = LineCamera::released;
    panel_open_ = true;
    selected_.reset();
    for (const auto &creature : world_.creatures())
        if (creature.id == id)
            selected_ = id;
    camera_locked_ = selected_.has_value();
}

namespace {
constexpr std::array<std::string_view, 8> hand_over_names{"TOLA", "KAI", "MIRA", "ODE",
                                                          "SAGE", "IVO", "LUMA", "REN"};
}

bool Application::one_line() const {
    return tells_one_line(world_.settings());
}

void Application::take_up_line(kinetra::Camera2D &camera) {
    if (line_taken_ || !one_line() || world_.creatures().empty())
        return;
    line_taken_ = true;
    const auto &founder = world_.creatures().front();
    line_founder_ = founder.id;
    line_began_ = world_.ticks();
    ladder_.observe(world_);
    lineage_.observe(world_);
    leaver_.observe(world_);
    if (!documentary_) {
        follow(founder.id);
        line_camera_ = LineCamera::shows;
    }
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
        if (is_parent_of(line_founder_, creature)) {
            first_child_ = Birth{creature.id, creature.position, world_.ticks()};
            names_.try_emplace(creature.id, "BO");
            return;
        }
}

void Application::follow_line() {
    if (!line_taken_)
        return;
    if (line_camera_ == LineCamera::released || selected())
        return;
    const Creature *oldest = nullptr;
    for (const auto &creature : world_.creatures())
        if (creature.role == Role::grazer && (!oldest || creature.age > oldest->age))
            oldest = &creature;
    if (!oldest) {
        line_camera_ = LineCamera::released;
        return;
    }
    selected_ = oldest->id;
    camera_locked_ = true;
    line_camera_ = LineCamera::shows;
    if (!names_.contains(oldest->id)) {
        const auto round = hand_overs_ / hand_over_names.size();
        std::string name(hand_over_names[hand_overs_ % hand_over_names.size()]);
        if (round > 0)
            name += " " + std::to_string(round + 1);
        names_.emplace(oldest->id, std::move(name));
        ++hand_overs_;
    }
}

std::optional<std::uint32_t>
Application::creature_near(kinetra::Vec2 point, const std::function<bool(const Creature &)> &counts) const {
    std::optional<std::uint32_t> found;
    float nearest = settings_.creature_radius * select_radii;
    for (const auto &creature : world_.creatures()) {
        const float away = kinetra::distance(creature.position, point);
        if (away < nearest && counts(creature)) {
            nearest = away;
            found = creature.id;
        }
    }
    return found;
}

void Application::choose(Choice choice) {
    const bool same = choice.creature && choice.creature == selected_;
    const bool passes_on = same && line_camera_ != LineCamera::released;
    line_camera_ = passes_on ? LineCamera::chosen : LineCamera::released;
    panel_open_ = true;
    selected_ = choice.creature;
    camera_locked_ = selected_.has_value();
}

void Application::sample() {
    const auto count = census(world_);
    const auto night_hunters = count.population - census(world_, Counted::residents).population;
    const auto held = [](std::size_t number) {
        return static_cast<std::uint16_t>(std::min<std::size_t>(number, 0xffff));
    };
    if (history_.size() == history_limit)
        history_.erase(history_.begin());
    history_.push_back({held(count.population),
                        count.mean_generation,
                        held(count.hunters),
                        held(night_hunters),
                        world_.tally().births,
                        world_.tally().starved + world_.tally().aged + world_.tally().caught,
                        {world_.tally().starved, world_.tally().aged, world_.tally().caught}});
    next_sample_tick_ = world_.ticks() + real_time_ups;
}

void Application::restart() {
    const auto seed = began_ ? seed_ : seed_ + 1;
    begin_again(began_ ? *began_ : World(settings_, seed, founders_), seed);
}

void Application::play_again() {
    const bool next = run_end_ && run_end_->won();
    if (next)
        began_.reset();
    const auto seed = next ? seed_ + 1 : seed_;
    begin_again(began_ ? *began_ : World(settings_, seed, founders_), seed);
}

void Application::begin_again(World begun, std::uint32_t seed) {
    begun.tick_pipeline() = world_.tick_pipeline();
    begun.set_rules(world_.rules());
    begin(std::move(begun), seed);
}

void Application::begin(World begun, std::uint32_t seed) {
    if (watcher_)
        watcher_->restart(world_, begun);
    seed_ = seed;
    world_ = std::move(begun);
    ++worlds_begun_;
    clear_selection();
    territory_.clear();
    level_glide_.reset();
    land_.reset();
    tribe_lands_tick_.reset();
    walks_.clear();
    migrations_.clear();
    road_lines_.clear();
    walks_.observe(world_);
    migrations_.observe(world_);
    road_lines_.observe(world_);
    return_to_overview_ = false;
    names_.clear();
    births_deaths_ = BirthsDeaths(world_);
    ladder_.clear();
    lineage_.clear();
    leaver_.clear();
    newcomers_ = {};
    newcomers_.observe(world_);
    run_end_.reset();
    line_taken_ = false;
    line_name_ = {};
    line_camera_ = LineCamera::released;
    first_child_.reset();
    hand_overs_ = 0;
    trail_starts_.clear();
    forget_poses();
    gait_.clear();
    charges_ = {};
    history_.clear();
    minute_start_.reset();
    minute_flows_.reset();
    fitted_ = false;
    clusters_.clear();
    next_cluster_tick_ = 0;
    next_cluster_ = 0;
    begin_documentary();
    sample();
    turn_minute();
}

std::optional<kinetra::Vec2> Application::jump_target(const Commands &commands) {
    if (commands.look_at)
        return commands.look_at;
    if (!commands.next_cluster || clusters_.empty())
        return std::nullopt;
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
    const auto found =
        std::ranges::lower_bound(trail_starts_, id, {}, [](const auto &start) { return start.first; });
    if (found == trail_starts_.end() || found->first != id)
        return std::nullopt;
    return found->second;
}

namespace {
Pose blend(const Pose &now, const Pose *before, float share) {
    if (!before || share >= 1)
        return now;
    const auto facing = kinetra::normalized(kinetra::lerp(before->facing, now.facing, share));
    const auto turning = kinetra::lerp({before->lean, before->swing}, {now.lean, now.swing}, share);
    return {kinetra::lerp(before->position, now.position, share),
            facing == kinetra::Vec2{} ? now.facing : facing, turning.x, turning.y};
}

template <typename List> auto *entry_of(List &list, std::uint32_t id) {
    const auto found = std::ranges::lower_bound(list, id, {}, [](const auto &earlier) { return earlier.id; });
    return found != list.end() && found->id == id ? &*found : nullptr;
}
}

Pose Application::drawn(const Creature &creature) const {
    const auto *earlier = entry_of(previous_, creature.id);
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

void Application::forget_poses() {
    previous_.clear();
    older_.clear();
    previous_tick_.reset();
    older_tick_.reset();
}

void Application::remember_poses() {
    const auto now = world_.ticks();
    if (!(older_tick_ && *older_tick_ + 1 == now)) {
        older_.swap(previous_);
        older_tick_ = previous_tick_;
    }
    const bool tick_before = older_tick_ && *older_tick_ + 1 == now;
    previous_.clear();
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
    gait_.swap(gait_spare_);
}

namespace {
kinetra::Vec2 dragged_floor(const kinetra::Camera2D &camera, const Commands &commands) {
    if (commands.view.mode == kinetra::ViewMode::flat)
        return camera.screen_to_world({}) - camera.screen_to_world(commands.drag);
    const kinetra::SceneCamera eye{camera, commands.view};
    const auto floor_under = [&](kinetra::Vec2 pixel) {
        if (commands.view.mode == kinetra::ViewMode::perspective)
            pixel.y = std::max(pixel.y, 0.f);
        return eye.ground(pixel);
    };
    return floor_under(commands.drag_at - commands.drag) - floor_under(commands.drag_at);
}
}

namespace {
bool asks_for_camera(const Commands &commands) {
    return commands.pan != kinetra::Vec2{} || commands.drag != kinetra::Vec2{} || commands.select ||
           commands.choose || commands.hand || commands.toggle_camera_lock || commands.next_cluster ||
           commands.look_at || commands.level;
}

bool moves_camera(const Commands &commands) {
    return commands.pan != kinetra::Vec2{} || commands.drag != kinetra::Vec2{} || commands.select ||
           commands.choose || commands.toggle_camera_lock || commands.next_cluster || commands.look_at;
}
}

std::string documentary_command(bool on) {
    return on ? "documentary on" : "documentary off";
}

void Application::set_documentary(bool on) {
    if (on == documentary_)
        return;
    documentary_ = on;
    begin_documentary();
    level_glide_.reset();
    if (on) {
        if (following_line())
            clear_selection();
        line_camera_ = LineCamera::released;
        camera_locked_ = return_to_overview_ = false;
    }
    if (executed)
        executed(documentary_command(on));
}

void Application::begin_documentary() {
    director_.clear();
    scene_place_ = {};
    glide_ = kinetra::Transition{glide_seconds, true};
    if (documentary_)
        director_.observe(world_, named_creatures());
}

const Creature *Application::scene_subject() const {
    const auto *scene = director_.scene();
    return scene ? living_subject(world_, scene->story) : nullptr;
}

ShownScene Application::shown_scene() const {
    if (!documentary_ || !director_.scene())
        return {};
    return {director_.scene(), scene_subject(), scene_place_};
}

kinetra::Vec2 Application::place_in_scene(const Story &story, kinetra::Vec2 before) const {
    const auto *subject = living_subject(world_, story);
    return subject ? drawn(*subject).position : before;
}

void Application::look_at_scene(kinetra::Vec2 place, kinetra::Camera2D &camera) const {
    camera.position = place;
    camera.pixels_per_unit = std::max(line_zoom, fit_zoom(camera.viewport));
}

std::vector<NamedCreature> Application::named_creatures() const {
    std::vector<NamedCreature> named;
    for (const auto &[id, name] : names_)
        named.push_back({id, name});
    for (std::size_t slot = 0; slot < newcomer_lines; ++slot)
        if (world_.arrivals().at(slot))
            if (const auto *bearer =
                    name_bearer(world_, static_cast<std::uint8_t>(first_newcomer_tribe + slot)))
                named.push_back({bearer->id, std::string(name_of(bearer->id))});
    return named;
}

void Application::film(double elapsed, bool running, kinetra::Camera2D &camera) {
    if (!documentary_)
        return;
    if (running && !ended()) {
        glide_.advance(elapsed, calm ? kinetra::ui::calm_motion : kinetra::ui::Motion{});
        if (director_.advance(elapsed, world_, camera_view(camera), calm)) {
            glide_from_ = camera;
            glide_ = kinetra::Transition{glide_seconds, director_.scene()->cuts};
            glide_.open();
            scene_place_ = director_.scene()->story.place;
        }
    }
    if (!director_.scene())
        return;
    scene_place_ = place_in_scene(director_.scene()->story, scene_place_);
    look_at_scene(scene_place_, camera);
    if (!glide_.settled()) {
        const float share = kinetra::ease_in_out_cubic(glide_.progress());
        camera.pixels_per_unit =
            1 / kinetra::lerp(glide_from_.world_length(1), camera.world_length(1), share);
        camera.position = kinetra::lerp(glide_from_.position, scene_place_, share);
    }
    zoom.observe(camera);
}

void Application::advance(double elapsed, const Commands &commands, kinetra::Camera2D &camera) {
    if (ups == 0)
        throw std::invalid_argument("UPS must be at least one");
    if (!std::isfinite(elapsed) || elapsed < 0)
        throw std::invalid_argument("Frame time must be finite and not negative");
    const auto overview_position = [&](float zoom_level) { return middle_of(world_.bounds(), zoom_level); };
    const float fit = fit_zoom(camera.viewport);
    if (!std::exchange(fitted_, true)) {
        camera.position = overview_position(fit);
        camera.pixels_per_unit = fit;
    }
    const float zoom_steps = commands.zoom_steps + zoom.take_steps();
    if (zoom_steps != 0 || asks_for_camera(commands))
        give_camera_back();
    if (zoom_steps != 0 || moves_camera(commands))
        level_glide_.reset();
    kinetra::zoom(camera, zoom_steps, zoom_limits(camera.viewport));
    zoom.observe(camera);
    take_up_line(camera);
    const bool from_overview =
        !world_.open_terrain() && camera.position == overview_position(fit) && camera.pixels_per_unit == fit;
    const bool was_locked = camera_locked_;
    if (commands.pan != kinetra::Vec2{} || commands.drag != kinetra::Vec2{}) {
        camera_locked_ = false;
        line_camera_ = LineCamera::released;
        return_to_overview_ = false;
    }
    camera.position +=
        kinetra::normalized(commands.pan) * kinetra::pan_step(camera, elapsed, pan_pixels_per_second);
    if (commands.drag != kinetra::Vec2{})
        camera.position += dragged_floor(camera, commands);
    if (const auto target = jump_target(commands)) {
        camera_locked_ = false;
        line_camera_ = LineCamera::released;
        return_to_overview_ = false;
        camera.position = *target;
    }
    if (commands.select)
        choose({creature_near(*commands.select)});
    if (commands.choose)
        choose(*commands.choose);
    if (commands.level)
        glide_to(*commands.level, camera);
    if (commands.hand)
        touch(commands.hand->tool, commands.hand->point, commands.hand->creature);
    if (commands.toggle_camera_lock && selected_) {
        camera_locked_ = !camera_locked_;
        line_camera_ = LineCamera::released;
    }
    if (camera_locked_ && !was_locked)
        return_to_overview_ = from_overview;
    if (time_.speed_index() != 0)
        fast_ = 1;
    const bool running = !ended() && (!time_.paused() || time_.running_to());
    run_.follow_rate(time_.rate(static_cast<double>(ups)) * fast_);
    const auto ticks =
        run_.advance(elapsed, time_.limit(tick_limit), ended() ? kinetra::RunMode::paused : time_.mode());
    time_.ran(ticks);
    update_rate_.count(static_cast<int>(ticks));
    update_rate_.advance(elapsed);
    charges_.refill(static_cast<float>(ticks) * world_.settings().tick_seconds);
    const bool overview = camera.position == overview_position(fit) && camera.pixels_per_unit == fit;
    const bool gate_was_closed = world_.rift_gate().has_value();
    if (ticks > 0) {
        trail_starts_.clear();
        for (const auto &creature : world_.creatures())
            trail_starts_.emplace_back(creature.id, creature.position);
    }
    if (run_.resumed())
        remember_poses();
    for (std::uint64_t tick = 0; tick < ticks; ++tick) {
        if (tick + 2 == ticks)
            remember_older();
        if (tick + 1 == ticks)
            remember_poses();
        auto named = documentary_ ? named_creatures() : std::vector<NamedCreature>{};
        world_.tick();
        if (watcher_)
            watcher_->tick(world_);
        if (line_taken_) {
            ladder_.observe(world_);
            leaver_.observe(world_);
            find_first_child();
            if (!run_end_ && has_ending(world_.settings())) {
                lineage_.observe(world_);
                run_end_ = evo::run_end(world_, ladder_, lineage_, line_began_);
            }
        }
        births_deaths_.observe(world_, names_);
        territory_.observe(world_);
        walks_.observe(world_);
        migrations_.observe(world_);
        newcomers_.observe(world_);
        if (documentary_) {
            std::ranges::move(named_creatures(), std::back_inserter(named));
            director_.observe(world_, named);
        }
        if (world_.ticks() >= next_sample_tick_)
            sample();
        turn_minute();
        if (ended()) {
            if (tick + 1 < ticks)
                forget_poses();
            break;
        }
    }
    road_lines_.observe(world_);
    if (world_.ticks() >= next_cluster_tick_) {
        clusters_ = creature_clusters(world_);
        land_ = explored_land(world_);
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
    if (!camera_locked_ && std::exchange(return_to_overview_, false)) {
        camera.pixels_per_unit = fit_zoom(camera.viewport);
        camera.position = overview_position(camera.pixels_per_unit);
        zoom.observe(camera);
    }
    glide(elapsed, camera);
    film(elapsed, running, camera);
    if (world_.open_terrain()) {
        constexpr float limit = OpenTerrain::coordinate_limit - OpenTerrain::tile_size;
        camera.position.x = std::clamp(camera.position.x, -limit, limit);
        camera.position.y = std::clamp(camera.position.y, -limit, limit);
        const auto shares = zoom_shares(camera.pixels_per_unit);
        if (shares.creatures > 0 && !gliding()) {
            auto looking = camera;
            looking.pixels_per_unit = std::max(camera.pixels_per_unit, fit / 2);
            world_.explore(camera_view(looking));
        }
        tribe_lands_age_ += elapsed;
        if (shares.territory > 0 && tribe_lands_tick_ != world_.ticks() &&
            (!tribe_lands_tick_ || tribe_lands_age_ >= tribe_lands_seconds)) {
            tribe_lands_ = territories(world_);
            tribe_lands_tick_ = world_.ticks();
            tribe_lands_age_ = 0;
        }
    }
}

std::vector<kinetra::DebugEntry> Application::debug_entries() {
    std::vector<kinetra::DebugEntry> entries;
    kinetra_lab::add_run_rows(entries, time_);
    entries.push_back(kinetra_lab::ups_entry(ups));
    entries.push_back(frame_rate_setting.entry());
    entries.push_back({.label = "RESTART", .action = [this] { restart(); }, .depth = 1});
    entries.push_back(kinetra_lab::zoom_entry(zoom));
    entries.push_back(folds_.section("LAYERS"));
    kinetra_lab::name_cards(entries, 0, "evo.menu");
    const auto layers_first = entries.size();
    if (folds_.section_open("LAYERS")) {
        entries.push_back(kinetra::debug_check("VELOCITY", layers.velocity));
        entries.push_back(kinetra::debug_check("SENSES", layers.senses));
        entries.push_back(kinetra::debug_check("GOALS", layers.goals));
        entries.push_back(kinetra::debug_check("TERRAIN", layers.terrain));
    }
    kinetra_lab::name_cards(entries, layers_first, "evo.layer");
    const auto overlays_first = entries.size();
    entries.push_back(folds_.section("OVERLAYS", "evo.menu.overlays"));
    if (folds_.section_open("OVERLAYS")) {
        entries.push_back(kinetra::debug_check("TERRITORY", overlays.territory));
        entries.push_back(kinetra::debug_check("FOOD", overlays.food));
        entries.push_back(kinetra::debug_check("FIRE LIGHT", overlays.light));
        entries.back().card = "evo.overlay.light";
        entries.push_back(kinetra::debug_check("KILN SMOKE", overlays.smoke));
        entries.back().card = "evo.overlay.smoke";
        entries.push_back(kinetra::debug_check("HEARING", overlays.hearing));
        entries.push_back(kinetra::debug_check("ENERGY", overlays.energy));
    }
    kinetra_lab::name_cards(entries, overlays_first, "evo.overlay");
    const auto systems_first = entries.size();
    entries.push_back(folds_.section(std::string(kinetra::systems_section), "evo.menu.systems"));
    if (folds_.section_open(kinetra::systems_section))
        kinetra::add_system_rows(entries, world_.tick_pipeline(), tick_systems, "evo.systems");
    kinetra_lab::name_cards(entries, systems_first, "evo.system");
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
           (world_.tally().hand_wood > 0 ? " wood by hand " + std::to_string(world_.tally().hand_wood) : "") +
           (world_.tally().droughts > 0 ? " droughts " + std::to_string(world_.tally().droughts) : "") +
           (world_.tally().floods > 0 ? " floods " + std::to_string(world_.tally().floods) : "") +
           (world_.tally().hand_hunters > 0
                ? " hunters by hand " + std::to_string(world_.tally().hand_hunters)
                : "") +
           (world_.tally().moved > 0 ? " moved by hand " + std::to_string(world_.tally().moved) : "") +
           (time_.paused() ? " paused" : "") +
           (world_.tick_pipeline().all_enabled()
                ? ""
                : " " +
                      kinetra::systems_off_line(kinetra::systems_off(world_.tick_pipeline(), tick_systems)));
}

void Application::give_hunter_founder(Founder founder) {
    if (founder.role != Role::hunter)
        throw std::invalid_argument("The hand's hunter founder must be a hunter");
    if (founder.brain.kind() == BrainKind::mind && world_.settings().brain_kind == BrainKind::reflex)
        throw std::invalid_argument("A mind cannot found a world of reflex brains: pass --brain-kind mind");
    hunter_founder_ = std::move(founder);
}

bool Application::use_hand(HandTool tool, kinetra::Vec2 point, std::optional<std::uint32_t> creature) {
    switch (tool) {
    case HandTool::food:
        return world_.scatter_food(point) > 0;
    case HandTool::wood:
        return world_.give_wood(point);
    case HandTool::stone:
        return world_.give_stone(point);
    case HandTool::fire:
        return world_.light_camp_fire(point);
    case HandTool::flood:
        return world_.start_flood(point);
    case HandTool::drought:
        return world_.start_drought();
    case HandTool::hunters:
        return hunter_founder_ && world_.release_hunters(point, *hunter_founder_) > 0;
    case HandTool::move:
        if (!creature || !world_.move_creature(*creature, point))
            return false;
        forget_way_here(*creature);
        return true;
    }
    return false;
}

void Application::forget_way_here(std::uint32_t id) {
    const auto of_mover = [id](const auto &entry) { return entry.id == id; };
    std::erase_if(previous_, of_mover);
    std::erase_if(older_, of_mover);
    std::erase_if(gait_, of_mover);
    std::erase_if(trail_starts_, [id](const auto &start) { return start.first == id; });
    walks_.forget(id);
    migrations_.carried(world_, id);
}

void Application::touch(HandTool tool, kinetra::Vec2 point, std::optional<std::uint32_t> creature) {
    give_camera_back();
    if (!touch_refusal(tool, point, creature).empty())
        return;
    if (use_hand(tool, point, creature))
        charges_.spend(tool);
    if (executed)
        executed(hand_command(tool, point, creature));
}

std::string Application::touch_refusal(HandTool tool, kinetra::Vec2 point,
                                       std::optional<std::uint32_t> creature) const {
    const auto name = std::string(hand_tool_label(tool));
    if (!tool_available(tool))
        return !lab() && !play_tool(tool)  ? name + " is a tool of LAB"
               : tool == HandTool::hunters ? "This world has no hunter to release."
               : tool == HandTool::fire    ? "FIRE needs a world that settles"
                                           : name + " needs a camp";
    const auto preview = hand_preview(tool, point, creature);
    return preview.ready ? std::string() : preview.hint;
}

void Application::send(const Newcomer &newcomer) {
    world_.admit_line(newcomer.founder, newcomer.name);
    give_camera_back();
    newcomers_.observe(world_);
    if (executed)
        executed(send_command(newcomer));
}

void Application::send_to(World world, std::optional<Founder> hunter, const Newcomer &newcomer) {
    World(world).admit_line(newcomer.founder, newcomer.name);
    founders_.assign(world.founders().begin(), world.founders().end());
    settings_ = world.settings();
    const auto seed = world.seed();
    begin(std::move(world), seed);
    hunter_founder_.reset();
    if (hunter)
        give_hunter_founder(std::move(*hunter));
    send(newcomer);
    began_ = world_;
    if (const auto *arrival = newest_arrival(world_))
        follow(arrival->first);
}

std::string hand_command(HandTool tool, kinetra::Vec2 point, std::optional<std::uint32_t> creature) {
    return "hand " + kinetra::debug_id_part(hand_tool_label(tool)) + ' ' +
           (creature ? std::to_string(*creature) + ' ' : std::string()) + number_word(point.x) + ' ' +
           number_word(point.y);
}

std::string rule_command(LiveRule rule, float value) {
    return "rule " + std::string(rule_name(rule)) + ' ' + rule_word(rule, value);
}

float Application::rule(LiveRule rule) const {
    return rule == LiveRule::speed ? static_cast<float>(speed()) : rule_of(world_.rules(), rule);
}

float Application::own_rule(LiveRule rule) const {
    return rule_of(own_rules(world_.settings()), rule);
}

std::string Application::rule_text(LiveRule rule) const {
    const auto value = this->rule(rule);
    const auto shown = [](float number, int decimals) {
        std::array<char, 32> digits{};
        const auto end = std::to_chars(digits.data(), digits.data() + digits.size(), number,
                                       std::chars_format::fixed, decimals)
                             .ptr;
        std::string text(digits.data(), end);
        return text.ends_with(".0") ? text.substr(0, text.size() - 2) : text;
    };
    switch (rule) {
    case LiveRule::food:
        return world_.plants() ? shown(100 * value, 0) + "%"
                               : shown(world_.settings().food_per_second * value, 1) + " A SECOND";
    case LiveRule::mutation:
        return shown(100 * value, 0) + "%";
    case LiveRule::hunters:
        return value == automatic_hunters ? "AUTO" : shown(value, 0);
    case LiveRule::speed:
        break;
    }
    return value < 1 ? "x1/" + shown(1 / value, 0) : "x" + shown(value, 0);
}

void Application::set_rule(LiveRule rule, float value) {
    if (rule != LiveRule::speed) {
        world_.set_rules(with_rule(world_.rules(), rule, rule_value(rule, rule_word(rule, value))));
        return;
    }
    const auto speed = static_cast<double>(value);
    if (std::ranges::find(run_speeds, speed) == run_speeds.end())
        throw std::invalid_argument("speed takes 0.125, 0.25, 0.5, 1, 2, 4 or 8");
    fast_ = std::max(speed, 1.0);
    while (time_.speed_index() > 0)
        time_.faster();
    while (time_.speed() > speed)
        time_.slower();
}

void Application::change_rule(LiveRule rule, float value) {
    if (!rule_counts(rule))
        throw std::invalid_argument("hunters: this world has no nights");
    if (value == this->rule(rule))
        return;
    set_rule(rule, value);
    if (rule != LiveRule::speed)
        give_camera_back();
    if (executed)
        executed(rule_command(rule, value));
}

void Application::reset_rules() {
    give_camera_back();
    bool changed = false;
    for (const auto rule : live_rules) {
        const auto own = own_rule(rule);
        changed = changed || own != this->rule(rule);
        set_rule(rule, own);
    }
    if (changed && executed)
        executed(reset_rules_command);
}

bool Application::tool_available(HandTool tool) const {
    if (!lab() && !play_tool(tool))
        return false;
    switch (tool) {
    case HandTool::food:
    case HandTool::flood:
    case HandTool::drought:
    case HandTool::move:
        return true;
    case HandTool::wood:
    case HandTool::stone:
        return world_.settings().settling && !world_.camps().empty();
    case HandTool::fire:
        return world_.settings().settling;
    case HandTool::hunters:
        return hunter_founder_.has_value();
    }
    return false;
}

HandPreview Application::move_preview(kinetra::Vec2 point, std::optional<std::uint32_t> creature) const {
    const auto &settings = world_.settings();
    const auto mover =
        creature ? std::ranges::find(world_.creatures(), *creature, &Creature::id) : world_.creatures().end();
    if (mover == world_.creatures().end())
        return {point, settings.creature_radius, false,
                creature ? "This creature is gone." : "MOVE needs a creature."};
    const auto answer = [&](bool ready, std::string hint) {
        return HandPreview{point, body_radius(*mover, settings), ready, std::move(hint)};
    };
    switch (world_.standing_for(*mover, point)) {
    case World::Standing::free:
        break;
    case World::Standing::outside:
        return answer(false, "This lies outside the world.");
    case World::Standing::flooded:
        return answer(false, "This lies under water.");
    case World::Standing::blocked:
        return answer(false, world_.river() ? "A rock, a wall or the river is in the way."
                                            : "A rock or a wall is in the way.");
    case World::Standing::taken:
        return answer(false, "Another creature stands here.");
    }
    return answer(true, "Puts it down here. It chooses anew where to go.");
}

HandPreview Application::hand_preview(HandTool tool, kinetra::Vec2 point,
                                      std::optional<std::uint32_t> creature) const {
    if (tool == HandTool::move)
        return move_preview(point, creature);
    const auto &settings = world_.settings();
    const auto refused = [&](std::string why) {
        return HandPreview{point, settings.hand_radius / 2, false, std::move(why)};
    };
    const auto seconds = [](double left) { return std::to_string(whole_seconds(left)) + " s"; };
    const auto pieces = [](int count, std::string_view one, std::string_view many) {
        return std::to_string(count) + " " + std::string(count == 1 ? one : many);
    };
    if (charges_.left(tool) == 0)
        return refused("No charge left: the next comes in " +
                       seconds(static_cast<double>(charges_.seconds_to_next(tool))) + ".");
    if (world_.flooded(point) && tool != HandTool::drought && tool != HandTool::flood)
        return refused("This lies under water.");
    const auto no_camp = [&] {
        return refused(world_.camp_at(point) ? "This camp lies under water." : "No camp stands here.");
    };
    switch (tool) {
    case HandTool::food:
        if (!world_.hand_reaches(point))
            return refused("This lies outside the world.");
        break;
    case HandTool::wood:
        if (const auto *camp = world_.camp_for_hand(point))
            return {camp->center, settings.camp_radius, true,
                    "Gives this camp " + pieces(settings.hand_wood, "piece", "pieces") + " of wood."};
        return no_camp();
    case HandTool::stone:
        if (const auto *camp = world_.camp_for_hand(point))
            return {camp->center, settings.camp_radius, true,
                    "Gives this camp " + pieces(settings.hand_stones, "stone", "stones") + "."};
        return no_camp();
    case HandTool::fire:
        if (const auto *camp = world_.hearth_to_light(point))
            return {camp->center, settings.camp_radius, true, "Lights this camp's cold hearth."};
        if (const auto *camp = world_.camp_for_hand(point))
            return refused(camp->fire ? "The fire burns already." : "This camp has no hearth yet.");
        return no_camp();
    case HandTool::flood:
        if (world_.flood())
            return refused("A flood runs: " + std::to_string(flood_seconds()) + " s to go.");
        if (!world_.flood_reaches(point))
            return refused("This lies outside the world.");
        return {point, settings.flood_radius, true,
                "Water closes the ring for " + seconds(static_cast<double>(settings.flood_seconds)) + "."};
    case HandTool::drought:
        if (world_.drought_ticks() > 0)
            return {point, 0, false, "A drought runs: " + std::to_string(drought_seconds()) + " s to go."};
        return {point, 0, true,
                "Halves the wild growth everywhere for " +
                    seconds(static_cast<double>(settings.drought_seconds)) + "."};
    case HandTool::hunters:
        if (const int pack = hunter_founder_ ? world_.pack_size(point, *hunter_founder_) : 0; pack > 0)
            return {point, settings.hand_radius, true,
                    "Releases " + pieces(pack, "hunter", "hunters") + " in the ring.", pack};
        return refused("There is no room for a pack here.");
    case HandTool::move:
        break;
    }
    return {point, settings.hand_radius, true,
            "Scatters " + pieces(settings.hand_pieces, "piece", "pieces") + " of food in the ring."};
}

std::vector<std::pair<HandTool, std::uint64_t>> Application::touched() const {
    const auto &tally = world_.tally();
    std::vector<std::pair<HandTool, std::uint64_t>> uses;
    for (const auto tool : hand_tools) {
        const auto used = tool == HandTool::fire      ? tally.hand_fires
                          : tool == HandTool::wood    ? tally.hand_wood
                          : tool == HandTool::stone   ? tally.hand_stones
                          : tool == HandTool::flood   ? tally.floods
                          : tool == HandTool::drought ? tally.droughts
                          : tool == HandTool::hunters ? tally.hand_hunters
                          : tool == HandTool::move    ? tally.moved
                                                      : tally.scattered;
        if (used > 0)
            uses.emplace_back(tool, used);
    }
    return uses;
}

namespace {
std::uint64_t seconds_of(const World &world, std::uint64_t ticks, double left) {
    const auto per_second = static_cast<std::uint64_t>(ticks_per_second(world.settings()));
    return per_second > 0 ? ticks / per_second + (ticks % per_second != 0 ? 1U : 0U) : whole_seconds(left);
}
}

std::uint64_t Application::drought_seconds() const {
    return seconds_of(world_, world_.drought_ticks(), world_.drought_left());
}

std::uint64_t Application::flood_seconds() const {
    const auto &flood = world_.flood();
    return flood ? seconds_of(world_, flood->ticks_left, world_.flood_left()) : 0;
}

std::string Application::flood_countdown() const {
    return world_.flood() ? "FLOOD " + std::to_string(flood_seconds()) + " S" : std::string{};
}

std::string Application::drought_countdown() const {
    return world_.drought_ticks() == 0 ? std::string{}
                                       : "DROUGHT " + std::to_string(drought_seconds()) + " S";
}

}
