#include "demo/application.h"
#include "demo/presentation/effects.h"
#include <kinetra/view/camera.h>
#include <kinetra/view/ui/theme.h>

#include <doctest/doctest.h>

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

TEST_CASE("a teleport bursts sparks where it arrives and shakes, a refused click only shakes") {
    Played played(42);
    played.act(PointerAction::teleport, {9999, 9999}, true);
    REQUIRE(played.application.last_action() == ActionResult::teleport_blocked);
    CHECK(played.effects.sparks.empty());
    CHECK(played.effects.shake.trauma() == doctest::Approx(0.25f));

    Played teleported(42);
    teleported.act(PointerAction::teleport, {0, 0}, true);
    REQUIRE(teleported.application.last_action() == ActionResult::teleported);
    CHECK(teleported.effects.sparks.size() == 32);
    CHECK(teleported.effects.shake.trauma() == doctest::Approx(0.35f));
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
