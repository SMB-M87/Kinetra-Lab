#include "demo/application.h"
#include "demo/input/mapping.h"
#include "demo/presentation/effects.h"
#include "demo/presentation/renderer.h"
#include "demo/presentation/theme.h"
#include <kinetra/view/camera.h>
#include <kinetra/view/synthetic_input.h>
#include <kinetra/view/ui/theme.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

using namespace demo;
using kinetra::Camera2D;
using kinetra::Vec2;

namespace {
struct Played {
    Application application;
    Camera2D camera;
    Effects effects;

    explicit Played(std::uint32_t seed) : application(6, seed), effects(application.seed()) {
        application.advance(0, {}, camera);
        application.time().toggle_pause();
    }
    void act(PointerAction action, Vec2 at, bool ghost, const kinetra::ui::Motion &motion = {}) {
        FrameCommands commands;
        commands.debug = commands.ghost = ghost;
        commands.pointer = PointerCommand{action, camera.world_to_screen(at)};
        application.advance(0, commands, camera);
        effects.advance(1.0 / 60, application, motion);
    }
    void idle(const kinetra::ui::Motion &motion = {}) {
        application.advance(0, {}, camera);
        effects.advance(1.0 / 60, application, motion);
    }
};

const ActionRing &last_ring(const Effects &effects) {
    return effects.rings[(effects.next_ring + effects.rings.size() - 1) % effects.rings.size()];
}

int rings_shown(const Effects &effects, const kinetra::ui::Motion &motion) {
    return static_cast<int>(std::count_if(effects.rings.begin(), effects.rings.end(), [&](const auto &ring) {
        return ring.pulse.moving(motion) || ring.pulse.highlighted(motion);
    }));
}

void check_ring(const Played &played, kinetra::Color color) {
    const auto &ring = last_ring(played.effects);
    CHECK(rings_shown(played.effects, {}) == 1);
    CHECK(ring.at == played.application.action_at());
    CHECK(ring.color.r == color.r);
    CHECK(ring.color.g == color.g);
    CHECK(ring.color.b == color.b);
}

std::vector<Vec2> positions(const Effects &effects) {
    std::vector<Vec2> result;
    for (const auto &particle : effects.sparks.particles())
        result.push_back(particle.position);
    return result;
}

void play(Played &played) {
    played.act(PointerAction::walk, {12, 0}, false);
    played.act(PointerAction::teleport, {0, 0}, true);
    for (int frame = 0; frame < 5; ++frame)
        played.idle();
}
}

TEST_CASE("a teleport bursts sparks where it arrives and shakes, a refused click shakes without sparks") {
    Played played(42);
    played.act(PointerAction::teleport, {9999, 9999}, true);
    REQUIRE(played.application.last_action() == ActionResult::teleport_blocked);
    CHECK(played.effects.sparks.empty());
    CHECK(played.effects.shake.trauma() == doctest::Approx(0.5f * kinetra::feedback_neutral.shake_trauma));

    Played teleported(42);
    teleported.act(PointerAction::teleport, {0, 0}, true);
    REQUIRE(teleported.application.last_action() == ActionResult::teleported);
    CHECK(teleported.effects.sparks.size() == 32);
    CHECK(teleported.effects.shake.trauma() == doctest::Approx(kinetra::feedback_neutral.shake_trauma));
    for (const auto &particle : teleported.effects.sparks.particles()) {
        CHECK(particle.position.x == doctest::Approx(teleported.application.action_at().x));
        CHECK(particle.position.y == doctest::Approx(teleported.application.action_at().y));
    }
    CHECK(played.effects.shake.trauma() < teleported.effects.shake.trauma());
}

TEST_CASE("a walk goal bursts a few sparks and does not shake, and each action bursts once") {
    Played played(42);
    played.act(PointerAction::walk, {12, 0}, false);
    REQUIRE(played.application.last_action() == ActionResult::walking);
    CHECK(played.effects.sparks.size() == 12);
    CHECK(played.effects.shake.trauma() == 0);
    played.idle();
    CHECK(played.effects.sparks.size() == 12);
    for (int frame = 0; frame < 60; ++frame)
        played.idle();
    CHECK(played.effects.sparks.empty());
}

TEST_CASE("the same seed and actions give the same sparks and shake, another seed others") {
    Played first(42), again(42), other(43);
    play(first);
    play(again);
    play(other);
    REQUIRE_FALSE(first.effects.sparks.empty());
    const auto drawn = positions(first.effects);
    const auto repeated = positions(again.effects);
    REQUIRE(drawn.size() == repeated.size());
    for (std::size_t spark = 0; spark < drawn.size(); ++spark) {
        CHECK(drawn[spark].x == repeated[spark].x);
        CHECK(drawn[spark].y == repeated[spark].y);
    }
    const Vec2 offset = first.effects.shake.offset({});
    CHECK(offset.x == again.effects.shake.offset({}).x);
    CHECK(offset.y == again.effects.shake.offset({}).y);
    const auto elsewhere = positions(other.effects);
    REQUIRE(elsewhere.size() == drawn.size());
    bool differs = other.effects.shake.offset({}).x != offset.x;
    for (std::size_t spark = 0; spark < drawn.size(); ++spark)
        differs = differs || elsewhere[spark].x != drawn[spark].x || elsewhere[spark].y != drawn[spark].y;
    CHECK(differs);
}

TEST_CASE("in calm the actions show no sparks and no shake") {
    Played played(42);
    played.act(PointerAction::walk, {12, 0}, false, kinetra::ui::calm_motion);
    played.act(PointerAction::teleport, {0, 0}, true, kinetra::ui::calm_motion);
    played.act(PointerAction::teleport, {9999, 9999}, true, kinetra::ui::calm_motion);
    CHECK(played.effects.sparks.empty());
    const Vec2 offset = played.effects.shake.offset(kinetra::ui::calm_motion);
    CHECK(offset.x == 0);
    CHECK(offset.y == 0);
}

TEST_CASE("actions in calm leave no shake behind once calm is turned off") {
    Played played(42);
    played.act(PointerAction::teleport, {0, 0}, true, kinetra::ui::calm_motion);
    played.act(PointerAction::teleport, {9999, 9999}, true, kinetra::ui::calm_motion);
    CHECK(played.effects.shake.trauma() == 0);
    const Vec2 offset = played.effects.shake.offset({});
    CHECK(offset.x == 0);
    CHECK(offset.y == 0);
}

TEST_CASE("a walk with no route shakes without sparks, at the refused strength") {
    Played played(42);
    played.act(PointerAction::walk, {9999, 9999}, false);
    REQUIRE(played.application.last_action() == ActionResult::no_route);
    CHECK(played.effects.sparks.empty());
    CHECK(played.effects.shake.trauma() == doctest::Approx(0.5f * kinetra::feedback_neutral.shake_trauma));
}

TEST_CASE("sending the agents bursts the walk's sparks where they were sent, without a shake") {
    Played played(42);
    played.act(PointerAction::target_agents, {3, 4}, false);
    REQUIRE(played.application.last_action() == ActionResult::agent_goals_set);
    CHECK(played.effects.sparks.size() == 12);
    CHECK(played.effects.shake.trauma() == 0);
    for (const auto &particle : played.effects.sparks.particles()) {
        CHECK(particle.position.x == doctest::Approx(3));
        CHECK(particle.position.y == doctest::Approx(4));
    }
}

TEST_CASE("selecting an agent or closing the selection is no action and shows no effect") {
    Played played(42);
    const auto &scene = played.application.simulation();
    const auto agent = std::find_if(scene.population().agents().begin(), scene.population().agents().end(),
                                    [](const auto &candidate) { return candidate.active(); });
    REQUIRE(agent != scene.population().agents().end());
    played.act(PointerAction::walk, scene.bodies().world().body(agent->body()).position, false);
    REQUIRE(scene.selection().home().has_value());
    played.act(PointerAction::clear_selection, {12, 0}, false);
    REQUIRE_FALSE(scene.selection().home().has_value());
    CHECK(played.application.actions() == 0);
    CHECK(played.effects.sparks.empty());
    CHECK(played.effects.shake.trauma() == 0);
}

TEST_CASE("a tap on a phone sends the walker and bursts the same sparks as a click") {
    Played tapped(42), clicked(42);
    kinetra::SyntheticInput input;
    const Vec2 screen = tapped.camera.world_to_screen({12, 0});
    input.touch_down(1, screen);
    tapped.application.advance(0, read_commands(input.next_frame()), tapped.camera);
    input.touch_up(1);
    tapped.application.advance(0, read_commands(input.next_frame()), tapped.camera);
    tapped.effects.advance(1.0 / 60, tapped.application, {});
    clicked.act(PointerAction::walk, {12, 0}, false);
    REQUIRE(tapped.application.last_action() == ActionResult::walking);
    CHECK(tapped.application.actions() == 1);
    const auto drawn = positions(tapped.effects);
    const auto expected = positions(clicked.effects);
    REQUIRE(drawn.size() == 12);
    REQUIRE(expected.size() == 12);
    for (std::size_t spark = 0; spark < drawn.size(); ++spark) {
        CHECK(drawn[spark].x == expected[spark].x);
        CHECK(drawn[spark].y == expected[spark].y);
    }
}

TEST_CASE("each action pulses a ring where it happened, in the color of its result") {
    Played walked(42), sent(42), teleported(42), unreachable(42), blocked(42);
    CHECK(rings_shown(walked.effects, {}) == 0);
    walked.act(PointerAction::walk, {12, 0}, false);
    REQUIRE(walked.application.last_action() == ActionResult::walking);
    check_ring(walked, motion_color::controlled);
    sent.act(PointerAction::target_agents, {3, 4}, false);
    REQUIRE(sent.application.last_action() == ActionResult::agent_goals_set);
    check_ring(sent, motion_color::controlled);
    teleported.act(PointerAction::teleport, {0, 0}, true);
    REQUIRE(teleported.application.last_action() == ActionResult::teleported);
    check_ring(teleported, motion_color::player);
    unreachable.act(PointerAction::walk, {9999, 9999}, false);
    REQUIRE(unreachable.application.last_action() == ActionResult::no_route);
    check_ring(unreachable, motion_color::refused);
    blocked.act(PointerAction::teleport, {9999, 9999}, true);
    REQUIRE(blocked.application.last_action() == ActionResult::teleport_blocked);
    check_ring(blocked, motion_color::refused);
}

TEST_CASE("an action's ring grows while the simulation is paused and is gone after its time") {
    Played played(42);
    played.act(PointerAction::walk, {12, 0}, false);
    REQUIRE(played.application.paused());
    const float first = last_ring(played.effects).pulse.ring_scale({});
    played.idle();
    CHECK(last_ring(played.effects).pulse.ring_scale({}) > first);
    for (int frame = 0; frame < 30; ++frame)
        played.idle();
    CHECK(rings_shown(played.effects, {}) == 0);
}

TEST_CASE("in calm an action's ring stands still for its time, moves nothing and is gone after") {
    const auto &calm = kinetra::ui::calm_motion;
    Played played(42);
    played.act(PointerAction::teleport, {9999, 9999}, true, calm);
    const auto &pulse = last_ring(played.effects).pulse;
    for (int frame = 0; frame < 12; ++frame) {
        CAPTURE(frame);
        CHECK(pulse.highlighted(calm));
        CHECK_FALSE(pulse.moving(calm));
        CHECK(pulse.scale(calm) == 1);
        CHECK(pulse.ring_scale(calm) == 1);
        CHECK(played.effects.shake.offset(calm) == Vec2{});
        played.idle(calm);
    }
    for (int frame = 0; frame < 18; ++frame)
        played.idle(calm);
    CHECK(rings_shown(played.effects, calm) == 0);
}

TEST_CASE("more actions than rings replace the oldest ring") {
    Played played(42);
    for (std::size_t action = 0; action <= Effects::ring_count; ++action)
        played.act(PointerAction::target_agents, {static_cast<float>(action), 4}, false);
    CHECK(played.application.actions() == Effects::ring_count + 1);
    CHECK(rings_shown(played.effects, {}) == static_cast<int>(Effects::ring_count));
    CHECK(last_ring(played.effects).at == played.application.action_at());
    CHECK(std::none_of(played.effects.rings.begin(), played.effects.rings.end(),
                       [](const auto &ring) { return std::abs(ring.at.x) < 0.5f; }));
}

TEST_CASE("the rings stay on their place in the world when a far teleport moves its origin") {
    Application application(0, 42);
    Camera2D camera;
    application.advance(1.0 / 60, {}, camera);
    FrameCommands commands;
    commands.debug = commands.ghost = true;
    commands.camera_pan = {300, 0};
    application.advance(0.1, commands, camera);
    commands.camera_pan = {};
    Effects effects(42);
    effects.advance(0, application, {});
    const Vec2 looked_at = camera.position;
    commands.pointer = PointerCommand{PointerAction::target_agents, camera.world_to_screen(looked_at)};
    application.advance(0, commands, camera);
    effects.advance(0, application, {});
    REQUIRE(application.simulation().origin() == Vec2{});
    const std::size_t before = (effects.next_ring + effects.rings.size() - 1) % effects.rings.size();
    Vec2 clicked;
    for (int step = 0; step < 40 && application.last_action() != ActionResult::teleported; ++step) {
        clicked = looked_at + Vec2{0, static_cast<float>(step) * 0.5f};
        commands.pointer = PointerCommand{PointerAction::teleport, camera.world_to_screen(clicked)};
        application.advance(0, commands, camera);
    }
    REQUIRE(application.last_action() == ActionResult::teleported);
    const Vec2 origin = application.simulation().origin();
    REQUIRE(origin != Vec2{});
    effects.advance(0, application, {});
    CHECK(length(effects.rings[before].at + origin - looked_at) < 0.01f);
    CHECK(length(last_ring(effects).at + origin - clicked) < 0.01f);
    REQUIRE_FALSE(effects.sparks.empty());
    CHECK(length(effects.sparks.particles().front().position + origin - clicked) < 0.01f);
}

TEST_CASE("an action after a slow frame still shows its ring from the start, also in calm") {
    for (const auto &motion : {kinetra::ui::Motion{}, kinetra::ui::calm_motion}) {
        CAPTURE(motion.transition_scale);
        Played played(42);
        FrameCommands commands;
        commands.pointer = PointerCommand{PointerAction::walk, played.camera.world_to_screen({12, 0})};
        played.application.advance(0, commands, played.camera);
        played.effects.advance(2, played.application, motion);
        CHECK(rings_shown(played.effects, motion) == 1);
        CHECK(last_ring(played.effects).pulse.progress(motion) == 0);
        played.effects.advance(kinetra::feedback_neutral.pulse_seconds * 0.9, played.application, motion);
        CHECK(rings_shown(played.effects, motion) == 1);
        played.effects.advance(kinetra::feedback_neutral.pulse_seconds * 0.2, played.application, motion);
        CHECK(rings_shown(played.effects, motion) == 0);
    }
}

TEST_CASE("each ring keeps its own place, color and age when another action follows") {
    Played played(42);
    played.act(PointerAction::target_agents, {3, 4}, false);
    const auto sent = (played.effects.next_ring + played.effects.rings.size() - 1) % Effects::ring_count;
    const Vec2 place = played.application.action_at();
    for (int frame = 0; frame < 12; ++frame)
        played.idle();
    played.act(PointerAction::teleport, {9999, 9999}, true);
    REQUIRE(played.application.last_action() == ActionResult::teleport_blocked);
    CHECK(rings_shown(played.effects, {}) == 2);
    const auto &older = played.effects.rings[sent];
    CHECK(older.at == place);
    CHECK(older.color.r == motion_color::controlled.r);
    CHECK(older.color.g == motion_color::controlled.g);
    CHECK(older.color.b == motion_color::controlled.b);
    CHECK(older.pulse.progress({}) > last_ring(played.effects).pulse.progress({}));
    for (int frame = 0; frame < 13; ++frame)
        played.idle();
    CHECK(rings_shown(played.effects, {}) == 1);
    CHECK(last_ring(played.effects).pulse.moving({}));
}

TEST_CASE("the shake never moves the view more than the neutral preset's 8 pixels") {
    Played played(42);
    float farthest = 0;
    for (int action = 0; action < 40; ++action) {
        played.act(PointerAction::teleport, action % 2 == 0 ? Vec2{0, 0} : Vec2{9999, 9999}, true);
        const Vec2 offset = played.effects.shake.offset({});
        farthest = std::max({farthest, std::abs(offset.x), std::abs(offset.y)});
    }
    REQUIRE(played.application.actions() == 40);
    CHECK(farthest > 2);
    CHECK(farthest <= 8);
}

TEST_CASE("with only the shake turned off, an action's ring still moves") {
    kinetra::ui::Motion motion;
    motion.shake_scale = 0;
    Played played(42);
    played.act(PointerAction::teleport, {0, 0}, true, motion);
    REQUIRE(played.application.last_action() == ActionResult::teleported);
    CHECK(played.effects.shake.trauma() == 0);
    const auto &pulse = last_ring(played.effects).pulse;
    CHECK(pulse.moving(motion));
    const float first = pulse.ring_scale(motion);
    played.idle(motion);
    CHECK(pulse.ring_scale(motion) > first);
}

TEST_CASE("selecting an agent or closing the selection pulses no ring") {
    Played played(42);
    const auto &scene = played.application.simulation();
    const auto agents = scene.population().agents();
    const auto agent =
        std::find_if(agents.begin(), agents.end(), [](const auto &candidate) { return candidate.active(); });
    REQUIRE(agent != agents.end());
    played.act(PointerAction::walk, scene.bodies().world().body(agent->body()).position, false);
    REQUIRE(scene.selection().home().has_value());
    CHECK(rings_shown(played.effects, {}) == 0);
    played.act(PointerAction::clear_selection, {12, 0}, false);
    CHECK(rings_shown(played.effects, {}) == 0);
}

TEST_CASE("a refusal's ring has the theme's danger color") {
    const auto danger = demo::theme().colors.danger;
    CHECK(motion_color::refused.r == danger.r);
    CHECK(motion_color::refused.g == danger.g);
    CHECK(motion_color::refused.b == danger.b);
}

TEST_CASE("the last action and its ring keep their place when walking moves the world's origin") {
    Application application(0, 42);
    Camera2D camera;
    Effects effects(42);
    application.advance(0, {}, camera);
    const auto player = [&] {
        const auto &bodies = application.simulation().bodies();
        return bodies.world().body(bodies.player()).position;
    };
    const float limit = static_cast<float>(Simulation::rebase_chunks) * Terrain::chunk_size;
    FrameCommands ghost;
    ghost.debug = ghost.ghost = true;
    ghost.camera_pan = {(limit - 2 - camera.position.x) / 2, 0};
    application.advance(0.1, ghost, camera);
    ghost.camera_pan = {};
    for (int step = 0; step < 40 && application.last_action() != ActionResult::teleported; ++step) {
        const Vec2 to{limit - 2, static_cast<float>(step) * 0.5f};
        ghost.pointer = PointerCommand{PointerAction::teleport, camera.world_to_screen(to)};
        application.advance(0, ghost, camera);
    }
    REQUIRE(application.last_action() == ActionResult::teleported);
    FrameCommands send;
    send.pointer = PointerCommand{PointerAction::target_agents, camera.world_to_screen(player())};
    application.advance(0, send, camera);
    effects.advance(0, application, {});
    REQUIRE(application.simulation().origin() == Vec2{});
    const auto actions = application.actions();
    const Vec2 place = application.action_at();
    FrameCommands walk;
    for (int frame = 0; frame < 600 && application.simulation().origin() == Vec2{}; ++frame) {
        walk.player.direction = {1, frame / 60 % 2 == 0 ? 0.5f : -0.5f};
        application.advance(1.0 / 60, walk, camera);
        effects.advance(0, application, {});
    }
    const Vec2 origin = application.simulation().origin();
    REQUIRE(origin != Vec2{});
    REQUIRE(application.actions() == actions);
    CHECK(length(application.action_at() + origin - place) < 0.01f);
    CHECK(length(last_ring(effects).at + origin - place) < 0.01f);
}
