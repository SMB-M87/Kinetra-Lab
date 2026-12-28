#include "skatepark/rider.h"

#include <kinetra/simulation/fingerprint.h>
#include <kinetra/simulation/state_text.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <stdexcept>

namespace skatepark {
namespace {

using kinetra::Vec3;

constexpr float above_everything = 100;
constexpr Vec3 up{0, 0, 1};

kinetra::RollingSettings settings(float help) {
    kinetra::RollingSettings board;
    board.brake_grip = feel::brake_grip;
    board.balance_help = feel::balance_help * help;
    board.settle_help = feel::settle_help * help;
    board.landing_help = feel::landing_help * help;
    board.landing_sight = feel::landing_sight;
    board.slide_grip = feel::slide_grip;
    return board;
}

void store_pose(kinetra::StateWriter &out, const char *tag, const kinetra::Pose &pose) {
    const auto &at = pose.position;
    const auto &turn = pose.rotation;
    out.line(tag) << at.x << at.y << at.z << turn.w << turn.x << turn.y << turn.z;
}

kinetra::Pose read_pose(kinetra::StateReader &in, const char *tag) {
    kinetra::Pose pose;
    auto &at = pose.position;
    auto &turn = pose.rotation;
    in.line(tag) >> at.x >> at.y >> at.z >> turn.w >> turn.x >> turn.y >> turn.z;
    return pose;
}

void add_pose(kinetra::Fingerprint &print, const kinetra::Pose &pose) {
    print.add(pose.position);
    print.add(pose.rotation.w);
    print.add(pose.rotation.vector());
}

std::array<float, 8> numbers(const RiderState &state) {
    return {state.travel,  state.stance_seconds, state.push_left,   state.stopped_seconds,
            state.backing, state.still_seconds,  state.air_seconds, state.safe_age};
}

bool sound(const kinetra::Pose &pose) {
    const float size = dot(pose.rotation, pose.rotation);
    return finite(pose.position) && std::isfinite(size) && size > 0;
}

bool lies_on_the_weight(const kinetra::RollingState &board) {
    return board.wheels_touching() < kinetra::RollingState::wheel_count && board.weight_contact &&
           board.weight_contact->normal.z > feel::hung_up_flatness;
}

bool rests_on_the_board(const kinetra::RollingState &board) {
    return board.wheels_touching() == 0 && board.board_contact.has_value();
}

bool holds_an_edge(const kinetra::RollingState &board) {
    return std::ranges::any_of(board.wheels, [&board](const auto &wheel) {
        return wheel && std::ranges::any_of(board.wheels, [&wheel](const auto &other) {
                   return other && dot(wheel->normal, other->normal) < feel::hung_up_facing &&
                          dot(other->point - wheel->point, wheel->normal) < 0;
               });
    });
}

bool noses_down(const kinetra::RollingState &board, float travel) {
    const auto touches = [&board](std::size_t wheel) { return board.wheels[wheel].has_value(); };
    const bool front = touches(0) || touches(1), back = touches(2) || touches(3);
    return (front != back || board.board_contact) && board.forward().z * travel < -feel::nose_down;
}

float nose_rise_rate(const kinetra::RollingState &board, float travel) {
    return -kinetra::rotated(board.angular_velocity, kinetra::conjugate(board.rotation)).y * travel;
}

bool only_lightly_off_the_ground(const RiderState &state) {
    const float reach =
        kinetra::peak_height(state.board.weight.z, state.board.weight_velocity.z, feel::weight_acceleration);
    return state.air_seconds < feel::light_wheels_seconds && state.board.up().z >= feel::push_flatness &&
           reach > feel::stand && reach < feel::stretch;
}

std::array<std::size_t, 2> leading_wheels(float travel) {
    return travel > 0 ? std::array<std::size_t, 2>{0, 1} : std::array<std::size_t, 2>{2, 3};
}

bool leads_on_level_ground(const kinetra::RollingState &board, float travel) {
    return std::ranges::all_of(leading_wheels(travel), [&board](std::size_t index) {
        const auto &wheel = board.wheels[index];
        return wheel && wheel->normal.z >= feel::push_flatness;
    });
}

Vec3 way_ahead(const kinetra::RollingState &board, float travel) {
    const Vec3 ahead = board.forward() * travel;
    if (!leads_on_level_ground(board, travel))
        return ahead;
    const Vec3 ground = board.wheels[leading_wheels(travel).front()]->normal;
    return kinetra::normalized(ahead - ground * dot(ahead, ground));
}

bool stands_on_one_plane(const kinetra::SolidScene &scene, const kinetra::Pose &pose, Vec3 slope) {
    constexpr float same_plane = 0.9999f, off_the_plane = 0.002f;
    const kinetra::RollingBody board({}, kinetra::rolling_state_at(pose));
    const float radius = board.settings().wheel_radius;
    for (std::size_t wheel = 0; wheel < kinetra::RollingState::wheel_count; ++wheel) {
        const auto under = scene.cast({board.wheel(wheel), -slope}, 2 * radius);
        if (!under || dot(under->surface.normal, slope) < same_plane ||
            std::abs(under->distance - radius) > off_the_plane)
            return false;
    }
    return true;
}

kinetra::Pose starting_at(const kinetra::SolidScene &scene, const Spot &spot) {
    constexpr float level_ground = 0.9999f;
    const kinetra::Pose level = standing_at(scene, spot);
    const auto hit =
        scene.cast({kinetra::at_height(spot.place, above_everything), -up}, 2 * above_everything);
    if (!hit || hit->surface.normal.z > level_ground || hit->surface.normal.z < feel::push_flatness)
        return level;
    const Vec3 slope = hit->surface.normal;
    const kinetra::Pose along{hit->point() + slope * kinetra::RollingSettings{}.wheel_radius,
                              kinetra::rotation_between(up, slope) * level.rotation};
    return stands_on_one_plane(scene, along, slope) ? along : level;
}

kinetra::Pose upright(const kinetra::RollingState &board) {
    const auto pose = board.pose();
    return {pose.position, pose.rotation * kinetra::rotation_about({1, 0, 0}, board.axle_lean.front())};
}

bool holds_up(const RideControls &controls) {
    return controls.direction.y > feel::stick_held;
}

bool holds_down(const RideControls &controls) {
    return controls.direction.y < -feel::stick_held;
}

bool flat_under(const kinetra::RollingState &board, float flatness) {
    return std::ranges::all_of(
        board.wheels, [flatness](const auto &wheel) { return !wheel || wheel->normal.z >= flatness; });
}

bool flies(const kinetra::RollingState &board) {
    return board.wheels_touching() == 0 && !board.sliding() && !board.board_contact;
}

float speed_aside(const kinetra::RollingState &board) {
    return std::abs(dot(board.velocity, cross(board.up(), board.forward())));
}

float lean_at(float speed) {
    const float share = std::clamp(
        (speed - feel::turn_speed_slow) / (feel::turn_speed_fast - feel::turn_speed_slow), 0.f, 1.f);
    return kinetra::lerp(feel::lean_slow, feel::lean_fast, share);
}

}

std::uint64_t RiderState::fingerprint() const {
    kinetra::Fingerprint print;
    print.add(board.fingerprint());
    print.add(static_cast<int>(stance));
    for (const float value : numbers(*this))
        print.add(value);
    add_pose(print, safe);
    add_pose(print, next_safe);
    print.add(proven);
    if (slips)
        print.add(slips);
    for (const auto count : {ticks, falls, pops})
        print.add(count);
    tricks.add_to(print);
    return print.value();
}

void RiderState::store(std::ostream &out) const {
    board.store(out);
    kinetra::StateWriter writer(out);
    writer.line("rider") << stance << travel << stance_seconds << push_left << stopped_seconds << backing
                         << still_seconds << air_seconds << safe_age << proven << slips << ticks << falls
                         << pops;
    store_pose(writer, "safe", safe);
    store_pose(writer, "next-safe", next_safe);
    tricks.store(writer);
}

RiderState RiderState::restored(std::istream &in) {
    RiderState state;
    state.board = kinetra::RollingState::restored(in);
    kinetra::StateReader reader(in);
    reader.line("rider") >> state.stance >> state.travel >> state.stance_seconds >> state.push_left >>
        state.stopped_seconds >> state.backing >> state.still_seconds >> state.air_seconds >>
        state.safe_age >> state.proven >> state.slips >> state.ticks >> state.falls >> state.pops;
    if (state.stance < Stance::riding || state.stance >= Stance::count)
        throw std::runtime_error("The rider has an unknown stance");
    state.safe = read_pose(reader, "safe");
    state.next_safe = read_pose(reader, "next-safe");
    state.tricks = TrickState::restored(reader);
    reader.end_line();
    if (!std::ranges::all_of(numbers(state), [](float value) { return std::isfinite(value); }) ||
        std::abs(state.travel) != 1 || std::abs(state.backing) > 1 || !sound(state.safe) ||
        !sound(state.next_safe))
        throw std::runtime_error(
            "A rider needs finite values, a direction of 1 or -1 and safe places with a rotation");
    return state;
}

kinetra::Pose standing_at(const kinetra::SolidScene &scene, const Spot &spot) {
    const auto hit =
        scene.cast({kinetra::at_height(spot.place, above_everything), -up}, 2 * above_everything);
    const float ground = hit ? hit->point().z : 0;
    return {kinetra::at_height(spot.place, ground + kinetra::RollingSettings{}.wheel_radius),
            kinetra::rotation_between({1, 0, 0}, kinetra::at_height(heading(spot.turn), 0))};
}

Rider::Rider(const kinetra::SolidScene &scene, const Spot &start, float help)
    : body_(settings(help)), start_(starting_at(scene, start)), help_(help) {
    state_.safe = state_.next_safe = start_;
    stand_up(start_);
}

void Rider::state(const RiderState &state) {
    state_ = state;
    body_.state(state.board);
    body_.settings(settings(state.stance == Stance::fallen ? 0 : help_));
}

float Rider::speed() const {
    return kinetra::length(state_.board.velocity);
}

float Rider::height() const {
    return state_.board.pose().position.z - body_.settings().wheel_radius;
}

void Rider::stand_up(const kinetra::Pose &at) {
    state_.board = kinetra::rolling_state_at(at, {0, 0, feel::stand});
    state_.stance = Stance::riding;
    state_.travel = 1;
    state_.stance_seconds = 0;
    state_.push_left = -feel::push_rest;
    state_.stopped_seconds = state_.backing = 0;
    state_.still_seconds = state_.air_seconds = 0;
    state_.safe = state_.next_safe = at;
    state_.safe_age = 0;
    state_.proven = state_.slips = false;
    state_.tricks.drop();
    body_.settings(settings(help_));
    body_.state(state_.board);
}

void Rider::fall() {
    state_.stance = Stance::fallen;
    state_.stance_seconds = 0;
    ++state_.falls;
    state_.slips = false;
    state_.tricks.drop();
    body_.settings(settings(0));
}

bool Rider::fallen_now(Vec3 before) const {
    const auto &board = state_.board;
    const bool hit =
        board.weight_contact && (kinetra::length(board.velocity - before) > feel::bump_speed * help_ ||
                                 board.up().z < feel::bump_lean);
    return hit || state_.still_seconds > feel::hung_up_seconds || state_.air_seconds > feel::lost_seconds;
}

void Rider::lie() {
    if (state_.stance_seconds > feel::lie_seconds || state_.air_seconds > feel::lost_seconds)
        stand_up(state_.proven ? state_.safe : start_);
}

void Rider::notice_ground() {
    const auto &board = state_.board;
    const bool in_the_air = flies(board);
    const bool hangs =
        (in_the_air || rests_on_the_board(board) || lies_on_the_weight(board) || holds_an_edge(board)) &&
        speed() < feel::hung_up_speed;
    state_.still_seconds = hangs ? state_.still_seconds + feel::tick_seconds : 0;
    if (in_the_air) {
        state_.air_seconds += feel::tick_seconds;
        return;
    }
    state_.air_seconds = 0;
    const float along = board.forward_speed();
    if (std::abs(along) > feel::travel_speed)
        state_.travel = along > 0 ? 1.f : -1.f;
}

void Rider::remember_safe_place() {
    const auto &board = state_.board;
    if (state_.stance != Stance::riding || board.sliding() ||
        board.wheels_touching() < kinetra::RollingState::wheel_count || board.up().z < feel::safe_flatness ||
        !flat_under(board, feel::safe_flatness))
        return;
    state_.safe_age += feel::tick_seconds;
    if (state_.safe_age < feel::safe_seconds)
        return;
    state_.safe_age = 0;
    state_.proven = state_.proven || state_.next_safe != state_.safe;
    state_.safe = state_.next_safe;
    state_.next_safe = upright(board);
}

void Rider::push(const RideControls &controls, kinetra::RollingControls &out) {
    if (state_.slips) {
        state_.push_left = 0;
        return;
    }
    const auto &board = state_.board;
    const float speed = std::abs(board.forward_speed());
    if (holds_up(controls) && state_.push_left <= -feel::push_rest)
        state_.push_left = feel::push_seconds;
    if (state_.push_left > 0 && speed < feel::push_top_speed && flat_under(board, feel::push_flatness))
        out.push = feel::push_force * state_.travel;
}

void Rider::slow_down(const RideControls &controls, kinetra::RollingControls &out) {
    const float along = state_.board.forward_speed();
    state_.push_left = -feel::push_rest;
    if (state_.backing != 0) {
        if (along * state_.backing < feel::back_off_top_speed)
            out.push = feel::back_off_force * state_.backing;
        else
            out.brake = -controls.direction.y;
        return;
    }
    out.brake = -controls.direction.y;
    state_.stopped_seconds =
        std::abs(along) < feel::back_off_speed ? state_.stopped_seconds + feel::tick_seconds : 0;
    if (state_.stopped_seconds > feel::back_off_wait)
        state_.backing = -state_.travel;
}

void Rider::on_the_ground(const RideControls &controls, kinetra::RollingControls &out) {
    const auto &board = state_.board;
    const float speed = std::abs(board.forward_speed());
    out.lean = -controls.direction.x * lean_at(speed) * state_.travel;
    if (holds_down(controls)) {
        slow_down(controls, out);
        return;
    }
    state_.stopped_seconds = state_.backing = 0;
    if (state_.stance == Stance::riding)
        push(controls, out);
}

void Rider::on_an_edge(const RideControls &controls, kinetra::RollingControls &out) const {
    out.lean = -controls.direction.x * feel::grind_lean * state_.travel;
    out.slide = std::abs(state_.board.forward_speed()) > feel::grind_slowest;
}

void Rider::in_the_air(const RideControls &controls, kinetra::RollingControls &out, RideEvents &events) {
    events.trick_started = state_.tricks.fly(controls, state_.air_seconds, state_.travel);
    if (!state_.tricks.stops_turning(controls))
        out.spin.z = -controls.direction.x * feel::air_turn;
    const bool just_let_go =
        state_.tricks.grind_seconds > 0 && state_.air_seconds < feel::grind_again_seconds;
    out.slide = !just_let_go && std::abs(state_.board.forward_speed()) > feel::grind_catch &&
                state_.board.velocity.z <= 0;
}

void Rider::judge_tricks(const RiderState &before, RideEvents &events) {
    const auto &board = state_.board;
    if (airborne())
        return;
    const auto wheel = std::ranges::find_if(board.wheels, [](const auto &each) { return each.has_value(); });
    const auto &down = wheel != board.wheels.end() ? *wheel : board.board_contact;
    if (before.air_seconds > feel::landing_air_seconds && down)
        events.landing_speed = std::max(0.f, -dot(before.board.velocity, down->normal));
    const bool grinds = grinding(), rolls = board.wheels_touching() == kinetra::RollingState::wheel_count;
    if (state_.tricks.misses(help_)) {
        fall();
        return;
    }
    const bool next_grind = events.grind_started && before.air_seconds > feel::grind_break_seconds;
    if ((next_grind || (rolls && !grinds)) && state_.tricks.leave_the_edge())
        events.grind_landed = state_.tricks.last;
    if (grinds)
        state_.tricks.grind(state_.travel);
    const auto end = state_.tricks.touch_down(help_, grinds || rolls);
    events.trick_landed = events.grind_landed || end == TrickEnd::landed;
}

void Rider::move_weight(const RideControls &controls, kinetra::RollingControls &out) {
    const auto &board = state_.board;
    out.weight = {0, 0, feel::stand};
    out.weight_speed = feel::weight_speed;
    out.weight_acceleration = feel::weight_acceleration;
    if (state_.stance == Stance::crouching)
        out.weight.z = feel::crouch;
    else if (state_.stance == Stance::popping) {
        out.weight.z = feel::stretch;
        out.weight_speed = feel::pop_speed;
        out.weight_acceleration = feel::pop_acceleration;
        if (grinding())
            out.weight.y = -controls.direction.x * feel::grind_pop_aside * state_.travel;
    } else if (grinding()) {
        return;
    } else if (state_.tricks.grind_seconds > 0) {
        out.weight.z = feel::edge_end_stand;
        out.weight_speed = feel::pump_speed;
        out.weight_acceleration = feel::pump_acceleration;
    } else if (state_.backing == 0 && state_.air_seconds < feel::left_the_ground &&
               nose_rise_rate(board, state_.travel) < -feel::nose_thrown) {
        out.weight.z = feel::tucked;
        out.weight_speed = feel::pump_speed;
        out.weight_acceleration = feel::pump_acceleration;
    } else if (state_.backing == 0 && noses_down(board, state_.travel) &&
               flat_under(board, feel::push_flatness)) {
        out.weight = {-feel::lean_back * state_.travel, 0, feel::crouch};
    } else if (airborne()) {
        if (!only_lightly_off_the_ground(state_)) {
            out.weight_speed = feel::tuck_speed;
            out.weight_acceleration = feel::pop_acceleration;
        }
    } else if (holds_up(controls)) {
        const bool hollow = nose_rise_rate(board, state_.travel) > feel::pump_turning;
        if (hollow || !flat_under(board, feel::push_flatness)) {
            out.weight.z = hollow ? feel::pump_high : feel::pump_low;
            out.weight_speed = feel::pump_speed;
            out.weight_acceleration = feel::pump_acceleration;
        }
    }
}

std::optional<Rider::Edge> Rider::meets_an_edge(const kinetra::SolidScene &scene) const {
    const auto &board = state_.board;
    const Vec3 ahead = way_ahead(board, state_.travel);
    const float reach = std::max(0.f, dot(board.velocity, ahead)) * feel::tick_seconds + feel::edge_seen;
    const Vec3 above = board.up() * feel::edge_climbed;
    const auto steep = [&](const std::optional<kinetra::SceneHit> &hit, float steepness) {
        if (!hit)
            return false;
        const Vec3 normal = hit->surface.normal;
        return normal.z < steepness && dot(normal, board.up()) < steepness &&
               dot(normal, ahead) < -feel::edge_facing;
    };
    const auto rises_above = [&](const Vec3 &from) {
        return steep(scene.sweep(from, from + ahead * (reach + feel::edge_climbed), feel::edge_feeler),
                     feel::edge_corner);
    };
    for (const std::size_t index : leading_wheels(state_.travel)) {
        const Vec3 wheel = body_.wheel(index);
        const auto met = scene.sweep(wheel, wheel + ahead * reach, feel::edge_feeler);
        const bool edge =
            steep(met, feel::edge_steepness) ||
            (steep(met, feel::edge_corner) &&
             steep(scene.cast({wheel, ahead}, reach + 2 * feel::edge_feeler), feel::edge_steepness));
        if (edge && (state_.stance == Stance::crouching || rises_above(wheel + above)))
            return Edge{.away = met->surface.normal,
                        .above_the_legs = rises_above(wheel + board.up() * feel::stand)};
    }
    return std::nullopt;
}

void Rider::drift_back_in_the_air(const Edge &edge, float slowest) {
    auto &board = state_.board;
    const Vec3 away = kinetra::normalized({edge.away.x, edge.away.y, 0});
    const float into = -dot(board.velocity, away), back = std::max(into * feel::edge_back_share, slowest);
    if (into + back <= 0)
        return;
    const bool keeps_falling = edge.above_the_legs || board.velocity.z < -feel::pop_speed;
    board.velocity = board.velocity + away * (into + back);
    if (!keeps_falling)
        board.velocity.z = board.forward().z * (-back * state_.travel);
}

void Rider::roll_back_from_an_edge(const kinetra::SolidScene &scene, const RideControls &controls) {
    const bool rolls = state_.stance == Stance::riding || state_.stance == Stance::crouching;
    auto &board = state_.board;
    const bool comes_down = airborne() && board.velocity.z < 0;
    const bool stands = state_.stance == Stance::crouching
                            ? state_.air_seconds < feel::edge_crouch_lift
                            : board.wheels_touching() == kinetra::RollingState::wheel_count ||
                                  leads_on_level_ground(board, state_.travel);
    if (!rolls || !(stands || comes_down) || state_.backing != 0 || grinding() ||
        nose_rise_rate(board, state_.travel) < -feel::edge_tipping)
        return;
    const float along = board.forward_speed() * state_.travel;
    const bool arrives = along > feel::edge_slowest || (holds_up(controls) && along > -feel::edge_slowest);
    if (!arrives || along > feel::edge_catch_speed * help_)
        return;
    const auto edge = meets_an_edge(scene);
    if (!edge)
        return;
    const float slowest = holds_up(controls) ? feel::edge_back_speed : 0;
    if (stands)
        board.velocity =
            board.forward() * (-std::max(along * feel::edge_back_share, slowest) * state_.travel);
    else
        drift_back_in_the_air(*edge, slowest);
    body_.state(board);
}

bool Rider::keeps_sliding() const {
    return state_.slips && !grinding() && state_.air_seconds <= feel::landing_air_seconds &&
           speed_aside(state_.board) > feel::slip_speed;
}

bool Rider::lands_crosswise(const RiderState &before) const {
    return before.stance != Stance::fallen && before.air_seconds > feel::landing_air_seconds &&
           !flies(state_.board) && !grinding() && speed_aside(before.board) > feel::slip_start_speed;
}

kinetra::RollingSettings Rider::board_under(const RideControls &controls) const {
    auto board = settings(state_.stance == Stance::fallen ? 0 : help_);
    const bool on_level_wheels =
        state_.board.wheels_touching() > 0 && flat_under(state_.board, feel::push_flatness);
    const bool slow = state_.board.board_contact ? speed() < feel::off_the_edge_speed
                                                 : on_level_wheels && speed() < feel::hung_up_speed;
    if (holds_up(controls) && slow)
        board.settle_help = 0;
    return board;
}

void Rider::roll(const kinetra::SolidScene &scene, const kinetra::RollingControls &controls,
                 kinetra::RollingSettings board, bool slips) {
    if (slips)
        board.grip = feel::slip_grip;
    body_.settings(board);
    body_.step(scene, controls, feel::tick_seconds);
    state_.board = body_.state();
    state_.slips = slips;
}

RideEvents Rider::step(const kinetra::SolidScene &scene, const RideControls &controls) {
    ++state_.ticks;
    if (controls.restart) {
        stand_up(start_);
        return {};
    }
    RideEvents events;
    kinetra::RollingControls out;
    state_.stance_seconds += feel::tick_seconds;
    state_.tricks.same_press = state_.tricks.same_press && controls.trick;
    state_.push_left = std::max(state_.push_left - feel::tick_seconds, -feel::push_rest);
    if (state_.stance == Stance::fallen)
        out.brake = 1;
    else {
        const auto change = [this](Stance next) {
            state_.stance = next;
            state_.stance_seconds = 0;
        };
        const bool grounded = !airborne();
        const bool dropped = state_.stance == Stance::crouching && state_.air_seconds > feel::left_the_ground;
        const bool popped =
            state_.stance == Stance::popping &&
            (state_.board.weight.z >= feel::stretch_enough || state_.stance_seconds > feel::pop_seconds);
        if (dropped || popped)
            change(Stance::riding);
        else if (state_.stance == Stance::riding && grounded && controls.pop)
            change(Stance::crouching);
        else if (state_.stance == Stance::crouching && !controls.pop &&
                 state_.board.weight.z <= feel::crouch_enough) {
            change(Stance::popping);
            ++state_.pops;
            events.popped = true;
        }
        if (!grounded)
            in_the_air(controls, out, events);
        else if (grinding())
            on_an_edge(controls, out);
        else if (state_.stance != Stance::popping || !controls.trick)
            on_the_ground(controls, out);
        move_weight(controls, out);
        roll_back_from_an_edge(scene, controls);
    }
    const RiderState before = state_;
    const auto board = board_under(controls);
    roll(scene, out, board, keeps_sliding());
    if (!state_.slips && lands_crosswise(before)) {
        body_.state(before.board);
        roll(scene, out, board, true);
    }
    notice_ground();
    events.grind_started = grinding() && !before.board.sliding();
    events.grind_ended = !grinding() && before.board.sliding();
    if (state_.stance == Stance::fallen) {
        lie();
        return events;
    }
    if (fallen_now(before.board.velocity))
        fall();
    else
        judge_tricks(before, events);
    events.fell = state_.stance == Stance::fallen;
    if (!events.fell)
        remember_safe_place();
    return events;
}

}
