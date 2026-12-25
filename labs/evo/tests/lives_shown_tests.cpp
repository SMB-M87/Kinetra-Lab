#include "evo/application.h"
#include "evo/births_deaths.h"
#include "evo/configuration.h"
#include "evo/graduates.h"
#include "test_worlds.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace {
using evo::testing::bare;
using evo::testing::LastDay;
using evo::testing::stored;
using evo::testing::with_last_days;
constexpr int per_second = 60;

struct Watched {
    evo::Application application;
    kinetra::Camera2D camera;
    explicit Watched(evo::World world) : application(std::move(world)) { camera.viewport = {1280, 800}; }
    void run(int ticks) {
        for (int tick = 0; tick < ticks; ++tick)
            application.advance(1.0 / per_second, {}, camera);
    }
    const evo::World &world() const { return application.world(); }
};

evo::World idle(const evo::WorldSettings &settings) {
    return {settings, 3, std::vector<evo::Founder>{{evo::testing::steady(0, 0), 0}}};
}

}

TEST_CASE(
    "without carcasses a body lies as a picture where its creature died, whatever the cause, fades over "
    "its minute as a real one and is gone after it (#637)") {
    for (const auto cause : {evo::Cause::starved, evo::Cause::aged}) {
        CAPTURE(int(cause));
        auto settings = evo::testing::calm(3, 3);
        Watched picture(with_last_days(idle(settings), {LastDay{1, cause}}));
        settings.carcasses.on = true;
        Watched real(with_last_days(idle(settings), {LastDay{1, cause}}));
        const auto dying = picture.world().creatures()[1];
        picture.run(1);
        real.run(1);
        REQUIRE(picture.world().creatures().size() == 2);
        REQUIRE(picture.world().carcasses() == nullptr);
        for (int second = 0; second < 60; ++second) {
            CAPTURE(second);
            REQUIRE(picture.application.bodies().size() == 1);
            REQUIRE(real.application.bodies().size() == 1);
            const auto &drawn = picture.application.bodies()[0], &lying = real.application.bodies()[0];
            CHECK(drawn.id == dying.id);
            CHECK(drawn.position == dying.position);
            CHECK(drawn.position == lying.position);
            CHECK(drawn.facing == lying.facing);
            CHECK(drawn.body == lying.body);
            CHECK(drawn.cause == cause);
            CHECK(drawn.cause == lying.cause);
            CHECK(drawn.left / drawn.laid == doctest::Approx(lying.left / lying.laid).epsilon(0.03));
            picture.run(per_second);
            real.run(per_second);
        }
        CHECK(picture.application.bodies().empty());
        CHECK(real.application.bodies().empty());
    }
}

TEST_CASE("a hunter's catch leaves a body with that cause, as a picture and as a real carcass (#637)") {
    for (const bool carcasses : {false, true}) {
        CAPTURE(carcasses);
        Watched watched(evo::testing::with_every_death(carcasses));
        for (int tick = 0; tick < 60 * per_second && watched.world().tally().caught == 0; ++tick)
            watched.run(1);
        REQUIRE(watched.world().tally().caught > 0);
        const auto bodies = watched.application.bodies();
        CHECK(std::ranges::count(bodies, evo::Cause::caught, &evo::Carcass::cause) ==
              std::ptrdiff_t(watched.world().tally().caught));
        CHECK(std::ranges::all_of(bodies, [&](const evo::Carcass &body) {
            return body.cause != evo::Cause::caught || body.role == evo::Role::grazer;
        }));
    }
}

TEST_CASE("the picture's bodies are those of the deaths, and watching them changes no world (#637)") {
    const auto founders = evo::graduate_founders(evo::stored_schools());
    evo::WorldSettings nights;
    nights.settling = true;
    nights.night.on = true;
    nights.hunter_rescue_below = 0;
    nights.night.day_seconds = 20;
    nights.night.night_seconds = 20;
    nights.food_per_second = 6;
    evo::World alone(nights, 11, founders);
    Watched watched(evo::World(nights, 11, founders));
    std::size_t left = 0, most = 0;
    std::vector<std::pair<std::uint64_t, std::uint32_t>> dead;
    for (int tick = 0; tick < 100 * per_second; ++tick) {
        alone.tick();
        watched.run(1);
        for (const auto &death : alone.deaths())
            if (death.cause == evo::Cause::left)
                ++left;
            else
                dead.emplace_back(alone.ticks(), death.id);
        std::erase_if(dead, [&](const auto &one) { return alone.ticks() - one.first >= 60 * per_second; });
        const auto bodies = watched.application.bodies();
        REQUIRE(bodies.size() == dead.size());
        for (std::size_t body = 0; body < bodies.size(); ++body)
            REQUIRE(bodies[body].id == dead[body].second);
        most = std::max(most, bodies.size());
    }
    CHECK(most > 5);
    CHECK(left > 0);
    const bool same = stored(alone) == stored(watched.world());
    CHECK(same);
}

TEST_CASE(
    "a creature is drawn as small as it is young, also where children are born full-grown, and its body "
    "stays that small (#637)") {
    for (const bool growth : {false, true})
        for (const bool carcasses : {false, true}) {
            CAPTURE(growth);
            CAPTURE(carcasses);
            auto settings = evo::testing::calm(1, 2);
            settings.growth.on = growth;
            settings.carcasses.on = carcasses;
            Watched watched(evo::testing::with_a_birth(settings));
            watched.run(1);
            REQUIRE(watched.world().creatures().size() == 2);
            const auto &rules = watched.world().settings();
            const auto &parent = watched.world().creatures()[0], &child = watched.world().creatures()[1];
            CHECK(evo::shown_size(parent, rules) == parent.body.size);
            CHECK(evo::shown_size(child, rules) == doctest::Approx(0.5f * child.body.size));
            if (growth)
                CHECK(evo::shown_size(child, rules) * rules.creature_radius ==
                      evo::body_radius(child, rules));
            else
                CHECK(evo::body_radius(child, rules) == rules.creature_radius * child.body.size);
            watched.run(9 * per_second);
            CHECK(evo::shown_size(watched.world().creatures()[1], rules) ==
                  doctest::Approx(0.75f).epsilon(0.01));
            Watched dying(with_last_days(watched.world(), {LastDay{1, evo::Cause::starved}}));
            dying.run(1);
            REQUIRE(dying.application.bodies().size() == 1);
            const auto &body = dying.application.bodies()[0];
            CHECK(dying.application.births_deaths().shown_grown(body) ==
                  doctest::Approx(0.75f).epsilon(0.01));
            CHECK(body.grown ==
                  (carcasses && !growth ? 1.f : dying.application.births_deaths().shown_grown(body)));
            watched.run(9 * per_second + 1);
            CHECK(evo::shown_size(watched.world().creatures()[1], rules) == 1);
        }
}

TEST_CASE(
    "the chronicle's births and deaths are those of creatures with a name, children counted in one line "
    "(#637)") {
    auto settings = evo::testing::calm(2, 60);
    settings.birth_energy = 0.5f;
    settings.breed_energy = 1.5f;
    Watched watched(evo::testing::with_energy(
        evo::testing::with_energy(idle(settings), 0, settings.energy_limit), 1, settings.energy_limit));
    watched.application.follow(watched.world().creatures()[0].id);
    watched.application.rename_selected("Tom");
    const auto named = watched.world().creatures()[0].id;
    watched.run(20);
    REQUIRE(watched.world().creatures().size() < 60);
    REQUIRE(watched.world().tally().births >= 4);
    const auto children = watched.world().creatures()[0].children;
    REQUIRE(children >= 2);
    {
        const auto told = watched.application.births_deaths().told();
        REQUIRE(told.size() == 1);
        CHECK(told[0].id == named);
        CHECK(told[0].name == "Tom");
        CHECK(told[0].children == children);
        CHECK_FALSE(told[0].death.has_value());
    }
    for (const auto &[ends, tells] : {std::pair{std::size_t{0}, true}, std::pair{std::size_t{1}, false}}) {
        CAPTURE(tells);
        Watched dying(with_last_days(watched.world(), {LastDay{ends, evo::Cause::aged}}));
        dying.application.follow(named);
        dying.application.rename_selected("Tom");
        dying.run(1);
        REQUIRE(dying.world().tally().aged == 1);
        const auto told = dying.application.births_deaths().told();
        REQUIRE(told.size() == (tells ? 1 : 0));
        if (tells) {
            CHECK(told[0].name == "Tom");
            CHECK(told[0].death == evo::Cause::aged);
            CHECK(told[0].tick == dying.world().ticks());
        }
        dying.run(5);
        CHECK(dying.application.births_deaths().told().size() == (tells ? 1 : 0));
        dying.application.restart();
        CHECK(dying.application.births_deaths().told().empty());
        CHECK(dying.application.bodies().empty());
    }
}

TEST_CASE("one line's first child is told by both names (#637)") {
    Watched watched(evo::World(evo::one_line_settings(), 4, evo::graduate_founders(evo::stored_schools())));
    for (int tick = 0; tick < 120 * per_second && !watched.application.first_child(); ++tick)
        watched.run(1);
    REQUIRE(watched.application.first_child().has_value());
    const auto told = watched.application.births_deaths().told();
    REQUIRE(told.size() == 1);
    CHECK(told[0].name == watched.application.line_name());
    CHECK(told[0].child == "BO");
}
