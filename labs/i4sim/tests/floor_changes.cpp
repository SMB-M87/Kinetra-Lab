#include "i4sim/testing/floor_changes.h"
#include "i4sim/simulation/floor_change.h"
#include "i4sim/simulation/run_report.h"
#include "i4sim/simulation/snapshot.h"
#include "i4sim/testing/invariants.h"

#include <algorithm>
#include <array>
#include <cmath>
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
        if (run.fleet().movers.empty())
            return;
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
        const auto kind = below(14);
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
        if (kind == 7)
            return place_unit(floor, Model(below(std::size_t(Model::kuka))), cell);
        if (kind == 13) {
            const int rows = int(below(2));
            const int columns = int(below(3));
            return resize_floor(floor, std::max(1, grid.width() - columns),
                                std::max(1, grid.height() - rows));
        }
        const bool station = kind % 2 == 0;
        const auto count = station ? floor.producers.size() : floor.movers.size();
        if (count < 2)
            return EditRefusal::no_such_piece;
        const Piece piece{station ? PieceKind::station : PieceKind::mover, below(count)};
        if (kind >= 12)
            return turn_station(floor, piece);
        return kind >= 10 ? delete_piece(floor, piece) : move_piece(floor, piece, cell);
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

MotionSettings every_switch(MotionSettings motion) {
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

namespace {
template <class Units> std::optional<std::size_t> place_of(const Units &units, const auto &definition) {
    for (std::size_t i = 0; i < units.size(); ++i)
        if (units[i].definition.id == definition.id && units[i].definition.model == definition.model)
            return i;
    return std::nullopt;
}

class ChangeCheck {
  public:
    ChangeCheck(const Simulation &before, const Simulation &after) : before_(before), after_(after) {}

    void check_movers() {
        const auto &movers = after_.fleet().movers;
        for (std::size_t i = 0; i < before_.fleet().movers.size(); ++i) {
            const auto &was = before_.fleet().movers[i];
            const auto now = place_of(movers, was.definition);
            if (!now)
                continue;
            const auto &is = movers[*now];
            const auto &id = was.definition.id;
            const Vec2 place = is.definition == was.definition
                                   ? was.body.position
                                   : is.definition.position + is.body.half_extents;
            expect(is.body.position == place && is.previous_position == place, id + " jumped");
            if (!after_.motion_settings().planning.demand_parking)
                expect(is.parking == is.definition.position + is.body.half_extents, id + " parks elsewhere");
            expect(is.body.velocity == Vec2{}, id + " does not stand still");
            expect(is.product == was.product && is.operator_held == was.operator_held,
                   id + " lost its order");
            expect(is.distance == was.distance && is.idle_ticks == was.idle_ticks &&
                       is.transport_ticks == was.transport_ticks && is.interactions == was.interactions &&
                       is.collision_ticks == was.collision_ticks && is.contact_seconds == was.contact_seconds,
                   id + " lost a count");
            expect(after_.waiting(*now).total == before_.waiting(i).total &&
                       after_.waiting(*now).current == before_.waiting(i).current,
                   id + " lost waiting time");
        }
        if (after_.motion_settings().planning.demand_parking)
            check_parking();
    }
    void check_orders() {
        const auto &old = before_.production(), &now = after_.production();
        expect(now.products().size() == old.products().size(), "an open order is gone or new");
        for (const auto &was : old.products())
            check_order(was);
        expect(now.completed() == old.completed() &&
                   std::ranges::equal(now.completed_products(), old.completed_products(), {}, &Product::id,
                                      &Product::id),
               "a completed order is gone");
    }
    void check_stations() {
        for (const auto &was : before_.production().producers()) {
            const auto &id = was.definition.id;
            const auto now = place_of(after_.production().producers(), was.definition);
            if (!now)
                continue;
            const auto &is = after_.production().producers()[*now];
            auto queue = was.queue;
            std::erase_if(queue, [&](std::uint64_t order) {
                const auto *open = find(after_.production().products(), order);
                return !open || open->producer != now;
            });
            expect(is.queue == queue, id + " has another queue");
            const bool goes_on = was.product && is.definition == was.definition &&
                                 std::ranges::count(queue, *was.product) == 1 &&
                                 !mover_moved(*find(before_.production().products(), *was.product));
            expect(is.product == (goes_on ? was.product : std::nullopt) &&
                       is.remaining == (goes_on ? was.remaining : 0),
                   id + " has another step under way");
            expect(is.blocked == was.blocked && is.interactions == was.interactions &&
                       is.processing_ticks == was.processing_ticks && is.idle_ticks == was.idle_ticks,
                   id + " lost a count");
        }
    }
    void check_totals() {
        const auto &motion = after_.motion(), &old_motion = before_.motion();
        expect(motion.collisions() == old_motion.collisions() &&
                   motion.contact_ticks() == old_motion.contact_ticks() &&
                   motion.border_contact_ticks() == old_motion.border_contact_ticks() &&
                   motion.contact_seconds() == old_motion.contact_seconds(),
               "the contacts changed");
        expect(motion.safety_stops() == old_motion.safety_stops() &&
                   motion.safety_stop_ticks() == old_motion.safety_stop_ticks(),
               "the safety stops changed");
        expect(after_.stalls().stall_count() == before_.stalls().stall_count(), "the stalls changed");
        const auto &grid = after_.floor_plan().grid(), &old_grid = before_.floor_plan().grid();
        std::uint64_t present = 0, was_present = 0;
        for (const auto ticks : after_.floor_plan().presence())
            present += ticks;
        for (int cell = 0; cell < old_grid.width() * old_grid.height(); ++cell)
            if (grid.cell(old_grid.center(cell)) >= 0)
                was_present += before_.floor_plan().presence()[std::size_t(cell)];
        expect(present == was_present, "the busiest places lost ticks");
        const auto report = run_report(after_), old_report = run_report(before_);
        expect(near(report.distance, old_report.distance), "the report lost distance");
        expect(near(report.waiting_share, old_report.waiting_share), "the report lost waiting time");
        expect(report.disruptions.size() == old_report.disruptions.size(), "the report lost a disruption");
        for (std::size_t i = 0; i < std::min(report.disruptions.size(), old_report.disruptions.size()); ++i)
            expect(report.disruptions[i].target == old_report.disruptions[i].target &&
                       (!old_report.disruptions[i].ended ||
                        report.disruptions[i].ended == old_report.disruptions[i].ended),
                   "a disruption has another target or end");
    }
    void expect(bool holds, const std::string &what) {
        if (!holds)
            faults.push_back(what);
    }
    std::vector<std::string> faults;

  private:
    void check_parking() {
        const auto &fleet = after_.fleet();
        const auto &movers = fleet.movers;
        const Simulation fresh(after_.blueprint());
        const auto start = [](const Mover &mover) {
            return mover.definition.position + mover.body.half_extents;
        };
        const auto before = [&](const Mover &mover) -> const Mover * {
            const auto at = place_of(before_.fleet().movers, mover.definition);
            return at && before_.fleet().movers[*at].definition == mover.definition
                       ? &before_.fleet().movers[*at]
                       : nullptr;
        };
        std::vector<bool> taken(movers.size());
        for (std::size_t i = 0; i < movers.size(); ++i) {
            const auto &is = movers[i];
            const auto &id = is.definition.id;
            const auto owner_of = [&](Vec2 place) {
                return std::size_t(std::ranges::find_if(movers,
                                                        [&](const Mover &other) {
                                                            return other.body.half_extents ==
                                                                       is.body.half_extents &&
                                                                   start(other) == place;
                                                        }) -
                                   movers.begin());
            };
            const auto owner = owner_of(is.parking);
            expect(owner < movers.size(), id + " parks at no place of the floor");
            if (owner == movers.size())
                continue;
            expect(!taken[owner], id + " shares its place");
            taken[owner] = true;
            expect(fleet.enclosed[i] == fresh.fleet().enclosed[owner], id + " has another place's walls");
            const auto *was = before(is);
            if (!was) {
                expect(is.parking == start(is), id + " parks elsewhere");
                continue;
            }
            const auto old = owner_of(was->parking);
            expect(old == movers.size() || !before(movers[old]) || is.parking == was->parking,
                   id + " lost its place");
        }
    }
    static bool near(double a, double b) { return std::abs(a - b) <= 1e-9 * std::max(1.0, std::abs(b)); }
    static const Product *find(const std::vector<Product> &orders, std::uint64_t id) {
        const auto at = std::ranges::find(orders, id, &Product::id);
        return at == orders.end() ? nullptr : &*at;
    }
    bool mover_moved(const Product &was) const {
        if (!was.mover)
            return false;
        const auto &definition = before_.fleet().movers[*was.mover].definition;
        const auto now = place_of(after_.fleet().movers, definition);
        return !now || after_.fleet().movers[*now].definition != definition;
    }
    void check_order(const Product &was) {
        const auto name = "order " + std::to_string(was.id);
        const auto *is = find(after_.production().products(), was.id);
        if (!is) {
            faults.push_back(name + " is lost");
            return;
        }
        expect(is->kind == was.kind && is->step == was.step && is->rush == was.rush &&
                   is->created == was.created && is->transport_ticks == was.transport_ticks &&
                   is->processing_ticks == was.processing_ticks && is->distance == was.distance,
               name + " changed");
        const auto mover =
            was.mover ? place_of(after_.fleet().movers, before_.fleet().movers[*was.mover].definition)
                      : std::nullopt;
        expect(is->mover == mover, name + " has another mover");
        const auto &stations = after_.production().producers();
        const auto station =
            was.producer && mover
                ? place_of(stations, before_.production().producers()[*was.producer].definition)
                : std::nullopt;
        expect(is->producer == station, name + " has another station");
        const bool gone = !mover || (was.producer && !station);
        const bool starts_over =
            !gone && was.producer &&
            (mover_moved(was) ||
             stations[*station].definition != before_.production().producers()[*was.producer].definition) &&
            (was.state == ProductState::processing || was.state == ProductState::queued);
        expect(is->state == (gone          ? ProductState::waiting
                             : starts_over ? ProductState::transporting
                                           : was.state),
               name + " is in another state");
    }
    const Simulation &before_, &after_;
};
}

std::vector<std::string> faults_of_change(const Simulation &before, const Simulation &after) {
    ChangeCheck check(before, after);
    const auto expect = [&check](bool holds, const std::string &what) { check.expect(holds, what); };
    auto &faults = check.faults;
    expect(after.ticks() == before.ticks() && after.time() == before.time(), "the clock moved");
    expect(after.state() == before.state(), "the run state changed");
    check.check_movers();
    check.check_orders();
    check.check_stations();
    check.check_totals();
    const auto events = after.event_log().events();
    if (before.event_log().recording()) {
        const auto spells = open_spells(events);
        faults.insert(faults.end(), spells.faults.begin(), spells.faults.end());
        const auto added = events.subspan(before.event_log().size());
        expect(added.size() == open_spells(before.event_log().events()).open.size() + 1,
               "other spells ended than were open");
        expect(!added.empty() && added.back().kind == EventKind::floor_changed,
               "the change is not the last event");
        const auto ending_mover = [](const SimulationEvent &event) {
            return event.kind == EventKind::make_way_ended ? event.movers[1] : event.movers[0];
        };
        expect(std::ranges::is_sorted(added, {},
                                      [&](const SimulationEvent &event) {
                                          const auto at = std::ranges::find(order_of_ends, event.kind) -
                                                          order_of_ends.begin();
                                          return std::tuple(at, event.plan == 0 ? ending_mover(event) : 0);
                                      }),
               "the ends are not in their order");
        expect(std::ranges::adjacent_find(added,
                                          [&](const SimulationEvent &one, const SimulationEvent &next) {
                                              return one.kind == EventKind::make_way_ended &&
                                                     next.kind == one.kind &&
                                                     ending_mover(one) == ending_mover(next);
                                          }) == added.end(),
               "a mover ends making way twice");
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
    while (run.ticks() < edits.ticks && run.state() == RunState::running && outcome.faults.empty()) {
        run.tick();
        checker->observe(run);
        outcome.work.observe(run);
        for (std::size_t i = 0; i < run.fleet().movers.size(); ++i)
            outcome.yields += run.fleet().yields_to_cycle(i);
        if (checker->violations() > 0)
            fault(checker->first_violation());
        if (plans_drive(edits.motion) && run.planning().check(run.fleet()).conflicts > 0)
            fault("two plans meet");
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
            if (checker->violations() > 0)
                fault(checker->first_violation());
        }
        const auto wanted = editor.edit(draft_of(run));
        try {
            auto changed = changed_floor(run, wanted);
            if (changed.floor_changes().size() == run.floor_changes().size())
                continue;
            for (const auto &what : faults_of_change(run, changed))
                fault(what);
            const auto &size = changed.blueprint().dimension, &old_size = run.blueprint().dimension;
            outcome.moved += changed.floor_changes().back().moved > 0;
            outcome.removed += changed.floor_changes().back().removed > 0;
            outcome.smaller += size.x < old_size.x || size.y < old_size.y;
            outcome.with_failed += std::ranges::any_of(
                run.fleet().movers, [](const Mover &mover) { return mover.operator_held && mover.product; });
            outcome.with_closed += run.floor_plan().any_closed();
            std::istringstream text(stored(changed));
            auto again = restored_snapshot(text);
            for (const auto &station : run.production().producers())
                if (!place_of(changed.production().producers(), station.definition))
                    outcome.steps += station.interactions;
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
