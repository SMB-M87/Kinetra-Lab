#include "evo/genes.h"
#include "evo/world.h"

#include "test_worlds.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace {
using evo::testing::bare;
using evo::testing::chaser;
using evo::testing::run;

const evo::Body large{.size = 2}, small{.size = 0.5f}, elongated{.elongation = 3};

evo::Brain steady(float forward, float left) {
    evo::Genome genome{};
    constexpr std::size_t outputs = (evo::senses::count + 1) * evo::hidden_count;
    genome[outputs + evo::hidden_count] = forward;
    genome[outputs + (evo::hidden_count + 1) + evo::hidden_count] = left;
    return evo::Brain(genome);
}

evo::World alone(const evo::Body &body, const evo::Brain &brain, evo::WorldSettings settings = bare(1, 0)) {
    settings.half_extents = {60, 60};
    settings.breed_energy = settings.energy_limit = 1e6f;
    const std::vector<evo::Founder> founders{{.brain = brain, .tribe = 0, .body = body}};
    return evo::World(settings, 5, founders);
}

float burned(const evo::Body &body, float seconds) {
    auto world = alone(body, steady(0, 0));
    const float before = world.creatures()[0].energy;
    run(world, static_cast<int>(seconds * 60));
    return before - world.creatures()[0].energy;
}

float speed_after(const evo::Body &body, const evo::Brain &brain, int ticks) {
    auto world = alone(body, brain);
    run(world, ticks);
    return kinetra::length(world.creatures()[0].velocity);
}

float life(const evo::Body &body, evo::WorldSettings settings) {
    auto world = alone(body, steady(0, 0), settings);
    int ticks = 0;
    while (!world.creatures().empty() && ticks < 60 * 60 * 60) {
        world.tick();
        ++ticks;
    }
    REQUIRE(world.creatures().empty());
    return static_cast<float>(ticks) / 60;
}

}

TEST_CASE("a body of size 1 and elongation 1 scales nothing (#650)") {
    const auto scale = evo::scale_of({});
    for (const float factor :
         {scale.mass, scale.kleiber, scale.lifetime, scale.speed, scale.forward, scale.sideways})
        CHECK(factor == 1.f);
}

TEST_CASE("a large body burns more in all and less per mass than a small one, by Kleiber's law (#650)") {
    const float big = burned(large, 10), little = burned(small, 10), plain = burned({}, 10);
    CHECK(big > plain);
    CHECK(plain > little);
    CHECK(big / evo::scale_of(large).mass < little / evo::scale_of(small).mass);
    CHECK(big / plain == doctest::Approx(2.8284f).epsilon(0.001));
    CHECK(little / plain == doctest::Approx(0.3536f).epsilon(0.001));
    CHECK(alone(large, steady(0, 0)).creatures()[0].energy == 4 * evo::WorldSettings{}.birth_energy);
}

TEST_CASE("a large body is slower than a small one, and an elongated one faster straight ahead (#650)") {
    const auto ahead = steady(4, 0);
    const float top = evo::WorldSettings{}.max_speed;
    CHECK(speed_after({}, ahead, 120) == doctest::Approx(top));
    CHECK(speed_after(large, ahead, 120) < speed_after({}, ahead, 120));
    CHECK(speed_after(small, ahead, 120) > speed_after({}, ahead, 120));
    CHECK(speed_after(large, ahead, 120) == doctest::Approx(top / std::sqrt(2.f)).epsilon(0.002));
    CHECK(speed_after(elongated, ahead, 120) > speed_after({}, ahead, 120));
    CHECK(speed_after(large, ahead, 6) < speed_after({}, ahead, 6));
    CHECK(speed_after(elongated, ahead, 6) > speed_after({}, ahead, 6));
}

TEST_CASE("an elongated body is slower to turn than a round one (#650)") {
    const auto aside = steady(0, 4);
    CHECK(speed_after(elongated, aside, 1) / speed_after({}, aside, 1) ==
          doctest::Approx(1 / std::sqrt(std::sqrt(3.f))).epsilon(0.001));
    const auto ahead = steady(4, 0);
    CHECK(speed_after(elongated, ahead, 1) / speed_after({}, ahead, 1) ==
          doctest::Approx(std::sqrt(std::sqrt(3.f))).epsilon(0.001));
    CHECK(speed_after(elongated, aside, 6) < speed_after({}, aside, 6));
}

TEST_CASE("a large body lives longer and outlasts hunger longer than a small one (#650)") {
    auto aging = bare(1, 0);
    aging.lifespan = 2;
    aging.rest_cost = aging.speed_cost = 0;
    CHECK(life(large, aging) > life({}, aging));
    CHECK(life({}, aging) > life(small, aging));
    CHECK(life(large, aging) == doctest::Approx(2 * std::sqrt(2.f)).epsilon(0.01));
    auto starving = bare(1, 0);
    starving.lifespan = 1e6f;
    CHECK(life(large, starving) > life({}, starving));
    CHECK(life({}, starving) > life(small, starving));
}

TEST_CASE("bodies of different sizes keep apart by their own radii (#650)") {
    auto settings = bare(30, 0);
    settings.breed_energy = settings.energy_limit = 1e6f;
    settings.rest_cost = settings.speed_cost = settings.call_cost = 0;
    settings.lifespan = 1e6f;
    settings.hand_pieces = 1;
    settings.hand_radius = 0.05f;
    const std::vector<evo::Founder> founders{
        {.brain = chaser(), .tribe = 0, .body = large},
        {.brain = chaser(), .tribe = 0, .body = {}},
        {.brain = chaser(), .tribe = 0, .body = small},
    };
    evo::World world(settings, 3, founders);
    const auto deepest = [&] {
        float most = 0;
        const auto creatures = world.creatures();
        for (std::size_t first = 0; first < creatures.size(); ++first)
            for (std::size_t second = first + 1; second < creatures.size(); ++second) {
                const float touch =
                    settings.creature_radius * (creatures[first].body.size + creatures[second].body.size);
                most = std::max(
                    most, touch - kinetra::distance(creatures[first].position, creatures[second].position));
            }
        return most;
    };
    float most = 0;
    for (int tick = 0; tick < 60 * 20; ++tick) {
        world.scatter_food({0, 0});
        world.tick();
        if (tick > 60)
            most = std::max(most, deepest());
    }
    CHECK(most <= 0.1f);
}
