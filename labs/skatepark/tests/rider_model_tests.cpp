#include "ride_helpers.h"

#include "skatepark/look.h"
#include "skatepark/presentation/park_model.h"
#include "skatepark/presentation/rider_model.h"
#include "skatepark/presentation/skateboard.h"
#include "skatepark/rider_pose.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <limits>
#include <optional>
#include <set>
#include <vector>

using kinetra::Vec3;
using skatepark::Joint;
using skatepark::Stance;

namespace {

using Pieces = std::vector<kinetra::LitPiece>;

struct Triangle {
    Vec3 a, b, c;
};

Vec3 corner_of(const kinetra::LitPiece &piece, std::size_t index) {
    const auto &mesh = piece.mesh->mesh();
    return kinetra::to_world(piece.pose, mesh.vertices[mesh.indices[index]].position);
}

std::vector<Triangle> triangles(const Pieces &pieces) {
    std::vector<Triangle> all;
    for (const auto &piece : pieces)
        for (std::size_t i = 0; i < piece.mesh->mesh().indices.size(); i += 3)
            all.push_back({corner_of(piece, i), corner_of(piece, i + 1), corner_of(piece, i + 2)});
    return all;
}

float seen_from(const std::vector<Triangle> &skin, Vec3 from, Vec3 way) {
    float farthest = 0;
    for (const auto &[a, b, c] : skin) {
        const Vec3 one = b - a, two = c - a, side = kinetra::cross(way, two);
        const float volume = kinetra::dot(one, side);
        if (std::abs(volume) < 1e-12f)
            continue;
        const Vec3 off = from - a, other = kinetra::cross(off, one);
        const float u = kinetra::dot(off, side) / volume, v = kinetra::dot(way, other) / volume;
        if (u >= 0 && v >= 0 && u + v <= 1)
            farthest = std::max(farthest, kinetra::dot(two, other) / volume);
    }
    return farthest;
}

float away_from_bones(const skatepark::RiderPose &pose, Vec3 point) {
    float nearest = std::numeric_limits<float>::infinity();
    const auto bone = [&](Joint first, Joint second, float radius) {
        const Vec3 from = pose.at(first), along = pose.at(second) - from;
        const float share =
            std::clamp(kinetra::dot(point - from, along) / kinetra::dot(along, along), 0.f, 1.f);
        nearest = std::min(nearest, kinetra::length(point - from - along * share) - radius);
    };
    for (const auto &limb : skatepark::limbs)
        bone(limb.from, limb.to, std::max(limb.from_radius, limb.to_radius));
    bone(Joint::left_shoulder, Joint::right_shoulder, 0.055f);
    bone(Joint::left_hip, Joint::right_hip, 0.085f);
    return nearest;
}

bool shin(Joint from) {
    return from == Joint::left_knee || from == Joint::right_knee;
}

void check_drawn(const skatepark::RiderModel &model, const skatepark::RiderPose &pose) {
    for (const auto &limb : skatepark::limbs) {
        CAPTURE(static_cast<int>(limb.from));
        const Vec3 from = pose.at(limb.from), to = pose.at(limb.to);
        const Vec3 aside = kinetra::any_perpendicular(to - from);
        const Vec3 across = kinetra::normalized(kinetra::cross(to - from, aside));
        Pieces near;
        model.show(pose, 1, near);
        std::erase_if(near, [&](const auto &piece) {
            const bool torso = limb.from == Joint::pelvis || limb.from == Joint::chest;
            const Joint origin = torso                      ? Joint::chest
                                 : limb.from == Joint::neck ? Joint::head
                                 : shin(limb.from)          ? limb.to
                                                            : limb.from;
            const bool foot = limb.from == Joint::left_ankle || limb.from == Joint::right_ankle;
            return kinetra::length(piece.pose.position - pose.at(origin)) > 1e-4f ||
                   (foot && piece.surface.color.g != skatepark::look::shoes.g);
        });
        const auto skin = triangles(near);
        REQUIRE_FALSE(skin.empty());
        const Vec3 middle = kinetra::lerp(from, to, 0.5f);
        const float thin = std::min(limb.from_radius, limb.to_radius),
                    thick = std::max(limb.from_radius, limb.to_radius);
        for (const Vec3 way : {aside, -aside, across, -across}) {
            const float surface = seen_from(skin, middle, way);
            CHECK(surface > 0.6f * thin);
            CHECK(surface < thick + 0.12f);
        }
    }
    Pieces pieces;
    model.show(pose, 1, pieces);
    float farthest = 0;
    for (const auto &piece : pieces)
        for (std::size_t i = 0; i < piece.mesh->mesh().indices.size(); ++i)
            farthest = std::max(farthest, away_from_bones(pose, corner_of(piece, i)));
    CHECK(farthest < 0.08f);
}

struct Figured {
    explicit Figured(const skatepark::Park &park = {skatepark::testing::ground()})
        : ride(park), figure(ride.place.scene, ride.rider.state()) {}

    void go(float seconds, const skatepark::RideControls &controls = {},
            const skatepark::RiderMoves &moves = {}) {
        for (float at = 0; at < seconds; at += skatepark::feel::tick_seconds) {
            ride.rider.step(ride.place.scene, controls);
            figure.step(ride.place.scene, ride.rider.state(), moves);
        }
    }

    skatepark::testing::Ride ride;
    skatepark::RiderFigure figure;
};

}

TEST_CASE("Every limb is drawn around its joints: standing, crouching, leaning, pushing, reaching, fallen") {
    const skatepark::RiderModel model;
    Figured rider(
        {skatepark::testing::ground(),
         {.kind = skatepark::PartKind::platform,
          .place = {12, 0},
          .sizes = {
              {skatepark::Size::length, 2}, {skatepark::Size::width, 40}, {skatepark::Size::height, 2}}}});
    check_drawn(model, rider.figure.pose());
    rider.go(0.3f, {.direction = {0, 1}});
    check_drawn(model, rider.figure.pose());
    rider.go(0.4f, {.direction = {1, 0}});
    check_drawn(model, rider.figure.pose());
    rider.go(0.4f, {.pop = true});
    REQUIRE(rider.ride.rider.state().stance == Stance::crouching);
    check_drawn(model, rider.figure.pose());
    for (const auto grab : {skatepark::Grab::nose, skatepark::Grab::heels}) {
        rider.go(0.3f, {.pop = true}, {.grab = grab});
        check_drawn(model, rider.figure.pose());
    }
    rider.ride.roll(8);
    for (int i = 0; i < 100 && rider.ride.rider.state().stance != Stance::fallen; ++i)
        rider.go(0.1f, {.direction = {0, 1}});
    REQUIRE(rider.ride.rider.state().stance == Stance::fallen);
    rider.go(0.5f);
    check_drawn(model, rider.figure.pose());
}

TEST_CASE("The soles of both shoes rest flat on the deck, regular and goofy") {
    const skatepark::RiderModel model;
    const auto place = skatepark::park_scene({skatepark::testing::ground()});
    const skatepark::Rider rider(place.scene, {});
    const auto board = rider.state().board.pose();
    for (const auto footing : {skatepark::Footing::regular, skatepark::Footing::goofy}) {
        const skatepark::RiderFigure figure(place.scene, rider.state(), footing);
        for (const bool left : {true, false}) {
            const float deck = skatepark::ankle_on_board(footing, left).z - skatepark::body::ankle_height;
            Pieces pieces;
            model.show(figure.pose(), 1, pieces);
            const auto ankle = figure.pose().at(left ? Joint::left_ankle : Joint::right_ankle);
            std::erase_if(pieces, [&](const auto &piece) {
                return piece.surface.color.g != skatepark::look::shoes.g ||
                       kinetra::length(piece.pose.position - ankle) > 1e-4f;
            });
            REQUIRE(pieces.size() == 1);
            int resting = 0;
            for (const auto &vertex : pieces[0].mesh->mesh().vertices) {
                const float height =
                    kinetra::to_local(board, kinetra::to_world(pieces[0].pose, vertex.position)).z;
                CHECK(height > deck - 0.002f);
                resting += height < deck + 0.002f;
            }
            CHECK(resting > 8);
        }
    }
}

TEST_CASE("Between two ticks the rider is drawn between them, and a rider put elsewhere is not smeared") {
    Figured rider;
    const auto before = rider.figure.pose();
    rider.ride.roll(6);
    rider.go(skatepark::feel::tick_seconds, {.pop = true});
    const auto after = rider.figure.pose();
    REQUIRE(before != after);
    skatepark::RiderMotion motion(before);
    motion.ticked(after);
    const auto apart = [](const skatepark::RiderPose &one, const skatepark::RiderPose &other) {
        float most = 0;
        for (std::size_t joint = 0; joint < skatepark::joint_count; ++joint)
            most = std::max(most, kinetra::length(one.joints[joint] - other.joints[joint]));
        for (const auto &[a, b] : {std::pair{one.pelvis, other.pelvis}, std::pair{one.chest, other.chest},
                                   std::pair{one.head, other.head}, std::pair{one.feet[0], other.feet[0]},
                                   std::pair{one.feet[1], other.feet[1]}})
            most = std::max(most,
                            kinetra::length(kinetra::rotated({1, 1, 1}, a) - kinetra::rotated({1, 1, 1}, b)));
        return most;
    };
    CHECK(apart(motion.seen(0), before) < 1e-4f);
    CHECK(apart(motion.seen(1), after) < 1e-4f);
    const auto middle = motion.seen(0.5f);
    CHECK(middle.at(Joint::pelvis).x ==
          doctest::Approx((before.at(Joint::pelvis).x + after.at(Joint::pelvis).x) / 2));
    motion.put(before);
    for (const float share : {0.f, 0.5f, 1.f})
        CHECK(apart(motion.seen(share), before) < 1e-4f);
}

TEST_CASE("Eight riders on boards in the park keep the frame budget with cast shadows, the oval left out") {
    constexpr int riders = 8;
    constexpr std::size_t most_draws = 40, park_and_sky = 2, most_triangles = 150000,
                          kept_for_the_surroundings = 15000;
    const skatepark::RiderModel model;
    const skatepark::SkateboardModel boards;
    const skatepark::ParkModel park(skatepark::reference_park());
    Figured rider;
    Pieces pieces;
    for (int i = 0; i < riders; ++i) {
        rider.go(0.1f, {.direction = {0, 1}});
        const auto &board = rider.ride.rider.state().board;
        boards.show(skatepark::BoardMotion(board).seen(1), 1, pieces);
        model.show(rider.figure.pose(), 1, pieces);
    }
    std::set<const kinetra::LitMesh *> meshes;
    for (const auto &piece : pieces) {
        CHECK(piece.surface.color.a == 1);
        meshes.insert(piece.mesh.get());
    }
    const std::size_t with_cast_shadows = 2 * (meshes.size() + 1) + park_and_sky;
    CHECK(with_cast_shadows <= most_draws);
    CHECK(park.triangles() + 2 * triangles(pieces).size() < most_triangles - kept_for_the_surroundings);
    Pieces one;
    model.show(rider.figure.pose(), 1, one);
    std::set<const kinetra::LitMesh *> own;
    for (const auto &piece : one)
        own.insert(piece.mesh.get());
    CHECK(own.size() <= 8);
    CHECK(triangles(one).size() < 3000);
}

namespace {

skatepark::Part high_wall() {
    return {
        .kind = skatepark::PartKind::platform,
        .place = {12, 0},
        .sizes = {{skatepark::Size::length, 2}, {skatepark::Size::width, 40}, {skatepark::Size::height, 2}}};
}

float lowest_shoe(const skatepark::RiderModel &model, const skatepark::RiderPose &pose) {
    Pieces pieces;
    model.show(pose, 1, pieces);
    float lowest = std::numeric_limits<float>::infinity();
    for (const auto &piece : pieces)
        if (piece.surface.color.g == skatepark::look::shoes.g)
            for (const auto &vertex : piece.mesh->mesh().vertices)
                lowest = std::min(lowest, kinetra::to_world(piece.pose, vertex.position).z);
    return lowest;
}

constexpr float deepest_shoe = skatepark::body::ankle_radius;

}

TEST_CASE("Showing a rider keeps what the list holds and gives every piece the open sky") {
    const skatepark::RiderModel model;
    Figured rider;
    Pieces pieces;
    model.show(rider.figure.pose(), 0.25f, pieces);
    const Pieces first = pieces;
    REQUIRE_FALSE(first.empty());
    rider.ride.roll(4);
    rider.go(0.5f);
    model.show(rider.figure.pose(), 0.75f, pieces);
    REQUIRE(pieces.size() == 2 * first.size());
    for (std::size_t i = 0; i < first.size(); ++i) {
        CHECK(pieces[i].pose == first[i].pose);
        CHECK(pieces[i].sky == 0.25f);
        CHECK(pieces[i + first.size()].sky == 0.75f);
        CHECK(pieces[i + first.size()].mesh == first[i].mesh);
    }
}

TEST_CASE("Arms and legs that hang straight down or point straight up are drawn along their bones") {
    const skatepark::RiderModel model;
    const Figured rider;
    for (const float way : {-1.f, 1.f}) {
        CAPTURE(way);
        auto pose = rider.figure.pose();
        const auto hang = [&](Joint from, Joint to, float length) {
            pose.joints[static_cast<std::size_t>(to)] = pose.at(from) + Vec3{0, 0, way * length};
        };
        hang(Joint::left_shoulder, Joint::left_elbow, skatepark::body::upper_arm);
        hang(Joint::left_elbow, Joint::left_hand, skatepark::body::lower_arm);
        hang(Joint::right_shoulder, Joint::right_elbow, skatepark::body::upper_arm);
        hang(Joint::right_elbow, Joint::right_hand, skatepark::body::lower_arm);
        hang(Joint::left_hip, Joint::left_knee, skatepark::body::upper_leg);
        hang(Joint::left_knee, Joint::left_ankle, skatepark::body::lower_leg);
        hang(Joint::right_hip, Joint::right_knee, skatepark::body::upper_leg);
        hang(Joint::right_knee, Joint::right_ankle, skatepark::body::lower_leg);
        Pieces pieces;
        model.show(pose, 1, pieces);
        for (const auto &limb : skatepark::limbs) {
            if (limb.from < Joint::left_shoulder || limb.to == Joint::left_toe || limb.to == Joint::right_toe)
                continue;
            CAPTURE(static_cast<int>(limb.from));
            for (const float share : {0.25f, 0.75f}) {
                const Vec3 on_bone = kinetra::lerp(pose.at(limb.from), pose.at(limb.to), share);
                CHECK(seen_from(triangles(pieces), on_bone, {1, 0, 0}) > 0.02f);
                CHECK(seen_from(triangles(pieces), on_bone, {-1, 0, 0}) > 0.02f);
            }
        }
    }
}

TEST_CASE("A turn written the other way around does not spin the rider between two ticks") {
    const Figured rider;
    const auto pose = rider.figure.pose();
    auto other = pose;
    for (auto *turn : {&other.pelvis, &other.chest, &other.head, &other.feet[0], &other.feet[1]})
        *turn = -*turn;
    skatepark::RiderMotion motion(pose);
    motion.ticked(other);
    const auto same = [](kinetra::Quaternion one, kinetra::Quaternion two) {
        return kinetra::length(kinetra::rotated({1, 2, 3}, one) - kinetra::rotated({1, 2, 3}, two)) < 1e-4f;
    };
    for (const float share : {0.f, 0.3f, 0.5f, 1.f}) {
        CAPTURE(share);
        const auto seen = motion.seen(share);
        CHECK(same(seen.pelvis, pose.pelvis));
        CHECK(same(seen.chest, pose.chest));
        CHECK(same(seen.head, pose.head));
        CHECK(same(seen.feet[0], pose.feet[0]));
        CHECK(same(seen.feet[1], pose.feet[1]));
    }
}

TEST_CASE("The peak of the helmet points where the rider looks, regular and goofy, forward and backwards") {
    const skatepark::RiderModel model;
    for (const auto footing : {skatepark::Footing::regular, skatepark::Footing::goofy})
        for (const float way : {1.f, -1.f}) {
            CAPTURE(way);
            skatepark::testing::Ride ride({skatepark::testing::ground()});
            ride.roll(4 * way);
            skatepark::RiderFigure figure(ride.place.scene, ride.rider.state(), footing);
            for (int tick = 0; tick < skatepark::feel::ticks_per_second / 2; ++tick) {
                ride.rider.step(ride.place.scene, {});
                figure.step(ride.place.scene, ride.rider.state());
            }
            REQUIRE(ride.rider.state().travel == way);
            Pieces pieces;
            model.show(figure.pose(), 1, pieces);
            const Vec3 head = figure.pose().at(Joint::head);
            Vec3 peak = head;
            for (const auto &piece : pieces)
                if (piece.surface.color.g == skatepark::look::helmet.g)
                    for (const auto &vertex : piece.mesh->mesh().vertices) {
                        const Vec3 at = kinetra::to_world(piece.pose, vertex.position);
                        if (kinetra::length(kinetra::Vec2{at.x - head.x, at.y - head.y}) >
                            kinetra::length(kinetra::Vec2{peak.x - head.x, peak.y - head.y}))
                            peak = at;
                    }
            CHECK((peak.x - head.x) * way > 0.1f);
        }
}

TEST_CASE("The shoe that pushes stays out of the ground, straight on and while steering to either side") {
    const skatepark::RiderModel model;
    for (const float side : {0.f, -1.f, 1.f}) {
        CAPTURE(side);
        Figured rider;
        rider.ride.roll(4);
        float lowest = 1;
        for (int tick = 0; tick < skatepark::feel::ticks_per_second; ++tick) {
            rider.go(skatepark::feel::tick_seconds, {.direction = {side, 1}});
            lowest = std::min(lowest, lowest_shoe(model, rider.figure.pose()));
        }
        REQUIRE(rider.ride.rider.state().stance == Stance::riding);
        CHECK(lowest > -deepest_shoe);
    }
}

TEST_CASE(
    "The shoes of a rider who falls against a wall stay out of the ground, all the way down and up again") {
    const skatepark::RiderModel model;
    for (const float speed : {6.f, 7.f, 8.f}) {
        CAPTURE(speed);
        Figured rider({skatepark::testing::ground(), high_wall()});
        rider.ride.roll(speed);
        for (int i = 0; i < 1200 && rider.ride.rider.state().stance != Stance::fallen; ++i)
            rider.go(skatepark::feel::tick_seconds, {.direction = {0, 1}});
        REQUIRE(rider.ride.rider.state().stance == Stance::fallen);
        float lowest = 1;
        int under = 0;
        while (rider.ride.rider.state().stance == Stance::fallen) {
            const float shoe = lowest_shoe(model, rider.figure.pose());
            lowest = std::min(lowest, shoe);
            under += shoe <= -deepest_shoe;
            rider.go(skatepark::feel::tick_seconds);
        }
        CAPTURE(under);
        CHECK(lowest > -deepest_shoe);
        for (int tick = 0; tick < skatepark::feel::ticks_per_second; ++tick) {
            lowest = std::min(lowest, lowest_shoe(model, rider.figure.pose()));
            rider.go(skatepark::feel::tick_seconds);
        }
        REQUIRE(rider.figure.pose().left_foot_on_board);
        REQUIRE(rider.figure.pose().right_foot_on_board);
        CHECK(lowest > -deepest_shoe);
    }
}

TEST_CASE("The rider fills the view of an eye inside or against the body, not of one an arm away") {
    const Figured rider;
    const auto &pose = rider.figure.pose();
    for (const auto &limb : skatepark::limbs)
        CHECK(
            skatepark::rider_fills_the_view(kinetra::lerp(pose.at(limb.from), pose.at(limb.to), 0.5f), pose));
    CHECK(skatepark::rider_fills_the_view(pose.at(Joint::chest) + Vec3{0, 0, 0.15f}, pose));
    CHECK_FALSE(skatepark::rider_fills_the_view(pose.at(Joint::head) + Vec3{0, 0, 0.6f}, pose));
    CHECK_FALSE(skatepark::rider_fills_the_view(pose.at(Joint::pelvis) + Vec3{-1.2f, 0, 0}, pose));
}
