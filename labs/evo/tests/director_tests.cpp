#include "evo/configuration.h"
#include "evo/director.h"
#include "evo/graduates.h"

#include "test_worlds.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace {

using evo::Director;
using evo::StoryKind;
using evo::testing::bare;
using evo::testing::chaser;

constexpr kinetra::Aabb anywhere{{-1000, -1000}, {1000, 1000}};

std::optional<std::uint32_t> about(const evo::Story &story) {
    return story.subject ? story.subject : story.other;
}

bool same_subject(const evo::Story &one, const evo::Story &other) {
    return about(one) && about(one) == about(other);
}

int repeats(const evo::Story &story, const evo::Story &shown) {
    return same_subject(story, shown) ? 2 : story.kind == shown.kind ? 1 : 0;
}

struct Cuts {
    std::size_t early{}, late{}, same_kind{}, same_subject{}, after_a_wait{}, held_back{};
    std::size_t all() const { return early + late + after_a_wait; }
};

class Viewer {
  public:
    explicit Viewer(evo::World world) : world_(std::move(world)) {
        director_.observe(world_);
        stories_.observe(world_);
    }

    const Cuts &watch(int ticks, double viewer_seconds_a_tick) {
        for (int tick = 0; tick < ticks; ++tick) {
            world_.tick();
            director_.observe(world_);
            stories_.observe(world_);
            look(viewer_seconds_a_tick);
        }
        return cuts_;
    }

  private:
    evo::World world_;
    Director director_;
    evo::Stories stories_;
    std::vector<evo::Story> shown_;
    double seconds_{};
    Cuts cuts_;

    double score(const evo::Story &story) const { return stories_.score(story, world_.ticks()); }

    std::vector<evo::Story> unseen() const {
        std::vector<evo::Story> left;
        for (const auto &story : stories_.recent())
            if (score(story) > 0 && std::ranges::find(shown_, story) == shown_.end())
                left.push_back(story);
        return left;
    }

    void look(double viewer_seconds) {
        const auto before = director_.scene() ? std::optional(*director_.scene()) : std::nullopt;
        const auto left = unseen();
        seconds_ += viewer_seconds;
        const bool began = director_.advance(viewer_seconds, world_, anywhere);
        if (began)
            check_cut(before, *director_.scene(), left);
        else
            check_stay(before, left);
    }

    static bool may_cut_early(const evo::Scene &scene, const evo::Story &story, double score) {
        return repeats(story, scene.story) == 0 && score >= 1.5 * scene.score;
    }

    void check_cut(const std::optional<evo::Scene> &before, const evo::Scene &now,
                   const std::vector<evo::Story> &left) {
        REQUIRE(std::ranges::find(left, now.story) != left.end());
        CHECK(now.seconds == 0);
        CHECK(now.score == score(now.story));
        CHECK(now.worth_reading());
        const int again = before ? repeats(now.story, before->story) : 0;
        if (before && seconds_ < 20) {
            CHECK(seconds_ >= 6);
            CHECK(may_cut_early(*before, now.story, now.score));
            ++cuts_.early;
        } else if (before) {
            for (const auto &story : left) {
                const int other = repeats(story, before->story);
                CHECK((other > again || (other == again && score(story) <= now.score)));
                cuts_.held_back += other > again && score(story) > now.score ? 1u : 0u;
            }
            ++(seconds_ - 20 > 1 ? cuts_.after_a_wait : cuts_.late);
            cuts_.same_kind += again == 1 ? 1u : 0u;
            cuts_.same_subject += again == 2 ? 1u : 0u;
        }
        shown_.push_back(now.story);
        seconds_ = 0;
    }

    void check_stay(const std::optional<evo::Scene> &before, const std::vector<evo::Story> &left) {
        if (!before) {
            CHECK(left.empty());
            return;
        }
        const auto &now = *director_.scene();
        CHECK(now.story == before->story);
        CHECK(now.score == before->score);
        CHECK(now.seconds == doctest::Approx(seconds_));
        CHECK(now.worth_reading() == (now.seconds < 20));
        if (now.seconds >= 20)
            CHECK(left.empty());
        else if (now.seconds >= 6)
            for (const auto &story : left)
                CHECK_FALSE(may_cut_early(now, story, score(story)));
    }
};

evo::WorldSettings settling() {
    evo::WorldSettings settings;
    settings.settling = true;
    settings.founders = 8;
    settings.population_limit = 16;
    settings.material_per_second = 4;
    settings.hunter_rescue_below = 0;
    settings.night.on = true;
    settings.night.day_seconds = 44;
    settings.night.night_seconds = 2;
    return settings;
}

evo::WorldSettings hunting_ground(int grazers, int hunters) {
    auto settings = bare(grazers, hunters);
    settings.rest_cost = settings.speed_cost = 0;
    settings.lifespan = 1000;
    settings.breed_energy = settings.energy_limit = 1e6f;
    return settings;
}

evo::World hunt(const evo::WorldSettings &settings, std::uint32_t seed) {
    return {settings, seed, std::vector<evo::Founder>{{chaser(), 0}, {chaser(), 1, evo::Role::hunter}}};
}

const evo::Death *caught_now(const evo::World &world) {
    const auto found = std::ranges::find(world.deaths(), evo::Cause::caught, &evo::Death::cause);
    return found == world.deaths().end() ? nullptr : &*found;
}

}

TEST_CASE("a scene lasts from six to twenty of the viewer's seconds, and ends before twenty only for another "
          "subject and kind that scores half as much again (#647)") {
    Cuts all;
    for (const double seconds_a_tick : {1.0 / 60, 1.0 / 15, 1.0 / 240, 0.25}) {
        CAPTURE(seconds_a_tick);
        Viewer viewer({settling(), 339, evo::graduate_founders(evo::stored_schools())});
        const auto &cuts = viewer.watch(2400, seconds_a_tick);
        all.early += cuts.early;
        all.late += cuts.late;
        all.after_a_wait += cuts.after_a_wait;
        all.held_back += cuts.held_back;
    }
    CHECK(all.early > 5);
    CHECK(all.late > 5);
    CHECK(all.after_a_wait > 0);
    CHECK(all.held_back > 0);
}

TEST_CASE("the same subject returns only after twenty seconds with no other story (#647)") {
    Viewer viewer(hunt(hunting_ground(40, 1), 3));
    const auto &cuts = viewer.watch(900, 0.25);
    CHECK(cuts.early == 0);
    CHECK(cuts.same_subject > 1);
    CHECK(cuts.same_subject == cuts.all());
}

TEST_CASE("the same kind returns only after twenty seconds with no other kind (#647)") {
    auto settings = bare(12, 0);
    settings.rest_cost = settings.speed_cost = 0;
    settings.lifespan = 1000;
    settings.food_at_start = 60;
    settings.food_per_second = 20;
    settings.birth_energy = 1;
    settings.breed_energy = 1.5f;
    settings.population_limit = 60;
    Viewer viewer({settings, 1, std::vector<evo::Founder>{{chaser(), 0}}});
    const auto &cuts = viewer.watch(900, 0.25);
    CHECK(cuts.early == 0);
    CHECK(cuts.same_kind > 1);
    CHECK(cuts.same_kind == cuts.all());
}

TEST_CASE("a scene goes on when nothing new happens, but its caption is no longer worth reading after twenty "
          "seconds (#647)") {
    auto world = hunt(hunting_ground(1, 1), 1);
    Director director;
    director.observe(world);
    while (!director.advance(1.0 / 60, world, anywhere)) {
        REQUIRE(world.seconds() < 120);
        CHECK(director.scene() == nullptr);
        world.tick();
        director.observe(world);
    }
    REQUIRE(director.scene()->story.kind == StoryKind::caught);
    const auto shown = director.scene()->story;
    for (int second = 1; second <= 40; ++second) {
        for (int tick = 0; tick < 60; ++tick) {
            world.tick();
            director.observe(world);
        }
        CHECK_FALSE(director.advance(1, world, anywhere));
        REQUIRE(director.scene());
        CHECK(director.scene()->story == shown);
        CHECK(director.scene()->seconds == second);
        CHECK(director.scene()->worth_reading() == (second < 20));
    }
}

TEST_CASE(
    "a scene glides to a place in the view or beside it and cuts to a far one, where its subject is now "
    "(#647)") {
    auto settings = bare(1, 0);
    settings.lifespan = 1000;
    settings.birth_energy = 1;
    settings.breed_energy = 1.5f;
    settings.population_limit = 2;
    settings.food_at_start = 60;
    settings.food_per_second = 10;
    evo::World world(settings, 1, std::vector<evo::Founder>{{chaser(), 0}});
    Director before;
    before.observe(world);
    while (world.tally().births == 0) {
        REQUIRE(world.seconds() < 30);
        world.tick();
        before.observe(world);
    }
    const auto born_at = world.creatures().back().position;
    for (int tick = 0; tick < 300; ++tick) {
        world.tick();
        before.observe(world);
    }
    const auto child = world.creatures().back().position;
    REQUIRE(kinetra::distance(child, born_at) > 3);
    const auto cuts_from = [&](kinetra::Vec2 center) {
        auto director = before;
        REQUIRE(director.advance(0, world, {center - kinetra::Vec2{2, 1}, center + kinetra::Vec2{2, 1}}));
        REQUIRE(director.scene()->story.kind == StoryKind::birth);
        CHECK(director.scene()->story.place == born_at);
        return director.scene()->cuts;
    };
    CHECK_FALSE(cuts_from(child));
    CHECK_FALSE(cuts_from(child + kinetra::Vec2{3.9f, 1.9f}));
    CHECK(cuts_from(child + kinetra::Vec2{4.1f, 0}));
    CHECK(cuts_from(child + kinetra::Vec2{0, 2.1f}));
}

TEST_CASE("a scene keeps the names its story had when it happened, also of the dead (#647)") {
    auto world = hunt(hunting_ground(20, 1), 2);
    const auto names = [&](bool prey, bool late) {
        std::vector<evo::NamedCreature> named;
        for (const auto &creature : world.creatures())
            if (creature.role == evo::Role::hunter ? late : prey)
                named.push_back({creature.id, "N" + std::to_string(creature.id)});
        return named;
    };
    Director named, plain, later;
    for (auto *director : {&named, &plain, &later})
        director->observe(world);
    std::optional<std::uint32_t> prey;
    while (!prey) {
        REQUIRE(world.seconds() < 60);
        const auto before = names(true, false);
        world.tick();
        named.observe(world, before);
        plain.observe(world);
        later.observe(world);
        if (const auto *death = caught_now(world))
            prey = death->id;
    }
    for (int tick = 0; tick < 60; ++tick) {
        world.tick();
        named.observe(world);
        plain.observe(world);
        later.observe(world, names(true, true));
    }
    for (auto *director : {&named, &plain, &later}) {
        REQUIRE(director->advance(0, world, anywhere));
        REQUIRE(director->scene()->story.other == prey);
        CHECK(director->scene()->subject_name.empty());
    }
    CHECK(named.scene()->other_name == "N" + std::to_string(*prey));
    CHECK(named.scene()->story.named);
    CHECK(plain.scene()->other_name.empty());
    CHECK(later.scene()->other_name.empty());
    for (int tick = 0; tick < 700; ++tick) {
        world.tick();
        named.observe(world);
    }
    CHECK(named.scene()->other_name == "N" + std::to_string(*prey));
}

TEST_CASE("after a clear the director begins anew, and tells nothing from before (#647)") {
    auto world = hunt(hunting_ground(40, 1), 3);
    Director director;
    director.observe(world);
    while (!director.advance(1.0 / 60, world, anywhere)) {
        REQUIRE(world.seconds() < 60);
        world.tick();
        director.observe(world);
    }
    const auto last = director.scene()->story.tick;
    director.clear();
    CHECK(director.scene() == nullptr);
    director.observe(world);
    CHECK_FALSE(director.advance(60, world, anywhere));
    while (!director.advance(1.0 / 60, world, anywhere)) {
        REQUIRE(world.seconds() < 120);
        world.tick();
        director.observe(world);
    }
    CHECK(director.scene()->story.tick > last);
}
