#include "hole_check.h"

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
