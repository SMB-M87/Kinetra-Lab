#include "evo/trials.h"

#include "test_worlds.h"

#include <doctest/doctest.h>

#include <array>
#include <stdexcept>

namespace {
/// A grazer that walks to its food, and one that never moves.
const evo::Decoded walker{evo::testing::chaser(), evo::Role::grazer}, sitter{evo::Brain(), evo::Role::grazer};
} // namespace

TEST_CASE("a duel starts with exact copies of its two creatures as tribes 0 and 1, without rescue") {
    const auto duel = evo::duel_between({walker, sitter});
    REQUIRE(duel.founders.size() == 2);
    CHECK(duel.founders[0].tribe == 0);
    CHECK(duel.founders[1].tribe == 1);
    CHECK(duel.founders[0].brain.genome() == walker.brain.genome());
    CHECK(duel.founders[1].brain.genome() == sitter.brain.genome());
    CHECK(duel.settings.founders == 2 * evo::duel_grazers);
    CHECK(duel.settings.hunters == 0);
    CHECK_FALSE(duel.settings.mutate_founders);
    CHECK(duel.settings.rescue_below == 0);
    CHECK(duel.settings.hunter_rescue_below == 0);

    const evo::Decoded hunter{evo::testing::chaser(), evo::Role::hunter};
    const auto hunted = evo::duel_between({hunter, walker});
    CHECK(hunted.founders[0].role == evo::Role::hunter);
    CHECK(hunted.settings.founders == evo::duel_grazers);
    CHECK(hunted.settings.hunters == evo::duel_hunters);
    CHECK_THROWS_WITH_AS(evo::duel_between({hunter, hunter}),
                         "Two hunters cannot duel: a duel needs a grazer", std::invalid_argument);
}

TEST_CASE("a duel goes to the side with more living for each creature it started with") {
    // Half of 24 grazers against half of 8 hunters is level.
    CHECK(evo::DuelResult{{12, 4}, {24, 8}}.outcome() == evo::DuelOutcome::draw);
    CHECK(evo::DuelResult{{13, 4}, {24, 8}}.outcome() == evo::DuelOutcome::first);
    CHECK(evo::DuelResult{{12, 5}, {24, 8}}.outcome() == evo::DuelOutcome::second);
    CHECK(evo::DuelResult{{0, 0}, {24, 24}}.outcome() == evo::DuelOutcome::draw);
    CHECK(evo::DuelResult{{0, 1}, {24, 24}}.outcome() == evo::DuelOutcome::second);
}

TEST_CASE("in a duel the grazer that walks to its food outlives the one that sits, whichever side it is") {
    // A sitter starts with two units of energy and uses 0.06 a second: by two minutes its
    // line is gone, and with no rescue it stays gone.
    constexpr double seconds = 120;
    for (const auto habitat : {evo::Habitat::meadow, evo::Habitat::maze}) {
        CAPTURE(static_cast<int>(habitat));
        auto duel = evo::duel_between({walker, sitter});
        duel.settings.habitat = habitat;
        const auto result = evo::fight(duel, 3, seconds);
        CHECK(result.started == std::array<std::size_t, 2>{24, 24});
        CHECK(result.living[0] > 0);
        CHECK(result.living[1] == 0);
        CHECK(result.outcome() == evo::DuelOutcome::first);
        // The same duel again is the same duel.
        CHECK(evo::fight(duel, 3, seconds).living == result.living);

        auto swapped = evo::duel_between({sitter, walker});
        swapped.settings.habitat = habitat;
        CHECK(evo::fight(swapped, 3, seconds).outcome() == evo::DuelOutcome::second);
    }
}

TEST_CASE("a foraging trial counts what copies of a brain eat of the food a minute offers") {
    constexpr std::uint64_t offered = evo::forage_food_at_start + 60 * 6;
    for (const auto habitat : {evo::Habitat::meadow, evo::Habitat::maze}) {
        CAPTURE(static_cast<int>(habitat));
        const auto walked = evo::forage(evo::testing::chaser(), habitat, 1);
        const auto sat = evo::forage(evo::Brain(), habitat, 1);
        CHECK(walked <= offered);
        CHECK(walked > offered / 2);
        // Thirty sitters eat only what grows under them.
        CHECK(sat < offered / 10);
        CHECK(evo::forage(evo::testing::chaser(), habitat, 1) == walked);
        // Twice the time offers more, and a walker eats more of it.
        CHECK(evo::forage(evo::testing::chaser(), habitat, 1, 120) > walked);
    }
}
