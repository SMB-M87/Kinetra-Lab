#include "ride_helpers.h"
#include "skatepark/rider_pose.h"

#include <kinetra/simulation/random.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <initializer_list>
#include <numbers>
#include <random>
#include <utility>
#include <vector>

using namespace skatepark;
using namespace skatepark::testing;
using kinetra::Vec3;

namespace {

constexpr RideControls up{.direction = {0, 1}}, down{.direction = {0, -1}}, left{.direction = {-1, 0}},
    right{.direction = {1, 0}}, popping{.pop = true};
constexpr std::array footings{Footing::regular, Footing::goofy};
constexpr std::array grabs{Grab::nose, Grab::tail, Grab::toes, Grab::heels};
constexpr float biggest_move = 0.2f, elbow_in_front = 0.08f;

Part wall() {
    return {.kind = PartKind::platform,
            .place = {4, 0},
            .sizes = {{Size::length, 2}, {Size::width, 10}, {Size::height, 2}}};
}
Part bank() {
    return {.kind = PartKind::bank,
            .place = {6, 0},
            .turn = 4,
            .sizes = {{Size::length, 3}, {Size::width, 6}, {Size::height, 1.2f}, {Size::deck, 2}}};
}

constexpr float rail_height = 0.4f;

Part rail() {
    return {.kind = PartKind::square_rail,
            .sizes = {{Size::length, 12}, {Size::width, 0.06f}, {Size::height, rail_height}}};
}

struct Watched {
    explicit Watched(const Park &park, Footing footing = Footing::regular, float speed = 0,
                     const Spot &start = {})
        : ride(park, start), figure((ride.roll(speed), ride.place.scene), ride.rider.state(), footing) {}

    template <class Check>
    void go(float seconds, const RideControls &controls, const RiderMoves &moves, Check check) {
        const long steps = std::lround(seconds * static_cast<float>(feel::ticks_per_second));
        for (long i = 0; i < steps; ++i) {
            ride.rider.step(ride.place.scene, controls);
            figure.step(ride.place.scene, ride.rider.state(), moves);
            check();
        }
    }
    void go(float seconds, const RideControls &controls = {}, const RiderMoves &moves = {}) {
        go(seconds, controls, moves, [] {});
    }
    void fall() {
        for (int i = 0; i < 600 && state().stance != Stance::fallen; ++i)
            go(feel::tick_seconds);
        REQUIRE(state().stance == Stance::fallen);
    }
    const RiderState &state() const { return ride.rider.state(); }
    const RiderPose &pose() const { return figure.pose(); }
    kinetra::Pose board() const { return state().board.pose(); }

    Ride ride;
    RiderFigure figure;
};

void fly_at(Watched &watched, Footing footing, Vec3 place, float speed) {
    auto state = watched.state();
    state.board = kinetra::rolling_state_at({place, {}}, {0, 0, feel::stand});
    state.board.velocity = {speed, 0, 0};
    state.air_seconds = 0.2f;
    state.travel = speed < 0 ? -1.f : 1.f;
    watched.ride.rider.state(state);
    watched.figure = RiderFigure(watched.ride.place.scene, watched.state(), footing);
}

Vec3 local(const Watched &watched, Joint joint) {
    return kinetra::to_local(watched.board(), watched.pose().at(joint));
}

float gap(Vec3 a, Vec3 b) {
    return kinetra::length(a - b);
}

Joint next(Joint joint, int step) {
    return static_cast<Joint>(static_cast<int>(joint) + step);
}

Vec3 out_of_line(const RiderPose &pose, Joint first) {
    const Vec3 a = pose.at(first), b = pose.at(next(first, 1)), c = pose.at(next(first, 2));
    const Vec3 along = kinetra::normalized(c - a);
    return b - a - along * dot(b - a, along);
}

void check_body(const RiderPose &pose) {
    float worst = 0;
    const auto bone = [&](Joint a, Joint b, float length) {
        worst = std::max(worst, std::abs(gap(pose.at(a), pose.at(b)) - length));
    };
    bone(Joint::pelvis, Joint::chest, body::spine);
    bone(Joint::chest, Joint::neck, body::neck);
    bone(Joint::neck, Joint::head, body::head);
    for (const auto shoulder : {Joint::left_shoulder, Joint::right_shoulder}) {
        bone(Joint::chest, shoulder, body::shoulder_width);
        bone(shoulder, next(shoulder, 1), body::upper_arm);
        bone(next(shoulder, 1), next(shoulder, 2), body::lower_arm);
    }
    for (const auto hip : {Joint::left_hip, Joint::right_hip}) {
        bone(Joint::pelvis, hip, body::hip_width);
        bone(hip, next(hip, 1), body::upper_leg);
        bone(next(hip, 1), next(hip, 2), body::lower_leg);
    }
    CHECK(worst < 2e-3f);
    const Vec3 hips_left = kinetra::rotated({0, 1, 0}, pose.pelvis);
    for (const auto hip : {Joint::left_hip, Joint::right_hip}) {
        const Vec3 knee = pose.at(next(hip, 1));
        const Vec3 thigh = knee - pose.at(hip), shin = pose.at(next(hip, 2)) - knee;
        CHECK(dot(cross(thigh, shin), hips_left) > -1e-3f);
    }
    const Vec3 chest_front = kinetra::rotated({1, 0, 0}, pose.chest);
    for (const auto shoulder : {Joint::left_shoulder, Joint::right_shoulder})
        if (dot(pose.at(next(shoulder, 2)) - pose.at(shoulder), chest_front) > 0)
            CHECK(dot(out_of_line(pose, shoulder), chest_front) < elbow_in_front);
}

void check_feet(const Watched &watched, Footing footing) {
    if (watched.pose().left_foot_on_board)
        CHECK(gap(local(watched, Joint::left_ankle), ankle_on_board(footing, true)) < 2e-3f);
    if (watched.pose().right_foot_on_board)
        CHECK(gap(local(watched, Joint::right_ankle), ankle_on_board(footing, false)) < 2e-3f);
}

bool both_feet(const RiderPose &pose) {
    return pose.left_foot_on_board && pose.right_foot_on_board;
}

float distance_to(const kinetra::SolidScene &scene, Vec3 point) {
    const auto nearest = scene.nearest(point);
    return nearest ? nearest->surface.distance : 1000;
}

void check_lying(const Watched &watched) {
    const auto &scene = watched.ride.place.scene;
    for (const auto joint : {Joint::pelvis, Joint::head, Joint::left_ankle, Joint::right_ankle,
                             Joint::left_hand, Joint::right_hand}) {
        const float distance = distance_to(scene, watched.pose().at(joint));
        CAPTURE(static_cast<int>(joint));
        CHECK(distance > 0.02f);
        CHECK(distance < 0.2f);
    }
}

struct Moves {
    explicit Moves(const Watched &watched) : watched_(&watched) { remember(); }

    void check() {
        const auto &state = watched_->state();
        const bool put_back = fallen_ && state.stance != Stance::fallen;
        if (!put_back)
            for (std::size_t i = 0; i < joint_count; ++i)
                biggest = std::max(biggest, gap(watched_->pose().joints[i], joints_[i]) -
                                                gap(state.board.position, weight_));
        remember();
    }
    float biggest{};

  private:
    void remember() {
        joints_ = watched_->pose().joints;
        weight_ = watched_->state().board.position;
        fallen_ = watched_->state().stance == Stance::fallen;
    }
    const Watched *watched_;
    std::array<Vec3, joint_count> joints_{};
    Vec3 weight_{};
    bool fallen_{};
};

}

TEST_CASE("A standing rider has both feet on the board, stands sideways and looks where the board goes") {
    for (const auto footing : footings) {
        Watched watched({ground()}, footing);
        watched.go(1);
        CHECK(both_feet(watched.pose()));
        check_feet(watched, footing);
        check_body(watched.pose());
        const float leads = local(watched, Joint::left_ankle).x - local(watched, Joint::right_ankle).x;
        CHECK((leads > 0) == (footing == Footing::regular));
        CHECK(std::abs(kinetra::rotated({1, 0, 0}, watched.pose().pelvis).x) < 0.5f);
        CHECK(kinetra::rotated({1, 0, 0}, watched.pose().head).x > 0.8f);
        CHECK(watched.pose().at(Joint::head).z > 1.4f);
        CHECK(watched.pose().at(Joint::left_toe).z > watched.board().position.z);
    }
}

TEST_CASE("Holding POP bends the knees, letting go stretches the rider and lifts the arms") {
    Watched watched({ground()}, Footing::regular, 4);
    watched.go(0.5f);
    const float standing = local(watched, Joint::head).z;
    watched.go(0.6f, popping);
    REQUIRE(watched.state().stance == Stance::crouching);
    CHECK(local(watched, Joint::head).z < standing - 0.3f);
    const float hand = local(watched, Joint::left_hand).z;
    float highest = 0, highest_hand = 0;
    watched.go(0.3f, {}, {}, [&] {
        highest = std::max(highest, local(watched, Joint::head).z);
        highest_hand = std::max(highest_hand, local(watched, Joint::left_hand).z);
        check_feet(watched, Footing::regular);
        CHECK(both_feet(watched.pose()));
    });
    CHECK(highest > standing + 0.05f);
    CHECK(highest_hand > hand + 0.5f);
}

TEST_CASE("A push takes the foot at the back to the ground and brings it back, the front foot stays") {
    for (const auto footing : footings) {
        Watched watched({ground()}, footing);
        watched.go(0.6f);
        const bool regular = footing == Footing::regular;
        const auto stroking = regular ? Joint::right_ankle : Joint::left_ankle;
        float lowest = 10, furthest_back = 10;
        watched.go(feel::push_seconds + 0.1f, up, {}, [&] {
            const auto &pose = watched.pose();
            CHECK((regular ? pose.left_foot_on_board : pose.right_foot_on_board));
            lowest = std::min(lowest, pose.at(stroking).z);
            furthest_back = std::min(furthest_back, local(watched, stroking).x);
            check_feet(watched, footing);
            check_body(pose);
        });
        CHECK(std::abs(lowest - body::ankle_height) < 0.01f);
        CHECK(furthest_back < -0.4f);
        watched.go(0.2f);
        CHECK(both_feet(watched.pose()));
    }
}

TEST_CASE("A push that is broken off brings the foot back without a jump, and the next one starts in time") {
    Watched watched({ground()});
    watched.go(0.6f);
    Moves moves(watched);
    const auto look = [&] { moves.check(); };
    watched.go(0.3f, up, {}, look);
    CHECK_FALSE(both_feet(watched.pose()));
    watched.go(feel::tick_seconds, down, {}, look);
    float lowest = 1;
    watched.go(0.1f, up, {}, look);
    watched.go(0.3f, up, {}, [&] {
        look();
        lowest = std::min(lowest, watched.pose().at(Joint::right_ankle).z);
    });
    CHECK(std::abs(lowest - body::ankle_height) < 0.01f);
    CHECK_FALSE(both_feet(watched.pose()));
    watched.go(0.05f, down, {}, look);
    watched.go(0.1f, down, {}, look);
    CHECK(both_feet(watched.pose()));
    CHECK(moves.biggest < biggest_move);
}

TEST_CASE("A rider at top speed does not push in the air of the board") {
    Watched watched({ground()}, Footing::regular, feel::push_top_speed + 2);
    watched.go(0.8f, up, {}, [&] { CHECK(both_feet(watched.pose())); });
}

TEST_CASE("A hand reaches the board for every grab, forward and backwards, and lets go again") {
    for (const auto footing : footings)
        for (const float travel : {1.f, -1.f})
            for (const auto grab : grabs) {
                CAPTURE(static_cast<int>(grab));
                Watched watched({ground()}, footing, 3 * travel);
                watched.go(0.5f);
                const float before =
                    std::min(local(watched, Joint::left_hand).z, local(watched, Joint::right_hand).z);
                CHECK(before > 0.4f);
                watched.go(0.8f, {}, {.grab = grab});
                const Vec3 place = grab_place(footing, travel, grab);
                const float nearest = std::min(gap(local(watched, Joint::left_hand), place),
                                               gap(local(watched, Joint::right_hand), place));
                CHECK(nearest < 0.01f);
                CHECK(both_feet(watched.pose()));
                check_feet(watched, footing);
                check_body(watched.pose());
                if (grab == Grab::nose)
                    CHECK(place.x * travel > 0.3f);
                if (grab == Grab::tail)
                    CHECK(place.x * travel < -0.3f);
                watched.go(0.8f);
                CHECK(std::min(local(watched, Joint::left_hand).z, local(watched, Joint::right_hand).z) >
                      before - 0.05f);
            }
}

TEST_CASE("Free feet leave the board together and come back onto it") {
    Watched watched({ground()});
    watched.go(0.3f);
    watched.go(0.5f, {}, {.feet_free = true});
    CHECK_FALSE(watched.pose().left_foot_on_board);
    CHECK_FALSE(watched.pose().right_foot_on_board);
    CHECK(local(watched, Joint::left_ankle).z > ankle_on_board(Footing::regular, true).z + 0.1f);
    check_body(watched.pose());
    watched.go(0.8f);
    CHECK(both_feet(watched.pose()));
}

TEST_CASE("A rider who grinds along a rail spreads the arms and keeps both feet on the board") {
    for (const auto footing : footings)
        for (const float speed : {4.f, -4.f}) {
            CAPTURE(static_cast<int>(footing));
            CAPTURE(speed);
            const auto width = [](const Watched &watched) {
                return gap(local(watched, Joint::left_hand), local(watched, Joint::right_hand));
            };
            Watched rolling({ground()}, footing, speed);
            rolling.go(0.5f);

            Watched watched({ground(), rail()}, footing);
            fly_at(watched, footing, {speed < 0 ? 5.f : -5.f, 0, rail_height + 0.1f}, speed);
            Moves moves(watched);
            const auto check = [&] {
                moves.check();
                check_body(watched.pose());
                check_feet(watched, footing);
                CHECK(both_feet(watched.pose()));
            };
            watched.go(0.8f, {}, {}, check);
            REQUIRE(watched.ride.rider.grinding());
            CHECK(width(watched) > width(rolling) + 0.1f);
            watched.go(0.3f, popping, {}, check);
            REQUIRE(watched.ride.rider.grinding());
            watched.go(0.3f, right, {}, check);
            CHECK_FALSE(watched.ride.rider.grinding());
            CHECK(watched.state().stance != Stance::fallen);
            CHECK(moves.biggest < biggest_move);
        }
}

TEST_CASE(
    "The tricks of a ride move the rider without a jump: a grab holds the board, a flip frees the feet") {
    struct Asked {
        kinetra::Vec2 direction;
        Trick trick;
    };
    for (const auto footing : footings)
        for (const float speed : {4.f, -4.f})
            for (const auto &[direction, trick] :
                 {Asked{{-1, 0}, Trick::kickflip}, Asked{{1, 0}, Trick::heelflip},
                  Asked{{0, -1}, Trick::shove_it}, Asked{{0, 1}, Trick::grab}}) {
                CAPTURE(static_cast<int>(footing));
                CAPTURE(speed);
                CAPTURE(static_cast<int>(trick));
                Watched watched({ground()}, footing);
                fly_at(watched, footing, {0, 0, 2.5f}, speed);
                Moves moves(watched);
                const RideControls controls{.direction = direction, .trick = true};
                float nearest = 1;
                bool left_the_board = false;
                for (int i = 0; i < feel::ticks_per_second / 2; ++i) {
                    const auto &tricks = watched.state().tricks;
                    const bool holds = tricks.holds_the_board();
                    const bool flips = tricks.now.kind != Trick::none && !holds;
                    watched.go(feel::tick_seconds, controls,
                               {.grab = holds ? Grab::toes : Grab::none, .feet_free = flips}, [&] {
                                   moves.check();
                                   check_body(watched.pose());
                                   check_feet(watched, footing);
                               });
                    CHECK(watched.state().tricks.now.kind == trick);
                    const Vec3 place = grab_place(footing, watched.state().travel, Grab::toes);
                    nearest = std::min({nearest, gap(local(watched, Joint::left_hand), place),
                                        gap(local(watched, Joint::right_hand), place)});
                    left_the_board = left_the_board || !both_feet(watched.pose());
                }
                CHECK((nearest < 0.01f) == (trick == Trick::grab));
                CHECK(left_the_board == (trick != Trick::grab));
                watched.go(1);
                CHECK(watched.state().stance == Stance::riding);
                CHECK(both_feet(watched.pose()));
                CHECK(moves.biggest < biggest_move);
            }
}

TEST_CASE("What the tricks ask of the body: a hand for a grab, free feet until a flip is done") {
    RiderState ride;
    const auto asks = [&ride](Trick trick, float seconds, bool same_press) {
        ride.tricks.now = {trick};
        ride.tricks.seconds = seconds;
        ride.tricks.same_press = same_press;
        const auto moves = moves_of(ride);
        return std::pair{moves.grab != Grab::none, moves.feet_free};
    };
    CHECK(asks(Trick::none, 0, false) == std::pair{false, false});
    CHECK(asks(Trick::grab, 0.1f, true) == std::pair{true, false});
    CHECK(asks(Trick::grab, 0.1f, false) == std::pair{false, false});
    for (const auto flip : {Trick::kickflip, Trick::heelflip, Trick::shove_it}) {
        CHECK(asks(flip, feel::flip_seconds / 2, true) == std::pair{false, true});
        CHECK(asks(flip, feel::flip_seconds, true) == std::pair{false, false});
    }
}

TEST_CASE("A flip that is missed and a grab that has landed ask nothing more of the body") {
    const auto in_a_trick = [](float height, const RideControls &controls) {
        Ride ride({ground()});
        auto state = ride.rider.state();
        state.board.position.z += height;
        state.air_seconds = 0.2f;
        ride.rider.state(state);
        ride.go(feel::tick_seconds, controls);
        return ride;
    };
    auto flip = in_a_trick(0.25f, {.direction = {-1, 0}, .trick = true});
    REQUIRE(flip.rider.state().tricks.now.kind == Trick::kickflip);
    CHECK(moves_of(flip.rider.state()).feet_free);
    for (int i = 0; i < 240 && flip.rider.state().stance != Stance::fallen; ++i)
        flip.go(feel::tick_seconds);
    REQUIRE(flip.rider.state().stance == Stance::fallen);
    CHECK_FALSE(moves_of(flip.rider.state()).feet_free);
    CHECK(moves_of(flip.rider.state()).grab == Grab::none);

    constexpr RideControls holding{.direction = {0, 1}, .trick = true};
    auto grab = in_a_trick(1, holding);
    REQUIRE(grab.rider.state().tricks.now.kind == Trick::grab);
    CHECK(moves_of(grab.rider.state()).grab != Grab::none);
    CHECK_FALSE(moves_of(grab.rider.state()).feet_free);
    grab.go(1.5f, holding);
    REQUIRE(grab.rider.state().stance == Stance::riding);
    REQUIRE_FALSE(grab.rider.airborne());
    CHECK(moves_of(grab.rider.state()).grab == Grab::none);
}

TEST_CASE("Steering to the toes brings the hips over the toes, to the heels over the heels") {
    for (const auto footing : footings) {
        const auto hips_to_the_front = [&](const RideControls &controls) {
            Watched watched({ground()}, footing, 5);
            watched.go(0.5f, controls);
            const float hips = local(watched, Joint::pelvis).y;
            return footing == Footing::regular ? -hips : hips;
        };
        const auto &toes = footing == Footing::regular ? right : left;
        const auto &heels = footing == Footing::regular ? left : right;
        CHECK(hips_to_the_front(toes) > hips_to_the_front({}) + 0.01f);
        CHECK(hips_to_the_front(heels) < hips_to_the_front({}) - 0.01f);
    }
}

TEST_CASE("A goofy rider is the mirror image of a regular one") {
    const auto mirrored = [](Joint joint) {
        const int index = static_cast<int>(joint);
        if (joint >= Joint::left_hip)
            return static_cast<Joint>(joint < Joint::right_hip ? index + 4 : index - 4);
        if (joint >= Joint::left_shoulder)
            return static_cast<Joint>(joint < Joint::right_shoulder ? index + 3 : index - 3);
        return joint;
    };
    Watched regular({ground()}, Footing::regular), goofy({ground()}, Footing::goofy);
    const auto compare = [&] {
        for (std::size_t i = 0; i < joint_count; ++i) {
            const auto joint = static_cast<Joint>(i);
            const Vec3 a = regular.pose().at(joint), b = goofy.pose().at(mirrored(joint));
            CHECK(gap({a.x, -a.y, a.z}, b) < 0.01f);
        }
    };
    const auto both = [&](float seconds, const RideControls &controls, Grab grab = Grab::none) {
        auto other = controls;
        other.direction.x = -other.direction.x;
        regular.go(seconds, controls, {.grab = grab});
        goofy.go(seconds, other, {.grab = grab});
        compare();
    };
    both(0.8f, up);
    both(0.3f, left);
    both(0.3f, right);
    both(0.4f, popping);
    both(0.4f, {}, Grab::toes);
}

TEST_CASE("Rolling backwards, a regular rider stands as a goofy one who rolls forward") {
    Watched backwards({ground()}, Footing::regular, -4), forward({ground()}, Footing::goofy, 4);
    backwards.go(1);
    forward.go(1);
    for (std::size_t i = 0; i < joint_count; ++i) {
        const auto joint = static_cast<Joint>(i);
        const Vec3 a = local(backwards, joint), b = local(forward, joint);
        CHECK(gap({-a.x, -a.y, a.z}, b) < 0.01f);
    }
}

TEST_CASE("A fall ends lying on the ground, and getting up ends on the board") {
    for (const auto footing : footings) {
        Watched watched({ground(), wall()}, footing, 7);
        Moves moves(watched);
        watched.fall();
        watched.go(1, {}, {}, [&] {
            moves.check();
            check_body(watched.pose());
        });
        REQUIRE(watched.state().stance == Stance::fallen);
        check_lying(watched);
        CHECK_FALSE(watched.pose().left_foot_on_board);
        CHECK_FALSE(watched.pose().right_foot_on_board);
        while (watched.state().stance == Stance::fallen)
            watched.go(feel::tick_seconds);
        check_lying(watched);
        watched.go(0.7f, {}, {}, [&] {
            moves.check();
            check_body(watched.pose());
        });
        CHECK(both_feet(watched.pose()));
        check_feet(watched, footing);
        CHECK(moves.biggest < biggest_move);
    }
}

TEST_CASE("A rider lies along a slope after a fall on it") {
    Watched watched({ground(), bank()}, Footing::regular, 6);
    bool on_the_slope = false;
    for (int i = 0; i < 400 && !on_the_slope; ++i) {
        watched.go(feel::tick_seconds, up);
        const auto &board = watched.state().board;
        on_the_slope = board.wheels_touching() == 4 && board.up().z < 0.95f;
    }
    REQUIRE(on_the_slope);
    auto state = watched.state();
    state.stance = Stance::fallen;
    for (int i = 0; i < 120; ++i)
        watched.figure.step(watched.ride.place.scene, state);
    check_lying(watched);
    check_body(watched.pose());
}

TEST_CASE("A figure made for a ride under way starts in its pose, fallen as well") {
    Watched watched({ground(), wall()}, Footing::regular, 7);
    watched.fall();
    watched.go(1);
    const RiderFigure fresh(watched.ride.place.scene, watched.state());
    const auto &scene = watched.ride.place.scene;
    CHECK(distance_to(scene, fresh.pose().at(Joint::pelvis)) < 0.2f);
    CHECK(distance_to(scene, fresh.pose().at(Joint::head)) < 0.2f);
    Watched crouched({ground()});
    crouched.go(1, popping);
    const RiderFigure settled(crouched.ride.place.scene, crouched.state());
    for (std::size_t i = 0; i < joint_count; ++i)
        CHECK(gap(settled.pose().joints[i], crouched.pose().joints[i]) < 0.01f);
}

TEST_CASE("The figure changes nothing in the ride, and the same ride gives the same poses") {
    Watched watched(reference_park(), Footing::regular, 0, reference_start());
    Watched again(reference_park(), Footing::regular, 0, reference_start());
    Ride alone(reference_park(), reference_start());
    for (const auto &controls : {up, left, popping, up, right, up}) {
        watched.go(0.7f, controls);
        again.go(0.7f, controls);
        alone.go(0.7f, controls);
    }
    CHECK(watched.state().fingerprint() == alone.rider.state().fingerprint());
    CHECK(watched.pose() == again.pose());
}

TEST_CASE("The limbs join joints of the skeleton, each with a thickness") {
    for (const auto &limb : limbs) {
        CHECK(limb.from != limb.to);
        CHECK(limb.from < Joint::count);
        CHECK(limb.to < Joint::count);
        CHECK(std::min(limb.from_radius, limb.to_radius) > 0.02f);
    }
}

namespace {

constexpr int sixth_of_a_second = feel::ticks_per_second / 6;

Part block(float height) {
    return {.kind = PartKind::platform,
            .sizes = {{Size::length, 4}, {Size::width, 4}, {Size::height, height}}};
}

RiderState standing_on(const kinetra::SolidScene &scene, kinetra::Vec2 place, int turn) {
    RiderState state;
    state.board =
        kinetra::rolling_state_at(standing_at(scene, {.place = place, .turn = turn}), {0, 0, feel::stand});
    state.push_left = -feel::push_rest;
    return state;
}

struct Figure {
    Figure(const kinetra::SolidScene &place, const RiderState &ride, Footing footing = Footing::regular)
        : scene(&place), figure(place, ride, footing) {}

    void hold(const RiderState &ride, int steps, const RiderMoves &moves = {}) {
        for (int i = 0; i < steps; ++i) {
            const auto before = pose().joints;
            figure.step(*scene, ride, moves);
            for (std::size_t joint = 0; joint < joint_count; ++joint)
                biggest = std::max(biggest, gap(before[joint], pose().joints[joint]));
        }
    }
    const RiderPose &pose() const { return figure.pose(); }

    const kinetra::SolidScene *scene;
    RiderFigure figure;
    float biggest{};
};

struct Buried {
    float depth{};
    std::size_t joint{};
    float x{};
    int turn{};
};

Buried deepest_after_falls(const kinetra::SolidScene &scene, std::initializer_list<float> places) {
    Buried worst{.depth = 1000};
    for (const float x : places)
        for (int turn = 0; turn < turns; ++turn) {
            auto state = standing_on(scene, {x, 0}, turn);
            Figure fallen(scene, state);
            state.stance = Stance::fallen;
            fallen.hold(state, feel::ticks_per_second);
            for (std::size_t joint = 0; joint < joint_count; ++joint)
                if (const float depth = distance_to(scene, fallen.pose().joints[joint]); depth < worst.depth)
                    worst = {depth, joint, x, turn};
        }
    return worst;
}

std::vector<RiderState> ways_to_ride(const RiderState &standing) {
    std::vector<RiderState> ways;
    for (const float travel : {1.f, -1.f}) {
        auto way = standing;
        way.travel = travel;
        ways.push_back(way);
        way.stance = Stance::crouching;
        way.board.weight.z = feel::crouch;
        ways.push_back(way);
        way.stance = Stance::popping;
        way.board.weight.z = feel::stretch;
        ways.push_back(way);
        way.stance = Stance::riding;
        way.air_seconds = 0.5f;
        ways.push_back(way);
        way.air_seconds = 0;
        way.board.weight = {-feel::lean_back * travel, 0, feel::crouch};
        ways.push_back(way);
        way.board.weight = {0, 0, feel::stand};
        for (const float lean : {feel::lean_slow, -feel::lean_slow}) {
            way.board.axle_lean = {lean, lean};
            ways.push_back(way);
        }
        way.board.axle_lean = {};
        way.board.slides[0] = kinetra::SlideHold{};
        ways.push_back(way);
    }
    return ways;
}

}

TEST_CASE("A rider who falls beside a wall lies in front of it, no joint inside it") {
    const auto place = park_scene({ground(), block(2)});
    const auto worst = deepest_after_falls(place.scene, {-2.3f, -2.5f, -2.8f, -3.2f});
    CAPTURE(worst.joint);
    CAPTURE(worst.x);
    CAPTURE(worst.turn);
    CHECK(worst.depth > 0);
}

TEST_CASE("A rider who falls at a low step lies over it, no joint inside it") {
    const auto place = park_scene({ground(), block(0.2f)});
    const auto worst = deepest_after_falls(place.scene, {-1.6f, -1.9f, -2.2f, -2.5f, -2.9f});
    CAPTURE(worst.joint);
    CAPTURE(worst.x);
    CAPTURE(worst.turn);
    CHECK(worst.depth > 0);
}

namespace {

struct HeadIn {
    float lean{}, away{};
    int turn{};
};

constexpr std::array heads_in{HeadIn{0.5f, 0.5f, 0}, HeadIn{0.5f, 0.5f, 2}, HeadIn{0.5f, 0.5f, 4},
                              HeadIn{0.7f, 0.7f, 0}, HeadIn{0.7f, 0.7f, 2}, HeadIn{0.7f, 0.7f, 4}};

void fall_with_the_head_in(float thickness) {
    const auto place =
        park_scene({ground(),
                    {.kind = PartKind::platform,
                     .sizes = {{Size::length, thickness}, {Size::width, 4}, {Size::height, 2}}}});
    const auto &scene = place.scene;
    const float face = -thickness / 2;
    for (const auto &[lean, away, turn] : heads_in) {
        CAPTURE(lean);
        CAPTURE(turn);
        auto state = standing_on(scene, {face - away, 0}, turn);
        state.board = kinetra::rolling_state_at(
            {{face - away, 0, 0.3f}, kinetra::rotation_about({0, 1, 0}, lean) * state.board.pose().rotation},
            {0, 0, feel::stand});
        Figure figure(scene, state);
        REQUIRE(figure.pose().at(Joint::head).x > face + 0.1f);
        REQUIRE(figure.pose().at(Joint::pelvis).x < face - body::pelvis_radius);
        state.stance = Stance::fallen;
        const auto check_side = [&] {
            for (const auto joint : {Joint::pelvis, Joint::chest, Joint::neck, Joint::head}) {
                CAPTURE(static_cast<int>(joint));
                CHECK(figure.pose().at(joint).x < face);
                CHECK(distance_to(scene, figure.pose().at(joint)) > 0);
            }
        };
        figure.hold(state, feel::ticks_per_second / 10);
        check_side();
        figure.hold(state, feel::ticks_per_second);
        check_side();
        check_body(figure.pose());
        CHECK(figure.biggest < biggest_move);
    }
}

}

TEST_CASE("A head that is in a wall when the fall starts comes out at once, on the side of the hips") {
    fall_with_the_head_in(4);
}

TEST_CASE("A head that is through a thin ledge when the fall starts comes back to the side of the hips") {
    fall_with_the_head_in(0.1f);
}

namespace {

constexpr float still = 3e-3f, brushes = 0.05f;

RiderState leaning_on(const kinetra::SolidScene &scene, kinetra::Vec2 place, float lean, int turn) {
    auto state = standing_on(scene, place, turn);
    const auto board = state.board.pose();
    state.board = kinetra::rolling_state_at(
        {board.position + Vec3{0, 0, 0.24f}, kinetra::rotation_about({0, 1, 0}, lean) * board.rotation},
        {0, 0, feel::stand});
    return state;
}

float trunk_distance(const kinetra::SolidScene &scene, const RiderPose &pose) {
    float least = 1000;
    for (const auto joint : {Joint::pelvis, Joint::chest, Joint::neck, Joint::head})
        least = std::min(least, distance_to(scene, pose.at(joint)));
    return least;
}

}

TEST_CASE("A rider who fell beside a wall or a low step lies still in the end") {
    for (const float height : {2.f, 0.4f, 0.2f}) {
        const auto place = park_scene({ground(), block(height)});
        for (const float x : {-2.8f, -2.6f})
            for (int turn = 0; turn < turns; ++turn) {
                CAPTURE(height);
                CAPTURE(x);
                CAPTURE(turn);
                auto state = standing_on(place.scene, {x, 0}, turn);
                Figure figure(place.scene, state);
                state.stance = Stance::fallen;
                figure.hold(state, feel::ticks_per_second);
                figure.biggest = 0;
                figure.hold(state, feel::ticks_per_second / 10);
                CHECK(figure.biggest < still);
            }
    }
}

namespace {

void check_lies_unwrung(const Park &park, float x, float lean) {
    const auto place = park_scene(park);
    for (const auto footing : footings)
        for (int turn = 0; turn < turns; ++turn) {
            CAPTURE(x);
            CAPTURE(turn);
            CAPTURE(static_cast<int>(footing));
            auto state = lean > 0 ? leaning_on(place.scene, {x, 0}, lean, turn)
                                  : standing_on(place.scene, {x, 0}, turn);
            Figure figure(place.scene, state, footing);
            state.stance = Stance::fallen;
            figure.hold(state, 2 * feel::ticks_per_second);
            const auto &pose = figure.pose();
            const Vec3 ahead{1, 0, 0};
            CHECK(dot(kinetra::rotated(ahead, pose.pelvis), kinetra::rotated(ahead, pose.chest)) > 0);
            CHECK(trunk_distance(place.scene, pose) > 0);
        }
}

}

TEST_CASE("A rider who lies against a wall is not wrung at the waist, and no part is in it") {
    for (const float x : {-2.9f, -2.5f, -2.45f})
        check_lies_unwrung({ground(), block(2)}, x, 0.5f);
}

TEST_CASE("A rider who lies against a slope is not wrung at the waist, and no part is in it") {
    auto slope = bank();
    slope.place = {};
    slope.turn = 0;
    for (const float x : {-2.68f, -2.57f})
        check_lies_unwrung({ground(), slope}, x, 0);
}

TEST_CASE("A head that is in the wall of a corner when the fall starts ends on the side of the hips") {
    auto other = block(2);
    other.place = {-4, 4};
    const auto place = park_scene({ground(), block(2), other});
    for (const auto footing : footings)
        for (const float y : {1.4f, 1.7f})
            for (int turn = 0; turn < turns; ++turn) {
                CAPTURE(y);
                CAPTURE(turn);
                auto state = leaning_on(place.scene, {-2.5f, y}, 0.5f, turn);
                Figure figure(place.scene, state, footing);
                REQUIRE(distance_to(place.scene, figure.pose().at(Joint::head)) < -0.05f);
                REQUIRE(distance_to(place.scene, figure.pose().at(Joint::pelvis)) > 0);
                state.stance = Stance::fallen;
                figure.hold(state, feel::ticks_per_second);
                const auto &pose = figure.pose();
                CHECK(trunk_distance(place.scene, pose) > 0);
                CHECK_FALSE(place.scene.sweep(pose.at(Joint::pelvis), pose.at(Joint::head), 0));
                CHECK(figure.biggest < biggest_move);
                check_body(pose);
            }
}

TEST_CASE("A head that is in a wall by a slope when the fall starts comes out and stays out") {
    auto slope = bank();
    slope.place = {-5, 0};
    const auto place = park_scene({ground(), slope, block(2)});
    for (const auto footing : footings)
        for (int turn = 0; turn < turns; ++turn) {
            CAPTURE(turn);
            auto state = leaning_on(place.scene, {-2.5f, 0}, 0.5f, turn);
            Figure figure(place.scene, state, footing);
            REQUIRE(distance_to(place.scene, figure.pose().at(Joint::head)) < -0.05f);
            state.stance = Stance::fallen;
            figure.hold(state, sixth_of_a_second);
            float nearest = 1000;
            for (int i = 0; i < feel::ticks_per_second; ++i) {
                figure.hold(state, 1);
                nearest = std::min(nearest, trunk_distance(place.scene, figure.pose()));
            }
            CHECK(nearest > 0);
        }
}

TEST_CASE("A head that is in the slope the hips rest against comes out at once and stays out") {
    constexpr float lean = 1.7f, higher = 0.26f, foot_of_the_slope = 2.5f;
    for (const kinetra::Vec2 at : {kinetra::Vec2{6, 0}, kinetra::Vec2{6, 10}}) {
        auto slope = bank();
        slope.place = at;
        const auto place = park_scene({ground(), slope});
        for (const auto footing : footings)
            for (const float x : {at.x - foot_of_the_slope, at.x - foot_of_the_slope + 0.1f})
                for (int turn = 0; turn < turns; ++turn) {
                    CAPTURE(at.y);
                    CAPTURE(x);
                    CAPTURE(turn);
                    CAPTURE(static_cast<int>(footing));
                    auto state = leaning_on(place.scene, {x, at.y}, lean, turn);
                    state.board.position.z += higher;
                    Figure figure(place.scene, state, footing);
                    REQUIRE(distance_to(place.scene, figure.pose().at(Joint::head)) < -0.05f);
                    REQUIRE(distance_to(place.scene, figure.pose().at(Joint::pelvis)) > 0);
                    state.stance = Stance::fallen;
                    figure.hold(state, feel::ticks_per_second / 10);
                    float nearest = 1000;
                    for (int i = 0; i < feel::ticks_per_second / 2; ++i) {
                        figure.hold(state, 1);
                        nearest = std::min(nearest, distance_to(place.scene, figure.pose().at(Joint::head)));
                    }
                    CHECK(nearest > 0);
                    CHECK(figure.biggest < biggest_move);
                }
    }
}

TEST_CASE("A head that came out of a wall at most brushes it while the rider slides along it") {
    auto side = block(2);
    side.sizes[Size::width] = 30;
    const auto place = park_scene({ground(), side});
    constexpr float speed = 3;
    for (const auto footing : footings)
        for (int turn = 0; turn < turns; ++turn) {
            CAPTURE(turn);
            auto state = leaning_on(place.scene, {-2.5f, 0}, 0.5f, turn);
            Figure figure(place.scene, state, footing);
            REQUIRE(distance_to(place.scene, figure.pose().at(Joint::head)) < -0.05f);
            state.stance = Stance::fallen;
            state.board.velocity = {0, speed, 0};
            float nearest = 1000;
            for (int i = 0; i < feel::ticks_per_second; ++i) {
                state.board.position.y += speed * feel::tick_seconds;
                figure.hold(state, 1);
                if (i >= sixth_of_a_second)
                    nearest = std::min(nearest, trunk_distance(place.scene, figure.pose()));
            }
            CHECK(nearest > -brushes);
            CHECK(trunk_distance(place.scene, figure.pose()) > 0);
        }
}

TEST_CASE("A head that hung at a low step while the rider slid against it still comes down in the end") {
    auto step = block(0.3f);
    step.sizes[Size::width] = 30;
    const auto place = park_scene({ground(), step});
    constexpr float speed = 1, stopped_by_the_step = -2.2f, low = 0.2f;
    for (const auto footing : footings)
        for (const float x : {-3.2f, -3.3f, -3.36f, -3.37f})
            for (int turn = 0; turn < turns; ++turn) {
                CAPTURE(x);
                CAPTURE(turn);
                CAPTURE(static_cast<int>(footing));
                auto state = standing_on(place.scene, {x, 0}, turn);
                Figure figure(place.scene, state, footing);
                state.stance = Stance::fallen;
                state.board.velocity = {speed, speed / 2, 0};
                for (int i = 0; i < feel::ticks_per_second * 3 / 2; ++i) {
                    auto &board = state.board.position;
                    board.x = std::min(board.x + speed * feel::tick_seconds, stopped_by_the_step);
                    board.y += speed / 2 * feel::tick_seconds;
                    figure.hold(state, 1);
                }
                state.board.velocity = {};
                figure.hold(state, feel::ticks_per_second);
                CHECK(distance_to(place.scene, figure.pose().at(Joint::head)) < low);
            }
}

TEST_CASE("A rider who slid against a wall or a low step is not wrung at the waist in the end") {
    const auto check_slide = [](float height, Vec3 velocity, std::initializer_list<kinetra::Vec2> starts) {
        constexpr float stopped_by_the_block = -2.2f;
        auto side = block(height);
        side.sizes[Size::width] = 40;
        const auto place = park_scene({ground(), side});
        for (const auto footing : footings)
            for (const auto start : starts)
                for (int turn = 0; turn < turns; ++turn) {
                    CAPTURE(height);
                    CAPTURE(start.x);
                    CAPTURE(turn);
                    CAPTURE(static_cast<int>(footing));
                    auto state = standing_on(place.scene, start, turn);
                    Figure figure(place.scene, state, footing);
                    state.stance = Stance::fallen;
                    state.board.velocity = velocity;
                    for (int i = 0; i < feel::ticks_per_second * 3 / 2; ++i) {
                        const Vec3 moved = velocity * feel::tick_seconds;
                        auto &board = state.board.position;
                        if (board.x + moved.x <= stopped_by_the_block)
                            board.x += moved.x;
                        board.y += moved.y;
                        figure.hold(state, 1);
                    }
                    state.board.velocity = {};
                    figure.hold(state, feel::ticks_per_second);
                    const auto &pose = figure.pose();
                    for (const Vec3 way : {Vec3{1, 0, 0}, Vec3{0, 0, 1}})
                        CHECK(dot(kinetra::rotated(way, pose.pelvis), kinetra::rotated(way, pose.chest)) > 0);
                    CHECK(trunk_distance(place.scene, pose) > 0);
                }
    };
    check_slide(2, {3, 1.5f, 0}, {{-3.284f, 0.21f}, {-3.396f, 0.49f}});
    check_slide(0.4f, {0.5f, 0.5f, 0}, {{-3.368f, 0.42f}, {-3.396f, 0.49f}});
}

TEST_CASE(
    "A head that is clear of the walls does not end up inside one while the rider slides into a corner") {
    auto other = block(2);
    other.place = {-4, 4};
    const auto place = park_scene({ground(), block(2), other});
    constexpr float stopped_by_the_wall = -2.2f;
    const auto check_slide = [&](float x, float lean, Vec3 velocity) {
        for (const auto footing : footings)
            for (int turn = 0; turn < turns; ++turn) {
                CAPTURE(x);
                CAPTURE(turn);
                CAPTURE(static_cast<int>(footing));
                auto state = lean > 0 ? leaning_on(place.scene, {x, 0}, lean, turn)
                                      : standing_on(place.scene, {x, 0}, turn);
                Figure figure(place.scene, state, footing);
                state.stance = Stance::fallen;
                state.board.velocity = velocity;
                figure.hold(state, 1);
                REQUIRE(distance_to(place.scene, figure.pose().at(Joint::head)) > body::head_radius);
                float nearest = 1000;
                for (int i = 0; i < feel::ticks_per_second; ++i) {
                    const Vec3 moved = velocity * feel::tick_seconds;
                    auto &board = state.board.position;
                    if (board.x + moved.x <= stopped_by_the_wall)
                        board.x += moved.x;
                    board.y += moved.y;
                    figure.hold(state, 1);
                    nearest = std::min(nearest, distance_to(place.scene, figure.pose().at(Joint::head)));
                }
                CHECK(nearest > 0);
            }
    };
    check_slide(-3, 0.5f, {3, 2, 0});
    check_slide(-3.2f, 0, {2, 0.5f, 0});
}

TEST_CASE("Both feet stay planted in every way to ride and with every grab, however the board is turned") {
    const auto place = park_scene({ground()});
    const std::array board_turns{kinetra::Quaternion{}, kinetra::rotation_about({0, 1, 0}, 1.4f),
                                 kinetra::rotation_about({1, 0, 0}, 3),
                                 kinetra::rotation_about({1, 1, 1}, 2)};
    for (const auto footing : footings)
        for (const auto &turn : board_turns)
            for (const auto &way : ways_to_ride(standing_on(place.scene, {}, 0)))
                for (const auto grab : {Grab::none, Grab::nose, Grab::tail, Grab::toes, Grab::heels}) {
                    auto state = way;
                    state.board.rotation = turn;
                    Figure figure(place.scene, state, footing);
                    figure.hold(state, 60, {.grab = grab});
                    CHECK(both_feet(figure.pose()));
                    const auto board = state.board.pose();
                    const auto from_home = [&](Joint ankle, bool is_left) {
                        return gap(kinetra::to_local(board, figure.pose().at(ankle)),
                                   ankle_on_board(footing, is_left));
                    };
                    CHECK(from_home(Joint::left_ankle, true) < 2e-3f);
                    CHECK(from_home(Joint::right_ankle, false) < 2e-3f);
                    check_body(figure.pose());
                }
}

TEST_CASE("No change from one way to ride to another makes a joint jump, whatever the hands do") {
    const auto place = park_scene({ground()});
    const auto ways = ways_to_ride(standing_on(place.scene, {}, 0));
    float biggest = 0;
    for (const auto &from : ways)
        for (const auto &to : ways)
            for (const auto grab : grabs) {
                auto start = from;
                start.board.weight = to.board.weight;
                start.board.axle_lean = to.board.axle_lean;
                Figure figure(place.scene, start);
                figure.hold(start, sixth_of_a_second, {.grab = grab});
                figure.hold(to, 6);
                figure.hold(to, sixth_of_a_second, {.grab = Grab::nose});
                figure.hold(start, sixth_of_a_second, {.grab = Grab::tail, .feet_free = true});
                biggest = std::max(biggest, figure.biggest);
            }
    CHECK(biggest > 0);
    CHECK(biggest < biggest_move);
}

TEST_CASE("The pose does not depend on where in the park a ride is or which way it goes") {
    const auto place = park_scene({ground()});
    const kinetra::Pose elsewhere{{7, -4, 0}, kinetra::rotation_about({0, 0, 1}, 2.5f)};
    const auto moved = [&](RiderState state) {
        state.board.position = kinetra::to_world(elsewhere, state.board.position);
        state.board.rotation = elsewhere.rotation * state.board.rotation;
        state.board.velocity = kinetra::rotated(state.board.velocity, elsewhere.rotation);
        return state;
    };
    auto state = standing_on(place.scene, {}, 0);
    state.board.velocity = {3, 0, 0};
    Figure here(place.scene, state), there(place.scene, moved(state));
    const auto together = [&](int steps, const RiderMoves &moves = {}) {
        float apart = 0;
        for (int i = 0; i < steps; ++i) {
            here.hold(state, 1, moves);
            there.hold(moved(state), 1, moves);
            for (std::size_t joint = 0; joint < joint_count; ++joint)
                apart = std::max(apart, gap(kinetra::to_world(elsewhere, here.pose().joints[joint]),
                                            there.pose().joints[joint]));
        }
        CHECK(apart < 5e-3f);
    };
    together(30, {.grab = Grab::toes});
    state.stance = Stance::fallen;
    together(feel::ticks_per_second);
    state.stance = Stance::riding;
    together(feel::ticks_per_second);
}

TEST_CASE("Holding UP takes the foot to the ground once for every push, and back onto the board after it") {
    Watched watched({ground()}, Footing::regular);
    watched.go(0.6f);
    int pushes = 0, strokes = 0;
    bool low = false, stood = both_feet(watched.pose());
    float before = watched.state().push_left;
    watched.go(3, up, {}, [&] {
        const auto &state = watched.state();
        if (state.push_left > before) {
            ++pushes;
            CHECK(stood);
        }
        stood = both_feet(watched.pose());
        before = state.push_left;
        const bool now = watched.pose().at(Joint::right_ankle).z < body::ankle_height + 0.02f;
        strokes += now && !low;
        low = now;
    });
    CHECK(pushes == 3);
    CHECK(strokes == pushes);
}

TEST_CASE("Holding UP, a rider who lands crosswise keeps both feet on the board until the slide ends") {
    for (const auto footing : footings)
        for (const float side : {-1.f, 1.f}) {
            CAPTURE(static_cast<int>(footing));
            CAPTURE(side);
            Watched watched({ground()}, footing);
            auto state = watched.state();
            state.board = kinetra::rolling_state_at(
                {{0, 0, kinetra::RollingSettings{}.wheel_radius + 0.02f},
                 kinetra::rotation_about({0, 0, 1}, side * std::numbers::pi_v<float> / 2)},
                {0, 0, feel::stand});
            state.board.velocity = {4, 0, -1};
            state.air_seconds = 0.2f;
            state.push_left = -feel::push_rest;
            watched.ride.rider.state(state);
            watched.figure = RiderFigure(watched.ride.place.scene, watched.state(), footing);
            while (watched.ride.rider.airborne())
                watched.go(feel::tick_seconds, up);
            int slid = 0;
            for (; watched.state().slips && slid < feel::ticks_per_second; ++slid) {
                CHECK(both_feet(watched.pose()));
                watched.go(feel::tick_seconds, up);
            }
            CHECK(slid > feel::ticks_per_second / 10);
            CHECK_FALSE(watched.state().slips);
            bool pushed = false;
            watched.go(feel::push_seconds + feel::push_rest, up, {},
                       [&] { pushed |= !both_feet(watched.pose()); });
            CHECK(pushed);
        }
}

TEST_CASE("A figure made in the middle of a push has its foot off the board, as the ride has") {
    Watched watched({ground()});
    watched.go(0.6f);
    watched.go(feel::push_seconds / 2, up);
    REQUIRE_FALSE(watched.pose().right_foot_on_board);
    const RiderFigure fresh(watched.ride.place.scene, watched.state());
    CHECK_FALSE(fresh.pose().right_foot_on_board);
    CHECK(gap(fresh.pose().at(Joint::right_ankle), watched.pose().at(Joint::right_ankle)) < 0.1f);
}

TEST_CASE("A restart puts a rider who rides on the board at once, and one who lies beside it") {
    const RideControls restart{.restart = true};
    Watched riding({ground()}, Footing::regular, 5);
    riding.go(1);
    riding.go(feel::tick_seconds, restart);
    CHECK(both_feet(riding.pose()));
    check_feet(riding, Footing::regular);
    CHECK(gap(riding.pose().at(Joint::pelvis), riding.board().position) < 1.2f);

    Watched fallen({ground(), wall()}, Footing::regular, 7);
    fallen.fall();
    fallen.go(0.5f);
    fallen.go(feel::tick_seconds, restart);
    REQUIRE(fallen.state().stance == Stance::riding);
    check_lying(fallen);
    CHECK(gap(fallen.pose().at(Joint::pelvis), fallen.board().position) < 1);
    fallen.go(0.7f);
    CHECK(both_feet(fallen.pose()));
}

TEST_CASE("A rider who falls in the air does not go into the ground, and ends lying on it") {
    for (const auto footing : footings)
        for (const float height : {0.3f, 0.8f, 1.5f, 2.5f}) {
            CAPTURE(height);
            Watched watched({ground()}, footing, 3);
            auto state = watched.state();
            state.board.position.z += height;
            state.air_seconds = 0.2f;
            watched.ride.rider.state(state);
            watched.figure = RiderFigure(watched.ride.place.scene, state, footing);
            state.stance = Stance::fallen;
            state.stance_seconds = 0;
            watched.ride.rider.state(state);
            Moves moves(watched);
            float lowest = 1;
            watched.go(1.1f, {}, {}, [&] {
                moves.check();
                for (const auto joint : {Joint::pelvis, Joint::chest, Joint::neck, Joint::head})
                    lowest = std::min(lowest, watched.pose().at(joint).z);
            });
            REQUIRE(watched.state().stance == Stance::fallen);
            CHECK(lowest > 0);
            CHECK(moves.biggest < biggest_move);
            check_lying(watched);
            check_body(watched.pose());
        }
}

TEST_CASE("Getting up starts lying on the ground beside the board, near a wall and at an edge as well") {
    const auto walled = park_scene({ground(), block(2)}), edged = park_scene({ground(), block(1.5f)});
    const auto start = [&](const ParkScene &place, kinetra::Vec2 at, int turn, Footing footing) {
        CAPTURE(at.x);
        CAPTURE(turn);
        auto state = standing_on(place.scene, at, turn);
        state.stance = Stance::fallen;
        Figure figure(place.scene, state, footing);
        state.stance = Stance::riding;
        figure.hold(state, 1);
        const float board = state.board.pose().position.z;
        CHECK(std::abs(figure.pose().at(Joint::pelvis).z - board - 0.09f) < 0.05f);
        CHECK(figure.pose().at(Joint::head).z > board - 0.1f);
        for (const Vec3 joint : figure.pose().joints)
            CHECK(distance_to(place.scene, joint) > 0);
    };
    for (const auto footing : footings)
        for (int turn = 0; turn < turns; ++turn) {
            for (const float from_the_wall : {0.25f, 0.35f, 0.45f, 0.6f})
                start(walled, {-2 - from_the_wall, 0}, turn, footing);
            for (const float from_the_edge : {0.2f, 0.4f, 0.6f})
                start(edged, {-2 + from_the_edge, 0}, turn, footing);
        }
}

TEST_CASE("A rider who falls again while getting up lies down again without a jump") {
    const auto place = park_scene({ground()});
    const auto standing = standing_on(place.scene, {}, 0);
    auto lying = standing;
    lying.stance = Stance::fallen;
    for (const int up_for : {1, 20, 40, 70}) {
        CAPTURE(up_for);
        Figure figure(place.scene, lying);
        figure.hold(standing, 1);
        figure.biggest = 0;
        figure.hold(standing, up_for);
        figure.hold(lying, feel::ticks_per_second);
        CHECK(figure.biggest < biggest_move);
        CHECK(figure.biggest > 0);
        CHECK(distance_to(place.scene, figure.pose().at(Joint::pelvis)) < 0.2f);
        CHECK(distance_to(place.scene, figure.pose().at(Joint::head)) < 0.2f);
        CHECK_FALSE(figure.pose().left_foot_on_board);
        CHECK_FALSE(figure.pose().right_foot_on_board);
    }
}

namespace {

void ride_at_random(unsigned first) {
    int falls = 0, grabbed = 0;
    float biggest = 0;
    for (unsigned seed = first; seed < first + 5; ++seed) {
        CAPTURE(seed);
        std::mt19937 random(seed);
        const auto footing = footings[seed % footings.size()];
        Watched watched(reference_park(), footing, 0, reference_start());
        Moves moves(watched);
        bool was_fallen = false;
        for (int i = 0; i < 60; ++i) {
            RideControls controls;
            controls.direction.x = kinetra::uniform_signed_unit(random);
            controls.direction.y = kinetra::uniform_unit(random) < 0.75f ? 1.f : -1.f;
            controls.pop = kinetra::uniform_unit(random) < 0.3f;
            RiderMoves tricks;
            if (kinetra::uniform_unit(random) < 0.3f) {
                tricks.grab = grabs[static_cast<std::size_t>(
                    kinetra::uniform_index(random, static_cast<int>(grabs.size())))];
                ++grabbed;
            }
            tricks.feet_free = kinetra::uniform_unit(random) < 0.1f;
            const float seconds = kinetra::uniform_between(random, 0.05f, 0.9f);
            watched.go(seconds, controls, tricks, [&] {
                moves.check();
                check_body(watched.pose());
                check_feet(watched, footing);
                const bool fallen = watched.state().stance == Stance::fallen;
                falls += fallen && !was_fallen;
                was_fallen = fallen;
            });
        }
        biggest = std::max(biggest, moves.biggest);
    }
    CHECK(falls > 0);
    CHECK(grabbed > 0);
    CHECK(biggest < biggest_move);
}

}

TEST_CASE("Falls all over the park keep the hips out of it and the feet out of the ground, without a jerk" *
          doctest::test_suite("long")) {
    Watched watched(reference_park());
    const auto &scene = watched.ride.place.scene;
    const auto depth = [&scene](Vec3 point) {
        const auto near = scene.nearest(point, 0.1f);
        return near ? near->surface.distance : 0.1f;
    };
    std::mt19937 random(1);
    int fallen_steps = 0, hips_inside = 0, feet_inside = 0;
    float furthest = 0;
    for (int fall = 0; fall < 150; ++fall) {
        const kinetra::Vec2 place{kinetra::uniform_between(random, -18, 18),
                                  kinetra::uniform_between(random, -13, 13)};
        auto state = standing_on(scene, place, kinetra::uniform_index(random, turns));
        state.board.velocity = state.board.forward() * kinetra::uniform_between(random, 3, 8);
        watched.figure = RiderFigure(scene, state, footings[static_cast<std::size_t>(fall) % 2]);
        state.stance = Stance::fallen;
        watched.ride.rider.state(state);
        Vec3 hips{};
        bool started = false;
        watched.go(0.7f, {}, {}, [&] {
            const auto &pose = watched.pose();
            const Vec3 now = pose.at(Joint::pelvis) - watched.state().board.position;
            if (std::exchange(started, true)) {
                ++fallen_steps;
                hips_inside += depth(pose.at(Joint::pelvis)) < 0.03f;
                feet_inside +=
                    std::min(depth(pose.at(Joint::left_ankle)), depth(pose.at(Joint::right_ankle))) < -0.02f;
                furthest = std::max(furthest, gap(now, hips));
            }
            hips = now;
        });
    }
    CAPTURE(fallen_steps);
    REQUIRE(fallen_steps > 10000);
    CHECK(hips_inside == 0);
    CHECK(feet_inside * 50 < fallen_steps);
    CHECK(furthest < 0.13f);
}

TEST_CASE("Random rides in the park never tear, twist or jump the rider" * doctest::test_suite("long")) {
    ride_at_random(0);
}

TEST_CASE("More random rides never tear, twist or jump the rider" * doctest::test_suite("long")) {
    ride_at_random(5);
}
