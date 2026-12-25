#include "i4sim/testing/floor_changes.h"
#include "i4sim/simulation/floor_change.h"
#include "i4sim/simulation/snapshot.h"
#include "i4sim/testing/invariants.h"

#include <algorithm>
#include <array>
#include <optional>
#include <random>
#include <sstream>
#include <stdexcept>
#include <tuple>
#include <utility>

namespace i4sim::test {
namespace {
class Editor {
  public:
    explicit Editor(std::mt19937 &random) : random_(random) {}

    Blueprint edit(Blueprint floor) {
        const auto edits = 1 + below(4);
        for (std::size_t i = 0; i < edits; ++i)
            if (auto result = one(floor); std::holds_alternative<Edit>(result))
                floor = edited(std::move(result));
        return floor;
    }
    void disturb(Simulation &run) {
        const auto &floor = run.floor_plan();
        const auto &grid = floor.grid();
        const auto mover = below(run.fleet().movers.size());
        const auto cell = below(std::size_t(grid.width()) * std::size_t(grid.height()));
        const auto kind = below(6);
        if (kind < 3)
            run.move_to(mover, grid.center(int(cell)));
        else if (kind == 3)
            run.toggle_mover(mover);
        else if (kind == 4 && !run.production().producers().empty())
            run.toggle_producer(below(run.production().producers().size()));
        else if (kind == 5 && floor.aisle_origin(int(cell)))
            run.disrupt({DisruptionKind::aisle_block, cell, !floor.aisle_closed(int(cell))});
    }
    std::size_t below(std::size_t count) { return std::size_t(random_()) % count; }

  private:
    EditResult one(const Blueprint &floor) {
        const auto kind = below(8);
        const auto grid = detail::FloorPlan(floor).grid();
        const int cell = int(below(std::size_t(grid.width()) * std::size_t(grid.height())));
        if (kind < 3)
            return place_wall(floor, cell);
        if (kind < 5)
            return floor.zones.empty() ? place_wall(floor, cell)
                                       : delete_piece(floor, {PieceKind::wall, below(floor.zones.size())});
        if (kind == 5) {
            const auto columns = below(3);
            const auto rows = below(3);
            return resize_floor(floor, grid.width() + int(columns), grid.height() + int(rows));
        }
        if (kind == 6)
            return place_unit(floor, Model(std::size_t(Model::kuka) + below(4)), cell);
        return place_unit(floor, Model(below(std::size_t(Model::kuka))), cell);
    }
    std::mt19937 &random_;
};

constexpr std::array order_of_ends{EventKind::stall_ended, EventKind::passing_ended,
                                   EventKind::make_way_ended, EventKind::right_of_way_ended,
                                   EventKind::floor_changed};

std::string stored(const Simulation &simulation) {
    std::ostringstream out;
    store_snapshot(out, simulation);
    return out.str();
}
}

MotionSettings every_switch() {
    MotionSettings motion;
    motion.profile = SteeringProfile::reciprocal;
    motion.route_recovery = motion.parking_traffic = motion.junction_traffic = motion.corridor_traffic = true;
    motion.predictive_passing = motion.make_way = motion.departure_check = motion.right_of_way = true;
    return motion;
}

OpenSpells open_spells(std::span<const SimulationEvent> events) {
    OpenSpells spells;
    std::set<std::uint64_t> plans;
    const auto note = [&](const std::string &what, bool starts) {
        const bool fits = starts ? spells.open.insert(what).second : spells.open.erase(what) == 1;
        if (!fits)
            spells.faults.push_back(what + (starts ? " starts twice" : " ends without a start"));
    };
    for (const auto &event : events) {
        const auto one = std::to_string(event.movers[0]), pair = one + " " + std::to_string(event.movers[1]);
        switch (event.kind) {
        case EventKind::stall_started:
        case EventKind::stall_ended:
            note("stall " + one, event.kind == EventKind::stall_started);
            break;
        case EventKind::passing_formed:
            if (!plans.insert(event.plan).second)
                spells.faults.push_back("passing plan " + std::to_string(event.plan) + " is not new");
            [[fallthrough]];
        case EventKind::passing_ended:
            note("passing " + std::to_string(event.plan) + " of " + pair,
                 event.kind == EventKind::passing_formed);
            break;
        case EventKind::make_way_started:
        case EventKind::make_way_ended:
            note("make way " + pair, event.kind == EventKind::make_way_started);
            break;
        case EventKind::right_of_way_granted:
        case EventKind::right_of_way_ended:
            note("right of way " + one, event.kind == EventKind::right_of_way_granted);
            break;
        case EventKind::floor_changed:
            for (const auto &what : spells.open)
                spells.faults.push_back(what + " is open at a change");
            break;
        default:
            break;
        }
    }
    return spells;
}

std::vector<std::string> faults_of_change(const Simulation &before, const Simulation &after) {
    std::vector<std::string> faults;
    const auto expect = [&faults](bool holds, const std::string &what) {
        if (!holds)
            faults.push_back(what);
    };
    expect(after.ticks() == before.ticks() && after.time() == before.time(), "the clock moved");
    expect(after.state() == before.state(), "the run state changed");
    const auto &old_movers = before.fleet().movers, &movers = after.fleet().movers;
    expect(movers.size() >= old_movers.size(), "a mover is gone");
    for (std::size_t i = 0; i < std::min(movers.size(), old_movers.size()); ++i) {
        const auto &was = old_movers[i], &is = movers[i];
        const auto &id = was.definition.id;
        expect(is.definition == was.definition, id + " is another mover");
        expect(is.body.position == was.body.position && is.previous_position == was.body.position,
               id + " jumped");
        expect(is.body.velocity == Vec2{}, id + " does not stand still");
        expect(is.product == was.product && is.operator_held == was.operator_held, id + " lost its order");
        expect(is.distance == was.distance && is.idle_ticks == was.idle_ticks &&
                   is.transport_ticks == was.transport_ticks && is.interactions == was.interactions &&
                   is.collision_ticks == was.collision_ticks && is.contact_seconds == was.contact_seconds,
               id + " lost a count");
        expect(after.waiting(i).total == before.waiting(i).total, id + " lost waiting time");
    }
    const auto &old = before.production(), &now = after.production();
    expect(now.products().size() == old.products().size(), "an open order is gone");
    for (std::size_t i = 0; i < std::min(now.products().size(), old.products().size()); ++i) {
        const auto &was = old.products()[i], &is = now.products()[i];
        expect(is.id == was.id && is.kind == was.kind && is.state == was.state && is.step == was.step &&
                   is.mover == was.mover && is.producer == was.producer && is.rush == was.rush &&
                   is.created == was.created,
               "order " + std::to_string(was.id) + " changed");
    }
    expect(now.completed() == old.completed() &&
               now.completed_products().size() == old.completed_products().size(),
           "a completed order is gone");
    for (std::size_t i = 0; i < std::min(now.producers().size(), old.producers().size()); ++i) {
        const auto &was = old.producers()[i], &is = now.producers()[i];
        expect(is.definition == was.definition && is.queue == was.queue && is.product == was.product &&
                   is.remaining == was.remaining && is.blocked == was.blocked &&
                   is.interactions == was.interactions && is.processing_ticks == was.processing_ticks &&
                   is.idle_ticks == was.idle_ticks,
               was.definition.id + " changed");
    }
    const auto &motion = after.motion(), &old_motion = before.motion();
    expect(motion.collisions() == old_motion.collisions() &&
               motion.contact_ticks() == old_motion.contact_ticks() &&
               motion.border_contact_ticks() == old_motion.border_contact_ticks() &&
               motion.contact_seconds() == old_motion.contact_seconds(),
           "the contacts changed");
    expect(motion.safety_stops() == old_motion.safety_stops() &&
               motion.safety_stop_ticks() == old_motion.safety_stop_ticks(),
           "the safety stops changed");
    expect(after.stalls().stall_count() == before.stalls().stall_count(), "the stalls changed");
    std::uint64_t present = 0, was_present = 0;
    for (const auto ticks : after.floor_plan().presence())
        present += ticks;
    for (const auto ticks : before.floor_plan().presence())
        was_present += ticks;
    expect(present == was_present, "the busiest places lost ticks");
    const auto events = after.event_log().events();
    if (before.event_log().recording()) {
        const auto spells = open_spells(events);
        faults.insert(faults.end(), spells.faults.begin(), spells.faults.end());
        const auto added = events.subspan(before.event_log().size());
        expect(added.size() == open_spells(before.event_log().events()).open.size() + 1,
               "other spells ended than were open");
        expect(!added.empty() && added.back().kind == EventKind::floor_changed,
               "the change is not the last event");
        expect(std::ranges::is_sorted(added, {},
                                      [](const SimulationEvent &event) {
                                          const auto at = std::ranges::find(order_of_ends, event.kind) -
                                                          order_of_ends.begin();
                                          return std::tuple(at, event.plan == 0 ? event.movers[0] : 0);
                                      }),
               "the ends are not in their order");
        for (const auto &event : added)
            expect(event.tick == before.ticks(), "an event of the change has another tick");
    } else {
        expect(events.empty(), "a silent run got events");
    }
    return faults;
}

RandomOutcome run_random_edits(const RandomEdits &edits) {
    std::mt19937 random(edits.seed);
    Editor editor(random);
    Simulation run(load_blueprint(edits.floor), edits.seed);
    run.configure_motion(edits.motion);
    run.record_events(true);
    run.run();
    RandomOutcome outcome;
    std::optional<InvariantChecker> checker(std::in_place, edits.motion, run.blueprint().dimension);
    std::uint64_t next = 1 + editor.below(edits.longest_pause);
    const auto fault = [&](const std::string &what) {
        outcome.faults.push_back("tick " + std::to_string(run.ticks()) + ": " + what);
    };
    while (run.ticks() < edits.ticks && outcome.faults.empty()) {
        run.tick();
        checker->observe(run);
        if (checker->violations() > 0)
            fault(checker->first_violation());
        if (run.ticks() < next)
            continue;
        next = run.ticks() + 1 + editor.below(edits.longest_pause);
        if (edits.disturb) {
            const auto times = editor.below(4);
            for (std::size_t i = 0; i < times; ++i)
                editor.disturb(run);
            for (int i = 0; i < 40 && run.ticks() < edits.ticks; ++i) {
                run.tick();
                checker->observe(run);
            }
        }
        const auto wanted = editor.edit(draft_of(run));
        try {
            auto changed = changed_floor(run, wanted);
            if (changed.floor_changes().size() == run.floor_changes().size())
                continue;
            for (const auto &what : faults_of_change(run, changed))
                fault(what);
            std::istringstream text(stored(changed));
            auto again = restored_snapshot(text);
            run = std::move(changed);
            ++outcome.changes;
            checker.emplace(edits.motion, run.blueprint().dimension);
            for (int i = 0; i < 20 && run.ticks() < edits.ticks; ++i) {
                run.tick();
                again.tick();
                checker->observe(run);
            }
            if (stored(again) != stored(run))
                fault("the restored run went another way");
        } catch (const std::invalid_argument &) {
            ++outcome.refused;
        }
    }
    for (const auto &producer : run.production().producers())
        outcome.steps += producer.interactions;
    return outcome;
}
}
