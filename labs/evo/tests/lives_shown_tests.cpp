#include "evo/application.h"
#include "evo/births_deaths.h"
#include "evo/configuration.h"
#include "evo/graduates.h"
#include "evo/picking.h"
#include "test_worlds.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace {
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
    "a newborn's shape is half as wide and half as long as its grown one, and grows with it, with growth on "
    "and off (#637)") {
    for (const bool growth : {false, true}) {
        CAPTURE(growth);
        auto settings = evo::testing::calm(1, 2);
        settings.growth.on = growth;
        auto born = evo::testing::with_a_birth(settings);
        born.tick();
        REQUIRE(born.creatures().size() == 2);
        const auto shape_at = [&](float age) {
            const evo::Application application(evo::testing::with_age(born, 1, age));
            return evo::creature_shape(application, application.world().creatures()[1]);
        };
        const auto grown = shape_at(18);
        const auto &child = born.creatures()[1];
        REQUIRE(grown.radius == doctest::Approx(settings.creature_radius * child.body.size *
                                                evo::scale_of(child.body).width));
        for (const auto &[age, share] : {std::pair{0.f, 0.5f}, std::pair{9.f, 0.75f}, std::pair{18.f, 1.f}}) {
            CAPTURE(age);
            const auto shape = shape_at(age);
            CHECK(shape.radius == doctest::Approx(share * grown.radius));
            CHECK(shape.radius + shape.core == doctest::Approx(share * (grown.radius + grown.core)));
        }
    }
}

TEST_CASE("a tick that is no whole part of a second leaves the picture of a death without a fault (#637)") {
    auto settings = evo::testing::calm(2, 2);
    settings.tick_seconds = 0.03f;
    REQUIRE(evo::ticks_per_second(settings) == 0);
    auto world = with_last_days(idle(settings), {LastDay{0, evo::Cause::aged}});
    evo::BirthsDeaths watched(world);
    world.tick();
    watched.observe(world, {});
    REQUIRE(watched.bodies(world).size() == 1);
    for (int tick = 0; tick < 100; ++tick) {
        world.tick();
        watched.observe(world, {});
        for (const auto &body : watched.bodies(world)) {
            CHECK(body.laid == 1);
            CHECK((body.left >= 0 && body.left <= body.laid));
        }
    }
    CHECK(watched.bodies(world).empty());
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

TEST_CASE("a creature named after its first children is told with all the children it has had (#637)") {
    auto settings = evo::testing::calm(1, 60);
    settings.birth_energy = 0.5f;
    settings.breed_energy = 1.5f;
    Watched watched(evo::testing::with_energy(idle(settings), 0, settings.energy_limit));
    const auto children = [&] { return watched.world().creatures()[0].children; };
    for (int tick = 0; tick < 20 && children() < 2; ++tick)
        watched.run(1);
    REQUIRE(children() == 2);
    CHECK(watched.application.births_deaths().told().empty());
    watched.application.follow(watched.world().creatures()[0].id);
    watched.application.rename_selected("Tom");
    for (int tick = 0; tick < 20 && children() < 4; ++tick)
        watched.run(1);
    REQUIRE(children() == 4);
    const auto told = watched.application.births_deaths().told();
    REQUIRE(told.size() == 1);
    CHECK(told[0].children == 4);
}

TEST_CASE(
    "a creature that has a child and dies in the same tick is told of its child first, then of its death "
    "(#637)") {
    Watched watched(
        with_last_days(evo::testing::with_a_birth(evo::testing::calm(1, 3)), {LastDay{0, evo::Cause::aged}}));
    watched.application.follow(watched.world().creatures()[0].id);
    watched.application.rename_selected("Tom");
    watched.run(1);
    REQUIRE(watched.world().tally().births == 1);
    REQUIRE(watched.world().tally().aged == 1);
    const auto told = watched.application.births_deaths().told();
    REQUIRE(told.size() == 2);
    CHECK(told[0].tick == told[1].tick);
    CHECK_FALSE(told[0].death.has_value());
    CHECK(told[1].death == evo::Cause::aged);
}

TEST_CASE("a child's body keeps the size it was seen dying at when the world is stored and opened again "
          "(#637)") {
    for (const bool growth : {false, true}) {
        CAPTURE(growth);
        auto settings = evo::testing::calm(1, 2);
        settings.carcasses.on = true;
        settings.growth.on = growth;
        Watched born(evo::testing::with_a_birth(settings));
        born.run(1);
        REQUIRE(born.world().creatures().size() == 2);
        Watched seen(with_last_days(born.world(), {LastDay{1, evo::Cause::starved}}));
        const auto child = seen.world().creatures()[1].id;
        for (int tick = 0; tick < 5 && seen.application.bodies().empty(); ++tick)
            seen.run(1);
        REQUIRE(seen.application.bodies().size() == 1);
        REQUIRE(seen.application.bodies()[0].id == child);
        const float size = seen.application.births_deaths().shown_grown(seen.application.bodies()[0]);
        Watched opened(evo::testing::stores::restored(stored(seen.world()), settings));
        CHECK(size < 0.51f);
        REQUIRE(opened.application.bodies().size() == 1);
        CHECK(opened.application.births_deaths().shown_grown(opened.application.bodies()[0]) == size);
    }
}

TEST_CASE("a child's body keeps one size in every tick of its minute and goes at its end, at any tick rate "
          "(#637)") {
    for (const int rate : {30, 60})
        for (const bool carcasses : {false, true}) {
            CAPTURE(rate);
            CAPTURE(carcasses);
            auto settings = evo::testing::calm(1, 2);
            settings.tick_seconds = 1.f / static_cast<float>(rate);
            settings.carcasses.on = carcasses;
            Watched born(evo::testing::with_a_birth(settings));
            born.run(1);
            REQUIRE(born.world().creatures().size() == 2);
            Watched dying(with_last_days(born.world(), {LastDay{1, evo::Cause::starved}}));
            dying.run(1);
            REQUIRE(dying.application.bodies().size() == 1);
            const float size = dying.application.births_deaths().shown_grown(dying.application.bodies()[0]);
            CHECK(size < 0.51f);
            const auto died = dying.world().ticks();
            int resized = 0;
            for (int tick = 0; tick < 61 * rate && !dying.application.bodies().empty(); ++tick) {
                resized +=
                    dying.application.births_deaths().shown_grown(dying.application.bodies()[0]) != size;
                dying.run(1);
            }
            CHECK(resized == 0);
            CHECK(dying.world().ticks() - died == std::uint64_t(60 * rate));
        }
}

TEST_CASE("a window that runs several ticks in a frame tells and shows the same as one that sees each tick "
          "(#637)") {
    const auto lives = [](int ticks_in_a_frame) {
        auto one = std::make_unique<Watched>(evo::testing::with_every_death(true));
        auto &watched = *one;
        for (const std::size_t named : {0u, 1u, 2u}) {
            watched.application.follow(watched.world().creatures()[named].id);
            watched.application.rename_selected("Tom");
        }
        while (watched.world().ticks() < 1200)
            watched.application.advance(double(ticks_in_a_frame) / per_second, {}, watched.camera);
        REQUIRE(watched.world().ticks() == 1200);
        return one;
    };
    const auto each = lives(1), several = lives(4);
    const auto told = each->application.births_deaths().told(),
               also = several->application.births_deaths().told();
    REQUIRE(told.size() >= 2);
    REQUIRE(told.size() == also.size());
    for (std::size_t event = 0; event < told.size(); ++event) {
        CHECK(told[event].tick == also[event].tick);
        CHECK(told[event].id == also[event].id);
        CHECK(told[event].death == also[event].death);
        CHECK(told[event].children == also[event].children);
    }
    const auto lying = each->application.bodies(), others = several->application.bodies();
    REQUIRE(lying.size() >= 2);
    REQUIRE(lying.size() == others.size());
    for (std::size_t body = 0; body < lying.size(); ++body) {
        CHECK(lying[body].id == others[body].id);
        CHECK(lying[body].left == others[body].left);
        CHECK(each->application.births_deaths().shown_grown(lying[body]) ==
              several->application.births_deaths().shown_grown(others[body]));
    }
}

TEST_CASE("who was not born here is shown full-grown from its first tick, with growth on and off (#637)") {
    for (const bool growth : {false, true}) {
        CAPTURE(growth);
        auto settings = evo::testing::bare(3, 2);
        settings.growth.on = growth;
        const evo::World world{settings, 5,
                               std::vector<evo::Founder>{{evo::testing::steady(0, 0), 0},
                                                         {evo::testing::steady(0, 0), 1, evo::Role::hunter}}};
        REQUIRE(world.creatures().size() == 5);
        for (const auto &founder : world.creatures())
            CHECK(evo::shown_size(founder, settings) == founder.body.size);
    }
}

TEST_CASE("the count of a creature's children goes on after sixteen newer events pushed its line out of the "
          "chronicle, and after the world was stored and opened again (#637)") {
    constexpr std::size_t others = evo::BirthsDeaths::told_limit;
    auto settings = evo::testing::calm(int(others) + 1, 100);
    settings.birth_energy = 0.5f;
    settings.breed_energy = 1.5f;
    settings.lifespan = 1e5f;
    auto world = evo::testing::with_energy(idle(settings), 0, 3 * settings.birth_energy + 1.4f);
    for (std::size_t other = 1; other <= others; ++other)
        world = evo::testing::with_energy(world, other, settings.breed_energy * 1.1f);
    Watched watched(std::move(world));
    const auto parent = watched.world().creatures()[0].id;
    for (std::size_t creature = 0; creature <= others; ++creature) {
        watched.application.follow(watched.world().creatures()[creature].id);
        watched.application.rename_selected("Tom");
    }
    const auto of_the_parent = [&](const Watched &seen) {
        const auto told = seen.application.births_deaths().told();
        return std::ranges::count(told, parent, &evo::LifeEvent::id);
    };
    watched.run(1);
    REQUIRE(watched.world().tally().births == others + 1);
    REQUIRE(watched.world().creatures()[0].children == 1);
    REQUIRE(watched.application.births_deaths().told().size() == evo::BirthsDeaths::told_limit);
    REQUIRE(of_the_parent(watched) == 0);
    Watched opened(evo::testing::stores::restored(stored(watched.world()), settings));
    opened.application.follow(parent);
    opened.application.rename_selected("Tom");
    for (auto *seen : {&watched, &opened}) {
        seen->run(1);
        REQUIRE(seen->world().tally().births == others + 2);
        REQUIRE(of_the_parent(*seen) == 1);
        CHECK(seen->application.births_deaths().told().back().id == parent);
        CHECK(seen->application.births_deaths().told().back().children == 2);
    }
}

TEST_CASE("a world stored before a body kept the size it was seen at opens, lives the same life and stores "
          "the same, and the fingerprint never reads that size (#637)") {
    auto settings = evo::testing::calm(2, 3);
    settings.carcasses.on = true;
    auto born = evo::testing::with_energy(idle(settings), 0, settings.breed_energy * 1.1f);
    born.tick();
    REQUIRE(born.creatures().size() == 3);
    auto world = with_last_days(born, {LastDay{1, evo::Cause::aged}, LastDay{2, evo::Cause::starved}});
    world.tick();
    REQUIRE(world.carcasses()->lying().size() == 2);
    const auto text = stored(world);
    const float shown = world.carcasses()->lying()[1].shown;
    CHECK(shown < 0.51f);
    CHECK(world.carcasses()->lying()[1].grown == 1);
    CHECK(world.carcasses()->lying()[0].shown == 1);
    const auto size = ' ' + evo::testing::stores::hex(shown) + '\n';
    const auto earlier = evo::testing::stores::changed(text, size, "\n");
    CHECK(earlier.find(size) == std::string::npos);

    auto now = evo::testing::stores::restored(text, settings),
         before = evo::testing::stores::restored(earlier, settings);
    CHECK(stored(now) == text);
    CHECK(stored(before) == earlier);
    CHECK(before.carcasses()->lying()[1].shown == 1);
    for (int second = 0; second < 5; ++second) {
        CHECK(now.fingerprint() == world.fingerprint());
        CHECK(before.fingerprint() == world.fingerprint());
        for (auto *one : {&world, &now, &before})
            evo::testing::run(*one, per_second);
    }
    for (const float wrong : {0.f, 1.5f, -0.5f})
        CHECK_THROWS_WITH(
            evo::testing::stores::restored(
                evo::testing::stores::changed(text, size, ' ' + evo::testing::stores::hex(wrong) + '\n'),
                settings),
            doctest::Contains("share of a full size"));
}
