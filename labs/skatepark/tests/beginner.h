#pragma once

#include "ride_helpers.h"

#include <kinetra/simulation/random.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <random>
#include <string_view>

namespace skatepark::testing {

enum class Mix { push_or_steer, push_and_steer, push_steer_and_pop, all_in_turn, count };

constexpr std::string_view name(Mix mix) {
    constexpr std::array<std::string_view, static_cast<std::size_t>(Mix::count)> names{
        "push or steer, one at a time", "push while steering", "push, steer and pop at once",
        "push, steer, pop or brake, one at a time"};
    return names.at(static_cast<std::size_t>(mix));
}

class Beginner {
  public:
    Beginner(Mix mix, std::uint32_t seed) : mix_(mix), random_(seed) {}

    RideControls next() {
        if (mix_ == Mix::push_or_steer || mix_ == Mix::all_in_turn)
            one_at_a_time();
        else
            together();
        return held_;
    }

  private:
    bool over(float &left) {
        left -= feel::tick_seconds;
        return left <= 0;
    }
    float seconds(float least, float most) { return kinetra::uniform_between(random_, least, most); }
    float side() { return seconds(-1, 1) < 0 ? -1.f : 1.f; }

    void one_at_a_time() {
        if (!over(main_))
            return;
        held_ = {};
        const float choice = seconds(0, 1);
        const bool all = mix_ == Mix::all_in_turn;
        if (choice < (all ? 0.5f : 0.6f)) {
            held_.direction.y = 1;
            main_ = seconds(0.5f, 3);
        } else if (choice < (all ? 0.7f : 0.9f)) {
            held_.direction.x = side();
            main_ = seconds(0.3f, 1.2f);
        } else if (all && choice < 0.85f) {
            held_.pop = true;
            main_ = seconds(0.1f, 0.7f);
        } else if (all && choice < 0.95f) {
            held_.direction.y = -1;
            main_ = seconds(0.3f, 2);
        } else
            main_ = seconds(0.3f, 1.5f);
    }
    void together() {
        if (over(main_)) {
            held_.direction.y = 1 - held_.direction.y;
            main_ = held_.direction.y > 0 ? seconds(1, 4) : seconds(0.3f, 1.5f);
        }
        if (over(aside_)) {
            held_.direction.x = held_.direction.x == 0 ? side() : 0;
            aside_ = held_.direction.x != 0 ? seconds(0.2f, 1.2f) : seconds(0.5f, 3);
        }
        if (mix_ == Mix::push_steer_and_pop && over(pop_)) {
            held_.pop = !held_.pop;
            pop_ = held_.pop ? seconds(0.1f, 0.7f) : seconds(2, 6);
        }
    }

    Mix mix_;
    std::mt19937 random_;
    RideControls held_{};
    float main_{}, aside_{}, pop_{};
};

struct FirstMinute {
    int over_an_edge{}, against_a_wall{}, hung_up{}, other_falls{}, standstills{};
    float metres{};

    int falls() const { return over_an_edge + against_a_wall + hung_up + other_falls; }
    FirstMinute &operator+=(const FirstMinute &other) {
        over_an_edge += other.over_an_edge;
        against_a_wall += other.against_a_wall;
        hung_up += other.hung_up;
        other_falls += other.other_falls;
        standstills += other.standstills;
        metres += other.metres;
        return *this;
    }
};

inline bool runs_into_a_steep_face(const kinetra::RollingState &before, const kinetra::RollingState &after) {
    return std::ranges::any_of(after.wheels, [&before](const auto &wheel) {
        return wheel && std::abs(wheel->normal.z) < 0.5f && dot(wheel->normal, before.velocity) < -0.5f;
    });
}

inline FirstMinute first_minute(Ride &ride, Beginner beginner) {
    constexpr int minute = 60 * feel::ticks_per_second, just_before = feel::ticks_per_second / 2;
    constexpr float moved = 0.5f, still_too_long = 3, pushed_enough = 1.5f;
    FirstMinute seen;
    auto anchor = ride.at();
    float still = 0, pushed = 0;
    int last_edge = -just_before - 1;
    for (int tick = 0; tick < minute; ++tick) {
        const auto before = ride.rider.state();
        const auto controls = beginner.next();
        const auto events = ride.rider.step(ride.place.scene, controls);
        const auto &state = ride.rider.state();
        if (runs_into_a_steep_face(before.board, state.board))
            last_edge = tick;
        if (events.fell) {
            const auto &hit = state.board.weight_contact;
            if (before.still_seconds > feel::hung_up_seconds - 2 * feel::tick_seconds)
                ++seen.hung_up;
            else if (!hit || tick - last_edge > just_before)
                ++seen.other_falls;
            else if (std::abs(hit->normal.z) < 0.5f)
                ++seen.against_a_wall;
            else
                ++seen.over_an_edge;
        }
        if (state.stance != Stance::fallen)
            seen.metres += ride.rider.speed() * feel::tick_seconds;
        if (state.stance == Stance::fallen || kinetra::length(ride.at() - anchor) > moved) {
            anchor = ride.at();
            still = pushed = 0;
            continue;
        }
        const bool counted = still > still_too_long && pushed > pushed_enough;
        still += feel::tick_seconds;
        pushed += controls.direction.y > 0 ? feel::tick_seconds : 0;
        seen.standstills += !counted && still > still_too_long && pushed > pushed_enough;
    }
    return seen;
}

}
