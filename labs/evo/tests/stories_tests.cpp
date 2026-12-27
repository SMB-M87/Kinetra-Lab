#include "evo/configuration.h"
#include "evo/graduates.h"
#include "evo/open_world.h"
#include "evo/stories.h"

#include "test_worlds.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <utility>
#include <vector>

namespace {

using evo::Craft;
using evo::EventKind;
using evo::StoryKind;
using evo::testing::bare;
using evo::testing::chaser;
using evo::testing::stored;

constexpr auto fire = static_cast<std::uint8_t>(Craft::fire);

struct Before {
    std::vector<evo::Creature> creatures;
    std::vector<evo::Camp> camps;
    std::size_t events{};

    explicit Before(const evo::World &world)
        : creatures(world.creatures().begin(), world.creatures().end()),
          camps(world.camps().begin(), world.camps().end()), events(world.chronicle().size()) {}

    const evo::Creature *creature(std::uint32_t id) const { return find(creatures, id); }
    const evo::Camp *camp(kinetra::Vec2 center) const { return find_camp(camps, center); }

    static const evo::Creature *find(std::span<const evo::Creature> creatures, std::uint32_t id) {
        const auto found = std::ranges::find(creatures, id, &evo::Creature::id);
        return found == creatures.end() ? nullptr : &*found;
    }
    static const evo::Camp *find_camp(std::span<const evo::Camp> camps, kinetra::Vec2 center) {
        const auto found = std::ranges::find(camps, center, &evo::Camp::center);
        return found == camps.end() ? nullptr : &*found;
    }
};

bool of_chronicle(const evo::Story &story) {
    return story.kind <= StoryKind::store_built;
}

bool same(const evo::Story &story, const evo::Event &event) {
    const bool craft = event.kind == EventKind::craft_found || event.kind == EventKind::built;
    return story.tick == event.tick && story.kind == evo::story_of(event.kind) &&
           story.tribe == event.tribe && story.craft == (craft ? std::optional(event.craft) : std::nullopt) &&
           story.region == (event.kind == EventKind::reached ? std::optional(event.region) : std::nullopt);
}

void check_event(const evo::World &world, const Before &before, const evo::Story &story) {
    const auto *camp = Before::find_camp(world.camps(), story.place);
    const auto *earlier = before.camp(story.place);
    const auto *actor = story.subject ? before.creature(*story.subject) : nullptr;
    switch (story.kind) {
    case StoryKind::fire_lit:
    case StoryKind::fire_out:
    case StoryKind::built:
    case StoryKind::camp_left:
    case StoryKind::night_lit:
    case StoryKind::store_built:
        CHECK_FALSE(story.subject);
        break;
    default:
        break;
    }
    switch (story.kind) {
    case StoryKind::camp_founded:
        REQUIRE(camp);
        CHECK_FALSE(earlier);
        CHECK(camp->tribe == story.tribe);
        REQUIRE(actor);
        CHECK(actor->position == camp->center);
        CHECK(actor->tribe == story.tribe);
        CHECK(actor->carried[0] + actor->carried[1] > 0);
        break;
    case StoryKind::craft_found: {
        REQUIRE(actor);
        CHECK(actor->tribe == story.tribe);
        CHECK(actor->position == story.place);
        CHECK((actor->know_how & static_cast<std::uint8_t>(*story.craft)) == 0);
        const auto *finder = Before::find(world.creatures(), *story.subject);
        if (finder)
            CHECK((finder->know_how & static_cast<std::uint8_t>(*story.craft)) != 0);
        break;
    }
    case StoryKind::fire_lit:
        REQUIRE(camp);
        CHECK(camp->tribe == story.tribe);
        CHECK(camp->fire);
        CHECK_FALSE((earlier && earlier->fire));
        break;
    case StoryKind::fire_out:
        REQUIRE(earlier);
        CHECK(earlier->tribe == story.tribe);
        CHECK(earlier->fire);
        CHECK_FALSE((camp && camp->fire));
        break;
    case StoryKind::built:
        CHECK(std::ranges::any_of(world.camps(), [&](const evo::Camp &each) {
            const auto *old = before.camp(each.center);
            const auto huts = std::span(each.huts).first(each.hut_count);
            const bool hut = std::ranges::find(huts, story.place) != huts.end() &&
                             each.hut_count > (old ? old->hut_count : 0);
            const bool field = each.field && each.field->center == story.place && !(old && old->field);
            const bool kiln = each.kiln && each.kiln->center == story.place && !(old && old->kiln);
            const bool engine = each.engine && each.center == story.place && !(old && old->engine);
            const bool mine = each.mine && each.mine->center == story.place && !(old && old->mine);
            return each.tribe == story.tribe &&
                   ((story.craft == Craft::building && hut) || (story.craft == Craft::farming && field) ||
                    (story.craft == Craft::smelting && kiln) || (story.craft == Craft::engine && engine) ||
                    (story.craft == Craft::mining && mine));
        }));
        break;
    case StoryKind::camp_left:
        REQUIRE(earlier);
        CHECK(earlier->tribe == story.tribe);
        CHECK_FALSE(camp);
        break;
    case StoryKind::night_lit:
        REQUIRE(camp);
        CHECK(camp->tribe == story.tribe);
        CHECK(camp->fire);
        break;
    case StoryKind::night_dark:
        CHECK(std::ranges::none_of(
            world.camps(), [&](const evo::Camp &each) { return each.tribe == story.tribe && each.fire; }));
        if (camp) {
            CHECK(camp->tribe == story.tribe);
            CHECK_FALSE(story.subject);
        } else {
            REQUIRE(actor);
            CHECK(actor->tribe == story.tribe);
            CHECK(std::ranges::none_of(world.camps(),
                                       [&](const evo::Camp &each) { return each.tribe == story.tribe; }));
            const auto *living = Before::find(world.creatures(), *story.subject);
            REQUIRE(living);
            CHECK(living->role == evo::Role::grazer);
            CHECK(living->position == story.place);
            CHECK(std::ranges::none_of(world.creatures(), [&](const evo::Creature &each) {
                return each.tribe == story.tribe && each.role == evo::Role::grazer && each.age > living->age;
            }));
        }
        break;
    case StoryKind::crossed:
        REQUIRE(camp);
        CHECK(camp->ford);
        CHECK_FALSE((earlier && earlier->ford));
        CHECK(camp->tribe == story.tribe);
        REQUIRE(actor);
        CHECK(actor->tribe == story.tribe);
        CHECK(actor->wayfare.stone_across);
        CHECK(kinetra::distance(actor->position, camp->center) < world.settings().camp_radius);
        if (const auto *living = Before::find(world.creatures(), *story.subject))
            CHECK_FALSE(living->wayfare.stone_across);
        break;
    case StoryKind::reached:
        REQUIRE(actor);
        CHECK(actor->position == story.place);
        CHECK(actor->tribe == story.tribe);
        CHECK(evo::region_in_sight(*story.region, story.place,
                                   world.settings().sense.radii * world.settings().creature_radius));
        break;
    default:
        break;
    }
}

void check_catch(const evo::World &world, const Before &before, const evo::Story &story) {
    REQUIRE(story.other);
    REQUIRE(story.subject);
    const auto *prey = before.creature(*story.other);
    const auto *hunter = before.creature(*story.subject);
    REQUIRE(prey);
    REQUIRE(hunter);
    CHECK(prey->position == story.place);
    CHECK(prey->tribe == story.tribe);
    CHECK(hunter->role == evo::Role::hunter);
    CHECK(kinetra::distance(hunter->position, story.place) < 3 * world.settings().creature_radius);
    if (const auto *living = Before::find(world.creatures(), *story.subject))
        CHECK(living->eaten > hunter->eaten);
}

void check_meals(const evo::World &world, const Before &before, std::span<const evo::Story> lives) {
    const auto eaten = [&](std::uint32_t id) {
        if (const auto *living = Before::find(world.creatures(), id))
            return living->eaten;
        const auto death = std::ranges::find(world.deaths(), id, &evo::Death::id);
        REQUIRE(death != world.deaths().end());
        return death->eaten;
    };
    for (const auto &hunter : before.creatures) {
        const auto named = std::ranges::count_if(lives, [&](const evo::Story &story) {
            return story.kind == StoryKind::caught && story.subject == hunter.id;
        });
        if (named > 0)
            CHECK(static_cast<std::uint32_t>(named) <= eaten(hunter.id) - hunter.eaten);
    }
}

std::vector<const evo::Creature *> eaters(const evo::World &world, const Before &before) {
    std::vector<const evo::Creature *> found;
    for (const auto &creature : world.creatures())
        if (const auto *earlier = before.creature(creature.id);
            earlier && creature.role == evo::Role::hunter && creature.eaten > earlier->eaten)
            found.push_back(earlier);
    return found;
}

bool nearest_ate_too_little(const evo::World &world, const Before &before) {
    const auto hunters = eaters(world, before);
    std::map<std::uint32_t, std::uint32_t> named;
    for (const auto &death : world.deaths()) {
        if (death.cause != evo::Cause::caught || hunters.empty())
            continue;
        const auto place = before.creature(death.id)->position;
        const auto nearest = std::ranges::min_element(hunters, {}, [&](const evo::Creature *hunter) {
            return kinetra::distance(hunter->position, place);
        });
        ++named[(*nearest)->id];
    }
    return std::ranges::any_of(named, [&](const auto &entry) {
        const auto &[id, times] = entry;
        return times > Before::find(world.creatures(), id)->eaten - before.creature(id)->eaten;
    });
}

struct Told {
    std::vector<evo::Story> stories;
    std::size_t most_camps{};

    std::size_t count(StoryKind kind) const {
        return static_cast<std::size_t>(std::ranges::count(stories, kind, &evo::Story::kind));
    }
    const evo::Story *first(StoryKind kind) const {
        const auto found = std::ranges::find(stories, kind, &evo::Story::kind);
        return found == stories.end() ? nullptr : &*found;
    }
};

void watch_tick(evo::World &world, evo::Stories &stories, Told &told,
                std::span<const std::uint32_t> named = {}) {
    const Before before(world);
    world.tick();
    const auto kept = static_cast<std::size_t>(std::ranges::count_if(
        stories.recent(), [&](const evo::Story &story) { return stories.score(story, world.ticks()) > 0; }));
    stories.observe(world, named);
    const auto fresh = stories.recent().subspan(kept);

    const auto events = world.chronicle().subspan(before.events);
    std::vector<evo::Story> happened, lives;
    std::ranges::copy_if(fresh, std::back_inserter(happened), of_chronicle);
    std::ranges::copy_if(fresh, std::back_inserter(lives),
                         [](const auto &one) { return !of_chronicle(one); });
    REQUIRE(happened.size() == events.size());
    for (std::size_t index = 0; index < events.size(); ++index) {
        CHECK(same(happened[index], events[index]));
        check_event(world, before, happened[index]);
    }
    std::size_t expected = 0;
    for (const auto &death : world.deaths()) {
        if (death.cause == evo::Cause::left)
            continue;
        ++expected;
        const bool caught = death.cause == evo::Cause::caught;
        const auto story = std::ranges::find_if(lives, [&](const evo::Story &one) {
            return caught ? one.kind == StoryKind::caught && one.other == death.id
                          : one.kind != StoryKind::birth && one.kind != StoryKind::caught &&
                                one.subject == death.id;
        });
        REQUIRE(story != lives.end());
        CHECK(story->tick == world.ticks());
        CHECK(story->tribe == death.tribe);
        CHECK(story->role == death.role);
        CHECK(story->children == death.children);
        CHECK(before.creature(death.id)->position == story->place);
        if (caught)
            check_catch(world, before, *story);
        else
            CHECK(story->kind == (death.cause == evo::Cause::aged ? StoryKind::old_age : StoryKind::starved));
    }
    for (const auto &creature : world.creatures()) {
        if (before.creature(creature.id) || creature.id == creature.parent)
            continue;
        ++expected;
        const auto story = std::ranges::find_if(lives, [&](const evo::Story &one) {
            return one.kind == StoryKind::birth && one.subject == creature.id;
        });
        REQUIRE(story != lives.end());
        CHECK(story->tick == world.ticks());
        CHECK(story->other == creature.parent);
        CHECK(story->tribe == creature.tribe);
        CHECK(story->place == creature.position);
    }
    CHECK(lives.size() == expected);
    check_meals(world, before, lives);
    told.stories.insert(told.stories.end(), fresh.begin(), fresh.end());
    for (const auto &camp : world.camps())
        told.most_camps = std::max(told.most_camps, static_cast<std::size_t>(std::ranges::count(
                                                        world.camps(), camp.tribe, &evo::Camp::tribe)));
}

template <class Done> Told watch(evo::World &world, double seconds, Done done) {
    evo::Stories stories;
    stories.observe(world);
    CHECK(stories.recent().empty());
    Told told;
    const double end = world.seconds() + seconds;
    while (world.seconds() < end && !done(told))
        watch_tick(world, stories, told);
    return told;
}

Told watch(evo::World &world, double seconds) {
    return watch(world, seconds, [](const Told &) { return false; });
}

evo::WorldSettings settlers(int grazers) {
    auto settings = bare(grazers, 0);
    settings.settling = true;
    settings.rest_cost = settings.speed_cost = 0;
    settings.lifespan = 1000;
    settings.sense.radii = 64;
    settings.material_per_second = 4;
    settings.crafts = 1;
    return settings;
}

evo::World line(const evo::WorldSettings &settings, std::uint32_t seed) {
    return {settings, seed, evo::graduate_founders(evo::stored_schools())};
}

evo::WorldSettings settling_settings() {
    evo::WorldSettings settings;
    settings.settling = true;
    settings.founders = 8;
    settings.population_limit = 16;
    settings.material_per_second = 4;
    settings.ecology = evo::Ecology::pieces;
    settings.hunter_rescue_below = 0;
    settings.night.on = true;
    settings.night.day_seconds = 44;
    settings.night.night_seconds = 2;
    return settings;
}

evo::World settling_line() {
    return line(settling_settings(), 339);
}

evo::WorldSettings nights_with_a_pack() {
    auto settings = evo::one_line_settings();
    settings.night.shelter = false;
    settings.night.pack = 3;
    settings.night.day_seconds = 20;
    settings.night.night_seconds = 10;
    return settings;
}

double expected_score(std::span<const evo::Story> earlier, const evo::Story &story, std::uint64_t memory) {
    const auto before = std::ranges::count_if(earlier, [&](const evo::Story &one) {
        return one.kind == story.kind && one.tick + memory > story.tick;
    });
    double score = evo::drama_of(story.kind) / static_cast<double>(1 + before);
    for (const bool twice : {story.first, story.named, story.children >= evo::many_children})
        if (twice)
            score *= 2;
    return score;
}

void check_crossing_beside_a_carrier(std::uint32_t seed, int ticks, bool same_tribe) {
    auto settings = evo::regions_settings(evo::Region::river);
    settings.founders = settings.population_limit = 8;
    settings.night.on = false;
    settings.rescue_below = settings.hunter_rescue_below = 0;
    settings.material_per_second = 4;
    settings.rest_cost = settings.speed_cost = 0;
    settings.lifespan = 1000;
    auto world = line(settings, seed);
    evo::testing::run(world, ticks);
    const Before before(world);
    evo::Stories stories;
    stories.observe(world);
    Told told;
    watch_tick(world, stories, told);
    const auto *story = told.first(StoryKind::crossed);
    REQUIRE(story);
    REQUIRE(story->subject);
    CHECK(std::ranges::any_of(before.creatures, [&](const evo::Creature &creature) {
        return creature.id < *story->subject && creature.wayfare.stone_across &&
               (creature.tribe == story->tribe) == same_tribe;
    }));
}

struct Twice {
    std::vector<evo::Story> plain, named;
};

Twice watch_twice(evo::World &world, double seconds, std::span<const std::uint32_t> names) {
    evo::Stories stories, with_names;
    stories.observe(world);
    with_names.observe(world, names);
    Told told;
    Twice twice;
    const double end = world.seconds() + seconds;
    while (world.seconds() < end) {
        const auto before = told.stories.size();
        watch_tick(world, stories, told);
        with_names.observe(world, names);
        const auto fresh = told.stories.size() - before;
        REQUIRE(with_names.recent().size() == stories.recent().size());
        std::ranges::copy(with_names.recent().last(fresh), std::back_inserter(twice.named));
    }
    twice.plain = std::move(told.stories);
    for (std::size_t index = 0; index < twice.plain.size(); ++index) {
        const auto &plain = twice.plain[index], &named = twice.named[index];
        CHECK(named.tick == plain.tick);
        CHECK(named.kind == plain.kind);
        CHECK(named.place == plain.place);
        CHECK(named.subject == plain.subject);
        CHECK(named.other == plain.other);
    }
    return twice;
}

evo::WorldSettings quiet_nights(double day_seconds, float tick_seconds) {
    auto settings = bare(1, 0);
    settings.tick_seconds = tick_seconds;
    settings.rest_cost = settings.speed_cost = settings.call_cost = 0;
    settings.lifespan = 1e6f;
    settings.night.on = true;
    settings.night.edge = 2;
    settings.night.night_seconds = 10;
    settings.night.day_seconds = static_cast<float>(day_seconds) - settings.night.night_seconds;
    return settings;
}

evo::World without_hunters(const evo::WorldSettings &settings) {
    evo::World world(settings, 1, std::vector<evo::Founder>{{chaser(), 0}});
    auto rules = world.rules();
    rules.night_hunters = 0;
    world.set_rules(rules);
    return world;
}

evo::WorldSettings hunting_ground() {
    auto settings = bare(60, 20);
    settings.population_limit = 200;
    return settings;
}

evo::WorldSettings with_layers(evo::WorldSettings settings) {
    settings.carcasses.on = settings.growth.on = true;
    return settings;
}

struct ToldWithLayers {
    Told told;
    std::size_t laid{}, young{}, catches{};
};

void check_laid(const evo::World &world, const evo::Stories &stories, ToldWithLayers &layers) {
    for (const auto &carcass : world.carcasses()->lying()) {
        if (carcass.tick + 1 != world.ticks())
            continue;
        const bool caught = carcass.cause == evo::Cause::caught;
        const auto story = std::ranges::find_if(stories.recent(), [&](const evo::Story &one) {
            return one.tick == world.ticks() &&
                   (caught ? one.kind == StoryKind::caught && one.other == carcass.id
                           : (one.kind == StoryKind::starved || one.kind == StoryKind::old_age) &&
                                 one.subject == carcass.id);
        });
        REQUIRE(story != stories.recent().end());
        CHECK(kinetra::distance(story->place, carcass.position) < world.settings().creature_radius);
        ++layers.laid;
        if (carcass.grown < 1)
            ++layers.young;
    }
}

ToldWithLayers watch_with_layers(evo::World &world, double seconds) {
    REQUIRE(world.carcasses());
    REQUIRE(world.settings().growth.on);
    evo::Stories stories;
    stories.observe(world);
    ToldWithLayers layers;
    while (world.seconds() < seconds) {
        watch_tick(world, stories, layers.told);
        check_laid(world, stories, layers);
        for (const auto &death : world.deaths())
            if (death.role == evo::Role::hunter)
                layers.catches += death.eaten;
    }
    for (const auto &creature : world.creatures())
        if (creature.role == evo::Role::hunter)
            layers.catches += creature.eaten;
    return layers;
}

evo::World hunt(const evo::WorldSettings &settings, std::uint32_t seed) {
    return {settings, seed, std::vector<evo::Founder>{{chaser(), 0}, {chaser(), 1, evo::Role::hunter}}};
}

}

TEST_CASE("every kind of chronicle event has a story of its own, and every story its drama (#647)") {
    std::set<StoryKind> kinds;
    for (auto kind = 0; kind <= static_cast<int>(EventKind::store_built); ++kind)
        kinds.insert(evo::story_of(static_cast<EventKind>(kind)));
    CHECK(kinds.size() == static_cast<std::size_t>(EventKind::store_built) + 1);
    CHECK(*kinds.rbegin() == StoryKind::store_built);
    for (std::size_t kind = 0; kind < evo::story_kinds; ++kind)
        CHECK(evo::drama_of(static_cast<StoryKind>(kind)) > 0);
    for (std::size_t kind = 0; kind < evo::story_kinds; ++kind)
        CHECK(evo::drama_of(StoryKind::died_in_night) >= evo::drama_of(static_cast<StoryKind>(kind)));
}

TEST_CASE("the drama of the seventeen kinds is what was decided (#647, #580)") {
    const std::array<std::pair<StoryKind, double>, 17> decided{{
        {StoryKind::camp_founded, 4},
        {StoryKind::craft_found, 8},
        {StoryKind::fire_lit, 3},
        {StoryKind::fire_out, 3},
        {StoryKind::built, 5},
        {StoryKind::camp_left, 2},
        {StoryKind::night_lit, 2},
        {StoryKind::night_dark, 3},
        {StoryKind::died_in_night, 10},
        {StoryKind::crossed, 6},
        {StoryKind::reached, 8},
        {StoryKind::store_built, 5},
        {StoryKind::caught, 7},
        {StoryKind::starved, 1},
        {StoryKind::old_age, 2},
        {StoryKind::newcomer, 4},
        {StoryKind::birth, 4},
    }};
    std::set<StoryKind> kinds;
    for (const auto &[kind, drama] : decided) {
        CAPTURE(static_cast<int>(kind));
        CHECK(evo::drama_of(kind) == drama);
        kinds.insert(kind);
    }
    CHECK(kinds.size() == evo::story_kinds);
}

TEST_CASE("the open world begun at second 600 tells each event, death and birth once, and no old thing as "
          "the first (#647)") {
    auto world = evo::stored_open_world();
    const auto start = world.ticks();
    std::set<std::pair<EventKind, Craft>> known;
    for (const auto &event : world.chronicle())
        known.emplace(event.kind, event.craft);
    REQUIRE(known.contains({EventKind::fire_out, Craft::fire}));
    REQUIRE(world.tally().births > 0);
    const auto told = watch(world, 12);
    CHECK(told.count(StoryKind::birth) > 10);
    CHECK(told.count(StoryKind::starved) + told.count(StoryKind::old_age) > 10);
    REQUIRE(told.count(StoryKind::fire_out) > 0);
    for (const auto &story : told.stories) {
        CHECK(story.tick >= start);
        if (story.kind == StoryKind::birth || story.kind == StoryKind::starved ||
            story.kind == StoryKind::old_age || story.kind == StoryKind::fire_out)
            CHECK_FALSE(story.first);
    }
}

TEST_CASE("a settling world tells every event at the camp it happened to, also of a tribe with several "
          "(#647)") {
    auto world = settling_line();
    const auto told = watch(world, 45);
    CHECK(told.most_camps > 1);
    CHECK(told.count(StoryKind::camp_founded) > 1);
    CHECK(told.count(StoryKind::fire_lit) > 1);
    CHECK(told.count(StoryKind::craft_found) > 0);
    CHECK(told.count(StoryKind::built) > 0);
    CHECK(told.count(StoryKind::night_lit) > 0);
    std::set<std::pair<StoryKind, std::optional<Craft>>> seen;
    for (const auto &story : told.stories)
        if (!story.region)
            CHECK(story.first == seen.emplace(story.kind, story.craft).second);
}

TEST_CASE("a camp is founded, lit, burnt out and left, each at its hearth and by the grazer that did it "
          "(#647)") {
    auto settings = settlers(3);
    settings.fire_wood_seconds = 3;
    settings.rest_cost = 0.02f;
    settings.fire_rest_share = 1;
    evo::World world(settings, 1,
                     std::vector<evo::Founder>{{chaser(), 0, evo::Role::grazer, evo::Handicap::none, fire}});
    const auto told =
        watch(world, 200, [](const Told &so_far) { return so_far.count(StoryKind::camp_left) > 0; });
    const auto *founded = told.first(StoryKind::camp_founded), *lit = told.first(StoryKind::fire_lit),
               *out = told.first(StoryKind::fire_out), *left = told.first(StoryKind::camp_left);
    REQUIRE((founded && lit && out && left));
    CHECK(founded->subject);
    for (const auto *story : {founded, lit, out, left}) {
        CHECK(story->place == founded->place);
        CHECK(story->first);
        CHECK(story->score == doctest::Approx(2 * evo::drama_of(story->kind)));
    }
    CHECK(told.count(StoryKind::starved) == 3);
}

TEST_CASE("a catch shows its hunter beside its prey, a line the night took outdoes it, and hunters that "
          "leave at dawn are no story (#647)") {
    auto world = line(nights_with_a_pack(), 4);
    const auto told =
        watch(world, 30, [](const Told &so_far) { return so_far.count(StoryKind::died_in_night) > 0; });
    CHECK(told.count(StoryKind::caught) > 0);
    CHECK(told.count(StoryKind::night_lit) + told.count(StoryKind::night_dark) == 1);
    const auto *last = told.first(StoryKind::died_in_night);
    REQUIRE(last);
    const auto prey = std::ranges::find_if(told.stories, [&](const evo::Story &story) {
        return story.kind == StoryKind::caught && story.other == last->other;
    });
    REQUIRE(prey != told.stories.end());
    CHECK(prey->subject == last->subject);
    CHECK(prey->place == last->place);
    CHECK(last->score > prey->score);
    REQUIRE(std::ranges::any_of(
        world.creatures(), [](const evo::Creature &creature) { return creature.role == evo::Role::hunter; }));
    const auto dawn = watch(world, 10);
    CHECK(std::ranges::none_of(
        world.creatures(), [](const evo::Creature &creature) { return creature.role == evo::Role::hunter; }));
    CHECK(std::ranges::none_of(dawn.stories, [](const evo::Story &story) {
        return story.role == evo::Role::hunter && !of_chronicle(story);
    }));
}

TEST_CASE(
    "in a crowd where several hunters eat in one tick each catch shows a hunter that ate there (#647)") {
    auto settings = bare(60, 20);
    settings.population_limit = 200;
    evo::World world(settings, 2, std::vector<evo::Founder>{{chaser(), 0}, {chaser(), 1, evo::Role::hunter}});
    const auto told = watch(world, 5);
    std::set<std::pair<std::uint64_t, std::uint32_t>> eaters;
    std::set<std::uint64_t> ticks;
    for (const auto &story : told.stories)
        if (story.kind == StoryKind::caught) {
            eaters.emplace(story.tick, *story.subject);
            ticks.insert(story.tick);
        }
    CHECK(eaters.size() > ticks.size());
}

TEST_CASE("a catch tells that its hunter is a guess when several hunters ate in its tick, and only then "
          "(#647)") {
    auto world = hunt(hunting_ground(), 2);
    evo::Stories stories;
    stories.observe(world);
    Told told;
    std::size_t sure = 0, guessed = 0;
    while (world.seconds() < 5) {
        const Before before(world);
        const auto earlier = told.stories.size();
        watch_tick(world, stories, told);
        const bool several = eaters(world, before).size() > 1;
        for (const auto &story : std::span(told.stories).subspan(earlier)) {
            CHECK(story.guessed == (several && story.kind == StoryKind::caught));
            sure += story.kind == StoryKind::caught && !several ? 1u : 0u;
            guessed += story.guessed ? 1u : 0u;
        }
    }
    CHECK(sure > 0);
    CHECK(guessed > 0);
}

TEST_CASE("a hunter is named for no more catches than it ate in a tick (#647)") {
    auto world = hunt(hunting_ground(), 12);
    evo::Stories stories;
    stories.observe(world);
    Told told;
    std::size_t crowded = 0;
    while (world.seconds() < 5) {
        const Before before(world);
        watch_tick(world, stories, told);
        crowded += nearest_ate_too_little(world, before) ? 1u : 0u;
    }
    CHECK(told.count(StoryKind::caught) > 0);
    CHECK_MESSAGE(crowded > 0, "in some tick the nearest hunter alone would be named too often");
}

TEST_CASE(
    "with carcasses and growth on, each birth, catch and death is told where it was, also of the young, "
    "and a meal from a carcass is no catch (#647)") {
    auto settings = with_layers(bare(24, 6));
    settings.population_limit = 60;
    settings.breed_energy = 2.5f;
    settings.birth_energy = 1;
    settings.rest_cost = 0.4f;
    settings.food_per_second = 20;
    settings.food_at_start = 60;
    settings.lifespan = 5;
    auto world = hunt(settings, 1);
    const auto [told, laid, young, catches] = watch_with_layers(world, 6);
    CHECK(told.count(StoryKind::birth) > 0);
    CHECK(told.count(StoryKind::old_age) > 0);
    CHECK(told.count(StoryKind::starved) > 0);
    CHECK(told.count(StoryKind::caught) == static_cast<std::size_t>(world.tally().caught));
    CHECK(catches == world.tally().caught);
    CHECK(laid == world.tally().caught + world.tally().starved + world.tally().aged);
    CHECK(young > 0);
    CHECK(world.carcasses()->account().eaten_by_hunters > 0);
    CHECK(world.carcasses()->account().eaten_by_grazers > 0);
}

TEST_CASE(
    "with carcasses and growth on, a settling world tells every event at the camp it happened to (#647)") {
    auto world = line(with_layers(settling_settings()), 394);
    const auto told = watch_with_layers(world, 45).told;
    CHECK(told.most_camps > 1);
    CHECK(told.count(StoryKind::camp_founded) > 1);
    CHECK(told.count(StoryKind::craft_found) > 0);
    CHECK(told.count(StoryKind::fire_lit) > 1);
    CHECK(told.count(StoryKind::built) > 0);
    CHECK(told.count(StoryKind::night_lit) > 0);
    CHECK(told.count(StoryKind::birth) > 0);
}

TEST_CASE(
    "with carcasses and growth on, a line the night takes is told at its last catch, also when a young one "
    "was caught (#647)") {
    auto world = line(with_layers(nights_with_a_pack()), 19);
    const auto [told, laid, young, catches] = watch_with_layers(world, 30);
    CHECK(laid == told.count(StoryKind::caught));
    CHECK(catches == laid);
    CHECK(young > 0);
    const auto *last = told.first(StoryKind::died_in_night);
    REQUIRE(last);
    CHECK(std::ranges::any_of(told.stories, [&](const evo::Story &story) {
        return story.kind == StoryKind::caught && story.other == last->other &&
               story.subject == last->subject && story.place == last->place;
    }));
}

TEST_CASE("a night without a fire is told at the tribe's cold camp, or at its oldest grazer without one "
          "(#647)") {
    for (const bool camps : {true, false}) {
        CAPTURE(camps);
        auto settings = evo::one_line_settings();
        settings.night.day_seconds = 60;
        settings.night.night_seconds = 2;
        settings.settling = camps;
        settings.fire_wood = 1000;
        auto world = line(settings, 5);
        const auto told = watch(world, 61);
        REQUIRE(world.camps().empty() != camps);
        const auto *dark = told.first(StoryKind::night_dark);
        REQUIRE(dark);
        CHECK(told.count(StoryKind::night_dark) == 1);
        CHECK(dark->subject.has_value() != camps);
        if (camps)
            CHECK(dark->place == world.camps()[0].center);
    }
}

TEST_CASE("the first way across the river and a place that comes in sight are told with who did it (#647)") {
    auto world = line(evo::regions_settings(evo::Region::river), 3);
    const auto told = watch(world, 400, [](const Told &so_far) {
        return so_far.count(StoryKind::crossed) > 0 && so_far.count(StoryKind::reached) > 0;
    });
    CHECK(told.count(StoryKind::crossed) > 0);
    CHECK(told.count(StoryKind::reached) > 0);
}

TEST_CASE("the first way across is told of the grazer that brought the stone, not of one of another tribe "
          "still under way (#647)") {
    check_crossing_beside_a_carrier(9, 7362, false);
}

TEST_CASE("the first way across is told of the grazer that brought the stone, not of one of its own tribe "
          "still under way (#647)") {
    check_crossing_beside_a_carrier(123, 14316, true);
}

TEST_CASE("a story scores its drama, shared with its kind in the last five minutes and doubled for a first "
          "time, a name and many children (#647)") {
    auto world = evo::stored_open_world();
    std::vector<std::uint32_t> names;
    for (const auto &creature : world.creatures())
        if (creature.id % 3 == 0)
            names.push_back(creature.id);
    std::vector<evo::Story> earlier;
    for (const auto &event : world.chronicle()) {
        evo::Story story;
        story.tick = event.tick;
        story.kind = evo::story_of(event.kind);
        earlier.push_back(story);
    }
    const auto memory = static_cast<std::uint64_t>(evo::story_memory_seconds) *
                        static_cast<std::uint64_t>(evo::ticks_per_second(world.settings()));
    const auto told = watch_twice(world, 17, names);
    std::size_t doubled = 0;
    for (std::size_t index = 0; index < told.plain.size(); ++index) {
        const auto &story = told.plain[index], &other = told.named[index];
        CHECK_FALSE(story.named);
        CHECK(story.score == doctest::Approx(expected_score(earlier, story, memory)));
        CHECK(other.score == doctest::Approx(other.named ? 2 * story.score : story.score));
        doubled += other.named ? 1u : 0u;
        earlier.push_back(story);
    }
    CHECK(doubled > 0);
    CHECK(doubled < told.plain.size());
}

TEST_CASE("the best story is the highest that is still fresh: a story fades to nothing in ten seconds "
          "(#647)") {
    auto world = evo::stored_open_world();
    evo::Stories stories;
    stories.observe(world);
    CHECK_FALSE(stories.best(world.ticks()));
    Told told;
    const auto ten = static_cast<std::uint64_t>(evo::story_fade_seconds) *
                     static_cast<std::uint64_t>(evo::ticks_per_second(world.settings()));
    for (int tick = 0; tick < 60 * 15; ++tick) {
        watch_tick(world, stories, told);
        const auto *best = stories.best(world.ticks());
        CHECK((best != nullptr) == !stories.recent().empty());
        for (const auto &story : stories.recent()) {
            CHECK(story.tick + ten > world.ticks());
            CHECK(stories.score(story, world.ticks()) <= stories.score(*best, world.ticks()));
        }
    }
    REQUIRE_FALSE(stories.recent().empty());
    const auto story = stories.recent().back();
    CHECK(stories.score(story, story.tick) == doctest::Approx(story.score));
    CHECK(stories.score(story, story.tick + ten / 2) == doctest::Approx(story.score / 2));
    CHECK(stories.score(story, story.tick + ten) == 0);
    CHECK_FALSE(stories.best(world.ticks() + ten));
}

TEST_CASE("a named line that walks in is one story, and founders that come to the rescue are none (#647)") {
    auto world = evo::stored_open_world();
    evo::Stories stories;
    stories.observe(world);
    auto founder = evo::graduate_founders(evo::stored_schools()).front();
    founder.role = evo::Role::grazer;
    const auto tribe = world.admit_line(founder, "Ada");
    const auto arrival = world.arrivals()[tribe - evo::first_newcomer_tribe];
    REQUIRE(arrival);
    world.tick();
    stories.observe(world);
    const auto *walker = Before::find(world.creatures(), arrival->first);
    REQUIRE(walker);
    const auto entrance = walker->position;
    Told told;
    for (int tick = 1; tick < 60; ++tick) {
        world.tick();
        stories.observe(world);
    }
    told.stories.assign(stories.recent().begin(), stories.recent().end());
    CHECK(told.count(StoryKind::newcomer) == 1);
    const auto *walked_in = told.first(StoryKind::newcomer);
    REQUIRE(walked_in);
    CHECK(walked_in->tick == arrival->tick);
    CHECK(walked_in->subject == arrival->first);
    CHECK(walked_in->place == entrance);
    CHECK(walked_in->tribe == tribe);
    CHECK(walked_in->first);
    CHECK(walked_in->named);

    auto settings = bare(2, 0);
    settings.rescue_below = 3;
    settings.rescue_seconds = 0.5f;
    evo::World rescued(settings, 3, std::vector<evo::Founder>{{chaser(), 0}});
    const auto none = watch(rescued, 2);
    CHECK(rescued.tally().rescued > 0);
    CHECK(none.stories.empty());
}

TEST_CASE("after a gap, a restart or a clear the stories start anew, and a second look in one tick tells "
          "nothing (#647)") {
    auto world = evo::stored_open_world();
    evo::Stories stories;
    stories.observe(world);
    Told told;
    while (stories.recent().empty())
        watch_tick(world, stories, told);
    const auto count = stories.recent().size();
    stories.observe(world);
    CHECK(stories.recent().size() == count);
    evo::testing::run(world, 600);
    stories.observe(world);
    CHECK(stories.recent().empty());
    while (stories.recent().empty())
        watch_tick(world, stories, told);
    auto again = evo::stored_open_world();
    stories.observe(again);
    CHECK(stories.recent().empty());
    while (stories.recent().empty())
        watch_tick(again, stories, told);
    stories.clear();
    CHECK(stories.recent().empty());
    CHECK_FALSE(stories.best(again.ticks()));
}

TEST_CASE("a fire the hand lights is told at its camp, though it burns before the tick (#647)") {
    auto settings = settlers(3);
    settings.fire_wood = 1000;
    evo::World world(settings, 1,
                     std::vector<evo::Founder>{{chaser(), 2, evo::Role::grazer, evo::Handicap::none, fire}});
    evo::Stories stories;
    stories.observe(world);
    Told told;
    const auto cold = [&] { return !world.camps().empty() && world.camps()[0].hearth; };
    while (!cold() && world.seconds() < 60)
        watch_tick(world, stories, told);
    REQUIRE(cold());
    const auto center = world.camps()[0].center;
    REQUIRE(world.light_camp_fire(center));
    world.tick();
    stories.observe(world);
    REQUIRE_FALSE(stories.recent().empty());
    const auto &story = stories.recent().back();
    CHECK(story.kind == StoryKind::fire_lit);
    CHECK(story.place == center);
    CHECK(story.first);
}

TEST_CASE("a story knows the tick it is told at: an event the tick after its own, a birth and a death in "
          "their own (#647)") {
    std::set<StoryKind> told;
    for (const bool settling : {true, false}) {
        CAPTURE(settling);
        auto world = settling ? settling_line() : hunt(hunting_ground(), 0);
        evo::Stories stories;
        stories.observe(world);
        for (int tick = 0; tick < 60 * (settling ? 20 : 2); ++tick) {
            world.tick();
            stories.observe(world);
            for (const auto &story : stories.fresh()) {
                told.insert(story.kind);
                CHECK(story.told_at == world.ticks());
                CHECK(story.told_at - story.tick == (of_chronicle(story) ? 1 : 0));
            }
        }
    }
    for (const auto kind : {StoryKind::camp_founded, StoryKind::birth, StoryKind::caught}) {
        CAPTURE(evo::story_name(kind));
        CHECK(told.contains(kind));
    }
}

TEST_CASE("telling stories leaves the world as it is without them (#647)") {
    for (const bool open : {true, false}) {
        CAPTURE(open);
        auto told = open ? evo::stored_open_world() : settling_line();
        auto alone = open ? evo::stored_open_world() : settling_line();
        evo::Stories stories;
        stories.observe(told);
        for (int tick = 0; tick < 60 * (open ? 6 : 35); ++tick) {
            told.tick();
            stories.observe(told);
            alone.tick();
        }
        CHECK(stored(told) == stored(alone));
    }
}

TEST_CASE("the same kind of event shares its drama for 300 simulated seconds and then counts in full again, "
          "at any length of a tick (#647)") {
    struct Case {
        double day_seconds;
        std::vector<double> scores;
    };
    for (const float tick_seconds : {1.f / 30, 1.f / 15}) {
        for (const auto &[day_seconds, scores] :
             {Case{110, {6, 1.5, 1, 1}}, Case{200, {6, 1.5, 1.5}}, Case{310, {6, 3}}}) {
            CAPTURE(tick_seconds);
            CAPTURE(day_seconds);
            auto world = without_hunters(quiet_nights(day_seconds, tick_seconds));
            const auto told = watch(world, day_seconds * static_cast<double>(scores.size()));
            REQUIRE(told.stories.size() == scores.size());
            for (std::size_t night = 0; night < scores.size(); ++night) {
                CAPTURE(night);
                CHECK(told.stories[night].kind == StoryKind::night_dark);
                CHECK(told.stories[night].first == (night == 0));
                CHECK(told.stories[night].score == doctest::Approx(scores[night]));
            }
        }
    }
}

TEST_CASE("a story lasts ten simulated seconds, also in a world of longer ticks (#647)") {
    auto world = without_hunters(quiet_nights(20, 1.f / 30));
    evo::Stories stories;
    stories.observe(world);
    while (stories.recent().empty() && world.seconds() < 20) {
        world.tick();
        stories.observe(world);
    }
    REQUIRE(stories.recent().size() == 1);
    const auto told = stories.recent().front();
    CHECK(told.score == doctest::Approx(6));
    CHECK(stories.score(told, told.tick + 75) == doctest::Approx(4.5));
    CHECK(stories.score(told, told.tick + 150) == doctest::Approx(3));
    CHECK(stories.score(told, told.tick + 299) > 0);
    CHECK(stories.score(told, told.tick + 300) == 0);
    for (int tick = 0; tick < 299; ++tick) {
        world.tick();
        stories.observe(world);
    }
    REQUIRE(stories.best(world.ticks()));
    CHECK(stories.best(world.ticks())->tick == told.tick);
    world.tick();
    stories.observe(world);
    CHECK_FALSE(stories.best(world.ticks()));
}

TEST_CASE("a watcher that begins in the middle of a run scores each event of the chronicle as one that saw "
          "the whole run (#647)") {
    auto world = settling_line();
    evo::Stories whole;
    whole.observe(world);
    std::vector<evo::Stories> late;
    std::size_t compared = 0, repeated = 0;
    while (world.seconds() < 45) {
        world.tick();
        whole.observe(world);
        const auto fresh = [&](const evo::Stories &stories) {
            std::vector<evo::Story> told;
            std::ranges::copy_if(stories.recent(), std::back_inserter(told), [&](const evo::Story &story) {
                return of_chronicle(story) && story.tick + 1 >= world.ticks();
            });
            return told;
        };
        const auto expected = fresh(whole);
        for (auto &stories : late) {
            stories.observe(world);
            const auto told = fresh(stories);
            REQUIRE(told.size() == expected.size());
            for (std::size_t index = 0; index < told.size(); ++index) {
                CHECK(told[index].kind == expected[index].kind);
                CHECK(told[index].first == expected[index].first);
                CHECK(told[index].score == doctest::Approx(expected[index].score));
                ++compared;
                repeated += told[index].first ? 0u : 1u;
            }
        }
        if (world.ticks() % 840 == 0)
            late.emplace_back().observe(world);
    }
    CHECK(late.size() == 3);
    CHECK(compared > repeated);
    CHECK(repeated > 0);
}

TEST_CASE("a death after five children counts double, after four it does not (#647)") {
    auto settings = bare(12, 0);
    settings.food_at_start = 100;
    settings.food_per_second = 40;
    settings.birth_energy = 0.5f;
    settings.breed_energy = 1.5f;
    settings.lifespan = 6;
    settings.population_limit = 60;
    evo::World world(settings, 4, std::vector<evo::Founder>{{chaser(), 0}});
    const auto told = watch(world, 12);
    std::size_t deaths = 0, four = 0, five = 0, more = 0;
    for (const auto &story : told.stories) {
        if (story.kind != StoryKind::old_age)
            continue;
        const double alone = 2.0 / static_cast<double>(1 + deaths) * (deaths == 0 ? 2 : 1);
        CAPTURE(story.children);
        CHECK(story.score == doctest::Approx(story.children >= 5 ? 2 * alone : alone));
        ++deaths;
        four += story.children == 4 ? 1u : 0u;
        five += story.children == 5 ? 1u : 0u;
        more += story.children > 5 ? 1u : 0u;
    }
    CHECK(four > 0);
    CHECK(five > 0);
    CHECK(more > 0);
}

TEST_CASE("a catch between two named creatures counts double once, and a birth counts for a named parent "
          "(#647)") {
    auto settings = hunting_ground();
    settings.food_at_start = 200;
    settings.food_per_second = 40;
    settings.breed_energy = 2.5f;
    auto world = hunt(settings, 2);
    std::vector<std::uint32_t> founders;
    for (const auto &creature : world.creatures())
        founders.push_back(creature.id);
    const auto told = watch_twice(world, 8, founders);
    const auto founder = [&](std::optional<std::uint32_t> id) {
        return id && std::ranges::find(founders, *id) != founders.end();
    };
    std::size_t catches = 0, births = 0, grandchildren = 0;
    for (std::size_t index = 0; index < told.plain.size(); ++index) {
        const auto &story = told.named[index];
        const bool known = founder(story.subject) || founder(story.other);
        CHECK(story.named == known);
        CHECK(story.score == doctest::Approx((known ? 2 : 1) * told.plain[index].score));
        catches +=
            story.kind == StoryKind::caught && founder(story.subject) && founder(story.other) ? 1u : 0u;
        births += story.kind == StoryKind::birth && known ? 1u : 0u;
        grandchildren += story.kind == StoryKind::birth && !known ? 1u : 0u;
    }
    CHECK(catches > 0);
    CHECK(births > 0);
    CHECK(grandchildren > 0);
}

TEST_CASE("hunters the hand releases are no births, and their catch in the first tick names one of them "
          "(#647)") {
    const auto settings = bare(200, 0);
    evo::World world(settings, 1, std::vector<evo::Founder>{{chaser(), 0}});
    evo::Stories stories;
    stories.observe(world);
    const Before before(world);
    REQUIRE(world.release_hunters({}, {chaser(), 1, evo::Role::hunter}) > 0);
    std::set<std::uint32_t> released;
    for (const auto &creature : world.creatures())
        if (creature.role == evo::Role::hunter)
            released.insert(creature.id);
    world.tick();
    stories.observe(world);
    const auto caught = world.tally().caught;
    REQUIRE(caught > 0);
    CHECK(stories.recent().size() == caught);
    for (const auto &story : stories.recent()) {
        CHECK(story.kind == StoryKind::caught);
        REQUIRE((story.subject && story.other));
        CHECK(released.contains(*story.subject));
        const auto *prey = before.creature(*story.other);
        REQUIRE(prey);
        CHECK(story.place == prey->position);
    }
}

TEST_CASE("a hunter that dies in the tick of its catch is still the subject of the catch (#647)") {
    auto settings = hunting_ground();
    settings.lifespan = 1000;
    auto scout = hunt(settings, 2);
    while (scout.tally().caught == 0 && scout.seconds() < 10)
        scout.tick();
    REQUIRE(scout.tally().caught > 0);
    settings.lifespan = (static_cast<float>(scout.ticks()) - 0.5f) * settings.tick_seconds;
    auto world = hunt(settings, 2);
    std::set<std::uint32_t> hunters;
    for (const auto &creature : world.creatures())
        if (creature.role == evo::Role::hunter)
            hunters.insert(creature.id);
    const auto lives = world.creatures().size();
    const auto told = watch(world, 10, [&](const Told &) { return world.creatures().empty(); });
    REQUIRE(world.creatures().empty());
    CHECK(world.ticks() == scout.ticks());
    CHECK(told.count(StoryKind::caught) == scout.tally().caught);
    CHECK(told.count(StoryKind::caught) + told.count(StoryKind::old_age) == lives);
    for (const auto &story : told.stories) {
        REQUIRE(story.subject);
        if (story.kind == StoryKind::caught)
            CHECK(hunters.contains(*story.subject));
        else
            CHECK((story.role == evo::Role::hunter) == hunters.contains(*story.subject));
    }
}

TEST_CASE("each named line that walks in has its own story, also two in one tick, and only the first ever is "
          "a first time (#647)") {
    auto world = evo::stored_open_world();
    auto founder = evo::graduate_founders(evo::stored_schools()).front();
    founder.role = evo::Role::grazer;
    const auto newcomers = [&](const evo::Stories &stories) {
        std::vector<evo::Story> told;
        std::ranges::copy_if(stories.recent(), std::back_inserter(told),
                             [](const evo::Story &story) { return story.kind == StoryKind::newcomer; });
        return told;
    };
    evo::Stories stories;
    stories.observe(world);
    const auto ada = world.admit_line(founder, "Ada");
    stories.observe(world);
    const auto bo = world.admit_line(founder, "Bo");
    CHECK(newcomers(stories).empty());
    world.tick();
    stories.observe(world);
    const auto both = newcomers(stories);
    REQUIRE(both.size() == 2);
    CHECK(both[0].tribe == ada);
    CHECK(both[1].tribe == bo);
    CHECK(both[0].subject != both[1].subject);
    CHECK(both[0].first);
    CHECK_FALSE(both[1].first);
    CHECK(both[0].score == doctest::Approx(16));
    CHECK(both[1].score == doctest::Approx(4));

    evo::Stories late;
    late.observe(world);
    CHECK(newcomers(late).empty());
    const auto cy = world.admit_line(founder, "Cy");
    world.tick();
    stories.observe(world);
    late.observe(world);
    REQUIRE(newcomers(late).size() == 1);
    CHECK(newcomers(late)[0].tribe == cy);
    CHECK_FALSE(newcomers(late)[0].first);
    CHECK(newcomers(late)[0].score == doctest::Approx(8));
    REQUIRE(newcomers(stories).size() == 3);
    CHECK(newcomers(stories)[2].score == doctest::Approx(8.0 / 3));
}

TEST_CASE("another world starts the stories anew, also when its clock reads the same or one tick later "
          "(#647)") {
    int later = 0;
    SUBCASE("the same tick") {
    }
    SUBCASE("one tick later") {
        later = 1;
    }
    auto one = hunt(hunting_ground(), 2), other = hunt(hunting_ground(), 9);
    evo::Stories stories;
    stories.observe(one);
    while (one.tally().caught < 5) {
        one.tick();
        stories.observe(one);
    }
    REQUIRE_FALSE(stories.recent().empty());
    evo::testing::run(other, static_cast<int>(one.ticks()) + later);
    stories.observe(other);
    CHECK(stories.recent().empty());
    evo::Stories fresh;
    fresh.observe(other);
    for (int tick = 0; tick < 30; ++tick) {
        other.tick();
        stories.observe(other);
        fresh.observe(other);
    }
    REQUIRE_FALSE(fresh.recent().empty());
    REQUIRE(stories.recent().size() == fresh.recent().size());
    for (std::size_t index = 0; index < fresh.recent().size(); ++index) {
        const auto &story = stories.recent()[index], &expected = fresh.recent()[index];
        CHECK(story.kind == expected.kind);
        CHECK(story.subject == expected.subject);
        CHECK(story.place == expected.place);
        CHECK(story.score == doctest::Approx(expected.score));
    }
}

TEST_CASE("a craft is told of its finder, not of a grazer that a fire the hand lit taught in the same tick "
          "(#647)") {
    auto settings = settlers(8);
    settings.sense.radii = evo::WorldSettings{}.sense.radii;
    settings.half_extents = {24, 16};
    settings.fire_wood_seconds = 0.5f;
    settings.discovery_chance = 0.1f;
    const auto make = [&] { return evo::World(settings, 106, std::vector<evo::Founder>{{chaser(), 0}}); };
    const auto cold_hearths = [](const evo::World &world) {
        std::vector<kinetra::Vec2> centers;
        for (const auto &camp : world.camps())
            if (camp.hearth && !camp.fire)
                centers.push_back(camp.center);
        return centers;
    };
    std::optional<std::uint64_t> found;
    for (auto scout = make(); !found && scout.seconds() < 60;) {
        const auto cold = cold_hearths(scout).size();
        const auto events = scout.chronicle().size();
        scout.tick();
        if (cold > 0 && std::ranges::any_of(scout.chronicle().subspan(events), [](const evo::Event &event) {
                return event.kind == EventKind::craft_found;
            }))
            found = scout.ticks();
    }
    REQUIRE(found);

    auto world = make();
    evo::testing::run(world, static_cast<int>(*found) - 1);
    evo::Stories stories;
    stories.observe(world);
    const Before before(world);
    const auto lit = cold_hearths(world);
    for (const auto center : lit)
        REQUIRE(world.light_camp_fire(center));
    world.tick();
    stories.observe(world);
    std::vector<std::uint32_t> pupils, finders;
    for (const auto &creature : world.creatures()) {
        const auto *earlier = before.creature(creature.id);
        REQUIRE(earlier);
        if ((earlier->know_how & fire) != 0 || (creature.know_how & fire) == 0)
            continue;
        const bool taught = std::ranges::any_of(lit, [&](kinetra::Vec2 center) {
            return kinetra::distance(center, earlier->position) <= settings.fire_glow;
        });
        (taught ? pupils : finders).push_back(creature.id);
    }
    REQUIRE(pupils.size() > 0);
    REQUIRE(finders.size() == 1);
    const auto story = std::ranges::find(stories.recent(), StoryKind::craft_found, &evo::Story::kind);
    REQUIRE(story != stories.recent().end());
    CHECK(story->subject == finders[0]);
    CHECK(story->place == before.creature(finders[0])->position);
}

TEST_CASE("another world of the same seed starts the stories anew when the last event told is not its own "
          "(#647)") {
    int later = 0;
    SUBCASE("the same tick") {
    }
    SUBCASE("one tick later") {
        later = 1;
    }
    const auto of_tribe = [](std::uint8_t tribe) {
        return evo::World(
            settlers(3), 1,
            std::vector<evo::Founder>{{chaser(), tribe, evo::Role::grazer, evo::Handicap::none, fire}});
    };
    auto one = of_tribe(2), other = of_tribe(3);
    evo::Stories stories;
    stories.observe(one);
    while (stories.recent().empty() && one.seconds() < 60) {
        one.tick();
        stories.observe(one);
    }
    REQUIRE_FALSE(stories.recent().empty());
    evo::testing::run(other, static_cast<int>(one.ticks()) + later);
    REQUIRE(other.seed() == one.seed());
    REQUIRE(other.chronicle().size() >= one.chronicle().size());
    stories.observe(other);
    CHECK(stories.recent().empty());
}

TEST_CASE("a craft is told of its finder, not of a grazer that learned it where another raised a building in "
          "the same tick (#647)") {
    constexpr auto building = static_cast<std::uint8_t>(Craft::building);
    auto settings = settlers(12);
    settings.half_extents = {24, 16};
    settings.population_limit = 12;
    settings.crafts = 2;
    settings.craft_chance = 0.5f;
    const std::vector<evo::Founder> founders{
        {chaser(), 0, evo::Role::grazer, evo::Handicap::none, fire | building},
        {chaser(), 0, evo::Role::grazer, evo::Handicap::none, fire},
        {chaser(), 0, evo::Role::grazer, evo::Handicap::none, fire}};
    evo::World world(settings, 76, founders);
    evo::testing::run(world, 1188);
    evo::Stories stories;
    stories.observe(world);
    const Before short_of_goods(world);
    for (const auto &camp : short_of_goods.camps)
        if (camp.fire && (camp.shows & building) == 0) {
            REQUIRE(world.give_wood(camp.center));
            REQUIRE(world.give_stone(camp.center));
        }
    const Before before(world);
    world.tick();
    stories.observe(world);

    REQUIRE(std::ranges::count(world.chronicle().subspan(before.events), EventKind::craft_found,
                               &evo::Event::kind) == 1);
    std::vector<std::uint32_t> pupils, finders;
    for (const auto &camp : world.camps()) {
        const auto *earlier = before.camp(camp.center);
        if ((camp.shows & building) == 0 || (earlier && (earlier->shows & building) != 0))
            continue;
        const auto near = [&](const evo::Creature &creature, float reach) {
            return kinetra::distance(creature.position, camp.center) < reach;
        };
        bool raised = false;
        for (const auto &creature : before.creatures) {
            raised = raised || ((creature.know_how & building) != 0 && near(creature, settings.camp_radius));
            const auto *living = Before::find(world.creatures(), creature.id);
            REQUIRE(living);
            if ((creature.know_how & building) == 0 && (living->know_how & building) != 0 &&
                near(creature, settings.fire_glow))
                (raised ? pupils : finders).push_back(creature.id);
        }
    }
    REQUIRE_FALSE(pupils.empty());
    REQUIRE_FALSE(finders.empty());
    REQUIRE(pupils.front() < finders.front());
    const auto story = std::ranges::find(stories.recent(), StoryKind::craft_found, &evo::Story::kind);
    REQUIRE(story != stories.recent().end());
    CHECK(story->subject == finders.front());
    CHECK(story->place == before.creature(finders.front())->position);
}

TEST_CASE("a craft is told without a finder when the hand lit one of two cold hearths and a grazer the other "
          "(#647)") {
    auto settings = settlers(8);
    settings.sense.radii = evo::WorldSettings{}.sense.radii;
    settings.half_extents = {24, 16};
    settings.fire_wood_seconds = 0.5f;
    settings.discovery_chance = 0.1f;
    evo::World world(settings, 353, std::vector<evo::Founder>{{chaser(), 0}});
    evo::testing::run(world, 3138);
    evo::Stories stories;
    stories.observe(world);
    const Before before(world);
    const auto cold = [](const evo::Camp &camp) { return camp.hearth && !camp.fire; };
    REQUIRE(std::ranges::count_if(before.camps, cold) == 2);
    const auto hearth = std::find_if(before.camps.rbegin(), before.camps.rend(), cold);
    REQUIRE(world.light_camp_fire(hearth->center));
    world.tick();
    stories.observe(world);

    std::size_t learned_at = 0;
    for (const auto &camp : world.camps()) {
        const auto *earlier = before.camp(camp.center);
        REQUIRE(earlier);
        if (!camp.fire || !cold(*earlier))
            continue;
        learned_at += std::ranges::any_of(before.creatures, [&](const evo::Creature &creature) {
            const auto *living = Before::find(world.creatures(), creature.id);
            return (creature.know_how & fire) == 0 && living && (living->know_how & fire) != 0 &&
                   kinetra::distance(creature.position, camp.center) < settings.camp_radius;
        });
    }
    REQUIRE(learned_at == 2);
    const auto stories_of_craft =
        std::ranges::count(stories.recent(), StoryKind::craft_found, &evo::Story::kind);
    REQUIRE(stories_of_craft == 1);
    const auto story = std::ranges::find(stories.recent(), StoryKind::craft_found, &evo::Story::kind);
    CHECK_FALSE(story->subject);
    CHECK_FALSE(story->named);
}

TEST_CASE("a hut, a field, a kiln, an engine and a mine are each told where they stand (#647)") {
    auto world = evo::testing::craftsmen();
    const auto told = watch(world, 600, [&](const Told &) {
        return !world.camps().empty() && world.camps()[0].hut_count > 0 && world.camps()[0].field &&
               world.camps()[0].kiln && world.camps()[0].engine && world.camps()[0].mine;
    });
    REQUIRE(world.camps().size() == 1);
    const auto &camp = world.camps()[0];
    REQUIRE((camp.hut_count > 0 && camp.field && camp.kiln && camp.engine && camp.mine));
    const auto place = [&](Craft craft) {
        const auto story = std::ranges::find(told.stories, std::optional(craft), &evo::Story::craft);
        REQUIRE(story != told.stories.end());
        REQUIRE(story->kind == StoryKind::built);
        return story->place;
    };
    CHECK(place(Craft::building) == camp.huts[0]);
    CHECK(place(Craft::farming) == camp.field->center);
    CHECK(place(Craft::smelting) == camp.kiln->center);
    CHECK(place(Craft::engine) == camp.center);
    CHECK(place(Craft::mining) == camp.mine->center);
    for (const auto site : {camp.huts[0], camp.field->center, camp.kiln->center, camp.mine->center})
        CHECK_FALSE(site == camp.center);
}

TEST_CASE("a store is told once, where it stands, as the first here only once (#580)") {
    auto world = evo::testing::craftsmen(true);
    const auto told = watch(world, 600, [&](const Told &) {
        return !world.camps().empty() && world.camps()[0].store && world.camps()[0].kiln;
    });
    REQUIRE(world.camps().size() == 1);
    REQUIRE(world.camps()[0].store);
    CHECK(told.count(StoryKind::store_built) == 1);
    const auto story = std::ranges::find(told.stories, StoryKind::store_built, &evo::Story::kind);
    REQUIRE(story != told.stories.end());
    CHECK(story->place == *world.camps()[0].store);
    CHECK(story->first);
    CHECK_FALSE(story->craft);
    CHECK_FALSE(story->subject);
}

TEST_CASE("two huts raised at one camp in one tick are each told at their own place (#647)") {
    constexpr auto building = static_cast<std::uint8_t>(Craft::building);
    auto settings = settlers(8);
    settings.crafts = 2;
    settings.fire_wood_seconds = 1e6f;
    evo::World world(
        settings, 1,
        std::vector<evo::Founder>{{chaser(), 0, evo::Role::grazer, evo::Handicap::none, fire | building}});
    evo::testing::run(world, 624);
    REQUIRE(world.camps().size() == 1);
    REQUIRE(world.camps()[0].fire);
    const auto standing = world.camps()[0].hut_count;
    for (int gift = 0; gift < 4; ++gift) {
        REQUIRE(world.give_wood(world.camps()[0].center));
        REQUIRE(world.give_stone(world.camps()[0].center));
    }
    evo::Stories stories;
    stories.observe(world);
    Told told;
    watch_tick(world, stories, told);
    const auto &camp = world.camps()[0];
    REQUIRE(camp.hut_count == standing + 2);
    REQUIRE(told.count(StoryKind::built) == 2);
    std::vector<kinetra::Vec2> places;
    for (const auto &story : told.stories)
        if (story.kind == StoryKind::built)
            places.push_back(story.place);
    CHECK(places[0] == camp.huts[standing]);
    CHECK(places[1] == camp.huts[standing + 1]);
}

namespace {

struct LastTick {
    std::vector<evo::Creature> creatures, lived;
    std::vector<evo::Camp> camps;
    std::vector<evo::Event> events;
    std::vector<evo::Story> stories, lived_on;

    const evo::Story *told(StoryKind kind) const { return find(stories, kind); }
    const evo::Story *true_story(StoryKind kind) const { return find(lived_on, kind); }

    static const evo::Story *find(const std::vector<evo::Story> &stories, StoryKind kind) {
        const auto found = std::ranges::find(stories, kind, &evo::Story::kind);
        return found == stories.end() ? nullptr : &*found;
    }
};

std::vector<evo::Story> events_of_tick(const evo::World &world, const evo::Stories &stories) {
    std::vector<evo::Story> told;
    std::ranges::copy_if(stories.recent(), std::back_inserter(told), [&](const evo::Story &story) {
        return of_chronicle(story) && story.tick + 1 == world.ticks();
    });
    return told;
}

LastTick all_die_at(evo::WorldSettings settings, std::uint32_t seed,
                    const std::vector<evo::Founder> &founders, int ticks) {
    settings.lifespan = 1000;
    evo::World survivors(settings, seed, founders);
    settings.lifespan = (static_cast<float>(ticks) + 0.5f) * settings.tick_seconds;
    evo::World world(settings, seed, founders);
    evo::Stories whole, late, lived_on;
    whole.observe(world);
    for (int tick = 0; tick < ticks; ++tick) {
        world.tick();
        whole.observe(world);
    }
    evo::testing::run(survivors, ticks);
    lived_on.observe(survivors);
    late.observe(world);
    const Before before(world);
    REQUIRE(survivors.chronicle().size() == before.events);
    world.tick();
    survivors.tick();
    whole.observe(world);
    late.observe(world);
    lived_on.observe(survivors);
    REQUIRE(world.creatures().empty());
    REQUIRE(world.camps().empty());

    LastTick last{.creatures = before.creatures,
                  .lived = {survivors.creatures().begin(), survivors.creatures().end()},
                  .camps = before.camps,
                  .events = {},
                  .stories = events_of_tick(world, whole),
                  .lived_on = events_of_tick(survivors, lived_on)};
    const auto events = world.chronicle().subspan(before.events);
    last.events.assign(events.begin(), events.end());
    REQUIRE(last.stories.size() == events.size());
    const auto begun_late = events_of_tick(world, late);
    REQUIRE(begun_late.size() == events.size());
    for (std::size_t index = 0; index < events.size(); ++index) {
        const auto &story = last.stories[index], &other = begun_late[index];
        CHECK(same(story, events[index]));
        CHECK(other.kind == story.kind);
        CHECK(other.place == story.place);
        CHECK(other.subject == story.subject);
        CHECK(other.first == story.first);
        CHECK(other.score == doctest::Approx(story.score));
    }
    std::vector<kinetra::Vec2> left, standing;
    for (const auto &story : last.stories)
        if (story.kind == StoryKind::camp_left)
            left.push_back(story.place);
    for (const auto &camp : survivors.camps())
        standing.push_back(camp.center);
    CHECK(left == standing);
    CHECK(std::ranges::equal(world.camps_left(), survivors.camps(), {}, &evo::Camp::center,
                             &evo::Camp::center));
    CHECK(
        std::ranges::equal(world.camps_left(), survivors.camps(), {}, &evo::Camp::tribe, &evo::Camp::tribe));
    REQUIRE(last.lived_on.size() <= last.stories.size());
    for (std::size_t index = 0; index < last.stories.size(); ++index) {
        const auto &story = last.stories[index];
        if (index >= last.lived_on.size()) {
            CHECK(story.kind == StoryKind::camp_left);
            continue;
        }
        const auto &truth = last.lived_on[index];
        CHECK(story.kind == truth.kind);
        CHECK(story.place == truth.place);
        CHECK(story.subject == (story.kind == StoryKind::crossed ? std::nullopt : truth.subject));
    }
    return last;
}

std::vector<kinetra::Vec2> huts_told(const std::vector<evo::Story> &stories) {
    std::vector<kinetra::Vec2> places;
    for (const auto &story : stories)
        if (story.kind == StoryKind::built && story.craft == Craft::building)
            places.push_back(story.place);
    return places;
}

std::vector<evo::Founder> of_know_how(std::uint8_t know_how) {
    return {{chaser(), 2, evo::Role::grazer, evo::Handicap::none, know_how}};
}

}

TEST_CASE("a camp founded in the tick in which its tribe dies out is told at its place, with its founder "
          "(#647)") {
    struct Case {
        std::uint32_t seed;
        int ticks;
    };
    for (const auto &[seed, ticks] : {Case{10, 180}, Case{53, 120}}) {
        CAPTURE(seed);
        const auto last = all_die_at(settlers(3), seed, of_know_how(0), ticks);
        REQUIRE(last.events.size() == 2);
        const auto *founded = last.told(StoryKind::camp_founded), *left = last.told(StoryKind::camp_left);
        REQUIRE((founded && left));
        REQUIRE(founded->subject);
        CHECK(left->place == founded->place);
        const auto *founder = Before::find(last.creatures, *founded->subject);
        REQUIRE(founder);
        CHECK(founder->position == founded->place);
        CHECK(founder->carried[0] + founder->carried[1] > 0);
    }
}

TEST_CASE("a craft found, a fire lit and a building raised in the tick in which their tribe dies out are "
          "told where they were, the craft by its finder or by nobody (#647)") {
    struct Case {
        std::uint32_t seed;
        int ticks;
        std::uint8_t know_how;
        std::size_t events;
    };
    std::size_t crafts = 0, named = 0, fires = 0, buildings = 0;
    for (const auto &[seed, ticks, know_how, events] :
         {Case{4, 1320, 0, 3}, Case{56, 1260, 0, 3}, Case{10, 600, fire, 2}, Case{14, 1200, fire, 3},
          Case{5, 1860, fire, 3}, Case{5, 2760, fire, 2}, Case{1, 2220, fire, 3}, Case{2, 2160, fire, 3},
          Case{10, 2700, fire, 2}}) {
        CAPTURE(seed);
        CAPTURE(ticks);
        auto settings = settlers(3);
        if (know_how != 0) {
            settings.crafts = 7;
            settings.craft_chance = 0.5f;
            settings.fire_wood_seconds = 1e6f;
        }
        const auto last = all_die_at(settings, seed, of_know_how(know_how), ticks);
        REQUIRE(last.events.size() == events);
        REQUIRE(last.camps.size() == 1);
        const auto center = last.camps[0].center;
        for (const auto &story : last.stories) {
            if (story.kind == StoryKind::craft_found) {
                CHECK(kinetra::distance(story.place, center) < settings.camp_radius);
                ++crafts;
                named += story.subject ? 1u : 0u;
            } else {
                CHECK((story.kind == StoryKind::built || story.place == center));
                CHECK_FALSE(story.subject);
                fires += story.kind == StoryKind::fire_lit ? 1u : 0u;
                buildings += story.kind == StoryKind::built ? 1u : 0u;
            }
        }
    }
    CHECK(crafts > 1);
    CHECK(named == crafts);
    CHECK(fires > 1);
    CHECK(buildings > 1);
}

TEST_CASE("a camp founded, lit and left in one tick is told whole at its founder (#647)") {
    auto settings = settlers(3);
    settings.fire_wood = settings.hearth_stones = 1;
    settings.discovery_chance = 0.5f;
    const auto last = all_die_at(settings, 53, of_know_how(0), 120);
    REQUIRE(last.camps.empty());
    REQUIRE(last.events.size() == 4);
    const auto *truth = last.true_story(StoryKind::camp_founded);
    REQUIRE(truth);
    for (const auto kind :
         {StoryKind::camp_founded, StoryKind::craft_found, StoryKind::fire_lit, StoryKind::camp_left}) {
        const auto *story = last.told(kind);
        REQUIRE(story);
        CHECK(story->place == truth->place);
        const bool who = kind == StoryKind::camp_founded || kind == StoryKind::craft_found;
        CHECK(story->subject == (who ? truth->subject : std::nullopt));
    }
}

TEST_CASE("two tribes that leave their camps in one tick have each camp told once, at its own place, as "
          "their own (#647)") {
    auto settings = settlers(6);
    settings.half_extents = {24, 16};
    const auto last = all_die_at(settings, 4, {{chaser(), 2}, {chaser(), 3}}, 540);
    std::vector<std::pair<std::uint8_t, kinetra::Vec2>> left, standing;
    for (const auto &story : last.stories)
        if (story.kind == StoryKind::camp_left)
            left.emplace_back(story.tribe, story.place);
    for (const auto &camp : last.camps)
        standing.emplace_back(camp.tribe, camp.center);
    REQUIRE(standing.size() == 4);
    REQUIRE(std::ranges::count(last.camps, 2, &evo::Camp::tribe) == 2);
    REQUIRE(last.camps[0].tribe != last.camps[1].tribe);
    CHECK(left == standing);
}

TEST_CASE("the first way across in the tick in which its tribe dies out is told at the camp of the stone "
          "(#647)") {
    auto settings = evo::regions_settings(evo::Region::river);
    settings.founders = settings.population_limit = 6;
    settings.night.on = false;
    settings.rescue_below = settings.hunter_rescue_below = 0;
    settings.material_per_second = 4;
    settings.rest_cost = settings.speed_cost = 0;
    const auto last = all_die_at(settings, 126, evo::graduate_founders(evo::stored_schools()), 2100);
    REQUIRE(last.camps.size() == 3);
    const auto *story = last.told(StoryKind::crossed), *truth = last.true_story(StoryKind::crossed);
    REQUIRE((story && truth));
    CHECK(story->place == truth->place);
    CHECK_FALSE(story->subject);
}

TEST_CASE("a fire that burns out in the tick in which its tribe dies out is told there, not at a camp that "
          "still had wood (#647)") {
    auto settings = settlers(8);
    settings.half_extents = {24, 16};
    settings.fire_wood_seconds = 0.5f;
    settings.sense.radii = evo::WorldSettings{}.sense.radii;
    const auto last =
        all_die_at(settings, 26, {{chaser(), 0, evo::Role::grazer, evo::Handicap::none, fire}}, 2220);
    REQUIRE(std::ranges::count_if(last.camps, &evo::Camp::fire) > 1);
    const auto *story = last.told(StoryKind::fire_out), *truth = last.true_story(StoryKind::fire_out);
    REQUIRE((story && truth));
    CHECK_FALSE(truth->place == std::ranges::find_if(last.camps, &evo::Camp::fire)->center);
    CHECK(story->place == truth->place);
}

TEST_CASE("a fire lit in the tick in which its tribe dies out is told where a grazer stood, not at the first "
          "cold camp (#647)") {
    auto settings = settlers(8);
    settings.half_extents = {24, 16};
    settings.fire_wood_seconds = 0.5f;
    settings.sense.radii = evo::WorldSettings{}.sense.radii;
    const auto last =
        all_die_at(settings, 7, {{chaser(), 0, evo::Role::grazer, evo::Handicap::none, fire}}, 2940);
    const auto *story = last.told(StoryKind::fire_lit), *truth = last.true_story(StoryKind::fire_lit);
    REQUIRE((story && truth));
    const auto cold = std::ranges::find(last.camps, false, &evo::Camp::fire);
    REQUIRE(cold != last.camps.end());
    CHECK_FALSE(truth->place == cold->center);
    CHECK(story->place == truth->place);
}

TEST_CASE("a fire the hand lights in a tribe's last tick is told at its cold camp, not at a grazer that "
          "carries a piece elsewhere (#647)") {
    constexpr int ticks = 1200;
    auto settings = settlers(3);
    settings.half_extents = {24, 20};
    settings.fire_wood = 1000;
    settings.lifespan = (static_cast<float>(ticks) + 0.5f) * settings.tick_seconds;
    evo::World world(settings, 8, of_know_how(fire));
    evo::testing::run(world, ticks);
    REQUIRE(world.camps().size() == 1);
    const auto center = world.camps()[0].center;
    const auto carriers = [&](float nearest, float farthest) {
        return std::ranges::count_if(world.creatures(), [&](const evo::Creature &creature) {
            const float away = kinetra::distance(creature.position, center);
            return creature.carried[0] + creature.carried[1] > 0 && away >= nearest && away < farthest;
        });
    };
    REQUIRE(carriers(0, settings.camp_radius) == 0);
    REQUIRE(carriers(settings.camp_spacing, 1000) > 0);
    evo::Stories stories;
    stories.observe(world);
    REQUIRE(world.light_camp_fire(center));
    world.tick();
    stories.observe(world);
    REQUIRE(world.camps().empty());
    const auto told = events_of_tick(world, stories);
    REQUIRE(LastTick::find(told, StoryKind::camp_founded) == nullptr);
    const auto *lit = LastTick::find(told, StoryKind::fire_lit);
    REQUIRE(lit);
    CHECK(lit->place == center);
    CHECK_FALSE(lit->subject);
}

TEST_CASE("two huts raised at one camp in the tick in which its tribe dies out are each told at their own "
          "place (#647)") {
    constexpr auto building = static_cast<std::uint8_t>(Craft::building);
    constexpr int ticks = 540;
    auto settings = settlers(8);
    settings.crafts = 2;
    settings.fire_wood_seconds = 1e6f;
    settings.lifespan = (static_cast<float>(ticks) + 0.5f) * settings.tick_seconds;
    evo::World world(settings, 16, of_know_how(fire | building));
    evo::testing::run(world, ticks);
    REQUIRE(world.camps().size() == 1);
    const auto center = world.camps()[0].center;
    const auto standing = world.camps()[0].hut_count;
    for (int gift = 0; gift < 4; ++gift) {
        REQUIRE(world.give_wood(center));
        REQUIRE(world.give_stone(center));
    }
    evo::Stories stories;
    stories.observe(world);
    world.tick();
    stories.observe(world);
    REQUIRE(world.camps().empty());
    REQUIRE(world.camps_left().size() == 1);
    const auto &left = world.camps_left()[0];
    REQUIRE(left.center == center);
    REQUIRE(left.hut_count == standing + 2);
    CHECK(huts_told(events_of_tick(world, stories)) ==
          std::vector{left.huts[standing], left.huts[standing + 1]});
    world.tick();
    CHECK(world.camps_left().empty());
}

TEST_CASE(
    "two huts raised at one of a tribe's two camps in the tick in which it dies out are both told at that "
    "camp, not one at the camp where nobody was (#647)") {
    constexpr auto building = static_cast<std::uint8_t>(Craft::building);
    constexpr int ticks = 1560;
    auto settings = settlers(24);
    settings.half_extents = {24, 20};
    settings.crafts = 2;
    settings.fire_wood_seconds = 1e6f;
    evo::World survivors(settings, 90, of_know_how(fire | building));
    settings.lifespan = (static_cast<float>(ticks) + 0.5f) * settings.tick_seconds;
    evo::World world(settings, 90, of_know_how(fire | building));
    evo::testing::run(survivors, ticks);
    evo::testing::run(world, ticks);
    REQUIRE(world.camps().size() == 2);
    const auto busy = world.camps()[1].center, idle = world.camps()[0].center;
    REQUIRE(std::ranges::none_of(world.creatures(), [&](const evo::Creature &creature) {
        return creature.carried[0] + creature.carried[1] > 0 &&
               kinetra::distance(creature.position, idle) < settings.camp_radius;
    }));
    for (auto *each : {&survivors, &world})
        for (int gift = 0; gift < 4; ++gift) {
            each->give_wood(busy);
            each->give_stone(busy);
        }
    const Before before(survivors);
    evo::Stories stories;
    stories.observe(world);
    survivors.tick();
    world.tick();
    stories.observe(world);
    REQUIRE(world.camps().empty());
    const auto standing = before.camp(busy)->hut_count;
    const auto *raised = Before::find_camp(survivors.camps(), busy);
    REQUIRE(raised->hut_count == standing + 2);
    REQUIRE(Before::find_camp(survivors.camps(), idle)->hut_count == before.camp(idle)->hut_count);
    CHECK(huts_told(events_of_tick(world, stories)) ==
          std::vector{raised->huts[standing], raised->huts[standing + 1]});
}

TEST_CASE("a hut raised in a tribe's last tick is told where it stands, whatever its other grazers carried "
          "elsewhere (#647)") {
    enum class Lure { another_camp, no_camp, second_piece };
    struct Case {
        int grazers;
        float materials;
        kinetra::Vec2 half_extents;
        std::uint32_t seed;
        int ticks;
        Lure lure;
    };
    for (const auto &[grazers, materials, half_extents, seed, ticks, lure] :
         {Case{48, 16, {24, 20}, 40, 1020, Lure::another_camp},
          Case{80, 16, {24, 20}, 19, 1140, Lure::another_camp},
          Case{16, 2, {28, 24}, 56, 2700, Lure::no_camp},
          Case{24, 16, {24, 20}, 857, 1080, Lure::second_piece},
          Case{8, 8, {24, 20}, 585, 1620, Lure::second_piece}}) {
        CAPTURE(grazers);
        CAPTURE(seed);
        auto settings = settlers(grazers);
        settings.half_extents = half_extents;
        settings.crafts = 2;
        settings.material_per_second = materials;
        settings.fire_wood_seconds = 1e6f;
        const auto last =
            all_die_at(settings, seed, of_know_how(fire | static_cast<std::uint8_t>(Craft::building)), ticks);
        const auto huts = huts_told(last.stories);
        REQUIRE_FALSE(huts.empty());
        const auto held = [](const evo::Creature &creature) {
            return creature.carried[0] + creature.carried[1];
        };
        const auto away = [&](const evo::Creature &creature, const evo::Camp &camp) {
            return kinetra::distance(creature.position, camp.center);
        };
        const auto home = std::ranges::min_element(last.camps, {}, [&](const evo::Camp &camp) {
            return kinetra::distance(camp.center, huts.front());
        });
        REQUIRE(home != last.camps.end());
        CHECK(kinetra::distance(home->center, huts.front()) < settings.fire_glow);
        std::size_t to_another = 0, to_no_camp = 0, picked_and_laid = 0, laid = 0;
        for (const auto &creature : last.creatures) {
            const auto *after = Before::find(last.lived, creature.id);
            REQUIRE(after);
            const auto near = std::ranges::find_if(last.camps, [&](const evo::Camp &camp) {
                return away(creature, camp) < settings.camp_radius;
            });
            const bool homeless = std::ranges::none_of(last.camps, [&](const evo::Camp &camp) {
                return away(creature, camp) < settings.camp_spacing;
            });
            to_another += held(creature) > 0 && near < home ? 1u : 0u;
            to_no_camp += held(creature) > 0 && homeless ? 1u : 0u;
            picked_and_laid += near == home && held(creature) > 0 && held(*after) == held(creature) ? 1u : 0u;
            laid += near == home && held(*after) < held(creature) ? 1u : 0u;
        }
        if (lure == Lure::another_camp)
            CHECK(to_another > 0);
        else if (lure == Lure::no_camp)
            CHECK(to_no_camp > 0);
        else
            CHECK((laid == 0 && picked_and_laid > 0));
    }
}

TEST_CASE("an event of a tribe's last tick counts for the rarity of the next, as for a watcher that begins "
          "after it (#647)") {
    evo::Body small;
    small.size = 0.5f;
    auto settings = settlers(6);
    settings.half_extents = {32, 20};
    settings.lifespan = 420.5f * settings.tick_seconds / std::sqrt(small.size);
    evo::World world(settings, 1,
                     std::vector<evo::Founder>{
                         {chaser(), 0, evo::Role::grazer, evo::Handicap::none, 0, small}, {chaser(), 1}});
    evo::Stories whole, late;
    whole.observe(world);
    for (int tick = 0; tick <= 420; ++tick) {
        world.tick();
        whole.observe(world);
    }
    const auto told = events_of_tick(world, whole);
    REQUIRE(std::ranges::count(told, StoryKind::camp_founded, &evo::Story::kind) == 1);
    REQUIRE(std::ranges::count(told, StoryKind::camp_left, &evo::Story::kind) > 0);
    late.observe(world);
    std::size_t compared = 0;
    for (int tick = 0; tick < 600; ++tick) {
        world.tick();
        whole.observe(world);
        late.observe(world);
        const auto expected = events_of_tick(world, late), actual = events_of_tick(world, whole);
        REQUIRE(actual.size() == expected.size());
        for (std::size_t index = 0; index < actual.size(); ++index) {
            CHECK(actual[index].kind == expected[index].kind);
            CHECK(actual[index].first == expected[index].first);
            CHECK(actual[index].score == doctest::Approx(expected[index].score));
            compared += actual[index].kind == StoryKind::camp_founded ? 1u : 0u;
        }
    }
    CHECK(compared > 0);
}

TEST_CASE("a named line whose first member dies in its first tick is told with the next one that lives "
          "(#647)") {
    auto settings = bare(4, 60);
    settings.population_limit = 200;
    evo::World world(settings, 3, std::vector<evo::Founder>{{chaser(), 0}, {chaser(), 1, evo::Role::hunter}});
    evo::Stories stories;
    stories.observe(world);
    const auto tribe = world.admit_line({chaser(), 0}, "Ada");
    const auto first = world.arrivals()[tribe - evo::first_newcomer_tribe]->first;
    world.tick();
    stories.observe(world);
    REQUIRE_FALSE(Before::find(world.creatures(), first));
    const auto member = std::ranges::find(world.creatures(), tribe, &evo::Creature::tribe);
    REQUIRE(member != world.creatures().end());
    REQUIRE(std::ranges::count(stories.recent(), StoryKind::newcomer, &evo::Story::kind) == 1);
    const auto story = std::ranges::find(stories.recent(), StoryKind::newcomer, &evo::Story::kind);
    CHECK(story->subject == member->id);
    CHECK(story->place == member->position);
    CHECK(story->tribe == tribe);
    CHECK((story->first && story->named));
}

TEST_CASE("a line that dies out in its first tick is not told, because nobody saw where it was, but it "
          "counts for first and for rarity (#647)") {
    evo::Founder small{chaser(), 0};
    small.body.size = 0.5f;
    auto settings = bare(1, 0);
    settings.lifespan = 1.25f * settings.tick_seconds;
    evo::World world(settings, 1, std::vector<evo::Founder>{{chaser(), 0}});
    evo::Stories stories;
    stories.observe(world);
    const auto tribe = world.admit_line(small, "Ada");
    world.tick();
    stories.observe(world);
    REQUIRE(world.deaths().size() == evo::newcomer_count);
    REQUIRE(std::ranges::all_of(world.deaths(), [&](const evo::Death &death) {
        return death.tribe == tribe && death.cause == evo::Cause::aged;
    }));
    CHECK(stories.recent().empty());
    REQUIRE(world.creatures().size() == 1);
    const auto place = world.creatures()[0].position;
    world.admit_line({chaser(), 0}, "Bo");
    world.tick();
    stories.observe(world);
    const auto told = stories.recent();
    REQUIRE(told.size() == 2);
    CHECK(told[0].kind == StoryKind::old_age);
    CHECK(told[0].place == place);
    CHECK_FALSE(told[0].first);
    CHECK(told[0].score == doctest::Approx(2.0 / static_cast<double>(1 + evo::newcomer_count)));
    CHECK(told[1].kind == StoryKind::newcomer);
    CHECK_FALSE(told[1].first);
    CHECK(told[1].score == doctest::Approx(4));
}
