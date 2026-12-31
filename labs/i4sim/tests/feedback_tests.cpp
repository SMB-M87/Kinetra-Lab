#include "i4sim/blueprint/blueprint.h"
#include "i4sim/control/blueprint_session.h"
#include "i4sim/presentation/detail/feedback.h"
#include "i4sim/simulation/simulation.h"
#include "i4sim/testing/named_motion.h"
#include "i4sim/testing/showcase.h"

#include <kinetra/view/motion.h>
#include <kinetra/view/ui/theme.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <vector>

using namespace i4sim;

namespace {
constexpr double frame = 1.0 / 60;
constexpr double pulse_seconds = kinetra::feedback_tight.pulse_seconds;

struct Shown {
    std::size_t mover{};
    FeedbackMoment moment{};
    friend bool operator==(const Shown &, const Shown &) = default;
};

std::vector<Shown> started(const Feedback &feedback) {
    std::vector<Shown> result;
    for (const auto &ring : feedback.rings())
        if (ring.pulse.moving({}) && ring.pulse.progress({}) == 0)
            result.push_back({ring.mover, ring.moment});
    return result;
}

std::ptrdiff_t visible(const Feedback &feedback, const kinetra::ui::Motion &motion = {}) {
    return std::ranges::count_if(feedback.rings(), [&](const FeedbackRing &ring) {
        return ring.pulse.moving(motion) || ring.pulse.highlighted(motion);
    });
}

Simulation head_on(const MotionSettings &motion) {
    Simulation simulation(load_blueprint(test::showcase_blueprint("corridor-passing")));
    simulation.set_workload(false);
    simulation.configure_motion(motion);
    REQUIRE(simulation.move_to(0, {1900, 700}));
    REQUIRE(simulation.move_to(1, {300, 700}));
    simulation.run();
    return simulation;
}

Simulation factory(std::uint32_t seed = 42, std::string_view floor = "1680x960+") {
    Simulation simulation(load_blueprint(test::blueprint_directory() / (std::string(floor) + ".json")), seed);
    simulation.run();
    return simulation;
}
}

TEST_CASE("a mover that stalls gets one ring in the blocked moment, and one more when it is freed") {
    auto simulation = head_on(test::with_original());
    Feedback feedback;
    feedback.advance(frame, simulation, 1);
    std::vector<Shown> moments;
    std::vector<std::uint64_t> at;
    for (int tick = 0; tick < 1500; ++tick) {
        simulation.tick();
        feedback.advance(frame, simulation, 1);
        for (const auto &shown : started(feedback)) {
            moments.push_back(shown);
            at.push_back(simulation.ticks());
        }
    }
    REQUIRE(moments.size() == 2);
    for (std::size_t i = 0; i < moments.size(); ++i) {
        CAPTURE(i);
        CHECK(moments[i].moment == FeedbackMoment::blocked);
        const auto stall = simulation.stalls().details(moments[i].mover);
        REQUIRE(stall);
        CHECK(stall->detected_at == at[i]);
    }
    CHECK(moments[0].mover != moments[1].mover);

    REQUIRE(simulation.move_to(0, simulation.fleet().movers[0].body.position));
    for (int tick = 0; tick < 5 && simulation.stalls().details(0); ++tick) {
        simulation.tick();
        feedback.advance(frame, simulation, 1);
    }
    REQUIRE_FALSE(simulation.stalls().details(0));
    CHECK(started(feedback) == std::vector<Shown>{{0, FeedbackMoment::freed}});
}

TEST_CASE("a mover that fails and is repaired pulses once each, also while the run is paused") {
    Simulation simulation(load_blueprint(test::showcase_blueprint("corridor-passing")));
    Feedback feedback;
    feedback.advance(frame, simulation, 1);
    CHECK(visible(feedback) == 0);
    simulation.toggle_mover(1);
    feedback.advance(frame, simulation, 1);
    CHECK(started(feedback) == std::vector<Shown>{{1, FeedbackMoment::blocked}});
    feedback.advance(frame, simulation, 1);
    CHECK(started(feedback).empty());
    CHECK(visible(feedback) == 1);
    feedback.advance(pulse_seconds, simulation, 1);
    CHECK(visible(feedback) == 0);
    simulation.toggle_mover(1);
    feedback.advance(frame, simulation, 1);
    CHECK(started(feedback) == std::vector<Shown>{{1, FeedbackMoment::freed}});
    CHECK(simulation.ticks() == 0);
}

TEST_CASE("a stalled mover that fails pulses as blocked, not as freed") {
    auto simulation = head_on(test::with_planner_off());
    for (int tick = 0; tick < 1500; ++tick)
        simulation.tick();
    REQUIRE(simulation.stalls().details(0));
    Feedback feedback;
    feedback.advance(frame, simulation, 1);
    simulation.toggle_mover(0);
    simulation.tick();
    REQUIRE_FALSE(simulation.stalls().details(0));
    feedback.advance(frame, simulation, 1);
    CHECK(started(feedback) == std::vector<Shown>{{0, FeedbackMoment::blocked}});
}

TEST_CASE("each finished order pulses once, at the mover that finished it") {
    auto simulation = factory();
    Feedback feedback;
    feedback.advance(frame, simulation, 1);
    std::vector<std::size_t> pulsed, finished;
    for (int tick = 0; tick < 60000 && simulation.production().completed_products().size() < 5; ++tick) {
        simulation.tick();
        feedback.advance(frame, simulation, 1);
        for (const auto &shown : started(feedback))
            if (shown.moment == FeedbackMoment::order_done)
                pulsed.push_back(shown.mover);
    }
    for (const auto &order : simulation.production().completed_products()) {
        REQUIRE(order.mover);
        finished.push_back(*order.mover);
    }
    CHECK(finished.size() >= 5);
    CHECK(pulsed == finished);
}

TEST_CASE("many ticks in one frame keep to the pool, with the newest moments in it") {
    auto simulation = factory();
    const auto movers = simulation.fleet().movers.size();
    REQUIRE(movers > 1);
    Feedback feedback;
    feedback.advance(frame, simulation, 1);
    for (int batch = 0; batch < 100; ++batch) {
        for (std::uint64_t tick = 0; tick < default_tick_limit; ++tick)
            simulation.tick();
        feedback.advance(frame, simulation, 1);
        CHECK(started(feedback).size() <= Feedback::ring_count);
    }
    const std::size_t toggles = Feedback::ring_count + 1;
    for (std::size_t toggle = 0; toggle < toggles; ++toggle) {
        simulation.toggle_mover(0);
        feedback.advance(0, simulation, 1);
    }
    CHECK(visible(feedback) == static_cast<std::ptrdiff_t>(Feedback::ring_count));
    CHECK(std::ranges::all_of(feedback.rings(), [](const FeedbackRing &ring) { return ring.mover == 0; }));
    CHECK(feedback.rings().back().moment == FeedbackMoment::blocked);
}

TEST_CASE("a load, a restart, a restored earlier moment and a cleared feedback show no old moments") {
    BlueprintSession session(42, true, 200);
    REQUIRE(session.load(test::blueprint_directory() / "1680x960+.json"));
    Feedback feedback;
    const auto follow = [&] { feedback.advance(frame, session.simulation(), session.generation()); };
    follow();
    const auto fresh = session.simulation();
    for (int tick = 0; tick < 20000; ++tick)
        session.simulation().tick();
    REQUIRE(session.simulation().production().completed() > 0);
    follow();
    REQUIRE(visible(feedback) > 0);
    feedback.clear();
    CHECK(visible(feedback) == 0);
    follow();
    CHECK(visible(feedback) == 0);

    session.simulation().toggle_mover(0);
    follow();
    REQUIRE(visible(feedback) == 1);
    session.restart();
    session.simulation().run();
    for (int tick = 0; tick < 40000; ++tick)
        session.simulation().tick();
    REQUIRE(session.simulation().production().completed() > 0);
    follow();
    CHECK(visible(feedback) == 0);

    session.simulation().toggle_mover(0);
    follow();
    REQUIRE(visible(feedback) == 1);
    session.simulation() = fresh;
    follow();
    CHECK(visible(feedback) == 0);

    session.simulation().toggle_mover(0);
    follow();
    REQUIRE(visible(feedback) == 1);
    REQUIRE(session.load(test::showcase_blueprint("corridor-passing")));
    follow();
    CHECK(visible(feedback) == 0);
}

TEST_CASE("a run that is watched for feedback keeps the fingerprint of the same run without it") {
    auto watched = factory(7), alone = factory(7);
    Feedback feedback;
    std::size_t pulses = 0;
    for (int tick = 0; tick < 20000; ++tick) {
        watched.tick();
        alone.tick();
        feedback.advance(frame, watched, 1);
        pulses += started(feedback).size();
    }
    CHECK(pulses > 0);
    CHECK(watched.fingerprint() == alone.fingerprint());
}

TEST_CASE("in calm a ring stands still for its time and is gone after, and else it grows and fades") {
    Simulation simulation(load_blueprint(test::showcase_blueprint("corridor-passing")));
    Feedback feedback;
    feedback.advance(frame, simulation, 1);
    simulation.toggle_mover(0);
    feedback.advance(2, simulation, 1);
    const auto &calm = kinetra::ui::calm_motion;
    const auto &pulse = feedback.rings().back().pulse;
    float grown = pulse.ring_scale({});
    CHECK(grown == 1);
    const int frames = static_cast<int>(pulse_seconds / frame) - 1;
    for (int shown = 0; shown < frames; ++shown) {
        CAPTURE(shown);
        CHECK(pulse.highlighted(calm));
        CHECK(pulse.ring_scale(calm) == 1);
        feedback.advance(frame, simulation, 1);
        CHECK(pulse.ring_scale({}) > grown);
        grown = pulse.ring_scale({});
        CHECK(grown <= kinetra::feedback_tight.pulse_ring);
    }
    feedback.advance(3 * frame, simulation, 1);
    CHECK(visible(feedback, calm) == 0);
    CHECK(visible(feedback) == 0);
}

TEST_CASE("every stall of a busy run pulses at its mover in the tick it starts and in the tick it ends") {
    auto simulation = factory(42, "3840x2400");
    simulation.configure_motion(test::with_planner_off());
    Feedback feedback;
    feedback.advance(frame, simulation, 1);
    std::size_t begun = 0, ended = 0;
    while (simulation.ticks() < 60000 && simulation.stalls().stall_count() < detail::kept_stall_records) {
        simulation.tick();
        feedback.advance(frame, simulation, 1);
        std::vector<std::size_t> blocked, freed, expected_blocked, expected_freed;
        for (const auto &shown : started(feedback)) {
            if (shown.moment == FeedbackMoment::blocked)
                blocked.push_back(shown.mover);
            if (shown.moment == FeedbackMoment::freed)
                freed.push_back(shown.mover);
        }
        for (const auto &record : simulation.stalls().records()) {
            if (record.started == simulation.ticks())
                expected_blocked.push_back(record.mover);
            if (record.ended == simulation.ticks())
                expected_freed.push_back(record.mover);
        }
        std::ranges::sort(expected_blocked);
        std::ranges::sort(expected_freed);
        CAPTURE(simulation.ticks());
        REQUIRE(blocked == expected_blocked);
        REQUIRE(freed == expected_freed);
        begun += blocked.size();
        ended += freed.size();
    }
    CHECK(begun >= 20);
    CHECK(ended >= 20);
}

TEST_CASE("with the pool full, the next moment takes the place of the oldest ring and leaves the others") {
    Simulation simulation(load_blueprint(test::blueprint_directory() / "4320x2400.json"));
    REQUIRE(simulation.fleet().movers.size() > Feedback::ring_count);
    const auto shown_movers = [](const Feedback &feedback) {
        std::vector<std::size_t> movers;
        for (const auto &ring : feedback.rings())
            if (ring.pulse.moving({}))
                movers.push_back(ring.mover);
        std::ranges::sort(movers);
        return movers;
    };
    Feedback feedback;
    feedback.advance(0, simulation, 1);
    std::vector<std::size_t> expected;
    for (std::size_t mover = 0; mover < Feedback::ring_count; ++mover) {
        simulation.toggle_mover(mover);
        feedback.advance(pulse_seconds / 100, simulation, 1);
        expected.push_back(mover);
        REQUIRE(shown_movers(feedback) == expected);
    }
    simulation.toggle_mover(Feedback::ring_count);
    feedback.advance(pulse_seconds / 100, simulation, 1);
    expected.erase(expected.begin());
    expected.push_back(Feedback::ring_count);
    CHECK(shown_movers(feedback) == expected);
}

TEST_CASE("a disruption of a producer, an aisle or an order pulses at no mover") {
    auto simulation = factory();
    while (simulation.ticks() < 5000 || simulation.production().products().empty())
        simulation.tick();
    simulation.pause();
    std::optional<std::size_t> aisle;
    const auto &grid = simulation.floor_plan().grid();
    for (int cell = 0; cell < grid.width() * grid.height() && !aisle; ++cell)
        if (simulation.floor_plan().aisle_origin(cell))
            aisle = std::size_t(cell);
    REQUIRE(aisle);
    Feedback feedback;
    feedback.advance(frame, simulation, 1);
    const auto order = std::size_t(simulation.production().products().back().id);
    for (const Disruption &disruption : {Disruption{DisruptionKind::producer_stop, 0, true},
                                         Disruption{DisruptionKind::producer_stop, 0, false},
                                         Disruption{DisruptionKind::aisle_block, *aisle, true},
                                         Disruption{DisruptionKind::aisle_block, *aisle, false},
                                         Disruption{DisruptionKind::rush_order, order, true}}) {
        CAPTURE(name(disruption.kind));
        CAPTURE(disruption.active);
        REQUIRE(simulation.disrupt(disruption));
        feedback.advance(frame, simulation, 1);
        CHECK(visible(feedback) == 0);
    }
}

TEST_CASE("a scheduled failure and repair pulse at their mover, and show nothing when one frame holds both") {
    Simulation simulation(load_blueprint(test::showcase_blueprint("corridor-passing")));
    simulation.set_workload(false);
    simulation.schedule(
        {{{DisruptionKind::mover_failure, 1, true}, 0.1}, {{DisruptionKind::mover_failure, 1, false}, 0.5}});
    simulation.run();
    Feedback each, both;
    each.advance(0, simulation, 1);
    both.advance(0, simulation, 1);
    std::vector<Shown> moments;
    while (simulation.time() < 1) {
        simulation.tick();
        each.advance(frame, simulation, 1);
        std::ranges::copy(started(each), std::back_inserter(moments));
    }
    REQUIRE(simulation.disruptions().size() == 2);
    CHECK(moments == std::vector<Shown>{{1, FeedbackMoment::blocked}, {1, FeedbackMoment::freed}});
    both.advance(frame, simulation, 1);
    CHECK(visible(both) == 0);
}

TEST_CASE("the ring of a finished order lies over the ring of the same mover breaking down in that frame") {
    auto simulation = factory();
    Feedback feedback;
    while (simulation.production().completed_products().empty()) {
        REQUIRE(simulation.ticks() < 100000);
        feedback.advance(frame, simulation, 1);
        simulation.tick();
    }
    const auto mover = simulation.production().completed_products().front().mover;
    REQUIRE(mover);
    REQUIRE_FALSE(simulation.fleet().movers[*mover].operator_held);
    simulation.toggle_mover(*mover);
    feedback.advance(frame, simulation, 1);
    std::vector<FeedbackMoment> moments;
    for (const auto &shown : started(feedback))
        if (shown.mover == *mover)
            moments.push_back(shown.moment);
    CHECK(moments == std::vector{FeedbackMoment::blocked, FeedbackMoment::order_done});
}
