#include "random_state.h"

#include <doctest/doctest.h>

#include <random>
#include <sstream>
#include <string>

namespace {
/// Whether `one` and `other` draw the same next `draws` numbers; both are copies.
bool same_draws(std::mt19937 one, std::mt19937 other, int draws) {
    for (int draw = 0; draw < draws; ++draw)
        if (one() != other())
            return false;
    return true;
}
} // namespace

TEST_CASE("a stream's standard text gives the same stream back, wherever it stands in its batch") {
    // Each position in a batch of 624 words, and around the batch's ends and its twist's shift.
    for (const int drawn :
         {0, 1, 2, 226, 227, 228, 396, 397, 398, 622, 623, 624, 625, 1000, 1247, 1248, 5000}) {
        CAPTURE(drawn);
        std::mt19937 engine(4);
        engine.discard(static_cast<unsigned long long>(drawn));
        const auto text = evo::random_state::text_of(engine);
        const auto again = evo::random_state::engine_of(text);
        REQUIRE(again);
        CHECK(same_draws(engine, *again, 2000));
        CHECK(evo::random_state::text_of(*again) == text);
    }
}

TEST_CASE("a stream's standard text holds its last 624 words, oldest first") {
    // A seeded stream that drew nothing has the words of its seed; the standard text is them.
    std::mt19937 fresh(4);
    const auto words = evo::random_state::words_of(fresh);
    CHECK(words[0] == 4);
    // One draw later the oldest word has gone, the rest moved up, and one new word came last.
    std::mt19937 later(4);
    later.discard(1);
    const auto after = evo::random_state::words_of(later);
    for (std::size_t k = 0; k + 1 < words.size(); ++k)
        CHECK(after[k] == words[k + 1]);
}

TEST_CASE("a stream reads from what its own library writes, and nothing else") {
    std::mt19937 engine(9);
    engine.discard(700);
    std::ostringstream native;
    native << engine;
    const auto read = evo::random_state::engine_of(native.str());
    REQUIRE(read);
    CHECK(same_draws(engine, *read, 2000));
    CHECK_FALSE(evo::random_state::engine_of(""));
    CHECK_FALSE(evo::random_state::engine_of("1 2 3"));
    CHECK_FALSE(evo::random_state::engine_of(evo::random_state::text_of(engine) + " x"));
    CHECK_FALSE(evo::random_state::engine_of(evo::random_state::text_of(engine) + " 625"));
}
