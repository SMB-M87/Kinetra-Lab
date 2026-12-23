#include "skatepark/tricks.h"

#include "skatepark/feel.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string_view>

namespace skatepark {
namespace {

std::string_view plain_name(Trick kind) {
    switch (kind) {
    case Trick::kickflip:
        return "kickflip";
    case Trick::heelflip:
        return "heelflip";
    case Trick::shove_it:
        return "shove-it";
    case Trick::grab:
        return "grab";
    case Trick::grind:
        return "50-50 grind";
    case Trick::none:
    case Trick::count:
        break;
    }
    return "";
}

bool in_the_air(Trick kind) {
    return kind >= Trick::none && kind < Trick::grind;
}

}

std::string name(const LandedTrick &trick) {
    const auto plain = plain_name(trick.kind);
    return (trick.backwards && !plain.empty() ? "fakie " : "") + std::string(plain);
}

Trick asked_trick(const RideControls &controls) {
    const auto [aside, ahead] = controls.direction;
    if (!controls.trick || std::max(std::abs(aside), std::abs(ahead)) <= feel::stick_held)
        return Trick::none;
    if (std::abs(aside) >= std::abs(ahead))
        return aside < 0 ? Trick::kickflip : Trick::heelflip;
    return ahead > 0 ? Trick::grab : Trick::shove_it;
}

bool TrickState::stops_turning(const RideControls &controls) const {
    const bool may_start = now.kind == Trick::none && !same_press;
    return controls.trick && now.kind != Trick::grab && (may_start || now.kind != Trick::none);
}

float TrickState::share() const {
    if (now.kind == Trick::none)
        return 0;
    return std::min(seconds / (now.kind == Trick::grab ? feel::grab_seconds : feel::flip_seconds), 1.f);
}

kinetra::Quaternion TrickState::board_turn() const {
    const float half_turn = 2 * kinetra::asin(1);
    switch (now.kind) {
    case Trick::kickflip:
        return kinetra::rotation_about({1, 0, 0}, -2 * half_turn * share());
    case Trick::heelflip:
        return kinetra::rotation_about({1, 0, 0}, 2 * half_turn * share());
    case Trick::shove_it:
        return kinetra::rotation_about({0, 0, 1}, half_turn * share());
    default:
        return {};
    }
}

bool TrickState::fly(const RideControls &controls, float air_seconds, float travel) {
    if (now.kind != Trick::none) {
        if (now.kind != Trick::grab || same_press)
            seconds += feel::tick_seconds;
        return false;
    }
    const auto asked = asked_trick(controls);
    if (same_press || asked == Trick::none || air_seconds < feel::trick_air_seconds)
        return false;
    now = {asked, travel < 0};
    seconds = 0;
    same_press = true;
    return true;
}

bool TrickState::misses(float help) const {
    return now.kind != Trick::none && now.kind != Trick::grab && share() > feel::trick_begun &&
           share() < 1 - feel::catch_help * help;
}

TrickEnd TrickState::touch_down(float help, bool settled) {
    if (now.kind == Trick::none)
        return TrickEnd::nothing;
    if (misses(help))
        return TrickEnd::missed;
    const bool done = share() >= (now.kind == Trick::grab ? 1 : 1 - feel::catch_help * help);
    if (done && !settled)
        return TrickEnd::nothing;
    if (done)
        earn(now);
    now = {};
    seconds = 0;
    return done ? TrickEnd::landed : TrickEnd::nothing;
}

void TrickState::grind(float travel) {
    if (grind_seconds == 0)
        grind_backwards = travel < 0;
    grind_seconds += feel::tick_seconds;
}

bool TrickState::leave_the_edge() {
    const bool long_enough = grind_seconds >= feel::grind_seconds;
    if (long_enough)
        earn({Trick::grind, grind_backwards});
    grind_seconds = 0;
    grind_backwards = false;
    return long_enough;
}

void TrickState::drop() {
    now = {};
    seconds = grind_seconds = 0;
    grind_backwards = false;
}

void TrickState::earn(const LandedTrick &trick) {
    last = trick;
    ++landed;
}

void TrickState::add_to(kinetra::Fingerprint &print) const {
    if (*this == TrickState{})
        return;
    for (const auto &trick : {now, last}) {
        print.add(static_cast<int>(trick.kind));
        print.add(trick.backwards);
    }
    print.add(seconds);
    print.add(same_press);
    print.add(grind_seconds);
    print.add(grind_backwards);
    print.add(landed);
}

void TrickState::store(kinetra::StateWriter &out) const {
    out.line("tricks") << now.kind << now.backwards << seconds << same_press << grind_seconds
                       << grind_backwards << last.kind << last.backwards << landed;
}

TrickState TrickState::restored(kinetra::StateReader &in) {
    TrickState state;
    in.line("tricks") >> state.now.kind >> state.now.backwards >> state.seconds >> state.same_press >>
        state.grind_seconds >> state.grind_backwards >> state.last.kind >> state.last.backwards >>
        state.landed;
    if (!in_the_air(state.now.kind) || state.last.kind < Trick::none || state.last.kind >= Trick::count)
        throw std::runtime_error("The rider does an unknown trick");
    for (const float value : {state.seconds, state.grind_seconds})
        if (!std::isfinite(value) || value < 0)
            throw std::runtime_error("A trick needs a time of 0 or more");
    return state;
}

}
