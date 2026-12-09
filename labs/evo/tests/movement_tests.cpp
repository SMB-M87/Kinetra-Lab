#include "evo/genes.h"
#include "evo/world.h"

#include "test_worlds.h"

#include <doctest/doctest.h>

#include <cmath>
#include <cstddef>
#include <numbers>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

// Movement::body (#652, step 3): a body thrusts along its heading against drag and turns that
// heading within a turn rate, as BodyScale sets them from its size and elongation.

namespace {
using evo::testing::bare;
using evo::testing::run;

const evo::Body elongated{.elongation = 3}, large{.size = 2}, long_large{.size = 2, .elongation = 3};

/// A brain whose actions are `forward` and `left` exactly, whatever it senses: a bias so large
/// that the squash of 1 rounds to 1 in floats, times the share asked.
evo::Brain steady(float forward, float left) {
    constexpr float huge = 1e9f;
    evo::Genome genome{};
    constexpr std::size_t outputs = (evo::senses::count + 1) * evo::hidden_count;
    // squash(b) = b / (1 + |b|): a share s of 1 needs b = s / (1 - |s|), and 1 a huge one.
    const auto bias = [&](float share) {
        return share == 1 ? huge : share == -1 ? -huge : share / (1 - std::abs(share));
    };
    genome[outputs + evo::hidden_count] = bias(forward);
    genome[outputs + (evo::hidden_count + 1) + evo::hidden_count] = bias(left);
    return evo::Brain(genome);
}

evo::WorldSettings bodies() {
    auto settings = bare(1, 0);
    settings.movement = evo::Movement::body;
    settings.half_extents = {60, 60};
    settings.breed_energy = settings.energy_limit = 1e9f;
    return settings;
}

/// A wide meadow of bodies with one creature of `body`, deciding by `brain` every tick, that
/// neither eats nor breeds.
evo::World alone(const evo::Body &body, const evo::Brain &brain, evo::WorldSettings settings = bodies()) {
    settings.decision_ticks = 1;
    const std::vector<evo::Founder> founders{{.brain = brain, .tribe = 0, .body = body}};
    return evo::World(settings, 5, founders);
}

/// The largest push and the top speed of `body` under the default settings.
float push_of(const evo::Body &body) {
    return evo::WorldSettings{}.max_acceleration * evo::scale_of(body).forward;
}
float top_of(const evo::Body &body) {
    return evo::WorldSettings{}.max_speed * evo::scale_of(body).speed;
}
/// The turn rate of `body` at `speed`, as move_body() sets it.
float rate_of(const evo::Body &body, float speed) {
    const evo::WorldSettings settings;
    return settings.turn_rate * evo::scale_of(body).turn_rate / (1 + speed / top_of(body));
}

/// The radius of the circle a creature of `body` runs at full thrust and full turn, once it
/// has settled into it.
float circle_radius(const evo::Body &body) {
    auto world = alone(body, steady(1, 1));
    run(world, 600);
    const auto &creature = world.creatures()[0];
    return kinetra::length(creature.velocity) / creature.angular_velocity;
}

std::string stored(const evo::World &world) {
    std::ostringstream out;
    world.store(out);
    return out.str();
}

} // namespace

TEST_CASE("BodyScale's limits of a body are 1 for the round body of size 1, and grow as they should (#652)") {
    const auto round = evo::scale_of({});
    for (const float factor : {round.forward_drag, round.side_drag, round.turn_time, round.turn_rate})
        CHECK(factor == 1.f);
    // A keel: sideways drag elongation times the forward one, which stays push over top speed.
    const auto stretched = evo::scale_of(elongated);
    CHECK(stretched.forward_drag == 1.f);
    CHECK(stretched.side_drag == 3.f);
    // A larger and longer body has more to swing round, and a longer one turns slower at most.
    CHECK(evo::scale_of(large).turn_time == 2.f);
    CHECK(evo::scale_of(long_large).turn_time == 6.f);
    CHECK(stretched.turn_rate == doctest::Approx(1 / 3.f));
    CHECK(evo::scale_of(large).turn_rate == 1.f);
}

TEST_CASE("movement is named glide or body, and glide is the default (#652)") {
    CHECK(evo::WorldSettings{}.movement == evo::Movement::glide);
    CHECK(evo::movement_name(evo::Movement::glide) == "glide");
    CHECK(evo::movement_name(evo::Movement::body) == "body");
    CHECK(evo::movement_named("body") == evo::Movement::body);
    CHECK(evo::movement_named("glide") == evo::Movement::glide);
    CHECK_FALSE(evo::movement_named("swim"));
    auto settings = bodies();
    settings.turn_rate = 0;
    CHECK_THROWS_AS(evo::World(settings, 1, std::vector<evo::Founder>{{.brain = steady(0, 0), .tribe = 0}}),
                    std::invalid_argument);
}

TEST_CASE("a glider never turns by an angular velocity of its own (#652)") {
    auto settings = bodies();
    settings.movement = evo::Movement::glide;
    auto world = alone({}, steady(1, 1), settings);
    run(world, 120);
    CHECK(world.creatures()[0].angular_velocity == 0.f);
}

TEST_CASE(
    "full thrust from rest carries a body of size 1 to today's top speed, and drag slows it after (#652)") {
    auto world = alone({}, steady(1, 0));
    const auto heading = world.creatures()[0].facing;
    run(world, 180);
    const auto &creature = world.creatures()[0];
    // Drag 3 per second: after three seconds within e^-9 of the top speed.
    CHECK(kinetra::length(creature.velocity) ==
          doctest::Approx(evo::WorldSettings{}.max_speed).epsilon(1e-3));
    // Straight ahead, along a heading that never turned.
    CHECK(creature.facing.x == heading.x);
    CHECK(creature.facing.y == heading.y);
    CHECK(creature.angular_velocity == 0.f);
    // A larger body reaches its own, lower top speed.
    auto heavy = alone(large, steady(1, 0));
    run(heavy, 180);
    CHECK(kinetra::length(heavy.creatures()[0].velocity) == doctest::Approx(top_of(large)).epsilon(1e-3));
}

TEST_CASE("a body at rest with no ask stays at rest, with no 0 / 0 (#652)") {
    auto still = alone({}, steady(0, 0));
    run(still, 10);
    CHECK(still.creatures()[0].velocity == kinetra::Vec2{});
    CHECK(still.creatures()[0].angular_velocity == 0.f);
}

TEST_CASE(
    "at speed, left realizes its centripetal acceleration within the turn rate, and the rate beyond (#652)") {
    const float push = push_of({});
    SUBCASE("half a turn is within the rate: speed times turn is half the largest push") {
        auto world = alone({}, steady(1, 0.5f));
        run(world, 600);
        const auto before = world.creatures()[0].velocity;
        world.tick();
        const auto &creature = world.creatures()[0];
        const float speed = kinetra::length(creature.velocity);
        CHECK(creature.angular_velocity < rate_of({}, speed));
        CHECK(speed * creature.angular_velocity == doctest::Approx(0.5f * push).epsilon(1e-3));
        // The velocity itself turns by that acceleration across it.
        const float dt = evo::WorldSettings{}.tick_seconds;
        const float across =
            kinetra::cross(before / kinetra::length(before), creature.velocity - before) / dt;
        CHECK(across == doctest::Approx(0.5f * push).epsilon(0.01));
    }
    SUBCASE("a full turn asks more than the rate below top speed, and gets the rate") {
        auto world = alone({}, steady(1, 1));
        run(world, 600);
        const auto &creature = world.creatures()[0];
        const float speed = kinetra::length(creature.velocity);
        CHECK(speed < top_of({}));
        CHECK(push / speed > rate_of({}, speed));
        CHECK(creature.angular_velocity == doctest::Approx(rate_of({}, speed)).epsilon(1e-3));
    }
    SUBCASE("right is left mirrored") {
        auto left = alone({}, steady(1, 0.5f)), right = alone({}, steady(1, -0.5f));
        run(left, 300);
        run(right, 300);
        CHECK(right.creatures()[0].angular_velocity ==
              doctest::Approx(-left.creatures()[0].angular_velocity));
    }
}

TEST_CASE("the turn radius at top thrust grows with elongation (#652)") {
    const float round = circle_radius({}), longer = circle_radius({.elongation = 2}),
                longest = circle_radius(elongated);
    CHECK(round > 0);
    CHECK(longer > round);
    CHECK(longest > longer);
}

TEST_CASE("a body at rest turns on the spot and reverses its heading within a bounded time (#652)") {
    // Its turn is left times its rate at rest; it follows in its turn time. Half a turn takes
    // pi / rate plus about a turn time.
    for (const auto &body : {evo::Body{}, elongated, large, long_large}) {
        CAPTURE(body.size);
        CAPTURE(body.elongation);
        auto world = alone(body, steady(0, 1));
        const auto start = world.creatures()[0].facing;
        const float rate = evo::WorldSettings{}.turn_rate * evo::scale_of(body).turn_rate;
        const float bound = std::numbers::pi_v<float> / rate +
                            2 * evo::WorldSettings{}.turn_time * evo::scale_of(body).turn_time;
        int ticks = 0;
        while (kinetra::dot(world.creatures()[0].facing, start) > -0.99f && ticks < 600) {
            world.tick();
            ++ticks;
        }
        CHECK(static_cast<float>(ticks) / 60 <= bound);
        // On the spot: no thrust, so it never moved.
        CHECK(world.creatures()[0].velocity == kinetra::Vec2{});
        CHECK(world.creatures()[0].angular_velocity > 0);
    }
    // A half ask turns half as fast.
    auto half = alone({}, steady(0, 0.5f));
    run(half, 120);
    CHECK(half.creatures()[0].angular_velocity == doctest::Approx(0.5f * evo::WorldSettings{}.turn_rate));
}

TEST_CASE("a world of bodies stored mid-turn goes on tick for tick (#652)") {
    auto settings = bodies();
    settings.founders = 6;
    auto world = alone({}, steady(1, 0.7f), settings);
    run(world, 200);
    REQUIRE(world.creatures()[0].angular_velocity != 0.f);
    const auto text = stored(world);
    CHECK(text.starts_with("evo-world 7\nbrain reflex "));
    std::istringstream in(text);
    auto again = evo::World::restored(in, world.settings());
    CHECK(again.creatures()[0].angular_velocity == world.creatures()[0].angular_velocity);
    CHECK(stored(again) == text);
    run(world, 120);
    run(again, 120);
    CHECK(stored(again) == stored(world));
    // A world of bodies goes on as bodies under the rules of gliders.
    auto glide_rules = world.settings();
    glide_rules.movement = evo::Movement::glide;
    std::istringstream in_glide(text);
    CHECK(evo::World::restored(in_glide, glide_rules).settings().movement == evo::Movement::body);
}

TEST_CASE("a world of gliders goes on as bodies under their rules, every angular velocity zero (#652)") {
    auto glide = bodies();
    glide.movement = evo::Movement::glide;
    auto world = alone({}, steady(1, 0.7f), glide);
    run(world, 60);
    const auto text = stored(world);
    // Not version 7: what a world of gliders was written in before.
    CHECK_FALSE(text.starts_with("evo-world 7\n"));
    CHECK(text.find("\nbrain ") == std::string::npos);
    std::istringstream in(text);
    auto rules = world.settings();
    rules.movement = evo::Movement::body;
    auto as_bodies = evo::World::restored(in, rules);
    CHECK(as_bodies.settings().movement == evo::Movement::body);
    CHECK(as_bodies.creatures()[0].angular_velocity == 0.f);
    CHECK(as_bodies.creatures()[0].facing == world.creatures()[0].facing);
    as_bodies.tick();
    CHECK(stored(as_bodies).starts_with("evo-world 7\n"));
}

TEST_CASE("a world of minds as bodies stores its minds in version 7 and goes on tick for tick (#652)") {
    auto settings = bodies();
    settings.brain_kind = evo::BrainKind::mind;
    settings.founders = 4;
    auto world = alone({}, steady(1, 0.3f), settings);
    run(world, 100);
    const auto text = stored(world);
    CHECK(text.starts_with("evo-world 7\nbrain mind "));
    std::istringstream in(text);
    auto again = evo::World::restored(in, world.settings());
    run(world, 60);
    run(again, 60);
    CHECK(stored(again) == stored(world));
}

TEST_CASE("a stored creature with a facing of zero is refused, which a body could not turn (#652)") {
    auto world = alone({}, steady(1, 0.5f));
    run(world, 30);
    auto text = stored(world);
    // The facing of the first creature: after `c`, nine counts, what it carries, three flags,
    // its position and its velocity.
    const auto row = text.find("\nc ") + 1;
    std::istringstream words(text.substr(row, text.find('\n', row) - row));
    std::string word;
    std::size_t at = row;
    const std::size_t before = 1 + 9 + evo::material_kinds + 3 + 4;
    for (std::size_t index = 0; index < before; ++index) {
        words >> word;
        at += word.size() + 1;
    }
    text.replace(at, 17, "00000000 00000000");
    std::istringstream in(text);
    CHECK_THROWS_WITH_AS(evo::World::restored(in, world.settings()), doctest::Contains("is a facing of zero"),
                         std::runtime_error);
}
