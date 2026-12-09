#include "evo/brain.h"
#include "evo/lessons.h"
#include "evo/senses.h"

#include <doctest/doctest.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <random>
#include <span>
#include <vector>

namespace {
using kinetra::Vec2;

evo::Senses filled(float value) {
    evo::Senses senses;
    senses.fill(value);
    return senses;
}
} // namespace

TEST_CASE("a brain without weights decides to do nothing") {
    const auto action = evo::Brain{}.decide(filled(1));
    CHECK(action.forward == 0);
    CHECK(action.left == 0);
    CHECK(action.call == 0);
}

TEST_CASE("an action stays within one, whatever the senses") {
    std::mt19937 random(7);
    const auto brain = evo::Brain::random(random, 50);
    for (const float value : {-1e6f, -1.f, 0.f, 1.f, 1e6f}) {
        const auto action = brain.decide(filled(value));
        CHECK(std::abs(action.forward) <= 1);
        CHECK(std::abs(action.left) <= 1);
        CHECK(std::abs(action.call) <= 1);
    }
}

TEST_CASE("a random brain follows its seed and its scale") {
    std::mt19937 first(3), second(3), other(4);
    const auto brain = evo::Brain::random(first, 0.3f);
    CHECK(brain.genome() == evo::Brain::random(second, 0.3f).genome());
    CHECK(brain.genome() != evo::Brain::random(other, 0.3f).genome());
    for (const float gene : brain.genome())
        CHECK(std::abs(gene) <= 0.3f);
}

TEST_CASE("one step of learning lowers the error of its lesson") {
    std::mt19937 random(11);
    for (int pupil = 0; pupil < 20; ++pupil) {
        auto brain = evo::Brain::random(random, 0.5f);
        evo::Senses senses;
        for (auto &value : senses)
            value = static_cast<float>(random() % 2001) / 1000 - 1;
        const evo::Action wanted{0.6f, -0.4f};
        const float before = brain.learn(senses, wanted, 0.01f);
        const float after = brain.learn(senses, wanted, 0);
        CHECK(after < before);
    }
}

TEST_CASE("learning leaves the call alone: no teacher is heard calling") {
    std::mt19937 random(12);
    auto brain = evo::Brain::random(random, 0.5f);
    const auto before = brain.genome();
    const auto senses = filled(0.5f);
    // A wanted call, however far off, changes nothing.
    const float error = brain.learn(senses, {0.2f, 0.1f, 1}, 0.1f);
    const float again = evo::Brain(evo::BrainKind::reflex, before).learn(senses, {0.2f, 0.1f, -1}, 0);
    CHECK(error == again);
    // The call's weights, the last output's, are those it had.
    const std::size_t call_start = evo::gene_count - (evo::hidden_count + 1);
    for (std::size_t gene = call_start; gene < evo::gene_count; ++gene)
        CHECK(brain.genome()[gene] == before[gene]);
    CHECK(brain.genome() != before);
}

TEST_CASE("a brain learns to turn toward its attractor") {
    // The lesson: push forward as far as the attractor lies ahead, left as far as it lies left.
    evo::Lessons lessons;
    for (const Vec2 direction : {Vec2{1, 0}, Vec2{0, 1}, Vec2{-1, 0}, Vec2{0, -1}, Vec2{0.6f, 0.8f},
                                 Vec2{0.6f, -0.8f}, Vec2{-0.8f, 0.6f}, Vec2{-0.8f, -0.6f}}) {
        evo::Lesson lesson;
        lesson.senses[evo::senses::attractor_forward] = direction.x;
        lesson.senses[evo::senses::attractor_left] = direction.y;
        lesson.action = {direction.x * 0.8f, direction.y * 0.8f};
        lessons.push_back(lesson);
    }
    std::mt19937 random(5);
    auto brain = evo::Brain::random(random, 0.3f);
    evo::Schooling schooling;
    schooling.steps = 20000;
    const auto report = evo::teach(brain, lessons, schooling, random);
    CHECK(report.after < report.before / 20);
    const auto left = brain.decide(lessons[1].senses), right = brain.decide(lessons[3].senses);
    CHECK(left.left > 0.5f);
    CHECK(right.left < -0.5f);
}

TEST_CASE("teaching follows its generator and leaves a brain without lessons alone") {
    evo::Lessons lessons(3);
    lessons[0].action = {0.5f, 0};
    lessons[1].senses[evo::senses::speed] = 1;
    lessons[2].senses[evo::senses::hunger] = 1;
    lessons[2].action = {0, -0.5f};
    evo::Schooling schooling;
    schooling.steps = 500;
    std::mt19937 first(9), second(9);
    evo::Brain a, b, untouched;
    evo::teach(a, lessons, schooling, first);
    evo::teach(b, lessons, schooling, second);
    CHECK(a.genome() == b.genome());
    CHECK(a.genome() != untouched.genome());
    const auto report = evo::teach(untouched, evo::Lessons{}, schooling, first);
    CHECK(untouched.genome() == evo::Brain{}.genome());
    CHECK(report.before == 0);
    CHECK(report.after == 0);
}

TEST_CASE("mutation changes no gene at chance zero and every gene at chance one") {
    std::mt19937 random(13);
    const auto brain = evo::Brain::random(random, 0.3f);
    CHECK(brain.mutated(random, 0, 1).genome() == brain.genome());
    const auto child = brain.mutated(random, 1, 0.1f);
    std::size_t changed = 0;
    for (std::size_t gene = 0; gene < evo::gene_count; ++gene)
        changed += child.genome()[gene] != brain.genome()[gene];
    CHECK(changed == evo::gene_count);
    std::mt19937 first(21), second(21);
    CHECK(brain.mutated(first, 0.5f, 0.1f).genome() == brain.mutated(second, 0.5f, 0.1f).genome());
}

TEST_CASE("the sectors count counterclockwise from straight ahead") {
    const std::array<Vec2, 8> directions{Vec2{2, 1}, {1, 2},   {-1, 2}, {-2, 1},
                                         {-2, -1},   {-1, -2}, {1, -2}, {2, -1}};
    for (std::size_t sector = 0; sector < 8; ++sector)
        CHECK(evo::sector_of(directions[sector]) == sector);
    CHECK(evo::sector_of({}) == 0);
}

TEST_CASE("the body frame turns with the way a body faces") {
    const Vec2 up{0, 1};
    // Facing up, the world's +X lies to the right and its -X to the left.
    CHECK(evo::to_body({1, 0}, up) == Vec2{0, -1});
    CHECK(evo::to_body({-1, 0}, up) == Vec2{0, 1});
    CHECK(evo::to_body({0, 3}, up) == Vec2{3, 0});
    const Vec2 facing{0.6f, 0.8f}, world{-2, 5};
    const auto back = evo::to_world(evo::to_body(world, facing), facing);
    CHECK(back.x == doctest::Approx(world.x));
    CHECK(back.y == doctest::Approx(world.y));
}

TEST_CASE("a body faces along its travel and keeps its direction while it stands") {
    const Vec2 previous{0, 1};
    CHECK(evo::facing({3, 0}, 4, previous) == Vec2{1, 0});
    CHECK(evo::facing({0.1f, 0}, 4, previous) == previous);
    CHECK(evo::facing({}, 4, previous) == previous);
}

TEST_CASE("the senses report the attractor, the speed and the hunger") {
    evo::Sensor sensor;
    sensor.facing = {0, 1};
    sensor.velocity = {0, 2};
    sensor.max_speed = 4;
    sensor.hunger = 0.25f;
    sensor.attractor = Vec2{-3, 0};
    const auto senses = evo::sense(sensor, {}, {});
    CHECK(senses[evo::senses::attractor_forward] == doctest::Approx(0));
    CHECK(senses[evo::senses::attractor_left] == doctest::Approx(1));
    // Three units away with a reach of twelve radii of a half: halfway.
    CHECK(senses[evo::senses::attractor_near] == doctest::Approx(0.5f));
    CHECK(senses[evo::senses::speed] == doctest::Approx(0.5f));
    CHECK(senses[evo::senses::hunger] == 0.25f);
    for (std::size_t slot = evo::senses::neighbors; slot < evo::senses::count; ++slot)
        CHECK(senses[slot] == 0);
    sensor.attractor.reset();
    const auto without = evo::sense(sensor, {}, {});
    CHECK(without[evo::senses::attractor_forward] == 0);
    CHECK(without[evo::senses::attractor_near] == 0);
}

TEST_CASE("a neighbor counts in its sector by the gap between the surfaces") {
    evo::Sensor sensor;
    // Ahead to the left, surfaces 3 units apart of a reach of 6; behind, touching; one beyond reach.
    const std::vector<evo::Neighbor> neighbors{{{4, 0.5f}, 0.5f}, {{-0.9f, -0.1f}, 0.5f}, {{0, 30}, 0.5f}};
    const auto senses = evo::sense(sensor, neighbors, {});
    CHECK(senses[evo::senses::neighbors + 0] == doctest::Approx(1 - (std::sqrt(16.25f) - 1) / 6));
    CHECK(senses[evo::senses::neighbors + 4] == doctest::Approx(1));
    for (const std::size_t sector : {1u, 2u, 3u, 5u, 6u, 7u})
        CHECK(senses[evo::senses::neighbors + sector] == 0);
    // The nearer of two neighbors in one sector decides.
    const std::vector<evo::Neighbor> two{{{4, 0.5f}, 0.5f}, {{2, 0.5f}, 0.5f}};
    CHECK(evo::sense(sensor, two, {})[evo::senses::neighbors] > senses[evo::senses::neighbors]);
    // Without hunters, the hunter senses stay empty.
    for (std::size_t sector = 0; sector < evo::senses::sectors; ++sector)
        CHECK(senses[evo::senses::hunters + sector] == 0);
}

TEST_CASE("a hunter counts as a neighbor and as a hunter, in the same sector") {
    evo::Sensor sensor;
    // A grazer ahead to the left and a hunter behind to the right, both 2 units away.
    const std::vector<evo::Neighbor> neighbors{{{3, 0.5f}, 0.5f}, {{-3, -0.5f}, 0.5f, true}};
    const auto senses = evo::sense(sensor, neighbors, {});
    CHECK(senses[evo::senses::neighbors + 0] > 0);
    CHECK(senses[evo::senses::neighbors + 4] > 0);
    CHECK(senses[evo::senses::hunters + 4] == senses[evo::senses::neighbors + 4]);
    for (const std::size_t sector : {0u, 1u, 2u, 3u, 5u, 6u, 7u})
        CHECK(senses[evo::senses::hunters + sector] == 0);
}

TEST_CASE("the loudest call heard decides the hearing senses, beyond sight") {
    evo::Sensor sensor;
    // Sight reaches 6 units beyond the surfaces, hearing 12. A quiet caller ahead at a gap of
    // 2, a loud one to the left at a gap of 9, and a silent one close behind.
    const std::vector<evo::Neighbor> neighbors{
        {{3, 0}, 0.5f, false, 0.2f, 1u}, {{0, 10}, 0.5f, false, 1, 2u}, {{-2, 0}, 0.5f, false, -0.5f, 3u}};
    std::optional<std::uint32_t> heard_from;
    const auto senses = evo::sense(sensor, neighbors, {}, {}, &heard_from);
    // Loudness is the call times the nearness within hearing: 0.2 * (1 - 2/12) and 1 * (1 - 9/12).
    CHECK(senses[evo::senses::heard_loud] == doctest::Approx(0.25f));
    CHECK(senses[evo::senses::heard_forward] == doctest::Approx(0));
    CHECK(senses[evo::senses::heard_left] == doctest::Approx(1));
    CHECK(heard_from == 2u);
    // Out of sight, the loud caller counts in no neighbor sector.
    for (const std::size_t sector : {1u, 2u})
        CHECK(senses[evo::senses::neighbors + sector] == 0);
    // Without the loud one, the quiet one ahead is heard; with no caller, nothing is.
    const auto quiet = evo::sense(sensor, std::span(neighbors).first(1), {}, {}, &heard_from);
    CHECK(quiet[evo::senses::heard_forward] == doctest::Approx(1));
    CHECK(quiet[evo::senses::heard_loud] == doctest::Approx(0.2f * (1 - 2.f / 12)));
    CHECK(heard_from == 1u);
    const auto silent = evo::sense(sensor, std::span(neighbors).last(1), {}, {}, &heard_from);
    CHECK(silent[evo::senses::heard_loud] == 0);
    CHECK(silent[evo::senses::heard_forward] == 0);
    CHECK_FALSE(heard_from.has_value());
}

TEST_CASE("an obstacle counts in the sector of its nearest point") {
    evo::Sensor sensor;
    sensor.facing = {0, 1};
    // A long wall to the right of a sensor that faces up, its face 2 units from the center.
    const std::array<Vec2, 4> corners{Vec2{2, -50}, {3, -50}, {3, 50}, {2, 50}};
    const std::vector<kinetra::ConvexShape> obstacles{kinetra::convex_hull(corners)};
    const auto senses = evo::sense(sensor, {}, obstacles);
    const float right = senses[evo::senses::obstacles + 6] + senses[evo::senses::obstacles + 5];
    CHECK(right == doctest::Approx(1 - 1.5f / 6));
    for (const std::size_t sector : {0u, 1u, 2u, 3u, 4u, 7u})
        CHECK(senses[evo::senses::obstacles + sector] == 0);
    for (std::size_t sector = 0; sector < 8; ++sector)
        CHECK(senses[evo::senses::neighbors + sector] == 0);
}

TEST_CASE("the senses are the same in a scene that is turned and moved as a whole") {
    const auto scene = [](Vec2 origin, Vec2 facing) {
        const auto place = [&](Vec2 local) { return origin + evo::to_world(local, facing); };
        evo::Sensor sensor;
        sensor.position = origin;
        sensor.facing = facing;
        sensor.velocity = facing * 2;
        sensor.max_speed = 4;
        sensor.attractor = place({3, 2});
        const std::vector<evo::Neighbor> neighbors{{place({2, -3}), 0.5f}, {place({-4, 1}), 0.7f}};
        const std::array<Vec2, 3> rock{place({1, 4}), place({2, 5}), place({0, 5})};
        const std::vector<kinetra::ConvexShape> obstacles{kinetra::convex_hull(rock)};
        return evo::sense(sensor, neighbors, obstacles);
    };
    const auto plain = scene({}, {1, 0}), turned = scene({40, -7}, {-0.6f, 0.8f});
    for (std::size_t slot = 0; slot < evo::senses::count; ++slot)
        CHECK(turned[slot] == doctest::Approx(plain[slot]).epsilon(1e-4));
}
