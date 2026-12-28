#include "skatepark/rider_pose.h"

#include "skatepark/feel.h"

#include <kinetra/simulation/math.h>

#include <algorithm>
#include <cmath>
#include <optional>

namespace skatepark {
namespace {

using kinetra::Quaternion;
using kinetra::Vec2;
using kinetra::Vec3;

constexpr Vec3 front{1, 0, 0}, left{0, 1, 0}, up{0, 0, 1};

constexpr float deck_top = 0.0635f, foot_spread = 0.2f, ankle_back = 0.06f, foot_splay = 0.2f;
constexpr float hips_crouched = 0.5f, hips_standing = 0.76f, hips_stretched = 0.93f, hips_grabbing = 0.3f;
constexpr float hips_back = 0.03f, hips_back_per_pitch = 0.17f, hips_per_lean = 0.12f;
constexpr float pitch_standing = 0.3f, pitch_crouched = 0.8f, pitch_grabbing = 1.2f, pitch_per_lean = 0.4f;
constexpr float push_begins = 0.8f, push_drop = 0.05f, push_pitch = 0.15f, push_turn = 0.6f;
constexpr float push_lands = 0.25f, push_leaves = 0.72f;
constexpr float pelvis_turn = 0.2f, chest_turn = 0.45f, head_turn = 1.25f;
constexpr float free_feet_lift = 0.14f;
constexpr float in_the_air = 0.05f;
constexpr float posture_seconds = 0.07f, push_stop_seconds = 0.05f, quickest_settling = 0.06f;
constexpr float fall_seconds = 0.45f, get_up_seconds = 0.6f;

constexpr float fall_drop = 0.75f, clearance = 0.12f, wall_gap = 0.01f, settle_drop = 0.5f;
constexpr float steepest_bed = 0.3f, slide_speed = 0.5f;
constexpr Vec3 elbow_hint{-0.37f, 0.61f, -0.7f};
constexpr float trunk = body::spine + body::neck + body::head;
constexpr float stretched_arm = 0.01f;
constexpr float elbow_share = 0.2f;
constexpr float heading_step = 0.35f, seconds_between_turns = 0.15f;
constexpr int headings_each_way = 8;
constexpr float free_of_the_park = 0.02f, worth_turning = 0.01f;
constexpr float quickest_way_out = 0.08f, sole_clearance = 0.065f;
constexpr int rounds_to_clear = 3;
constexpr float worth_moving = 1e-3f, smallest_share = 0.125f;
constexpr float stands_free = 0.2f;
constexpr std::array beside_board{Vec2{-0.45f, 0},     Vec2{0.45f, 0}, Vec2{-0.45f, 0.3f},
                                  Vec2{-0.45f, -0.3f}, Vec2{-0.2f, 0}, Vec2{0.2f, 0}};
constexpr float room_beside = 0.2f, lowest_bed = 0.05f;

struct Key {
    float phase;
    Vec3 place;
};

float share_between(float value, float low, float high) {
    return std::clamp((value - low) / (high - low), 0.f, 1.f);
}

float side(std::size_t limb) {
    return limb == 0 ? 1.f : -1.f;
}

float leading(Footing footing, float travel) {
    return footing == Footing::regular ? travel : -travel;
}

Vec3 mirrored(Vec3 place, float to_side) {
    return {place.x, place.y * to_side, place.z};
}

Quaternion turned(float yaw, float pitch) {
    return kinetra::rotation_about(up, yaw) * kinetra::rotation_about(left, pitch);
}

Quaternion side_on(Footing footing) {
    return kinetra::rotation_between(front, footing == Footing::regular ? -left : left);
}

kinetra::Pose stance_frame(const kinetra::RollingState &board, Footing footing) {
    const auto pose = board.pose();
    return {pose.position, pose.rotation * side_on(footing)};
}

Vec3 foot_place(std::size_t foot) {
    return {-ankle_back, side(foot) * foot_spread, deck_top + body::ankle_height};
}

float hip_height(float weight) {
    return weight < feel::stand
               ? kinetra::lerp(hips_crouched, hips_standing, share_between(weight, feel::crouch, feel::stand))
               : kinetra::lerp(hips_standing, hips_stretched,
                               share_between(weight, feel::stand, feel::stretch));
}

std::size_t grabbing_arm(Grab grab, float toward) {
    const bool leads = grab == Grab::nose || grab == Grab::heels;
    return leads == (toward > 0) ? 0 : 1;
}

Vec3 hold_of(Grab grab, float toward) {
    switch (grab) {
    case Grab::nose:
        return {0.05f, toward * 0.34f, 0.08f};
    case Grab::tail:
        return {0.05f, toward * -0.34f, 0.08f};
    case Grab::heels:
        return {-0.1f, toward * 0.05f, deck_top};
    case Grab::toes:
    case Grab::none:
        break;
    }
    return {0.1f, toward * -0.03f, deck_top};
}

Vec3 push_place(float phase, Vec3 home, float toward) {
    const float ground = body::ankle_height - kinetra::RollingSettings{}.wheel_radius;
    const std::array keys{Key{0, home},
                          Key{0.12f, {0.16f, toward * -0.1f, home.z + 0.03f}},
                          Key{push_lands, {0.2f, toward * 0.02f, ground}},
                          Key{push_leaves, {0.2f, toward * -0.45f, ground}},
                          Key{0.88f, {0.14f, toward * -0.35f, home.z + 0.05f}},
                          Key{1, home}};
    const auto passed = static_cast<std::size_t>(
        std::ranges::count_if(keys, [phase](const Key &key) { return key.phase < phase; }));
    if (passed == 0 || passed == keys.size())
        return home;
    const Key &last = keys[passed - 1];
    const Key &next = keys[passed];
    return kinetra::lerp(last.place, next.place, share_between(phase, last.phase, next.phase));
}

float flat_on_the_ground(float phase) {
    return std::min(share_between(phase, 0, push_lands), 1 - share_between(phase, push_leaves, 1));
}

bool pushes(const RiderState &ride) {
    const auto &board = ride.board;
    return ride.stance == Stance::riding && !ride.slips && ride.push_left > 0 && ride.air_seconds == 0 &&
           board.wheels_touching() > 0 && std::abs(board.forward_speed()) < feel::push_top_speed &&
           std::ranges::all_of(
               board.wheels,
               [](const auto &wheel) { return !wheel || wheel->normal.z >= feel::push_flatness; });
}

Vec3 resting_hand(const RiderState &ride, bool leads, bool pushing) {
    if (ride.stance == Stance::popping)
        return {0.28f, 0.36f, 0.14f};
    if (ride.board.sliding())
        return {0.08f, 0.5f, 0.02f};
    if (ride.air_seconds > in_the_air)
        return {0.12f, 0.45f, -0.04f};
    if (ride.stance == Stance::crouching)
        return {0.24f, 0.26f, -0.34f};
    if (pushing)
        return leads ? Vec3{0.22f, 0.24f, -0.3f} : Vec3{0.02f, 0.3f, -0.36f};
    return leads ? Vec3{0.14f, 0.32f, -0.3f} : Vec3{0.08f, 0.3f, -0.36f};
}

Vec3 out_of_the_park(const kinetra::SolidScene &scene, Vec3 center, float radius) {
    const auto near = scene.nearest(center, radius);
    if (!near)
        return center;
    return center + near->surface.normal * std::min(radius - near->surface.distance, quickest_way_out);
}

Vec3 no_further(Vec3 step, float most) {
    return kinetra::normalized(step) * std::min(kinetra::length(step), most);
}

Vec3 turned_clear(const kinetra::SolidScene &scene, Vec3 pivot, Vec3 end, float radius) {
    const float reach = kinetra::length(end - pivot);
    for (int round = 0; round < rounds_to_clear; ++round) {
        const auto wall = scene.sweep(pivot, end, radius);
        if (!wall)
            break;
        const Vec3 normal = wall->surface.normal;
        const Vec3 offset = normal * (2 * (dot(wall->center - pivot, normal) + wall_gap));
        end =
            pivot + kinetra::two_joint_reach({}, offset, reach, reach, end - pivot + up * (reach / 2)).joint;
    }
    return end;
}

Vec3 laid_down(const kinetra::SolidScene &scene, Vec3 from, Vec3 to, Vec3 away, float radius) {
    const Vec3 start = from + away * clearance;
    Vec3 over = to + away * clearance;
    if (const auto wall = scene.sweep(start, over, radius))
        over = wall->center + kinetra::normalized(start - over) * wall_gap;
    const Vec3 below = over - away * settle_drop;
    const auto bed = scene.sweep(over, below, radius);
    return bed ? bed->center : below;
}

}

Vec3 ankle_on_board(Footing footing, bool left_foot) {
    return kinetra::rotated(foot_place(left_foot ? 0 : 1), side_on(footing));
}

Vec3 grab_place(Footing footing, float travel, Grab grab) {
    return kinetra::rotated(hold_of(grab, leading(footing, travel)), side_on(footing));
}

kinetra::Pose RiderFigure::hips_of(const Aim &aim) {
    return {aim.pelvis, aim.pelvis_turn};
}

kinetra::Pose RiderFigure::chest_of(const Aim &aim) {
    return {aim.pelvis + kinetra::rotated(up * body::spine, aim.chest_turn), aim.chest_turn};
}

Vec3 RiderFigure::head_from_hips(const Aim &aim) {
    return kinetra::rotated(up * (body::spine + body::neck), aim.chest_turn) +
           kinetra::rotated(up * body::head, aim.head_turn);
}

RiderMoves moves_of(const RiderState &ride) {
    const auto &tricks = ride.tricks;
    const bool flips = tricks.now.kind != Trick::none && tricks.now.kind != Trick::grab;
    return {.grab = tricks.holds_the_board() ? Grab::toes : Grab::none,
            .feet_free = flips && tricks.share() < 1};
}

RiderFigure::RiderFigure(const kinetra::SolidScene &scene, const RiderState &ride, Footing footing)
    : footing_(footing), was_fallen_(ride.stance == Stance::fallen), weight_(ride.board.position) {
    for (std::size_t arm = 0; arm < posture_.arms.size(); ++arm)
        coming_.arms[arm].hold = hold_of(Grab::none, side(arm));
    feel_the_ground(ride.board, 1);
    if (pushes(ride)) {
        push_phase_ = 1 - ride.push_left / feel::push_seconds;
        push_share_ = 1;
        push_toward_ = leading(footing_, ride.travel);
    }
    ease(coming_, wanted(ride, {}), 1);
    posture_ = coming_;
    aim_ = riding(ride);
    if (was_fallen_) {
        heading_ = kinetra::signed_angle({1, 0}, {ride.board.forward().x, ride.board.forward().y});
        aim_ = lie_down(scene, ride.board.position, heading_).aim;
    }
    place();
}

RiderFigure::Posture RiderFigure::wanted(const RiderState &ride, const RiderMoves &moves) const {
    Posture to;
    const float toward = leading(footing_, ride.travel);
    const bool pushing = push_phase_ < 1 && push_share_ > 0;
    to.toward = toward;
    to.pushing = pushing ? 1.f : 0.f;
    to.lift = moves.feet_free ? free_feet_lift : 0;
    to.toe_lean = leading(footing_, -ride.board.axle_lean.front());
    to.pitch = kinetra::lerp(pitch_crouched, pitch_standing,
                             share_between(ride.board.weight.z, feel::crouch, feel::stand));
    for (std::size_t arm = 0; arm < to.arms.size(); ++arm) {
        to.arms[arm].rest = resting_hand(ride, (toward > 0) == (arm == 0), pushing);
        to.arms[arm].hold = coming_.arms[arm].hold;
    }
    if (moves.grab != Grab::none && ride.stance != Stance::fallen) {
        auto &arm = to.arms[grabbing_arm(moves.grab, toward)];
        arm.hold = hold_of(moves.grab, toward);
        arm.reach = 1;
        to.pitch = pitch_grabbing;
        to.sit = 1;
    }
    return to;
}

void RiderFigure::ease(Posture &posture, const Posture &to, float share) {
    for (const auto part : {&Posture::toward, &Posture::pitch, &Posture::sit, &Posture::toe_lean,
                            &Posture::pushing, &Posture::lift})
        posture.*part = kinetra::lerp(posture.*part, to.*part, share);
    for (std::size_t i = 0; i < to.arms.size(); ++i) {
        auto &arm = posture.arms[i];
        arm.rest = kinetra::lerp(arm.rest, to.arms[i].rest, share);
        arm.hold = kinetra::lerp(arm.hold, to.arms[i].hold, share);
        arm.reach = kinetra::lerp(arm.reach, to.arms[i].reach, share);
    }
}

bool RiderFigure::strokes(std::size_t foot) const {
    return push_share_ > 0 && (push_toward_ > 0) != (foot == 0);
}

void RiderFigure::feel_the_ground(const kinetra::RollingState &board, float share) {
    Vec3 normals{};
    for (const auto &wheel : board.wheels)
        if (wheel)
            normals = normals + wheel->normal;
    if (board.wheels_touching() > 0)
        ground_ = kinetra::normalized(kinetra::lerp(ground_, kinetra::normalized(normals), share));
}

void RiderFigure::follow_push(const RiderState &ride) {
    const bool carried = ride.board.wheels_touching() > 0 || ride.board.sliding();
    off_the_wheels_ = carried ? 0 : off_the_wheels_ + feel::tick_seconds;
    if (push_share_ == 0 && ride.push_left > push_begins * feel::push_seconds && pushes(ride)) {
        push_phase_ = 0;
        push_share_ = 1;
        push_broken_ = false;
        push_toward_ = leading(footing_, ride.travel);
        return;
    }
    push_broken_ = push_share_ > 0 && (push_broken_ || ride.push_left <= -feel::push_rest ||
                                       ride.stance != Stance::riding || off_the_wheels_ > in_the_air);
    push_phase_ = std::min(push_phase_ + feel::tick_seconds / feel::push_seconds, 1.f);
    if (push_phase_ >= 1)
        push_share_ = 0;
    else if (push_broken_)
        push_share_ = std::max(push_share_ - feel::tick_seconds / push_stop_seconds, 0.f);
}

RiderFigure::Aim RiderFigure::on_its_feet(const kinetra::SolidScene &scene, std::optional<Vec3> weight,
                                          Aim aim, float most) {
    const Vec3 toe_from_ankle{body::foot, 0, body::toe_height - body::ankle_height};
    const Vec3 asked = aim.pelvis;
    const auto out = [&scene](Vec3 center, float radius) { return out_of_the_park(scene, center, radius); };
    for (int round = 0; round < rounds_to_clear; ++round) {
        for (const Vec3 from_hips : aim.ankles) {
            const Vec3 ankle = kinetra::to_world(hips_of(aim), from_hips);
            aim.pelvis = aim.pelvis + out(ankle, sole_clearance) - ankle;
        }
        if (!weight)
            aim.pelvis = out(aim.pelvis, body::pelvis_radius);
        else if (const auto hit = scene.sweep(*weight, aim.pelvis, body::pelvis_radius))
            aim.pelvis = hit->center;
    }
    aim.pelvis = asked + no_further(aim.pelvis - asked, most);
    for (std::size_t i = 0; i < 2; ++i) {
        const Vec3 ankle = kinetra::to_world(hips_of(aim), aim.ankles[i]);
        const Vec3 toe = kinetra::rotated(toe_from_ankle, aim.feet[i]);
        const Vec3 kept = toe + no_further(out(ankle + toe, body::toe_height) - ankle - toe, most);
        aim.feet[i] = kinetra::rotation_between(toe, kept) * aim.feet[i];
    }
    return aim;
}

RiderFigure::Aim RiderFigure::kept_out(const kinetra::SolidScene &scene, Vec3 weight, Aim aim,
                                       const Aim &before, const Aim &goal) {
    aim = on_its_feet(scene, weight, aim, quickest_way_out);
    const Vec3 head = head_from_hips(aim), asked = aim.pelvis + head;
    const Vec3 clear = turned_clear(scene, aim.pelvis, asked, body::head_radius);
    const Vec3 way = no_further(clear - asked, quickest_way_out);
    if (kinetra::length(way) == 0)
        return aim;
    const Vec3 last = kinetra::normalized(head_from_hips(before)) * kinetra::length(head);
    const Vec3 wanted = head_from_hips(goal);
    const auto blocked = [&](Vec3 place, float radius) {
        return scene.sweep(aim.pelvis, aim.pelvis + place, radius).has_value();
    };
    constexpr float nearly = body::head_radius - wall_gap;
    Vec3 next = head + way;
    const float nearer = kinetra::length(last - wanted) - kinetra::length(next - wanted);
    if ((nearer < worth_moving || blocked(next, nearly)) && !blocked(last, nearly)) {
        next = last;
        for (float share = 0.5f; share >= smallest_share; share /= 2)
            if (const Vec3 part = kinetra::lerp(last, head, share); !blocked(part, body::head_radius)) {
                next = part;
                break;
            }
    }
    const auto lift = kinetra::rotation_between(head, next);
    aim.chest_turn = lift * aim.chest_turn;
    aim.head_turn = lift * aim.head_turn;
    return aim;
}

float RiderFigure::room(const kinetra::SolidScene &scene, const Aim &aim) {
    std::array sides{elbow_hint, mirrored(elbow_hint, -1)};
    float least = free_of_the_park;
    for (const Vec3 joint : joined(aim, sides).joints)
        if (const auto near = scene.nearest(joint, free_of_the_park))
            least = std::min(least, near->surface.distance);
    return least;
}

RiderFigure::Bed RiderFigure::lie_down(const kinetra::SolidScene &scene, Vec3 from, float first,
                                       const kinetra::Pose *level) {
    const auto lie = [&](float heading) {
        const Aim aim = lying(scene, from, heading);
        float space = room(scene, aim);
        if (level) {
            const Vec3 head = aim.pelvis + kinetra::rotated(up * trunk, aim.chest_turn);
            const float lowest =
                std::min(kinetra::to_local(*level, aim.pelvis).z, kinetra::to_local(*level, head).z);
            space += std::min(lowest - lowest_bed, 0.f);
        }
        return Bed{aim, heading, space};
    };
    Bed best = lie(first);
    for (int i = 1; i <= 2 * headings_each_way && best.space < free_of_the_park; ++i) {
        const int steps_away = (i + 1) / 2;
        const Bed other =
            lie(first + static_cast<float>(i % 2 == 0 ? -steps_away : steps_away) * heading_step);
        if (other.space > best.space + worth_turning || other.space >= free_of_the_park)
            best = other;
    }
    return best;
}

RiderFigure::Aim RiderFigure::beside(const kinetra::SolidScene &scene, const kinetra::Pose &frame) {
    const Vec3 facing = kinetra::rotated(front, frame.rotation);
    const float first = kinetra::signed_angle({1, 0}, {facing.x, facing.y});
    const Vec3 above = kinetra::to_world(frame, up * feel::stand);
    std::optional<Bed> best;
    for (const Vec2 away : beside_board) {
        const Vec3 place = kinetra::to_world(frame, kinetra::at_height(away, feel::stand));
        const auto wall = scene.sweep(above, place, room_beside);
        const Bed bed = lie_down(scene, wall ? wall->center : place, first, &frame);
        if (!best || bed.space > best->space + worth_turning)
            best = bed;
        if (best->space >= free_of_the_park)
            break;
    }
    heading_ = best->heading;
    return best->aim;
}

float RiderFigure::come_nearer(float seconds) {
    const float before = way_ * way_;
    way_ = std::min(way_ + feel::tick_seconds / seconds, 1.f);
    return before < 1 ? share_between(way_ * way_, before, 1) : 1;
}

RiderFigure::Aim RiderFigure::fall(const kinetra::SolidScene &scene, const kinetra::RollingState &board) {
    if (!was_fallen_) {
        const Vec3 facing = kinetra::rotated(front, stance_frame(board, footing_).rotation);
        const Vec3 slide =
            kinetra::length(board.velocity) > slide_speed ? kinetra::normalized(board.velocity) : Vec3{};
        heading_ = kinetra::signed_angle({1, 0}, {facing.x - slide.x, facing.y - slide.y});
        way_ = 0;
        turn_wait_ = 0;
    }
    const Vec3 moved = board.position - weight_;
    turn_wait_ -= feel::tick_seconds;
    Aim fresh;
    if (turn_wait_ <= 0) {
        const Bed bed = lie_down(scene, board.position, heading_);
        turn_wait_ = seconds_between_turns;
        heading_ = bed.heading;
        fresh = bed.aim;
    } else
        fresh = lying(scene, board.position, heading_);
    const Aim before = shifted(aim_, moved);
    return kept_out(scene, board.position,
                    mixed(before, fresh, std::min(come_nearer(fall_seconds), quickest_settling)), before,
                    fresh);
}

RiderFigure::Aim RiderFigure::get_up(const kinetra::SolidScene &scene, const RiderState &ride) {
    const Aim standing = riding(ride);
    if (was_fallen_) {
        way_ = 0;
        return beside(scene, stance_frame(ride.board, footing_));
    }
    if (way_ >= 1)
        return standing;
    const Aim rising =
        mixed(shifted(aim_, ride.board.position - weight_), standing, come_nearer(get_up_seconds));
    return on_its_feet(scene, std::nullopt, rising,
                       quickest_way_out * share_between(1 - way_ * way_, 0, stands_free));
}

RiderFigure::Aim RiderFigure::riding(const RiderState &ride) const {
    const auto &posture = posture_;
    const auto frame = stance_frame(ride.board, footing_);
    const Vec3 weight = kinetra::rotated({ride.board.weight.x, ride.board.weight.y, 0},
                                         kinetra::conjugate(side_on(footing_)));
    const float yaw = posture.toward;
    const float pitch = posture.pitch + posture.pushing * push_pitch - posture.toe_lean * pitch_per_lean;
    const Vec3 pelvis{
        weight.x - hips_back - posture.pitch * hips_back_per_pitch + posture.toe_lean * hips_per_lean,
        weight.y,
        kinetra::lerp(hip_height(ride.board.weight.z), hips_grabbing + posture.lift, posture.sit) -
            posture.pushing * push_drop};
    Aim aim;
    aim.pelvis = kinetra::to_world(frame, pelvis);
    aim.pelvis_turn = frame.rotation * turned(yaw * (pelvis_turn + posture.pushing * push_turn), pitch / 2);
    aim.chest_turn = frame.rotation * turned(yaw * (chest_turn + posture.pushing * push_turn / 2), pitch);
    aim.head_turn = frame.rotation * turned(yaw * head_turn, pitch / 4);
    const kinetra::Pose chest = chest_of(aim);
    const kinetra::Pose level{frame.position,
                              kinetra::rotation_between(kinetra::rotated(up, frame.rotation), ground_) *
                                  frame.rotation};
    for (std::size_t i = 0; i < 2; ++i) {
        Vec3 ankle = kinetra::to_world(frame, foot_place(i) + up * posture.lift);
        Quaternion sole = frame.rotation;
        if (strokes(i)) {
            const Vec3 stroke = push_place(push_phase_, kinetra::to_local(level, ankle), push_toward_);
            ankle = kinetra::lerp(ankle, kinetra::to_world(level, stroke), push_share_);
            sole = kinetra::slerp(sole, level.rotation, flat_on_the_ground(push_phase_) * push_share_);
        }
        aim.ankles[i] = kinetra::to_local(hips_of(aim), ankle);
        aim.feet[i] = sole * turned(side(i) * foot_splay, 0);
        const auto &arm = posture.arms[i];
        const Vec3 rest = mirrored(arm.rest, side(i)) + left * (side(i) * body::shoulder_width);
        aim.hands[i] =
            kinetra::lerp(rest, kinetra::to_local(chest, kinetra::to_world(frame, arm.hold)), arm.reach);
    }
    return aim;
}

RiderFigure::Aim RiderFigure::lying(const kinetra::SolidScene &scene, Vec3 from, float heading) {
    const Vec3 lowest = from - up * fall_drop;
    const auto bed = scene.sweep(from, lowest, body::pelvis_radius);
    const Vec3 away = bed && bed->surface.normal.z > steepest_bed ? bed->surface.normal : up;
    const Quaternion flat = kinetra::rotation_between(up, away) * kinetra::rotation_about(up, heading) *
                            kinetra::rotation_between(front, up);
    const auto along = [&flat](Vec3 place) { return kinetra::rotated(place, flat); };
    Aim aim;
    aim.pelvis = bed ? bed->center : lowest;
    aim.pelvis_turn = flat;
    const Vec3 head = laid_down(scene, aim.pelvis, aim.pelvis + along(up * trunk), away, body::head_radius);
    aim.chest_turn = aim.head_turn = kinetra::rotation_between(along(up), head - aim.pelvis) * flat;
    const kinetra::Pose chest = chest_of(aim);
    for (std::size_t i = 0; i < 2; ++i) {
        const Vec3 ankle = laid_down(scene, aim.pelvis, aim.pelvis + along({0, side(i) * 0.2f, -0.78f}), away,
                                     body::ankle_radius);
        aim.ankles[i] = kinetra::to_local(hips_of(aim), ankle);
        const Vec3 hand =
            laid_down(scene, chest.position, chest.position + along({0, side(i) * 0.77f, -0.12f}), away,
                      body::hand_radius);
        aim.hands[i] = kinetra::to_local(chest, hand);
        aim.feet[i] = flat * turned(side(i) * foot_splay, 0);
    }
    return aim;
}

RiderFigure::Aim RiderFigure::shifted(Aim aim, Vec3 by) {
    aim.pelvis = aim.pelvis + by;
    return aim;
}

RiderFigure::Aim RiderFigure::mixed(const Aim &a, const Aim &b, float share) {
    Aim aim;
    aim.pelvis = kinetra::lerp(a.pelvis, b.pelvis, share);
    aim.pelvis_turn = kinetra::slerp(a.pelvis_turn, b.pelvis_turn, share);
    aim.chest_turn = kinetra::slerp(a.chest_turn, b.chest_turn, share);
    aim.head_turn = kinetra::slerp(a.head_turn, b.head_turn, share);
    for (std::size_t i = 0; i < 2; ++i) {
        aim.ankles[i] = kinetra::lerp(a.ankles[i], b.ankles[i], share);
        aim.hands[i] = kinetra::lerp(a.hands[i], b.hands[i], share);
        aim.feet[i] = kinetra::slerp(a.feet[i], b.feet[i], share);
    }
    return aim;
}

RiderPose RiderFigure::joined(const Aim &aim, std::array<Vec3, 2> &elbow_sides) {
    RiderPose pose;
    const auto set = [&pose](Joint joint, Vec3 at) { pose.joints[static_cast<std::size_t>(joint)] = at; };
    const auto beside = [](Joint first, std::size_t limb, int step) {
        const int stride = first == Joint::left_shoulder ? 3 : 4;
        return static_cast<Joint>(static_cast<int>(first) + static_cast<int>(limb) * stride + step);
    };
    pose.pelvis = aim.pelvis_turn;
    pose.chest = aim.chest_turn;
    pose.head = aim.head_turn;
    pose.feet = aim.feet;
    const kinetra::Pose chest = chest_of(aim);
    const Vec3 neck = kinetra::to_world(chest, up * body::neck);
    set(Joint::pelvis, aim.pelvis);
    set(Joint::chest, chest.position);
    set(Joint::neck, neck);
    set(Joint::head, neck + kinetra::rotated(up * body::head, aim.head_turn));
    for (std::size_t i = 0; i < 2; ++i) {
        const Vec3 shoulder = kinetra::to_world(chest, left * (side(i) * body::shoulder_width));
        const Vec3 hand = kinetra::to_world(chest, aim.hands[i]);
        const Vec3 bend = kinetra::lerp(elbow_sides[i], mirrored(elbow_hint, side(i)), elbow_share);
        const auto arm = kinetra::two_joint_reach(shoulder, hand, body::upper_arm, body::lower_arm,
                                                  kinetra::rotated(bend, aim.chest_turn));
        const Vec3 along = kinetra::normalized(arm.end - shoulder), bent = arm.joint - shoulder;
        const Vec3 aside = bent - along * dot(bent, along);
        elbow_sides[i] =
            kinetra::length(aside) > stretched_arm
                ? kinetra::rotated(kinetra::normalized(aside), kinetra::conjugate(aim.chest_turn))
                : bend;
        set(beside(Joint::left_shoulder, i, 0), shoulder);
        set(beside(Joint::left_shoulder, i, 1), arm.joint);
        set(beside(Joint::left_shoulder, i, 2), arm.end);
        const Vec3 ankle = kinetra::to_world(hips_of(aim), aim.ankles[i]);
        const Vec3 hip = aim.pelvis + kinetra::rotated(left * (side(i) * body::hip_width), aim.pelvis_turn);
        const Vec3 knee_side =
            kinetra::cross(ankle - hip, kinetra::rotated({side(i) * -0.25f, 1, 0}, aim.pelvis_turn));
        const auto leg = kinetra::two_joint_reach(hip, ankle, body::upper_leg, body::lower_leg, knee_side);
        const float drop = body::toe_height - body::ankle_height;
        set(beside(Joint::left_hip, i, 0), hip);
        set(beside(Joint::left_hip, i, 1), leg.joint);
        set(beside(Joint::left_hip, i, 2), leg.end);
        set(beside(Joint::left_hip, i, 3), leg.end + kinetra::rotated({body::foot, 0, drop}, aim.feet[i]));
        (i == 0 ? pose.left_foot_on_board : pose.right_foot_on_board) = leg.reached;
    }
    return pose;
}

void RiderFigure::place() {
    pose_ = joined(aim_, elbow_sides_);
    const bool stands = !was_fallen_ && way_ >= 1 && posture_.lift < 1e-3f;
    pose_.left_foot_on_board = pose_.left_foot_on_board && stands && !strokes(0);
    pose_.right_foot_on_board = pose_.right_foot_on_board && stands && !strokes(1);
}

void RiderFigure::step(const kinetra::SolidScene &scene, const RiderState &ride, const RiderMoves &moves) {
    feel_the_ground(ride.board, feel::tick_seconds / posture_seconds);
    follow_push(ride);
    ease(coming_, wanted(ride, moves), feel::tick_seconds / posture_seconds);
    ease(posture_, coming_, feel::tick_seconds / posture_seconds);
    aim_ = ride.stance == Stance::fallen ? fall(scene, ride.board) : get_up(scene, ride);
    was_fallen_ = ride.stance == Stance::fallen;
    weight_ = ride.board.position;
    place();
}

}
