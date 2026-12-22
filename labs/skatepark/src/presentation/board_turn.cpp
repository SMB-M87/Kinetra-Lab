#include "skatepark/presentation/board_turn.h"

#include "skatepark/feel.h"

#include <kinetra/simulation/math.h>

#include <algorithm>

namespace skatepark {
namespace {

using kinetra::Vec3;

constexpr float whole_at = 1 - feel::catch_help;
constexpr float drop = 0.06f, middle_height = 0.035f, let_go_seconds = 0.08f;

float eased(float share) {
    return share * share * (3 - 2 * share);
}

}

void BoardTurn::ticked(const TrickState &tricks) {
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
    now_ = pose();
}

kinetra::Pose BoardTurn::pose() const {
    auto shown = trick_;
    shown.seconds = eased(turned_) * feel::flip_seconds;
    const auto turn = shown.board_turn();
    constexpr Vec3 middle{0, 0, middle_height};
    const float below = 4 * drop * turned_ * (1 - turned_);
    return {middle - kinetra::rotated(middle, turn) - Vec3{0, 0, below}, turn};
}

SeenBoard BoardTurn::shown(SeenBoard board, float share) const {
    const kinetra::Pose turn{kinetra::lerp(before_.position, now_.position, share),
                             kinetra::slerp(before_.rotation, now_.rotation, share)};
    board.pose = {kinetra::to_world(board.pose, turn.position), board.pose.rotation * turn.rotation};
    return board;
}

}
