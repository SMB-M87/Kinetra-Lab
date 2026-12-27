#include "dotio/application.h"
#include "dotio/moments.h"
#include "dotio/presentation/feedback.h"
#include "dotio/presentation/presentation.h"
#include "dotio/presentation/theme.h"
#include "dotio/testing/worlds.h"

#include <kinetra/runtime/bitmap_text.h>
#include <kinetra/runtime/ui/draw.h>
#include <kinetra/view/ui/theme.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <memory>
#include <sstream>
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

TEST_CASE("a taken gift rings in its color and names what it gave where it lay, for a second (#478)") {
    for (const auto &motion : {full, calm})
        for (const auto kind : {GiftKind::mana, GiftKind::health}) {
            Arena arena;
            const Vec2 at = arena.player() + Vec2{25, 0};
            arena.world->add_gift({.kind = kind, .position = at});
            arena.world->get_player().*traits_of(kind).value -= traits_of(kind).amount;
            arena.world->take_gifts();
            REQUIRE(arena.kinds() == Kinds{MomentKind::gift});
            arena.frame(motion);
            CHECK(arena.rings(motion) == 1);
            CHECK(arena.feedback.rings()[0].at == at);
            check_color(arena.feedback.rings()[0].color, traits_of(kind).color);
            const auto &label = arena.feedback.gift();
            CHECK(label.at == at);
            CHECK(label.taken == (kind == GiftKind::mana ? std::array{1, 0} : std::array{0, 1}));
            REQUIRE(label.pop.started());
            CHECK(label.pop.highlighted(calm));
            CHECK(label.pop.scale(calm) == 1);
            CHECK(label.pop.scale(full) > 1);
            CHECK(arena.feedback.shake().trauma() == 0);
            CHECK_FALSE(arena.feedback.pop().started());
            arena.frame(motion, gift_text_seconds - 2 * frame_seconds);
            CHECK(label.pop.started());
            arena.frame(motion, 3 * frame_seconds);
            CHECK_FALSE(label.pop.started());
            CHECK(arena.rings(motion) == 0);
        }
}

TEST_CASE("gifts taken together are all named, equal ones added up, until the text is gone (#478)") {
    Arena arena;
    auto &player = arena.world->get_player();
    const auto &label = arena.feedback.gift();
    const auto take = [&](std::initializer_list<GiftKind> kinds, Vec2 at) {
        player.mana = player.health = 10;
        for (const auto kind : kinds)
            arena.world->add_gift({.kind = kind, .position = at});
        arena.world->take_gifts();
        REQUIRE(arena.kinds().size() == kinds.size());
        arena.frame();
    };
    const Vec2 first = arena.player(), second = arena.player() + Vec2{20, 0};
    take({GiftKind::health, GiftKind::mana, GiftKind::mana}, first);
    CHECK(label.taken == std::array{2, 1});
    CHECK(label.at == first);
    CHECK(arena.rings() == 3);
    arena.frame(full, gift_text_seconds / 2);
    take({GiftKind::health}, second);
    CHECK(label.taken == std::array{2, 2});
    CHECK(label.at == second);
    arena.frame(full, gift_text_seconds - 2 * frame_seconds);
    CHECK(label.pop.started());
    arena.frame(full, 3 * frame_seconds);
    REQUIRE_FALSE(label.pop.started());
    take({GiftKind::mana}, first);
    CHECK(label.taken == std::array{1, 0});
}

TEST_CASE("a freed ally rings where its cage stands, and a fallen one says ALLY DOWN for a moment (#480)") {
    Arena arena;
    const Vec2 at = arena.player() + Vec2{200, 0};
    arena.world->free_ally({.cell = {1, 1}, .position = at});
    REQUIRE(arena.kinds() == Kinds{MomentKind::ally_freed});
    arena.frame();
    CHECK(arena.rings() == 1);
    CHECK(arena.feedback.rings()[0].at == at);
    CHECK(arena.feedback.rings()[0].size == doctest::Approx(1.9));
    check_color(arena.feedback.rings()[0].color, ally_color::ally);
    CHECK_FALSE(arena.feedback.pop().started());
    for (int hit = 0; hit < Ally::full_hits; ++hit)
        arena.world->ally().hit();
    REQUIRE(arena.kinds() == Kinds{MomentKind::ally_fallen});
    arena.frame();
    CHECK(arena.rings() == 2);
    CHECK(arena.feedback.text() == ally_down_text);
    CHECK(arena.feedback.pop().started());
    arena.frame(full, wave_text_seconds - 2 * frame_seconds);
    CHECK(arena.feedback.pop().started());
    arena.frame(full, 3 * frame_seconds);
    CHECK_FALSE(arena.feedback.pop().started());
}

TEST_CASE("an announced hunter gives no ring where it waits (#479)") {
    Arena arena;
    dotio::testing::call_hunter(*arena.world);
    REQUIRE(arena.kinds() == Kinds{MomentKind::hunter_called});
    arena.frame();
    CHECK(arena.rings() == 0);
    CHECK_FALSE(arena.feedback.pop().started());
}

TEST_CASE(
    "a wave is not cleared while a hunter lives, and is when the hunter falls last, also after it touched "
    "the player (#479)") {
    bool touched = false;
    SUBCASE("without a touch") {
    }
    SUBCASE("with a touch after the last pursuer fell") {
        touched = true;
    }
    Arena arena(wave_enemies);
    auto &hunter = dotio::testing::send_hunter(*arena.world, arena.player() + Vec2{0, -200}, Vec2{640, 360});
    for (auto &enemy : arena.world->get_enemies())
        enemy.is_active = &enemy == &hunter;
    std::vector<Enemy *> pursuers;
    for (std::size_t slot = 0; pursuers.size() + 1 < wave_enemies; ++slot)
        if (slot != *arena.world->hunts().slot())
            pursuers.push_back(&arena.enemy(slot, {120.f + 60.f * float(slot), 0}, AiState::pursue));
    arena.world->clear_moments();
    arena.frame();
    for (auto *pursuer : pursuers) {
        arena.shoot(*pursuer);
        REQUIRE_FALSE(pursuer->is_active);
        arena.frame();
    }
    REQUIRE(arena.world->hunter() == &hunter);
    CHECK_FALSE(arena.feedback.pop().started());
    if (touched) {
        hunter.body.position = arena.player() + Vec2{0, -40};
        hunter.invulnerable = false;
        hunter.tick();
        REQUIRE(std::ranges::count(arena.kinds(), MomentKind::player_hit) == 1);
        arena.frame();
        REQUIRE(arena.world->hunter() == &hunter);
        CHECK_FALSE(arena.feedback.pop().started());
    }
    hunter.hits_remaining = 1;
    arena.shoot(hunter);
    REQUIRE_FALSE(arena.world->hunter());
    const int rings = arena.rings();
    arena.frame();
    CHECK(arena.rings() == rings + 1);
    CHECK(arena.feedback.text() == wave_text);
}

TEST_CASE("ALLY DOWN does not take the place of ROUND OVER (#480)") {
    Arena arena;
    arena.world->free_ally({.cell = {1, 1}, .position = arena.player() + Vec2{200, 0}});
    for (int hit = 0; hit < Ally::full_hits; ++hit)
        arena.world->ally().hit();
    arena.world->get_player().health = 5;
    arena.arrow();
    arena.world->add_moment({.kind = MomentKind::ally_fallen, .at = arena.player()});
    REQUIRE(arena.world->round_over());
    arena.frame();
    CHECK(arena.feedback.text() == round_text);
}

TEST_CASE("a cage that stays closed says why above it while the player touches it, and a second longer "
          "(#480)") {
    Arena arena;
    const Vec2 at = arena.player() + Vec2{30, 0};
    const auto &label = arena.feedback.cage();
    const auto touch = [&] {
        arena.world->add_moment({.kind = MomentKind::cage_closed, .at = at});
        arena.frame();
    };
    CHECK_FALSE(label.pop.started());
    touch();
    REQUIRE(label.pop.started());
    CHECK(label.at == at);
    CHECK(arena.rings() == 0);
    CHECK_FALSE(arena.feedback.pop().started());
    CHECK(label.pop.scale(full) > 1);
    for (int frame = 0; frame < 90; ++frame)
        touch();
    CHECK(label.pop.started());
    CHECK_MESSAGE(label.pop.scale(full) == 1, "the text starts again on every touch");
    arena.frame(full, cage_text_seconds - 2 * frame_seconds);
    CHECK(label.pop.started());
    arena.frame(full, 3 * frame_seconds);
    CHECK_FALSE(label.pop.started());
}

TEST_CASE("the ring of a hit or a kill is as large as its enemy, and a large gift counts for two (#479)") {
    for (const bool elite : {false, true}) {
        CAPTURE(elite);
        const float size = elite ? 1.4f : 1;
        Arena arena;
        auto &enemy = arena.enemy(0, {200, 0}, AiState::attack, 2);
        enemy.set_elite(elite);
        arena.shoot(enemy);
        arena.shoot(enemy);
        REQUIRE(arena.kinds() == Kinds{MomentKind::enemy_hit, MomentKind::kill});
        arena.frame();
        CHECK(arena.feedback.rings()[0].size == doctest::Approx(size));
        CHECK(arena.feedback.rings()[1].size == doctest::Approx(size));
        arena.world->get_player().mana = arena.world->get_player().health = 10;
        arena.world->add_gift({.kind = GiftKind::mana, .position = arena.player(), .large = elite});
        arena.world->take_gifts();
        arena.frame();
        CHECK(arena.feedback.rings()[2].size == doctest::Approx(size));
        CHECK(arena.feedback.gift().taken == std::array{elite ? 2 : 1, 0});
    }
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

TEST_CASE("a frame of several ticks clears the wave only when its last hunter falls to a kill") {
    enum class Last { killed, touched, exploded };
    for (const Last last : {Last::killed, Last::touched, Last::exploded}) {
        CAPTURE(static_cast<int>(last));
        Arena arena(3);
        for (std::size_t slot = 0; slot < 3; ++slot)
            arena.enemy(slot, {200, 100 * static_cast<float>(slot)}, AiState::attack);
        arena.frame();
        auto &enemies = arena.world->get_enemies();
        arena.shoot(enemies[0]);
        arena.frame();
        const auto reach_player = [&](AiState state) {
            auto &enemy = arena.enemy(1, {20, 0}, state);
            enemy.invulnerable = false;
            enemy.tick();
            REQUIRE_FALSE(enemy.is_active);
        };
        if (last == Last::killed) {
            reach_player(AiState::attack);
            arena.shoot(enemies[2]);
            REQUIRE(arena.kinds() == Kinds{MomentKind::touch, MomentKind::kill});
        } else {
            arena.shoot(enemies[2]);
            reach_player(last == Last::touched ? AiState::attack : AiState::kamikaze);
            REQUIRE(arena.kinds() == Kinds{MomentKind::kill, last == Last::touched ? MomentKind::touch
                                                                                   : MomentKind::player_hit});
        }
        arena.frame();
        CHECK(arena.feedback.pop().started() == (last == Last::killed));
    }
}

TEST_CASE("a hunter that comes and falls within one frame counts for the wave") {
    Arena arena(3);
    arena.enemy(0, {200, 0}, AiState::attack);
    arena.enemy(1, {200, 100}, AiState::attack);
    arena.frame();
    arena.enemy(2, {200, 200}, AiState::pursue);
    for (std::size_t slot = 0; slot < 3; ++slot)
        arena.shoot(arena.world->get_enemies()[slot]);
    REQUIRE(arena.kinds() == Kinds{MomentKind::kill, MomentKind::kill, MomentKind::kill});
    arena.frame();
    CHECK(arena.feedback.text() == wave_text);
}

TEST_CASE(
    "a last hunter that explodes on an invulnerable player after a kill in the same frame clears no wave") {
    Arena arena(3);
    for (std::size_t slot = 0; slot < 3; ++slot)
        arena.enemy(slot, {200, 100 * static_cast<float>(slot)}, AiState::attack);
    arena.frame();
    arena.shoot(arena.world->get_enemies()[0]);
    arena.shoot(arena.world->get_enemies()[1]);
    auto &last = arena.enemy(2, {20, 0}, AiState::kamikaze);
    last.invulnerable = true;
    last.tick();
    REQUIRE_FALSE(last.is_active);
    REQUIRE(arena.kinds() == Kinds{MomentKind::kill, MomentKind::kill});
    arena.frame();
    CHECK_FALSE(arena.feedback.pop().started());
}

TEST_CASE("a hunter that comes after the last kill of a frame starts a new wave and hides no cleared one") {
    Arena arena(4);
    for (std::size_t slot = 0; slot < 3; ++slot)
        arena.enemy(slot, {200, 100 * static_cast<float>(slot)}, AiState::attack);
    arena.frame();
    for (std::size_t slot = 0; slot < 3; ++slot)
        arena.shoot(arena.world->get_enemies()[slot]);
    auto &next = arena.enemy(3, {300, 0}, AiState::pursue);
    arena.frame();
    CHECK(arena.feedback.text() == wave_text);
    arena.frame(full, wave_text_seconds + 0.1);
    REQUIRE_FALSE(arena.feedback.pop().started());
    arena.shoot(next);
    arena.frame();
    CHECK_MESSAGE(!arena.feedback.pop().started(), "the new wave counted the hunters of the last one");
}

TEST_CASE("only the first of two kamikazes that reach a dying player gives a moment, the death") {
    Arena arena(2);
    arena.world->get_player().health = 30;
    for (std::size_t slot = 0; slot < 2; ++slot)
        arena.enemy(slot, {20, 0}, AiState::kamikaze).invulnerable = false;
    for (std::size_t slot = 0; slot < 2; ++slot)
        arena.world->get_enemies()[slot].tick();
    CHECK(arena.kinds() == Kinds{MomentKind::death});
    CHECK(arena.world->moments()[0].at == arena.player());
}

TEST_CASE("a death that restarts the round at once leaves nothing of the old round to show") {
    Arena arena;
    arena.arrow();
    arena.frame();
    REQUIRE(arena.feedback.shake().trauma() > 0);
    arena.shoot(arena.enemy(0, {300, 0}, AiState::attack));
    arena.world->set_after_death(AfterDeath::restart);
    arena.world->get_player().health = 5;
    arena.arrow();
    REQUIRE_FALSE(arena.world->round_over());
    CHECK(arena.kinds().empty());
    arena.frame();
    CHECK(arena.feedback.shake().trauma() == 0);
    CHECK(arena.feedback.flash().intensity(full) == 0);
    CHECK(arena.rings() == 0);
    CHECK_FALSE(arena.feedback.pop().started());
}

TEST_CASE("moments change neither the fingerprint nor a snapshot, and a restore empties them") {
    Application application(42);
    auto &world = application.simulation();
    const auto snapshot = [&] {
        std::ostringstream out;
        world.store(out);
        return out.str();
    };
    const auto before = snapshot();
    const auto fingerprint = world.fingerprint();
    world.add_moment({.kind = MomentKind::kill, .at = {100, 200}, .hunting = true});
    CHECK(snapshot() == before);
    CHECK(world.fingerprint() == fingerprint);
    std::istringstream in(before);
    world.restore(in);
    CHECK(world.moments().empty());
}

TEST_CASE("every kill of a played round is one moment, and the death is the last one") {
    const auto nearest = [](Simulation &world) {
        const Vec2 player = world.get_player().body.position;
        Vec2 at = player + Vec2{100, 0};
        float closest = std::numeric_limits<float>::infinity();
        for (const auto &enemy : world.get_enemies()) {
            const float distance = kinetra::length(enemy.body.position - player);
            if (enemy.is_active && !enemy.frozen && distance < closest) {
                closest = distance;
                at = enemy.body.position;
            }
        }
        return at;
    };
    for (const std::uint64_t steps : {std::uint64_t{1}, std::uint64_t{4}}) {
        CAPTURE(steps);
        int kills = 0, deaths = 0;
        for (std::uint32_t seed = 1; seed <= 3; ++seed) {
            CAPTURE(seed);
            Application application(seed, Difficulty::legendary);
            auto &world = application.simulation();
            world.set_after_death(AfterDeath::wait);
            int counted = 0;
            for (std::uint64_t tick = 0; tick < 2400 && !world.round_over(); tick += steps) {
                application.run_frame({.commands = {.direction = {tick % 240 < 120 ? 1.f : -1.f, 0},
                                                    .aim = to_world(nearest(world)),
                                                    .shoot = true},
                                       .viewport = {1280, 800},
                                       .steps = steps});
                const bool over = world.round_over();
                const auto moments = world.moments();
                const auto of = [&](MomentKind kind) {
                    return static_cast<int>(std::ranges::count(moments, kind, &Moment::kind));
                };
                counted += of(MomentKind::kill);
                REQUIRE(counted == world.round_kills());
                REQUIRE(of(MomentKind::death) == (over ? 1 : 0));
                if (over)
                    CHECK(moments.back().kind == MomentKind::death);
            }
            kills += counted;
            if (!world.round_over())
                continue;
            ++deaths;
            for (int after = 0; after < 40; ++after) {
                application.run_frame({.commands = {.shoot = true}, .viewport = {1280, 800}, .steps = steps});
                REQUIRE(world.moments().empty());
            }
        }
        CHECK(kills > 0);
        CHECK(deaths > 0);
    }
}

TEST_CASE("a storm of hits flashes at most three times a second, and a death within it still shows") {
    Arena arena;
    int flashes = 0;
    float before = 0;
    for (int frame = 0; frame < 180; ++frame) {
        arena.world->get_player().health = arena.world->get_player().max_health;
        arena.arrow();
        arena.frame();
        const float intensity = arena.feedback.flash().intensity(full);
        flashes += intensity > before ? 1 : 0;
        before = intensity;
        CHECK(arena.feedback.shake().trauma() <= 1);
    }
    CHECK(flashes >= 2);
    CHECK(flashes <= 9);
    arena.world->get_player().health = 5;
    arena.arrow();
    arena.frame();
    CHECK(arena.feedback.shake().trauma() == 1);
    CHECK((arena.feedback.flash().intensity(full) > 0 || arena.feedback.flash().highlighted(full)));
    CHECK(arena.feedback.text() == round_text);
}

TEST_CASE("the death's text takes the place of a cleared wave's and outlives its time") {
    Arena arena(3);
    for (std::size_t slot = 0; slot < 3; ++slot)
        arena.enemy(slot, {200, 100 * static_cast<float>(slot)}, AiState::attack);
    arena.frame();
    for (std::size_t slot = 0; slot < 3; ++slot)
        arena.shoot(arena.world->get_enemies()[slot]);
    arena.frame();
    REQUIRE(arena.feedback.text() == wave_text);
    arena.world->get_player().health = 5;
    arena.arrow();
    arena.frame();
    CHECK(arena.feedback.text() == round_text);
    arena.frame(full, wave_text_seconds + 0.1);
    CHECK(arena.feedback.text() == round_text);
    CHECK(arena.feedback.pop().started());
}

TEST_CASE("a moment's text stays on the screen and off the HUD wherever the bars and the map stand") {
    using kinetra::ui::Anchor;
    for (const Vec2 size :
         {Vec2{320, 568}, Vec2{390, 844}, Vec2{844, 390}, Vec2{1280, 800}, Vec2{2560, 1440}}) {
        Application application(42);
        application.debug = application.statistics = true;
        kinetra::Camera2D camera;
        camera.viewport = size;
        camera.pixels_per_unit = initial_zoom;
        application.advance(0, {}, camera);
        for (const auto text : {wave_text, round_text})
            for (const auto bars_at : {Anchor::top_left, Anchor::top, Anchor::top_right, Anchor::bottom})
                for (const bool minimized : {false, true})
                    for (const bool inspecting : {false, true}) {
                        CAPTURE(size.x);
                        CAPTURE(text);
                        CAPTURE(static_cast<int>(bars_at));
                        CAPTURE(minimized);
                        CAPTURE(inspecting);
                        HudPlaces places;
                        places.map_minimized = minimized;
                        places.bars.placement = kinetra::ui::Placement{.anchor = bars_at, .offset = {}};
                        const float width =
                            kinetra::ui::text_width(theme(), kinetra::ui::TextRole::body, text);
                        const auto shown = moment_text_layout(application, theme(), camera, width, inspecting,
                                                              nullptr, places);
                        const Vec2 extent = Vec2{width, kinetra::font::cap_height} * shown.scale;
                        const kinetra::ui::Rect place{shown.center - extent / 2, extent};
                        CHECK(shown.scale > 0);
                        CHECK(shown.center.x == size.x / 2);
                        CHECK(place.left() >= 0);
                        CHECK(place.right() <= size.x);
                        CHECK(place.top() >= kinetra::SettingsOverlay::toolbar_height);
                        CHECK(place.bottom() <= size.y / 3 + 1);
                        const auto hud = hud_layout(application, size, nullptr, places);
                        const auto map = map_layout(application, theme(), size, inspecting, places).corner;
                        const auto clear_of = [&](const kinetra::ui::Rect &other) {
                            return other.size.x <= 0 || place.left() >= other.right() ||
                                   other.left() >= place.right() || place.top() >= other.bottom() ||
                                   other.top() >= place.bottom();
                        };
                        CHECK(clear_of(hud.bars_group));
                        CHECK(clear_of(hud.strip.panel));
                        if (map)
                            CHECK(clear_of(*map));
                    }
    }
}

TEST_CASE(
    "a gift left lying at a full bar shows nothing, and a new round drops the text of a taken one (#478)") {
    Arena arena;
    arena.world->add_gift({.kind = GiftKind::mana, .position = arena.player()});
    arena.world->take_gifts();
    arena.frame();
    CHECK(arena.rings() == 0);
    CHECK_FALSE(arena.feedback.gift().pop.started());
    arena.world->get_player().mana = 10;
    arena.world->take_gifts();
    arena.frame();
    CHECK(arena.rings() == 1);
    REQUIRE(arena.feedback.gift().pop.started());
    arena.world->reset();
    arena.frame();
    CHECK(arena.rings() == 0);
    CHECK_FALSE(arena.feedback.gift().pop.started());
}
