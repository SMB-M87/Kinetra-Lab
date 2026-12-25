#include "skatepark/presentation/board_turn.h"

#include "skatepark/feel.h"

#include <kinetra/simulation/rolling_body.h>
#include <kinetra/view/motion.h>

#include <algorithm>
#include <array>

namespace skatepark {
namespace {

using kinetra::Vec3;

constexpr float whole_at = 1 - feel::catch_help;
constexpr float drop = 0.06f, middle_height = 0.035f, let_go_seconds = 0.08f;

constexpr float wheel_radius = kinetra::RollingSettings{}.wheel_radius;
constexpr float truck_reach = kinetra::RollingSettings{}.wheelbase / 2,
                wheel_reach = kinetra::RollingSettings{}.track / 2;
constexpr std::array outermost{Vec3{0.25f, 0.122f, -wheel_radius}, Vec3{0.25f, 0.122f, wheel_radius},
                               Vec3{0.3f, 0.105f, 0.07f}, Vec3{0.4f, 0.05f, 0.125f}};

float lowest(const kinetra::Pose &turn) {
    float low = far_above_ground;
    for (const Vec3 at : outermost)
        for (const float end : {at.x, -at.x})
            for (const float side : {at.y, -at.y})
                low = std::min(low, kinetra::to_world(turn, {end, side, at.z}).z);
    return low + wheel_radius;
}

}

float clearance_under(const kinetra::SolidScene &scene, const kinetra::Pose &board) {
    constexpr float above = 0.05f;
    const Vec3 down = kinetra::rotated({0, 0, -1}, board.rotation);
    float clearance = far_above_ground;
    for (const Vec3 at :
         {Vec3{0, 0, above}, Vec3{truck_reach, wheel_reach, above}, Vec3{truck_reach, -wheel_reach, above},
          Vec3{-truck_reach, wheel_reach, above}, Vec3{-truck_reach, -wheel_reach, above}})
        if (const auto under = scene.cast({kinetra::to_world(board, at), down}, far_above_ground))
            clearance = std::min(clearance, under->distance - above - wheel_radius);
    return std::max(clearance, 0.f);
}

void BoardTurn::ticked(const TrickState &tricks, const std::function<float()> &clearance) {
    const auto asked = tricks.now.kind;
    const bool turns = asked != Trick::none && asked != Trick::grab;
    if (turns && asked != trick_.now.kind)
        put();
    if (turns) {
        trick_.now = tricks.now;
        turned_ = std::min(tricks.share() / whole_at, 1.f);
    } else if (trick_.now.kind == Trick::none || turned_ >= 1) {
        put();
        return;
    } else {
        turned_ = std::min(turned_ + feel::tick_seconds / let_go_seconds, 1.f);
    }
    before_ = now_;
    now_ = pose(turned_ < 1 ? clearance() : far_above_ground);
}

kinetra::Pose BoardTurn::pose(float clearance) const {
    constexpr int steps = 32;
    constexpr float touching = 0.001f;
    for (int step = steps; step > 0; --step)
        if (const auto turn = pressed(static_cast<float>(step) / steps);
            lowest(turn) >= -clearance - touching)
            return turn;
    return pressed(0);
}

kinetra::Pose BoardTurn::pressed(float share) const {
    auto shown = trick_;
    shown.seconds = kinetra::ease_in_out_cubic(turned_) * feel::flip_seconds;
    const bool stays_flat = shown.now.kind == Trick::shove_it;
    const auto turn = stays_flat ? shown.board_turn() : kinetra::slerp({}, shown.board_turn(), share);
    constexpr Vec3 middle{0, 0, middle_height};
    const float below = 4 * drop * turned_ * (1 - turned_) * share;
    return {middle - kinetra::rotated(middle, turn) - Vec3{0, 0, below}, turn};
}

SeenBoard BoardTurn::shown(SeenBoard board, float share) const {
    const kinetra::Pose turn{kinetra::lerp(before_.position, now_.position, share),
                             kinetra::slerp(before_.rotation, now_.rotation, share)};
    board.pose = {kinetra::to_world(board.pose, turn.position), board.pose.rotation * turn.rotation};
    return board;
}

}
