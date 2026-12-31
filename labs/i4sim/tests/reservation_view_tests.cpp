#include "i4sim/presentation/detail/world_view.h"
#include "i4sim/simulation/simulation.h"
#include "i4sim/testing/planned_run.h"

#include <kinetra/simulation/geometry.h>
#include <kinetra/simulation/math.h>
#include <kinetra/view/color_vision.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <optional>
#include <ranges>
#include <string>
#include <vector>

using namespace i4sim;
using kinetra::Vec2;

namespace {
bool sent(const Mover &mover) {
    return mover.moving() && !mover.operator_held;
}

std::vector<bool> sent_movers(const Simulation &simulation) {
    std::vector<bool> result;
    for (const auto &mover : simulation.fleet().movers)
        result.push_back(sent(mover));
    return result;
}

std::vector<ReservedStretch> way_of(const ReservationBands &bands, std::size_t mover) {
    std::vector<ReservedStretch> way;
    for (const auto &stretch : bands.stretches | std::views::reverse)
        if (stretch.mover == mover)
            way.push_back(stretch);
    return way;
}

std::vector<ReservedEnd> ends_of(const ReservationBands &bands, std::size_t mover) {
    std::vector<ReservedEnd> ends;
    std::ranges::copy_if(bands.ends, std::back_inserter(ends),
                         [mover](const ReservedEnd &end) { return end.mover == mover; });
    return ends;
}

float away_from_floor(kinetra::Color color, kinetra::ColorVision vision) {
    const auto seen = kinetra::to_oklab(kinetra::simulate(color, vision)),
               floor = kinetra::to_oklab(kinetra::simulate(plan_color::floor, vision));
    return std::hypot(seen.l - floor.l, seen.a - floor.a, seen.b - floor.b);
}
}

TEST_CASE("every moving mover has one band and a parked or held one has none") {
    auto simulation = test::busy_planned_run();
    int moving = 0, parked = 0, driving = 0;
    for (int tick = 0; tick < 1600; ++tick) {
        if (tick == 200)
            simulation.toggle_mover(0);
        const auto before = sent_movers(simulation);
        simulation.tick();
        if (tick % 20 != 0)
            continue;
        CAPTURE(tick);
        const auto after = sent_movers(simulation);
        const auto bands = reservation_bands(simulation);
        for (std::size_t mover = 0; mover < after.size(); ++mover) {
            CAPTURE(mover);
            const auto way = way_of(bands, mover);
            const auto ends = ends_of(bands, mover);
            if (before[mover] && after[mover]) {
                CHECK(ends.size() == 1);
                ++moving;
                driving += !way.empty();
            } else if (!before[mover] && !after[mover]) {
                CHECK(ends.empty());
                CHECK(way.empty());
                ++parked;
            }
        }
    }
    CHECK(moving > 100);
    CHECK(driving > 100);
    CHECK(parked > 100);
}

TEST_CASE("a band runs unbroken from its mover to the outline at its end, over the whole mover") {
    auto simulation = test::busy_planned_run();
    const auto &movers = simulation.fleet().movers;
    const auto &motion = simulation.motion_settings();
    simulation.tick();
    const double off_plan =
        motion.speed * simulation.planning().times().interval + 2 * speed_per_step(motion);
    std::size_t stretches = 0;
    for (int tick = 0; tick < 1600; ++tick) {
        simulation.tick();
        if (tick % 20 != 0)
            continue;
        CAPTURE(tick);
        const auto bands = reservation_bands(simulation);
        for (std::size_t mover = 0; mover < movers.size(); ++mover) {
            CAPTURE(mover);
            const auto way = way_of(bands, mover);
            if (way.empty())
                continue;
            const auto &body = movers[mover].body;
            CHECK(kinetra::distance(way.front().from, body.position) <= off_plan);
            CHECK(kinetra::distance(way.back().to, ends_of(bands, mover).front().position) < 0.01f);
            for (std::size_t i = 0; i + 1 < way.size(); ++i)
                CHECK(kinetra::distance(way[i].to, way[i + 1].from) < 0.01f);
            for (const auto &stretch : way) {
                const std::array outline{reserved_outline(simulation, stretch)};
                for (const Vec2 place : {stretch.from, stretch.to}) {
                    auto standing = body;
                    standing.position = place;
                    CHECK(kinetra::covered(kinetra::convex_shape(standing), outline, 0.01f));
                }
            }
            stretches += way.size();
        }
    }
    CHECK(stretches > 1000);
}

TEST_CASE("a band fades with the time ahead, and the floor taken sooner is drawn over the later") {
    auto simulation = test::busy_planned_run();
    std::size_t fading = 0;
    for (int tick = 0; tick < 1200; ++tick) {
        simulation.tick();
        if (tick % 20 != 0)
            continue;
        CAPTURE(tick);
        const auto bands = reservation_bands(simulation);
        CHECK(std::ranges::is_sorted(bands.stretches, std::ranges::greater{}, &ReservedStretch::ahead));
        for (std::size_t mover = 0; mover < simulation.fleet().movers.size(); ++mover) {
            const auto way = way_of(bands, mover);
            if (way.empty())
                continue;
            CHECK(way.front().ahead >= 0);
            CHECK(way.back().ahead <= 1);
            fading += way.back().ahead > way.front().ahead + 0.5f;
        }
    }
    CHECK(fading > 20);
    constexpr int steps = 16;
    for (const auto vision : kinetra::color_visions) {
        INFO(std::string(kinetra::vision_name(vision)));
        for (std::size_t mover = 0; mover < kinetra::ui::default_theme().colors.categories.size(); ++mover) {
            CAPTURE(mover);
            float previous = away_from_floor(reservation_color(mover), vision);
            for (int step = 0; step <= steps; ++step) {
                const float away = away_from_floor(reservation_color(mover, float(step) / steps), vision);
                CHECK(away < previous);
                previous = away;
            }
            CHECK(previous > 0.02f);
        }
    }
}

TEST_CASE("without reservations there is no band, also once they are switched off in a run") {
    auto simulation = test::busy_planned_run();
    for (int tick = 0; tick < 200; ++tick)
        simulation.tick();
    REQUIRE_FALSE(reservation_bands(simulation).stretches.empty());
    auto motion = simulation.motion_settings();
    motion.planning.reservations = false;
    simulation.configure_motion(motion);
    for (int tick = 0; tick < 400; ++tick) {
        if (tick % 20 == 0) {
            const auto bands = reservation_bands(simulation);
            CHECK(bands.stretches.empty());
            CHECK(bands.ends.empty());
        }
        simulation.tick();
    }
    CHECK(std::ranges::any_of(simulation.fleet().movers, sent));
}
