#include "dotio/application.h"
#include "dotio/moments.h"
#include "dotio/presentation/feedback.h"
#include "dotio/presentation/presentation.h"
#include "dotio/testing/worlds.h"

#include <kinetra/view/ui/theme.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

using namespace dotio;
using dotio::testing::AiState;
using kinetra::Vec2;

namespace {
constexpr double frame_seconds = 1.0 / 60;
const kinetra::ui::Motion full{};
const kinetra::ui::Motion calm = kinetra::ui::calm_motion;

struct Arena {
    std::unique_ptr<Simulation> world = testing::fixture();
    Feedback feedback{42};

    explicit Arena(std::size_t enemies = 1) {
        world->set_after_death(AfterDeath::wait);
        world->get_enemies()[0].is_active = false;
        for (std::size_t slot = 1; slot < enemies; ++slot) {
            world->add_enemy({850, 550}, {550, 550}, 8);
            world->get_enemies()[slot].initialize();
            world->get_enemies()[slot].is_active = false;
        }
    }
    Vec2 player() const { return world->get_player().body.position; }
    Enemy &enemy(std::size_t slot, Vec2 from_player, AiState state, int hits = 1) {
        auto &placed = testing::wake(*world, slot, player() + from_player);
        testing::enter(placed, state);
        placed.hits_remaining = hits;
        return placed;
    }
    void shoot(const Enemy &enemy) {
        world->add_bolt(enemy.body.position - Vec2{40, 0}, {60, 0});
        world->update_bolts(1);
    }
    void arrow(bool invulnerable = false) {
        world->add_arrow(player() - Vec2{40, 0}, {60, 0});
        world->update_arrows(1, invulnerable);
    }
    void frame(const kinetra::ui::Motion &motion = full, double seconds = frame_seconds) {
        feedback.advance(seconds, *world, motion);
        world->clear_moments();
    }
    std::vector<MomentKind> kinds() const {
        std::vector<MomentKind> result;
        for (const auto &moment : world->moments())
            result.push_back(moment.kind);
        return result;
    }
    int rings(const kinetra::ui::Motion &motion = full) const {
        return static_cast<int>(std::ranges::count_if(feedback.rings(), [&](const FeedbackRing &ring) {
            return ring.pulse.moving(motion) || ring.pulse.highlighted(motion);
        }));
    }
};

void check_color(kinetra::Color shown, kinetra::Color wanted) {
    CHECK(shown.r == wanted.r);
    CHECK(shown.g == wanted.g);
    CHECK(shown.b == wanted.b);
}

using Kinds = std::vector<MomentKind>;
}

TEST_CASE(
    "an arrow that hits the player shakes and flashes once, an invulnerable player's hit does nothing") {
    Arena arena;
    arena.arrow(true);
    CHECK(arena.kinds().empty());
    arena.arrow();
    REQUIRE(arena.kinds() == Kinds{MomentKind::player_hit});
    CHECK(arena.world->moments()[0].at == arena.player());
    arena.frame();
    CHECK(arena.feedback.shake().trauma() == doctest::Approx(kinetra::feedback_playful.shake_trauma));
    CHECK(arena.feedback.flash().intensity(full) == 1);
    CHECK(arena.rings() == 0);
    CHECK_FALSE(arena.feedback.pop().started());
    const float before = arena.feedback.shake().trauma();
    arena.frame();
    CHECK(arena.feedback.shake().trauma() < before);
    arena.frame(full, 1);
    CHECK(arena.feedback.shake().trauma() == 0);
    CHECK(arena.feedback.flash().intensity(full) == 0);
}

TEST_CASE("a kamikaze that hits the player is a hit, any other enemy touched is a touch") {
    Arena arena;
    auto &kamikaze = arena.enemy(0, {20, 0}, AiState::kamikaze);
    kamikaze.invulnerable = true;
    kamikaze.tick();
    CHECK(arena.kinds().empty());

    auto &again = arena.enemy(0, {20, 0}, AiState::kamikaze);
    again.invulnerable = false;
    again.tick();
    CHECK(arena.kinds() == Kinds{MomentKind::player_hit});
    arena.frame();
    CHECK(arena.rings() == 0);

    auto &touched = arena.enemy(0, {20, 0}, AiState::recover);
    const Vec2 at = touched.body.position;
    touched.tick();
    REQUIRE(arena.kinds() == Kinds{MomentKind::touch});
    CHECK(arena.world->moments()[0].at == at);
    arena.frame();
    CHECK(arena.rings() == 1);
    CHECK(arena.feedback.rings()[0].at == at + arena.world->world_offset());
    check_color(arena.feedback.rings()[0].color, hud_bar_colors[1]);
    arena.frame();
    CHECK(arena.feedback.swell().scale(full) > 1);
    CHECK(arena.feedback.swell().scale(calm) == 1);
    arena.frame(full, 1);
    CHECK(arena.feedback.swell().scale(full) == 1);
    CHECK(arena.rings() == 0);
}

TEST_CASE("a bolt that leaves its enemy standing rings white, the one that takes it down in its state's "
          "color") {
    Arena arena;
    auto &enemy = arena.enemy(0, {300, 0}, AiState::recover, 2);
    const Vec2 at = enemy.body.position;
    arena.shoot(enemy);
    REQUIRE(arena.kinds() == Kinds{MomentKind::enemy_hit});
    CHECK(arena.world->moments()[0].at == at);
    arena.frame();
    CHECK(arena.rings() == 1);
    check_color(arena.feedback.rings()[0].color, feedback_color::enemy_hit);
    arena.shoot(enemy);
    REQUIRE(arena.kinds() == Kinds{MomentKind::kill});
    arena.frame();
    CHECK(arena.rings() == 2);
    CHECK(arena.feedback.rings()[1].at == at + arena.world->world_offset());
    check_color(arena.feedback.rings()[1].color, state_color::recover);
    CHECK(arena.feedback.shake().trauma() == 0);
}

TEST_CASE("the death shakes at full, flashes and says ROUND OVER until the feedback is cleared") {
    Arena arena;
    arena.world->get_player().health = 5;
    arena.arrow();
    REQUIRE(arena.world->round_over());
    CHECK(arena.kinds() == Kinds{MomentKind::death});
    arena.frame();
    CHECK(arena.feedback.shake().trauma() == 1);
    CHECK(arena.feedback.flash().intensity(full) == 1);
    CHECK(arena.feedback.text() == round_text);
    arena.frame(full, 30);
    CHECK(arena.feedback.pop().started());
    arena.arrow();
    auto &enemy = arena.enemy(0, {300, 0}, AiState::attack);
    arena.shoot(enemy);
    CHECK_MESSAGE(arena.kinds().empty(), "the world after the death still gives moments");
    arena.feedback.clear();
    CHECK_FALSE(arena.feedback.pop().started());
    CHECK(arena.feedback.text().empty());
    CHECK(arena.feedback.shake().trauma() == 0);
}

TEST_CASE("nothing of a round shows after the next one starts") {
    Arena arena;
    auto &enemy = arena.enemy(0, {300, 0}, AiState::attack);
    arena.shoot(enemy);
    arena.world->get_player().health = 5;
    arena.arrow();
    arena.frame();
    REQUIRE(arena.rings() == 1);
    arena.world->continue_round();
    CHECK(arena.kinds().empty());
    arena.frame();
    CHECK(arena.rings() == 0);
    CHECK(arena.feedback.shake().trauma() == 0);
    CHECK_FALSE(arena.feedback.pop().started());
}

TEST_CASE("WAVE CLEARED needs three hunters and a kill of the last, once, for a second and a half") {
    for (const std::size_t hunters : {std::size_t{2}, std::size_t{3}, std::size_t{4}}) {
        CAPTURE(hunters);
        Arena arena(hunters);
        for (std::size_t slot = 0; slot < hunters; ++slot)
            arena.enemy(slot, {200, 100 * static_cast<float>(slot)},
                        slot == 0   ? AiState::pursue
                        : slot == 1 ? AiState::kamikaze
                                    : AiState::attack);
        arena.frame();
        for (std::size_t slot = 0; slot < hunters; ++slot) {
            CHECK_FALSE(arena.feedback.pop().started());
            arena.shoot(arena.world->get_enemies()[slot]);
            arena.frame();
        }
        REQUIRE(arena.feedback.pop().started() == (hunters >= wave_enemies));
        if (hunters < wave_enemies)
            continue;
        CHECK(arena.feedback.text() == wave_text);
        arena.frame(full, wave_text_seconds - 0.1);
        CHECK(arena.feedback.pop().started());
        arena.frame(full, 0.11);
        CHECK_FALSE(arena.feedback.pop().started());
        arena.frame();
        CHECK_FALSE(arena.feedback.pop().started());
    }
}

TEST_CASE("a wave whose last hunter gives up, stays behind or is touched is not cleared") {
    enum class End { gives_up, frozen, inactive, touched };
    for (const End end : {End::gives_up, End::frozen, End::inactive, End::touched}) {
        CAPTURE(static_cast<int>(end));
        Arena arena(4);
        for (std::size_t slot = 0; slot < 3; ++slot)
            arena.enemy(slot, {200, 100 * static_cast<float>(slot)}, AiState::attack);
        arena.frame();
        for (std::size_t slot = 0; slot < 2; ++slot) {
            arena.shoot(arena.world->get_enemies()[slot]);
            arena.frame();
        }
        auto &last = arena.world->get_enemies()[2];
        switch (end) {
        case End::gives_up:
            testing::enter(last, AiState::wander);
            break;
        case End::frozen:
            last.frozen = true;
            break;
        case End::inactive:
            last.is_active = false;
            break;
        case End::touched:
            last.body.position = arena.player() + Vec2{20, 0};
            last.tick();
            break;
        }
        arena.frame();
        CHECK_FALSE(arena.feedback.pop().started());
        auto &later = arena.enemy(3, {200, 0}, AiState::attack);
        arena.frame();
        arena.shoot(later);
        arena.frame();
        CHECK_MESSAGE(!arena.feedback.pop().started(), "a new hunt counted the hunters of the last one");
    }
}

TEST_CASE("a hunter that changes how it hunts counts once") {
    Arena arena(2);
    auto &first = arena.enemy(0, {200, 0}, AiState::pursue);
    auto &second = arena.enemy(1, {200, 100}, AiState::pursue);
    arena.frame();
    testing::enter(first, AiState::attack);
    arena.frame();
    testing::enter(first, AiState::kamikaze);
    arena.frame();
    arena.shoot(first);
    arena.shoot(second);
    arena.frame();
    CHECK_FALSE(arena.feedback.pop().started());
}

TEST_CASE("in calm nothing moves or flashes and each moment keeps its steady form for its time") {
    Arena arena(3);
    for (std::size_t slot = 0; slot < 3; ++slot)
        arena.enemy(slot, {200, 100 * static_cast<float>(slot)}, AiState::attack);
    arena.frame(calm);
    for (std::size_t slot = 0; slot < 3; ++slot)
        arena.shoot(arena.world->get_enemies()[slot]);
    arena.arrow();
    arena.frame(calm);
    const auto &feedback = arena.feedback;
    for (int frame = 0; frame < 6; ++frame) {
        CHECK(feedback.shake().offset(calm) == Vec2{});
        CHECK(feedback.shake().highlighted(calm));
        CHECK(feedback.flash().intensity(calm) == 0);
        CHECK(feedback.flash().highlighted(calm));
        CHECK(arena.rings(calm) == 3);
        for (const auto &ring : feedback.rings())
            CHECK(ring.pulse.ring_scale(calm) == 1);
        CHECK(feedback.pop().scale(calm) == 1);
        CHECK(feedback.pop().opacity(calm) == 1);
        CHECK(feedback.pop().highlighted(calm));
        arena.frame(calm);
    }
    arena.frame(calm, 0.6);
    CHECK_FALSE(feedback.shake().highlighted(calm));
    CHECK_FALSE(feedback.flash().highlighted(calm));
    CHECK(arena.rings(calm) == 0);
    CHECK(feedback.pop().started());
    CHECK_FALSE(feedback.pop().highlighted(calm));
    arena.frame(calm, wave_text_seconds);
    CHECK_FALSE(feedback.pop().started());
}

TEST_CASE("more moments than there are rings replace the oldest, and the simulation's list stays bounded") {
    Arena arena;
    for (std::size_t hit = 0; hit < Moments::most + 5; ++hit)
        arena.world->add_moment({.kind = MomentKind::kill, .at = {static_cast<float>(hit), 0}});
    REQUIRE(arena.world->moments().size() == Moments::most);
    CHECK(arena.world->moments().back().at.x == float(Moments::most + 4));
    arena.frame();
    CHECK(arena.rings() == int(Feedback::ring_count));
    float oldest = float(Moments::most + 5);
    for (const auto &ring : arena.feedback.rings())
        oldest = std::min(oldest, ring.at.x);
    CHECK(oldest == float(Moments::most + 5 - Feedback::ring_count));
}

TEST_CASE("a moment keeps its place in the maze when the window shifts under the player, in its frame and "
          "after it") {
    Application application(42);
    auto &world = application.simulation();
    const Vec2 at = world.get_player().body.position;
    const auto absolute = [&](Vec2 point) { return point + world.world_offset(); };
    world.add_moment({.kind = MomentKind::kill, .at = at});
    world.get_player().body.position += Vec2{Grid::cell_size * 40, 0};
    const Vec2 shift = world.stream_around_player();
    REQUIRE(shift.x != 0);
    CHECK(absolute(world.moments()[0].at) == at);
    Feedback feedback(42);
    feedback.advance(frame_seconds, world, full);
    CHECK(feedback.rings()[0].at == at);
    world.get_player().body.position += Vec2{Grid::cell_size * 40, 0};
    REQUIRE(world.stream_around_player().x != 0);
    world.clear_moments();
    feedback.advance(frame_seconds, world, full);
    CHECK(feedback.rings()[0].at == at);
}

TEST_CASE("a frame starts with an empty list and gives a kill of its own ticks once") {
    Application application(42);
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    application.advance(0, {}, camera);
    auto &world = application.simulation();
    testing::open_map(world.grid());
    auto &enemy = testing::wake(world, 0, world.get_player().body.position + Vec2{200, 0});
    enemy.hits_remaining = 1;
    world.add_bolt(enemy.body.position - Vec2{40, 0}, {60, 0});
    const FrameInput frame{.commands = {}, .viewport = camera.viewport, .steps = 1};
    application.run_frame(frame);
    REQUIRE(world.moments().size() == 1);
    CHECK(world.moments()[0].kind == MomentKind::kill);
    FrameInput idle = frame;
    idle.steps = 0;
    application.run_frame(idle);
    CHECK(world.moments().empty());
}

TEST_CASE("the world runs the same with its moments watched and unwatched") {
    Application watched(7, Difficulty::legendary), alone(7, Difficulty::legendary);
    Feedback feedback(7);
    std::size_t seen = 0;
    for (int frame = 0; frame < 1800; ++frame) {
        const FrameInput input{
            .commands = {.direction = {frame % 240 < 120 ? 1.f : -1.f, 0}, .aim = {1000, 0}, .shoot = true},
            .viewport = {1280, 800},
            .steps = 1};
        watched.run_frame(input);
        alone.run_frame(input);
        seen += watched.simulation().moments().size();
        feedback.advance(frame_seconds, watched.simulation(), full);
    }
    CHECK(seen > 0);
    CHECK(watched.fingerprint() == alone.fingerprint());
}
