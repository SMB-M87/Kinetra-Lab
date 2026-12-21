#include "evo/code.h"
#include "evo/graduates.h"
#include "evo/open_world.h"
#include "evo/school/dotio_teacher.h"
#include "test_worlds.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <limits>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
std::string stored(const evo::World &world) {
    std::ostringstream text;
    world.store(text);
    return text.str();
}
}

TEST_CASE("the stored open world is the settling world of the graduates, where each school's tribe lives") {
    const auto world = evo::stored_open_world();
    CHECK(world.settings().habitat == evo::Habitat::open);
    CHECK(world.settings().settling);
    CHECK_FALSE(world.settings().tools);
    CHECK(world.seed() == evo::open_world_seed);
    CHECK(world.ticks() > 0);
    CHECK(std::ranges::equal(world.founders(), evo::graduate_founders(evo::stored_schools()),
                             [](const evo::Founder &one, const evo::Founder &other) {
                                 return one.tribe == other.tribe && one.role == other.role &&
                                        one.brain.genome() == other.brain.genome();
                             }));
    const auto count = evo::census(world);
    REQUIRE(count.tribes.size() == evo::habitats.size());
    for (const auto living : count.tribes)
        CHECK(living > 0);
    CHECK(count.hunters == 0);
    CHECK_FALSE(world.camps().empty());
    const auto plain = [](const auto &holder) { return holder.body == evo::Body{}; };
    CHECK(std::ranges::all_of(world.creatures(), plain));
    CHECK(std::ranges::all_of(world.founders(), plain));

    std::ostringstream again;
    world.store(again);
    CHECK(again.str() == std::string(evo::stored_open_world_text()));
}

TEST_CASE("the release's world keeps a hunter founder that its hand releases a pack of, and no rescue "
          "starts from it (#910)") {
    const auto hunter = evo::stored_open_world_hunter();
    CHECK(hunter.role == evo::Role::hunter);
    CHECK(hunter.tribe == evo::school::demo_tribe);
    CHECK(evo::encode(hunter.brain, hunter.role, hunter.body, hunter.temperament, hunter.mutation) + '\n' ==
          std::string(evo::stored_open_world_hunter_text()));

    auto world = evo::stored_open_world();
    const auto grazer = std::ranges::find(world.creatures(), evo::Role::grazer, &evo::Creature::role);
    REQUIRE(grazer != world.creatures().end());
    const auto point = grazer->position;
    const auto pack = world.pack_size(point, hunter);
    CHECK(pack == world.settings().hand_hunters);
    const auto hunters = evo::census(world).hunters;
    CHECK(world.release_hunters(point, hunter) == pack);
    CHECK(evo::census(world).hunters == hunters + static_cast<std::size_t>(pack));
    CHECK(world.tally().hand_hunters == static_cast<std::uint64_t>(pack));
    CHECK(std::ranges::none_of(
        world.founders(), [](const evo::Founder &founder) { return founder.role == evo::Role::hunter; }));
}

TEST_CASE("the hand lights a cold hearth and a saved world remembers the intervention") {
    auto world = evo::stored_open_world();
    const auto cold =
        std::ranges::find_if(world.camps(), [](const evo::Camp &camp) { return camp.hearth && !camp.fire; });
    REQUIRE(cold != world.camps().end());
    const auto center = cold->center;
    const auto stock = cold->stock;
    const auto fires = world.tally().fires_lit;
    const auto discoveries = world.tally().found;
    const auto ticks = world.ticks();

    CHECK_FALSE(world.light_camp_fire({100'000, 100'000}));
    REQUIRE(world.light_camp_fire(center));
    CHECK(world.lit(center));
    CHECK(cold->fire);
    CHECK(cold->stock == stock);
    CHECK(world.ticks() == ticks);
    CHECK(world.tally().fires_lit == fires + 1);
    CHECK(world.tally().hand_fires == 1);
    CHECK(world.tally().found == discoveries);
    CHECK(world.chronicle().back().kind == evo::EventKind::fire_lit);
    const auto text = stored(world);
    CHECK_FALSE(world.light_camp_fire(center));
    CHECK(stored(world) == text);

    std::istringstream input(text);
    auto restored = evo::World::restored(input, {});
    CHECK(restored.tally().hand_fires == 1);
    CHECK(restored.lit(center));
    CHECK(stored(restored) == text);
    world.tick();
    restored.tick();
    CHECK(stored(restored) == stored(world));
}

TEST_CASE("the hand gives stone to a camp, and a stored world keeps it as version 9 (#694)") {
    constexpr auto stone = static_cast<std::size_t>(evo::Material::stone);
    auto world = evo::stored_open_world();
    REQUIRE_FALSE(world.camps().empty());
    const auto &camp = world.camps().front();
    const auto center = camp.center;
    const auto stones = camp.stock[stone];
    const auto untouched = stored(world);
    CHECK(untouched.starts_with("evo-world 7\n"));
    CHECK_FALSE(world.tally().touched());

    CHECK_FALSE(world.camp_for_hand({100'000, 100'000}));
    CHECK_FALSE(world.give_stone({100'000, 100'000}));
    CHECK_FALSE(world.give_stone({std::numeric_limits<float>::quiet_NaN(), 0}));
    CHECK(stored(world) == untouched);
    const auto aimed = center + kinetra::Vec2{world.settings().camp_radius / 2, 0};
    CHECK(world.camp_for_hand(aimed) == &camp);
    REQUIRE(world.give_stone(aimed));
    CHECK(camp.stock[stone] == stones + world.settings().hand_stones);
    CHECK(world.tally().hand_stones == 4);
    CHECK(world.tally().touched());
    REQUIRE(world.give_stone(center));
    CHECK(camp.stock[stone] == stones + 2 * world.settings().hand_stones);
    CHECK(world.tally().hand_stones == 8);

    const auto text = stored(world);
    CHECK(text.starts_with("evo-world 9\n"));
    CHECK(text.find("\nkinds body pieces\n") != std::string::npos);
    CHECK(text.find("\nhand stones 8\n") != std::string::npos);
    std::istringstream input(text);
    auto restored = evo::World::restored(input, {});
    CHECK(restored.tally().hand_stones == 8);
    CHECK(restored.settings().ecology == evo::Ecology::pieces);
    CHECK(restored.settings().movement == evo::Movement::body);
    CHECK(restored.camps().front().stock[stone] == camp.stock[stone]);
    CHECK(stored(restored) == text);
    world.tick();
    restored.tick();
    CHECK(stored(restored) == stored(world));

    auto twin = evo::stored_open_world();
    REQUIRE(twin.give_stone(aimed));
    REQUIRE(twin.give_stone(center));
    twin.tick();
    CHECK(stored(twin) == stored(world));
}

TEST_CASE("the hand gives the camp under the pointer the wood its rules name, a miss changes nothing, and a "
          "stored world keeps it (#1201)") {
    constexpr auto wood = static_cast<std::size_t>(evo::Material::wood);
    evo::WorldSettings rules;
    rules.hand_wood = 7;
    auto world = evo::stored_open_world(rules);
    REQUIRE(world.settings().hand_wood == 7);
    REQUIRE(world.camps().size() >= 2);
    const auto untouched = stored(world);
    CHECK_FALSE(world.give_wood({100'000, 100'000}));
    CHECK_FALSE(world.give_wood({std::numeric_limits<float>::quiet_NaN(), 0}));
    CHECK(stored(world) == untouched);
    CHECK_FALSE(world.tally().touched());

    for (std::size_t aimed = 0; aimed < world.camps().size(); ++aimed) {
        std::vector<evo::Camp> before(world.camps().begin(), world.camps().end());
        REQUIRE(world.give_wood(before[aimed].center));
        for (std::size_t index = 0; index < before.size(); ++index) {
            auto expected = before[index].stock;
            if (index == aimed)
                expected[wood] += 7;
            CHECK(world.camps()[index].stock == expected);
        }
    }
    const auto given = 7 * world.camps().size();
    CHECK(world.tally().hand_wood == given);
    CHECK(world.tally().touched());

    const auto text = stored(world);
    CHECK(text.starts_with("evo-world 9\n"));
    CHECK(text.find("\nhand wood " + std::to_string(given) + "\n") != std::string::npos);
    std::istringstream input(text);
    auto restored = evo::World::restored(input, rules);
    CHECK(restored.tally().hand_wood == given);
    CHECK(stored(restored) == text);
}

TEST_CASE("the stored open world lives on, and takes the rules it is given") {
    evo::WorldSettings rules;
    rules.habitat = evo::Habitat::maze;
    rules.settling = false;
    rules.imitation_rate = 0.25f;
    auto world = evo::stored_open_world(rules);
    CHECK(world.settings().habitat == evo::Habitat::open);
    CHECK(world.settings().settling);
    CHECK(world.settings().imitation_rate == 0.25f);
    const auto stood = world.ticks();
    for (int tick = 0; tick < 120; ++tick)
        world.tick();
    CHECK(world.ticks() == stood + 120);
    CHECK_FALSE(world.creatures().empty());
}

TEST_CASE("a release admits graduates of depleted schools and keeps the world's living creatures") {
    auto rules = evo::testing::bare(11, 1);
    rules.habitat = evo::Habitat::open;
    const auto brain = evo::testing::chaser();
    std::vector<evo::Founder> founders(9, {brain, 0});
    founders.insert(founders.end(), {{brain, 1}, {brain, 1}, {brain, 2, evo::Role::hunter}});
    evo::World world(rules, evo::open_world_seed, founders);
    world.tick();
    auto same = world;
    const auto previous = same.creatures();

    REQUIRE(evo::admit_release_graduates(world) == 22);
    CHECK(evo::census(world).tribes == std::vector<std::size_t>{9, 8, 8, 8});
    CHECK(evo::census(world).hunters == 1);
    CHECK(world.ticks() == 1);
    CHECK(world.tally().rescued == 22);
    CHECK(world.tally().births == 0);
    CHECK(world.founders().size() == founders.size());
    for (std::size_t index = 0; index < previous.size(); ++index) {
        const auto &kept = world.creatures()[index];
        CHECK(kept.id == previous[index].id);
        CHECK(kept.position == previous[index].position);
        CHECK(kept.age == previous[index].age);
        CHECK(kept.brain.genome() == previous[index].brain.genome());
    }

    std::array<std::size_t, evo::habitats.size()> admitted{};
    const auto &schools = evo::stored_schools();
    auto next_id = previous.back().id + 1;
    for (const auto &creature : world.creatures().subspan(previous.size())) {
        REQUIRE(creature.tribe < schools.size());
        const auto graduate = admitted[creature.tribe]++;
        CHECK(creature.id == next_id);
        ++next_id;
        CHECK(creature.parent == creature.id);
        CHECK(creature.generation == 0);
        REQUIRE(graduate < schools[creature.tribe].graduates.size());
        CHECK(creature.brain.genome() == schools[creature.tribe].graduates[graduate].brain.genome());
    }

    const auto text = stored(world);
    CHECK(evo::admit_release_graduates(world) == 0);
    CHECK(stored(world) == text);
    CHECK(evo::admit_release_graduates(same) == 22);
    CHECK(stored(same) == text);

    std::istringstream input(text);
    auto reopened = evo::World::restored(input, rules);
    world.tick();
    reopened.tick();
    CHECK(stored(reopened) == stored(world));
}

TEST_CASE("a release without room for all its graduates keeps the world as it was") {
    auto rules = evo::testing::bare(8, 0);
    rules.habitat = evo::Habitat::open;
    rules.population_limit = 16;
    const std::array founders{evo::Founder{evo::testing::chaser(), 0}};
    evo::World world(rules, evo::open_world_seed, founders);
    const auto before = stored(world);
    CHECK_THROWS_WITH_AS(evo::admit_release_graduates(world),
                         "The release world has no room for all its school graduates", std::runtime_error);
    CHECK(stored(world) == before);
}

TEST_CASE("food from the hand far from every creature stays until one eats it (#627)") {
    auto world = evo::stored_open_world();
    const auto nearest = [&](kinetra::Vec2 point) {
        float distance = std::numeric_limits<float>::max();
        for (const auto &creature : world.creatures())
            distance = std::min(distance, kinetra::distance(point, creature.position));
        return distance;
    };
    std::optional<kinetra::Vec2> far;
    for (const kinetra::Vec2 way :
         {kinetra::Vec2{1, 0}, {0, 1}, {-1, 0}, {0, -1}, {.7f, .7f}, {-.7f, .7f}, {-.7f, -.7f}, {.7f, -.7f}})
        if (const auto point = world.bounds().center() + way * 400.f; !far && nearest(point) > 100)
            far = point;
    REQUIRE(far);
    const auto pieces_near = [&] {
        return std::ranges::count_if(world.food(), [&](kinetra::Vec2 piece) {
            return kinetra::distance(piece, *far) <=
                   world.settings().hand_radius + world.settings().food_radius;
        });
    };
    const auto before = pieces_near();
    std::ptrdiff_t scattered = 0;
    for (int hand = 0;
         hand < 10 && world.food().size() <= static_cast<std::size_t>(world.settings().food_limit); ++hand)
        scattered += world.scatter_food(*far);
    REQUIRE(world.food().size() > static_cast<std::size_t>(world.settings().food_limit));
    const auto eaten = world.tally().eaten;
    while (world.seconds() < 610)
        world.tick();
    REQUIRE(nearest(*far) > 2 * world.settings().hand_radius);
    CHECK(pieces_near() >= before + scattered);
    CHECK(world.tally().eaten > eaten);
}
