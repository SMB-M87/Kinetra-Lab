#include "demo/snapshot.h"
#include "demo/simulation.h"
#include "demo/world/agent.h"
#include "demo/world/body_store.h"
#include "demo/world/flow_fields.h"
#include "demo/world/passing_adapter.h"
#include "demo/world/player_walker.h"
#include "demo/world/population.h"
#include "demo/world/rule_runner.h"
#include "demo/world/scene_layout.h"
#include "demo/world/selection.h"
#include "demo/world/showcase.h"
#include "demo/world/showcase_legs.h"
#include "demo/world/showcase_runner.h"
#include "demo/world/showcase_scripts.h"
#include "demo/world/terrain.h"
#include "demo/world/terrain_streamer.h"
#include "demo/world/tuning.h"

#include <kinetra/simulation/distance_field.h>
#include <kinetra/simulation/fingerprint.h>
#include <kinetra/simulation/physics.h>
#include <kinetra/simulation/random.h>
#include <kinetra/simulation/snapshot.h>
#include <kinetra/simulation/state_text.h>
#include <kinetra/simulation/weighted_grid.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <istream>
#include <memory>
#include <optional>
#include <ostream>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace demo {

using kinetra::StateReader;
using kinetra::StateWriter;

namespace {

constexpr std::string_view state_tag = "demo-state";
constexpr std::uint32_t state_version = 4;
constexpr std::size_t most_stored_rules = 4096;
constexpr std::size_t most_text = 4096;

[[noreturn]] void invalid(const std::string &what) {
    throw std::runtime_error("Invalid demo state: " + what);
}

template <class Build> auto checked(const char *what, Build build) {
    try {
        return build();
    } catch (const std::invalid_argument &error) {
        invalid(std::string(what) + ": " + error.what());
    }
}

void write(StateWriter &out, kinetra::BodyHandle handle) {
    out << handle.slot << handle.generation;
}
kinetra::BodyHandle read_handle(StateReader &in) {
    kinetra::BodyHandle handle;
    in >> handle.slot >> handle.generation;
    return handle;
}
void write_text(StateWriter &out, std::string_view tag, const std::string &text) {
    out.list(tag, std::vector<unsigned char>(text.begin(), text.end()));
}
std::string read_text(StateReader &in, std::string_view tag) {
    const auto text = in.list<unsigned char>(tag, most_text);
    return {text.begin(), text.end()};
}
void write(StateWriter &out, kinetra::Aabb area) {
    out << area.min << area.max;
}
kinetra::Aabb read_area(StateReader &in) {
    kinetra::Aabb area;
    in >> area.min >> area.max;
    return area;
}
void write(StateWriter &out, Terrain::Coordinate coordinate) {
    out << coordinate.x << coordinate.y;
}
Terrain::Coordinate read_coordinate(StateReader &in) {
    Terrain::Coordinate coordinate;
    in >> coordinate.x >> coordinate.y;
    return coordinate;
}
void write_handles(StateWriter &out, std::string_view tag, std::span<const kinetra::BodyHandle> handles) {
    out.line(tag) << handles.size();
    for (const auto handle : handles)
        write(out, handle);
}
std::vector<kinetra::BodyHandle> read_handles(StateReader &in, std::string_view tag) {
    std::vector<kinetra::BodyHandle> handles(in.line(tag).value<std::size_t>());
    if (handles.size() > (std::size_t{1} << 24))
        invalid(std::string(tag) + " too many");
    for (auto &handle : handles)
        handle = read_handle(in);
    in.end_line();
    return handles;
}

void store_tuning(StateWriter &out, const Tuning &tuning) {
    const auto &m = tuning.motion;
    out.line("tuning.motion") << m.max_speed << m.max_acceleration << m.response_time << m.lookahead
                              << m.clearance << m.separation_radius << m.separation_weight << m.horizon
                              << m.passing_bias << m.geometry.exact_predicates << m.geometry.rotational_sweep
                              << m.geometry.guaranteed_avoidance << m.geometry.guarantee_mutation;
    const auto &w = tuning.wander;
    out.line("tuning.wander") << w.mode << w.range << w.reach << w.jitter;
    const auto &p = tuning.paths;
    out.line("tuning.paths") << p.smoothing << p.pursuit << p.flow_fields << p.flow_field_agents
                             << p.flow_field_radius << p.slot_assignment << p.flow_field_walk;
}
Tuning restore_tuning(StateReader &in) {
    Tuning tuning;
    auto &m = tuning.motion;
    in.line("tuning.motion") >> m.max_speed >> m.max_acceleration >> m.response_time >> m.lookahead >>
        m.clearance >> m.separation_radius >> m.separation_weight >> m.horizon >> m.passing_bias >>
        m.geometry.exact_predicates >> m.geometry.rotational_sweep >> m.geometry.guaranteed_avoidance;
    m.geometry.guarantee_mutation = in.choice(kinetra::GuaranteeMutation::minimax_relaxation);
    auto &w = tuning.wander;
    in.line("tuning.wander");
    w.mode = in.choice(WanderMode::route);
    in >> w.range >> w.reach >> w.jitter;
    auto &p = tuning.paths;
    in.line("tuning.paths");
    p.smoothing = in.choice(kinetra::PathSmoothing::fillet);
    in >> p.pursuit >> p.flow_fields >> p.flow_field_agents >> p.flow_field_radius >> p.slot_assignment >>
        p.flow_field_walk;
    checked("tuning", [&] {
        validate(tuning);
        return 0;
    });
    return tuning;
}

}

void BodyStore::store_state(StateWriter &out) const {
    world_.store_state(out);
    write_handles(out, "movers", movers_);
    out.line("player");
    write(out, player_);
}
void BodyStore::restore_state(StateReader &in) {
    kinetra::World world = world_;
    world.restore_state(in);
    auto movers = read_handles(in, "movers");
    in.line("player");
    const auto player = read_handle(in);
    in.end_line();
    for (const auto mover : movers)
        if (!world.contains(mover))
            invalid("a mover names no body");
    if (player != kinetra::BodyHandle{} && std::ranges::find(movers, player) == movers.end())
        invalid("the player is not a mover");
    world_ = std::move(world);
    movers_ = std::move(movers);
    player_ = player;
    mover_of_slot_.clear();
    index_movers(0);
}

void Terrain::store_state(StateWriter &out) const {
    out.line("terrain") << view_.has_value();
    if (view_) {
        write(out, view_->first);
        out << view_->second;
    }
}
void Terrain::restore_state(StateReader &in) {
    if (!in.line("terrain").value<bool>()) {
        cache_.clear();
        view_.reset();
        return;
    }
    const auto view = read_area(in);
    const int margin = in.value<int>();
    in.end_line();
    checked("terrain view", [&] { return update(view, margin); });
}

void TerrainStreamer::store_state(StateWriter &out) const {
    terrain_.store_state(out);
    preview_.store_state(out);
    out.line("streamer");
    write(out, origin_);
    write(out, navigation_area_);
    out << navigation_revision_;
    out.count("streamer.loaded", loaded_.size());
    for (std::size_t i = 0; i < loaded_.size(); ++i) {
        kinetra::store_state(out, loaded_[i]);
        out.line("streamer.source") << sources_[i].has_value();
        if (sources_[i]) {
            write(out, sources_[i]->first);
            out << sources_[i]->second;
        }
        write(out, handles_[i]);
    }
}
void TerrainStreamer::restore_state(StateReader &in) {
    terrain_.restore_state(in);
    preview_.restore_state(in);
    in.line("streamer");
    const auto origin = read_coordinate(in);
    const auto area = read_area(in);
    const auto revision = in.value<std::uint64_t>();
    std::vector<kinetra::Body> loaded(in.count("streamer.loaded"));
    std::vector<std::optional<Source>> sources(loaded.size());
    std::vector<kinetra::BodyHandle> handles(loaded.size());
    for (std::size_t i = 0; i < loaded.size(); ++i) {
        kinetra::restore_state(in, loaded[i]);
        if (in.line("streamer.source").value<bool>()) {
            const auto coordinate = read_coordinate(in);
            const auto index = in.value<std::size_t>();
            const auto chunk = terrain_.chunks().find(coordinate);
            if (chunk != terrain_.chunks().end() && index >= chunk->second.size())
                invalid("a loaded body names no body of its chunk");
            sources[i].emplace(coordinate, index);
        }
        handles[i] = read_handle(in);
    }
    origin_ = origin;
    if (revision != 0)
        checked("navigation", [&] {
            navigation_.rebuild(area, loaded);
            return 0;
        });
    navigation_area_ = area;
    navigation_revision_ = revision;
    loaded_ = std::move(loaded);
    sources_ = std::move(sources);
    handles_ = std::move(handles);
    dropped_.clear();
    index_loaded();
}

void Agent::store_state(StateWriter &out) const {
    out.line("agent") << length_scale_;
    write(out, body_);
    out << home_ << goal_ << active_ << steers_without_route_ << on_field_ << heading_ << wander_angle_
        << stalled_ << wander_drift_due_ << activity_.index();
    if (const auto *wandering = activity_.get_if<Wandering>())
        out << wandering->leg_left;
    else if (const auto *travelling = activity_.get_if<Travelling>())
        out << travelling->time_left << travelling->hold_after;
    if (on_field_)
        out << field_heading_;
    trip_.store_state(out);
    kinetra::store_state(out, "agent.random", random_);
}
Agent Agent::restored_state(StateReader &in) {
    const auto scale = in.line("agent").value<float>();
    if (!std::isfinite(scale) || scale <= 0)
        invalid("an agent's length scale");
    Agent agent(read_handle(in), 0, {}, 0, scale);
    in >> agent.home_ >> agent.goal_ >> agent.active_ >> agent.steers_without_route_ >> agent.on_field_ >>
        agent.heading_ >> agent.wander_angle_ >> agent.stalled_ >> agent.wander_drift_due_;
    switch (in.value<std::size_t>()) {
    case Activity::index_of<Wandering>:
        agent.activity_ = Activity{Wandering{in.value<float>()}};
        break;
    case Activity::index_of<Travelling>: {
        Travelling travelling;
        in >> travelling.time_left >> travelling.hold_after;
        agent.activity_ = Activity{travelling};
        break;
    }
    case Activity::index_of<Holding>:
        agent.activity_ = Activity{Holding{}};
        break;
    default:
        invalid("an agent's activity");
    }
    if (agent.on_field_)
        in >> agent.field_heading_;
    in.end_line();
    agent.trip_.restore_state(in);
    kinetra::restore_state(in, "agent.random", agent.random_);
    return agent;
}

void Population::store_state(StateWriter &out) const {
    out.line("population") << populated_.size();
    for (const auto chunk : populated_)
        write(out, chunk);
    out.count("population.agents", agents_.size());
    for (const auto &agent : agents_)
        agent.store_state(out);
}
void Population::restore_state(StateReader &in) {
    std::set<Terrain::Coordinate> populated;
    const auto chunks = in.line("population").value<std::size_t>();
    if (chunks > (std::size_t{1} << 24))
        invalid("too many populated chunks");
    for (std::size_t i = 0; i < chunks; ++i)
        populated.insert(read_coordinate(in));
    in.end_line();
    std::vector<Agent> agents;
    const auto count = in.count("population.agents");
    agents.reserve(count);
    for (std::size_t i = 0; i < count; ++i)
        agents.push_back(Agent::restored_state(in));
    populated_ = std::move(populated);
    agents_ = std::move(agents);
}

void PlayerWalker::store_state(StateWriter &out) const {
    walk_.store_state(out);
}
void PlayerWalker::restore_state(StateReader &in) {
    walk_.restore_state(in);
}

void Selection::store_state(StateWriter &out) const {
    out.line("selection") << home_;
}
void Selection::restore_state(StateReader &in) {
    in.line("selection") >> home_;
    in.end_line();
}

void FlowFields::store_state(StateWriter &out) const {
    out.line("flow") << revision_ << origin_ << raster_.has_value();
    if (raster_) {
        out << raster_extent_ << raster_->cell_size();
        raster_->store_state(out);
    }
    out.count("flow.fields", fields_.size());
    for (const auto &field : fields_) {
        out.line("flow.field") << field.anchor << field.reach;
        out.list("flow.goals", field.goals);
    }
}
void FlowFields::restore_state(StateReader &in) {
    std::optional<std::uint64_t> revision;
    kinetra::Vec2 origin;
    in.line("flow") >> revision >> origin;
    std::optional<kinetra::WeightedGrid> raster;
    kinetra::Vec2 extent{};
    if (in.value<bool>()) {
        kinetra::Vec2 cell;
        in >> extent >> cell;
        raster.emplace(checked("flow raster", [&] { return kinetra::WeightedGrid(extent, cell); }));
        raster->restore_state(in);
    } else {
        in.end_line();
    }
    std::vector<FlowField> fields;
    const auto count = in.count("flow.fields");
    if (count > 0 && !raster)
        invalid("flow fields without their raster");
    for (std::size_t i = 0; i < count; ++i) {
        kinetra::Vec2 anchor;
        float reach{};
        in.line("flow.field") >> anchor >> reach;
        auto goals = in.list<kinetra::Vec2>("flow.goals");
        std::vector<kinetra::Vec2> local;
        for (const auto goal : goals)
            local.push_back(goal - origin);
        fields.push_back({anchor, std::move(goals), reach, checked("flow field", [&] {
                              return kinetra::DistanceField(*raster, std::span<const kinetra::Vec2>(local));
                          })});
    }
    revision_ = revision;
    origin_ = origin;
    raster_ = std::move(raster);
    raster_extent_ = extent;
    fields_ = std::move(fields);
    settled_.reset();
}

void PassingAdapter::store_state(StateWriter &out) const {
    out.line("passing") << on_;
    coordinator_.store_state(out);
    write_handles(out, "passing.movers", movers_);
}
void PassingAdapter::restore_state(StateReader &in, const kinetra::World &world) {
    bool on{};
    in.line("passing") >> on;
    in.end_line();
    kinetra::PassingCoordinator coordinator = coordinator_;
    coordinator.restore_state(in);
    auto movers = read_handles(in, "passing.movers");
    for (const auto handle : movers)
        if (!world.contains(handle))
            invalid("a passing mover names no body");
    on_ = on;
    coordinator_ = std::move(coordinator);
    movers_ = std::move(movers);
    events_.clear();
}

void ShowcaseLegs::store_state(StateWriter &out) const {
    out.count("legs", legs_.size());
    for (const auto &leg : legs_)
        out.line("leg") << leg.held << leg.released;
}
void ShowcaseLegs::restore_state(StateReader &in) {
    std::vector<Leg> legs(in.count("legs"));
    if (legs.size() != legs_.size())
        invalid("legs differ in count from the showcase's agents");
    for (auto &leg : legs)
        in.line("leg") >> leg.held >> leg.released;
    legs_ = std::move(legs);
    commanded_.clear();
}

void ShuttleScript::store_state(StateWriter &out) const {
    out.line("shuttle") << turn_ << pause_ << group_held_ << turns_;
    out.count("shuttle.agents", stops_.size());
    for (std::size_t i = 0; i < stops_.size(); ++i) {
        out.list("shuttle.stops", stops_[i]);
        out.line("shuttle.next") << next_[i];
    }
}
ShuttleScript ShuttleScript::restored_state(StateReader &in) {
    in.line("shuttle");
    const auto turn = in.choice(Turn::alone);
    float pause{}, held{};
    std::size_t turns{};
    in >> pause >> held >> turns;
    std::vector<std::vector<kinetra::Vec2>> stops(in.count("shuttle.agents"));
    std::vector<std::size_t> next(stops.size());
    for (std::size_t i = 0; i < stops.size(); ++i) {
        stops[i] = in.list<kinetra::Vec2>("shuttle.stops");
        in.line("shuttle.next") >> next[i];
        if (next[i] >= stops[i].size())
            invalid("a shuttle's next stop");
    }
    auto script = checked("shuttle", [&] { return ShuttleScript(std::move(stops), turn, pause); });
    script.next_ = std::move(next);
    script.group_held_ = held;
    script.turns_ = turns;
    return script;
}

void RoamScript::store_state(StateWriter &out) const {
    out.line("roam") << agents_;
    write(out, area_);
    out << pause_;
    kinetra::store_state(out, "roam.random", random_);
}
RoamScript RoamScript::restored_state(StateReader &in) {
    const auto agents = in.line("roam").value<std::size_t>();
    const auto area = read_area(in);
    const auto pause = in.value<float>();
    auto script = checked("roam", [&] { return RoamScript(agents, area, pause, 0); });
    kinetra::restore_state(in, "roam.random", script.random_);
    return script;
}

void FollowScript::store_state(StateWriter &out) const {
    out.line("follow") << rotate_ << command_due_;
    out.count("follow.lures", lures_.size());
    for (const auto &lure : lures_) {
        out.line("follow.lure") << lure.speed << lure.start;
        out.list("follow.loop", lure.loop);
    }
    out.count("follow.slots", slots_.size());
    for (const auto &slot : slots_)
        out.line("follow.slot") << slot.lure << slot.offset;
    out.list("follow.slot_of", slot_of_);
    out.list("follow.travelled", travelled_);
}
FollowScript FollowScript::restored_state(StateReader &in) {
    bool rotate{};
    double due{};
    in.line("follow") >> rotate >> due;
    std::vector<Lure> lures(in.count("follow.lures"));
    for (auto &lure : lures) {
        in.line("follow.lure") >> lure.speed >> lure.start;
        lure.loop = in.list<kinetra::Vec2>("follow.loop");
    }
    std::vector<Slot> slots(in.count("follow.slots"));
    for (auto &slot : slots)
        in.line("follow.slot") >> slot.lure >> slot.offset;
    auto slot_of = in.list<std::size_t>("follow.slot_of");
    auto travelled = in.list<float>("follow.travelled");
    const auto lure_count = lures.size();
    const auto slot_count = slots.size();
    auto script = checked("follow", [&] { return FollowScript(std::move(lures), std::move(slots), rotate); });
    std::vector<bool> taken(slot_count);
    if (slot_of.size() != slot_count || travelled.size() != lure_count)
        invalid("a follow script's slots or lures differ in count");
    for (const auto slot : slot_of) {
        if (slot >= slot_count || taken[slot])
            invalid("a follow script's slot");
        taken[slot] = true;
    }
    if (!std::isfinite(due) || !std::ranges::all_of(travelled, [](float d) { return std::isfinite(d); }))
        invalid("a follow script's time or distance");
    script.slot_of_ = std::move(slot_of);
    script.travelled_ = std::move(travelled);
    script.command_due_ = due;
    return script;
}

void Showcase::store_state(StateWriter &out) const {
    out.line("showcase") << script_.index() << tracking_;
    std::visit([&](const auto &script) { script.store_state(out); }, script_);
    legs_.store_state(out);
}
Showcase Showcase::restored_state(StateReader &in) {
    const auto kind = in.line("showcase").value<std::size_t>();
    const auto tracking = in.value<bool>();
    in.end_line();
    const auto script = [&]() -> Script {
        switch (kind) {
        case 0:
            return ShuttleScript::restored_state(in);
        case 1:
            return RoamScript::restored_state(in);
        case 2:
            return FollowScript::restored_state(in);
        default:
            invalid("a showcase's script");
        }
    };
    Showcase showcase(script(), 0);
    showcase.tracking_ = tracking;
    showcase.legs_.restore_state(in);
    return showcase;
}

void ShowcaseRunner::store_state(StateWriter &out) const {
    out.line("showcase.runs") << showcase_.has_value();
    if (showcase_)
        showcase_->store_state(out);
}
void ShowcaseRunner::restore_state(StateReader &in) {
    if (in.line("showcase.runs").value<bool>())
        showcase_.emplace(Showcase::restored_state(in));
    else
        showcase_.reset();
}

void RuleRunner::store_state(StateWriter &out) const {
    out.line("rules") << radius_ << seed_ << elapsed_ << rules_.size() << walls_;
    for (std::size_t i = 0; i < rules_.size(); ++i) {
        const auto &[at, every, times, enter, open] = rules_[i];
        out.line("rule") << at << every << times << entered_[i] << enter.agents;
        write(out, enter.area);
        out << enter.leave;
        out.list("rule.stops", enter.stops);
        out.line("rule.opens") << open.has_value();
        if (open) {
            out << open->seconds;
            write_text(out, "rule.wall", open->wall);
        }
    }
    out.count("doors", doors_.size());
    for (const auto &door : doors_) {
        out.line("door") << door.wall << door.open;
        write_text(out, "door.name", door.name);
        kinetra::store_state(out, door.body);
    }
    out.count("travellers", travellers_.size());
    for (const auto &traveller : travellers_) {
        out.line("traveller");
        write(out, traveller.body);
        out << traveller.rule << traveller.next << traveller.waited << traveller.arrived;
    }
}
void RuleRunner::restore_state(StateReader &in) {
    const auto radius = in.line("rules").value<float>();
    const auto seed = in.value<std::uint32_t>();
    const auto elapsed = in.value<double>();
    const auto count = in.value<std::size_t>();
    const auto walls = in.value<std::size_t>();
    if (!std::isfinite(elapsed) || elapsed < 0)
        invalid("the time of the rules");
    if (count > most_stored_rules)
        invalid("too many rules");
    std::vector<RulePlan> rules(count);
    std::vector<std::uint64_t> entered(count);
    for (std::size_t i = 0; i < count; ++i) {
        auto &[at, every, times, enter, open] = rules[i];
        in.line("rule") >> at >> every >> times >> entered[i] >> enter.agents;
        enter.area = read_area(in);
        in >> enter.leave;
        enter.stops = in.list<kinetra::Vec2>("rule.stops");
        if (in.line("rule.opens").value<bool>()) {
            open.emplace().seconds = in.value<float>();
            open->wall = read_text(in, "rule.wall");
        }
    }
    std::vector<Door> doors(in.count("doors"));
    for (auto &door : doors) {
        in.line("door") >> door.wall >> door.open;
        door.name = read_text(in, "door.name");
        kinetra::restore_state(in, door.body);
    }
    auto runner =
        checked("rules", [&] { return RuleRunner(std::move(rules), std::move(doors), walls, radius, seed); });
    runner.elapsed_ = elapsed;
    runner.entered_ = std::move(entered);
    runner.travellers_.resize(in.count("travellers"));
    for (auto &traveller : runner.travellers_) {
        in.line("traveller");
        traveller.body = read_handle(in);
        in >> traveller.rule >> traveller.next >> traveller.waited >> traveller.arrived;
        if (traveller.rule >= count || traveller.next >= runner.rules_[traveller.rule].enter.stops.size() ||
            !std::isfinite(traveller.waited))
            invalid("an agent of a rule");
    }
    *this = std::move(runner);
}

Simulation::Simulation(float length_scale, std::uint32_t seed)
    : length_scale_(length_scale), bodies_(length_scale), streamer_(seed, length_scale),
      walker_(length_scale), population_(length_scale) {
}

void Simulation::store(std::ostream &out) const {
    StateWriter state(out);
    state.line(state_tag) << state_version << length_scale_ << streamer_.terrain().seed() << scenario_;
    write_text(state, "name", name_);
    store_tuning(state, tuning_);
    state.line("settings") << reciprocal_avoidance_ << following_;
    write(state, view_);
    state.line("counts") << avoidance_limited_ << smoothing_fallbacks_ << route_plans_ << field_builds_
                         << route_searches_;
    tick_.store_switches(state, "systems");
    bodies_.store_state(state);
    streamer_.store_state(state);
    population_.store_state(state);
    walker_.store_state(state);
    selection_.store_state(state);
    flow_fields_.store_state(state);
    showcase_runner().store_state(state);
    passing_adapter().store_state(state);
    rules_.store_state(state);
    state.line("end");
}

Simulation Simulation::restored(std::istream &in) {
    StateReader state(in);
    const auto version = state.line(state_tag).value<std::uint32_t>();
    if (version != state_version)
        invalid("version " + std::to_string(version) + " is not supported, only " +
                std::to_string(state_version));
    const auto scale = state.value<float>();
    const auto seed = state.value<std::uint32_t>();
    std::optional<Scenario> scenario;
    state >> scenario;
    state.end_line();
    if (!std::isfinite(scale) || scale <= 0)
        invalid("length scale");
    if (scenario && std::size_t(*scenario) > std::size_t(Scenario::rush_hour))
        invalid("scenario");
    auto name = read_text(state, "name");
    Simulation s(scale, seed);
    s.scenario_ = scenario;
    s.name_ = std::move(name);
    s.tuning_ = restore_tuning(state);
    state.line("settings") >> s.reciprocal_avoidance_ >> s.following_;
    s.view_ = read_area(state);
    state.end_line();
    state.line("counts") >> s.avoidance_limited_ >> s.smoothing_fallbacks_ >> s.route_plans_ >>
        s.field_builds_ >> s.route_searches_;
    state.end_line();
    s.tick_.restore_switches(state, "systems");
    s.bodies_.restore_state(state);
    s.streamer_.restore_state(state);
    s.population_.restore_state(state);
    s.walker_.restore_state(state);
    s.selection_.restore_state(state);
    s.flow_fields_.restore_state(state);
    s.showcase_runner().restore_state(state);
    s.passing_adapter().restore_state(state, s.bodies_.world());
    s.rules_.restore_state(state);
    state.line("end");
    state.end_line();
    const auto &world = s.bodies_.world();
    for (const auto &agent : s.population_.agents())
        if (!world.contains(agent.body()))
            invalid("an agent names no body");
    for (const auto handle : s.streamer_.handles())
        if (handle != kinetra::BodyHandle{} && !world.contains(handle))
            invalid("a loaded body names no body");
    if (!s.rules_.fits(s.streamer_))
        invalid("a door is not in its place among the walls");
    if (scenario == Scenario::terrain && !s.rules_.rules().empty())
        invalid("Terrain's streaming changes its agents, so it cannot run rules");
    if (scenario == Scenario::terrain && s.showcase_runner().showcase())
        invalid("Terrain's streaming changes its agents, so it cannot run a showcase");
    const auto agents = std::as_const(s.population_).agents();
    const auto travellers = s.rules_.travellers();
    if (travellers.size() > agents.size() ||
        !std::ranges::equal(agents.last(travellers.size()), travellers, {}, &Agent::body, &Traveller::body))
        invalid("the agents the rules let in are not the last of the population");
    if (const auto &showcase = s.showcase_runner().showcase();
        showcase && showcase->agent_count() > agents.size() - travellers.size())
        invalid("the showcase has more agents than the population");
    return s;
}

std::uint64_t Simulation::fingerprint() const {
    kinetra::Fingerprint hash;
    for (const auto &body : bodies_.world().bodies()) {
        hash.add(body.position);
        hash.add(body.velocity);
        hash.add(body.angle);
        hash.add(body.angular_velocity);
    }
    for (const auto handle : bodies_.movers()) {
        hash.add(handle.slot);
        hash.add(handle.generation);
    }
    for (const auto &agent : population_.agents()) {
        hash.add(agent.goal());
        hash.add(agent.active());
        hash.add(agent.wandering());
        hash.add(agent.holding());
    }
    hash.add(streamer_.origin());
    return hash.value();
}

void store_snapshot(std::ostream &out, const Simulation &simulation, std::uint64_t tick) {
    kinetra::write_snapshot_header(
        out, {std::string(snapshot_kind), snapshot_version, tick, simulation.fingerprint()});
    simulation.store(out);
}

Simulation restored_snapshot(std::istream &in) {
    const auto header = kinetra::read_snapshot_header(in, snapshot_kind);
    if (header.version != snapshot_version)
        throw std::runtime_error("Demo snapshot version " + std::to_string(header.version) +
                                 " is not supported, only " + std::to_string(snapshot_version));
    auto simulation = Simulation::restored(in);
    kinetra::check_restored(header, simulation);
    return simulation;
}

}
