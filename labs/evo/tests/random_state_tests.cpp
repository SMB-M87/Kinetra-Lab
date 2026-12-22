#include "random_state.h"

#include <doctest/doctest.h>

#include <random>
#include <string>

namespace {
std::mt19937 engine_drawn(int draws) {
    std::mt19937 engine(4);
    engine.discard(static_cast<unsigned long long>(draws));
    return engine;
}
}

TEST_CASE("a stream's text gives the same stream back") {
    for (const int drawn : {0, 1, 624, 1000}) {
        CAPTURE(drawn);
        auto engine = engine_drawn(drawn);
        const auto text = evo::random_state::text_of(engine);
        auto again = evo::random_state::engine_of(text);
        REQUIRE(again);
        CHECK(evo::random_state::text_of(*again) == text);
        for (int draw = 0; draw < 2000; ++draw)
            REQUIRE((*again)() == engine());
    }
}

TEST_CASE("a stream's text is its last 624 words, oldest first") {
    const auto fresh = evo::random_state::text_of(engine_drawn(0));
    const auto later = evo::random_state::text_of(engine_drawn(1));
    CHECK(fresh.starts_with("4 "));
    const auto kept = fresh.substr(fresh.find(' ') + 1);
    CHECK(later.starts_with(kept + ' '));
    CHECK(later.find(' ', kept.size() + 1) == std::string::npos);
}

TEST_CASE("a stream reads from exactly 624 numbers and nothing else") {
    const auto text = evo::random_state::text_of(engine_drawn(700));
    REQUIRE(evo::random_state::engine_of(text));
    std::string zeros = "0";
    for (int word = 1; word < 624; ++word)
        zeros += " 0";
    for (const auto &refused :
         {std::string{}, std::string("1 2 3"), text.substr(0, text.rfind(' ')), text + " 624", text + " x",
          text + ' ', ' ' + text, text + 'x', "-" + text, "4294967296" + text.substr(text.find(' ')), zeros})
        CHECK_FALSE(evo::random_state::engine_of(refused));
}
