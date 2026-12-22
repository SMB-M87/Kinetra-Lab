#include "build_helpers.h"
#include "hole_check.h"

#include <set>

using namespace skatepark;
using namespace skatepark::testing;

namespace {

void look(int quarter) {
    const auto lines = look_down_everywhere(reference_park(), 0.05f, quarter, 4);
    CHECK(lines.sent > 200000);
    CHECK(lines.through == 0);
    CHECK(lines.low == 0);
}

}

TEST_CASE("A line down every 5 cm of the reference park hits its surface, first quarter") {
    look(0);
}

TEST_CASE("A line down every 5 cm of the reference park hits its surface, second quarter") {
    look(1);
}

TEST_CASE("A line down every 5 cm of the reference park hits its surface, third quarter") {
    look(2);
}

TEST_CASE("A line down every 5 cm of the reference park hits its surface, fourth quarter") {
    look(3);
}

TEST_CASE("A line down every 25 cm of random built parks hits their surface") {
    std::set<PartKind> kinds;
    for (unsigned seed = 1; seed <= 5; ++seed) {
        CAPTURE(seed);
        const auto built = random_builder(seed, 150);
        for (const auto &part : built.park())
            kinds.insert(part.kind);
        const auto lines = look_down_everywhere(built.park(), 0.25f);
        CHECK(lines.sent > 20000);
        CHECK(lines.through == 0);
        CHECK(lines.low == 0);
    }
    CHECK(kinds.size() >= 9);
}
