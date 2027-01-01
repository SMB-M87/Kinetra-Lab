#include "i4sim/presentation/detail/world_view.h"
#include "i4sim/simulation/floor_change.h"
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
#include <sstream>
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

bool same_bands(const ReservationBands &a, const ReservationBands &b) {
    const auto stretch = [](const ReservedStretch &one, const ReservedStretch &other) {
        return one.mover == other.mover && one.ahead == other.ahead && one.from == other.from &&
               one.to == other.to;
    };
    const auto end = [](const ReservedEnd &one, const ReservedEnd &other) {
        return one.mover == other.mover && one.position == other.position;
    };
    return std::ranges::equal(a.stretches, b.stretches, stretch) && std::ranges::equal(a.ends, b.ends, end);
}

void check_one_end_per_sent_mover(const Simulation &simulation) {
    const auto sent_now = sent_movers(simulation);
    const auto bands = reservation_bands(simulation);
    for (std::size_t mover = 0; mover < sent_now.size(); ++mover) {
        CAPTURE(mover);
        CHECK(ends_of(bands, mover).size() == (sent_now[mover] ? 1 : 0));
    }
    CHECK(std::ranges::all_of(bands.stretches, [&](const ReservedStretch &stretch) {
        return stretch.mover < sent_now.size() && sent_now[stretch.mover];
    }));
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

TEST_CASE("a band's strength tells when its mover gets there: 0.8 now, 0.2 four seconds on") {
    constexpr double look_ahead = 4;
    constexpr int steps = 32, samples = 80;
    auto simulation = test::busy_planned_run();
    std::size_t found = 0;
    for (int tick = 0; tick < 1200; ++tick) {
        simulation.tick();
        if (tick % 40 != 0)
            continue;
        CAPTURE(tick);
        const auto bands = reservation_bands(simulation);
        const double now = simulation.time_at(simulation.ticks() - 1);
        const auto plans = simulation.planning().plans();
        for (std::size_t mover = 0; mover < plans.size(); ++mover) {
            CAPTURE(mover);
            const auto way = way_of(bands, mover);
            for (int sample = 0; sample < samples; ++sample) {
                const double share = (sample + 0.5) / samples, time = now + share * look_ahead;
                const auto &claimed = plans[mover].claimed;
                const auto leg = std::ranges::find_if(claimed, [time](const auto &segment) {
                    return segment.start <= time && time < segment.end;
                });
                if (leg == claimed.end() || leg->from == leg->to)
                    continue;
                CAPTURE(share);
                const Vec2 place = kinetra::position_at(*leg, time);
                CHECK(std::ranges::any_of(way, [&](const ReservedStretch &stretch) {
                    return std::abs(stretch.ahead - share) <= 1.0 / steps &&
                           kinetra::distance(stretch.from, place) + kinetra::distance(place, stretch.to) <=
                               kinetra::distance(stretch.from, stretch.to) + 0.01f;
                }));
                ++found;
            }
        }
    }
    CHECK(found > 1000);
    const auto &colors = kinetra::ui::default_theme().colors.categories;
    const auto same = [](kinetra::Color a, kinetra::Color b) {
        return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a;
    };
    for (std::size_t mover = 0; mover < 2 * colors.size(); ++mover) {
        CAPTURE(mover);
        const auto own = colors[mover % colors.size()];
        CHECK(same(reservation_color(mover), own));
        CHECK(same(reservation_color(mover, 0), kinetra::mix_perceptual(plan_color::floor, own, 0.8f)));
        CHECK(same(reservation_color(mover, 1), kinetra::mix_perceptual(plan_color::floor, own, 0.2f)));
    }
}

TEST_CASE("a band starts where its mover is due at the moment shown, also between ticks and after STEP") {
    auto simulation = test::busy_planned_run();
    for (int tick = 0; tick < 300; ++tick)
        simulation.tick();
    auto motion = simulation.motion_settings();
    motion.steps_per_second = 50;
    simulation.configure_motion(motion);
    simulation.updates_per_second(10);
    std::size_t due = 0;
    for (int frame = 0; frame < 1000; ++frame) {
        simulation.advance(0.03);
        if (simulation.time_at(simulation.ticks()) <= simulation.time_at(300))
            continue;
        CAPTURE(frame);
        const double shown = simulation.time_at(simulation.ticks() - 1) + simulation.interpolation() / 50;
        const auto bands = reservation_bands(simulation);
        const auto plans = simulation.planning().plans();
        for (std::size_t mover = 0; mover < plans.size(); ++mover) {
            CAPTURE(mover);
            const auto way = way_of(bands, mover);
            if (way.empty() || way.front().ahead > 0)
                continue;
            const auto leg = std::ranges::find_if(plans[mover].claimed, [shown](const auto &segment) {
                return segment.from != segment.to && segment.end > shown;
            });
            REQUIRE(leg != plans[mover].claimed.end());
            const Vec2 place = kinetra::position_at(*leg, std::max(shown, leg->start));
            CHECK(kinetra::distance(way.front().from, place) < 0.05f);
            ++due;
        }
    }
    CHECK(due > 500);
}

TEST_CASE("a run restored from its state shows the bands of the run, and goes on showing them") {
    auto simulation = test::busy_planned_run();
    for (int tick = 0; tick < 500; ++tick)
        simulation.tick();
    std::stringstream state;
    simulation.store(state);
    auto restored = Simulation::restored(state);
    REQUIRE(reservation_bands(simulation).stretches.size() > 20);
    for (int tick = 0; tick < 300; ++tick) {
        CAPTURE(tick);
        CHECK(same_bands(reservation_bands(simulation), reservation_bands(restored)));
        simulation.tick();
        restored.tick();
    }
}

TEST_CASE("the bands follow the fleet through a new SPEED and through a mover taken off and added") {
    auto simulation = test::busy_planned_run();
    const auto go_on = [&] {
        for (const auto &band : reservation_bands(simulation).ends)
            CHECK(band.mover < simulation.fleet().movers.size());
        simulation.tick();
        check_one_end_per_sent_mover(simulation);
        for (int tick = 0; tick < 200; ++tick)
            simulation.tick();
        CHECK_FALSE(reservation_bands(simulation).stretches.empty());
    };
    go_on();
    auto motion = simulation.motion_settings();
    motion.speed /= 2;
    simulation.configure_motion(motion);
    go_on();
    auto floor = simulation.blueprint();
    const auto taken = floor.movers[1];
    floor.movers.erase(floor.movers.begin() + 1);
    simulation = changed_floor(simulation, floor);
    REQUIRE(simulation.fleet().movers.size() == floor.movers.size());
    go_on();
    floor = simulation.blueprint();
    floor.movers.push_back(taken);
    simulation = changed_floor(simulation, floor);
    REQUIRE(simulation.fleet().movers.size() == floor.movers.size());
    go_on();
}

TEST_CASE("the bands stay on the floor and with their movers when FORCE falls under way") {
    for (const double force : {1., 1e-40}) {
        CAPTURE(force);
        auto simulation = test::busy_planned_run();
        for (int tick = 0; tick < 100; ++tick)
            simulation.tick();
        REQUIRE_FALSE(reservation_bands(simulation).stretches.empty());
        auto motion = simulation.motion_settings();
        motion.acceleration_limit = force;
        simulation.configure_motion(motion);
        const Vec2 floor = simulation.blueprint().dimension;
        const auto on_the_floor = [floor](Vec2 place) {
            return place.x >= 0 && place.y >= 0 && place.x <= floor.x && place.y <= floor.y;
        };
        for (int tick = 0; tick < 100; ++tick) {
            REQUIRE_NOTHROW(simulation.tick());
            check_one_end_per_sent_mover(simulation);
            const auto bands = reservation_bands(simulation);
            CHECK(std::ranges::all_of(bands.ends, on_the_floor, &ReservedEnd::position));
            CHECK(std::ranges::all_of(bands.stretches, on_the_floor, &ReservedStretch::from));
            CHECK(std::ranges::all_of(bands.stretches, on_the_floor, &ReservedStretch::to));
        }
    }
}
