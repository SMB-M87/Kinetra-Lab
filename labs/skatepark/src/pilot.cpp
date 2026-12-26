#include "skatepark/pilot.h"

#include <algorithm>
#include <cmath>

namespace skatepark {
namespace {

using kinetra::Vec2;

constexpr float back_off_seconds = 3.5f, rolling_back = 0.6f;
constexpr float sight = 2.5f, line_sight = 1.5f, reached = 0.8f;
constexpr float steer_gain = 2.5f, too_slow = 0.3f, slow_enough = 1;
constexpr float sharp_turn = 0.8f, turning_speed = 2, speed_slack = 0.25f;
constexpr float cross_seconds = 7, drop_in_seconds = 2.5f, reach_seconds = 4.5f;
constexpr float run_out = 1.2f, back_out = 0.8f;
constexpr float crouch_seconds = 0.3f;
constexpr std::uint64_t brake_ticks = 48;

Vec2 flat(kinetra::Vec3 v) {
    return {v.x, v.y};
}

}

void Pilot::enter(Stage stage) {
    stage_ = stage;
    stage_seconds_ = slow_seconds_ = 0;
}

RideControls Pilot::toward(const Rider &rider, Vec2 target) const {
    const auto &board = rider.state().board;
    const Vec2 to = kinetra::normalized(target - flat(board.pose().position));
    const Vec2 going = kinetra::normalized(flat(board.forward()) * rider.state().travel);
    const float left = kinetra::cross(going, to);
    float turn = std::clamp(-left * steer_gain, -1.f, 1.f);
    if (kinetra::dot(going, to) < 0)
        turn = left > 0 ? -1.f : 1.f;
    const bool sharp = kinetra::dot(going, to) < sharp_turn;
    const float wanted = sharp ? std::min(plan_.speed, turning_speed) : plan_.speed;
    const float faster = rider.speed() - wanted;
    return {.direction = {turn, faster > speed_slack ? -1.f : faster < -speed_slack ? 1.f : 0.f}};
}

RideControls Pilot::approach(const Rider &rider, Vec2 place) {
    auto &route = plan_.route;
    if (route.empty() || stage_seconds_ > plan_.seconds) {
        enter(Stage::finished);
        return {};
    }
    const Vec2 target = lines_->ahead(place, route, sight);
    if (route.size() == 1 && kinetra::distance(place, target) < reached)
        enter(plan_.line ? Stage::cross : Stage::finished);
    return toward(rider, target);
}

RideControls Pilot::cross(const Rider &rider, Vec2 place) {
    const Line &line = *plan_.line;
    const float along = line.along(place), aside = line.aside(place);
    been_over_ = been_over_ || line.over(place);
    const bool past = along > line.half_length + run_out;
    const bool came_back = been_over_ && along < -line.half_length - back_out;
    const float over_seconds = line.uphill ? drop_in_seconds : cross_seconds;
    if (((past || came_back) && !rider.airborne()) ||
        stage_seconds_ > (been_over_ ? over_seconds : reach_seconds)) {
        enter(Stage::finished);
        return {};
    }
    const bool going_back = kinetra::dot(flat(rider.state().board.velocity), line.way) < 0 && been_over_;
    const float next = along + (going_back ? -line_sight : line_sight);
    auto controls = toward(rider, line.at(next, plan_.aside));
    if (going_back || std::abs(aside - plan_.aside) > line_sight)
        controls.direction.y = 0;
    if (plan_.pop && !popped_ && !going_back) {
        const float ready = -line.half_length - plan_.pop_before;
        controls.pop = along > ready - rider.speed() * crouch_seconds && along < ready;
        popped_ = along >= ready;
    }
    return controls;
}

RideControls Pilot::steer(const Rider &rider) {
    stage_seconds_ += feel::tick_seconds;
    slow_seconds_ = rider.speed() < too_slow ? slow_seconds_ + feel::tick_seconds : 0;
    const Vec2 place = flat(rider.state().board.pose().position);
    if (plan_.restart) {
        enter(Stage::finished);
        return {.restart = true};
    }
    if (stage_ == Stage::wriggle) {
        if (stage_seconds_ < plan_.seconds)
            return {.direction = {*plan_.wriggle, plan_.back_off ? -1.f : 1.f}};
        enter(Stage::finished);
        return {};
    }
    if (stage_ == Stage::back_off) {
        const float travel = rider.state().travel;
        if (first_travel_ == 0)
            first_travel_ = travel;
        const bool turned = travel != first_travel_ && rider.speed() > rolling_back;
        if (plan_.back_off && !turned && stage_seconds_ < back_off_seconds)
            return {.direction = {0, -1}};
        enter(plan_.line && plan_.route.empty() ? Stage::cross : Stage::approach);
    }
    if (slow_seconds_ > slow_enough) {
        enter(Stage::finished);
        return {};
    }
    if (stage_ == Stage::approach)
        return approach(rider, place);
    if (stage_ == Stage::cross)
        return cross(rider, place);
    return {};
}

RideControls hold_still(const Rider &rider) {
    return {.direction = {0, rider.state().ticks % brake_ticks == 0 ? 0.f : -1.f}};
}

}
