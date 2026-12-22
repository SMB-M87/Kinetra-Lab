#include "reversi/presentation/effects.h"
#include "reversi/presentation/theme.h"

#include <algorithm>
#include <cmath>

namespace reversi {
namespace {
constexpr double breath_seconds = 0.8, grow_seconds = 0.12;
constexpr float breath_growth = 0.14f, pointed_growth = 0.40f;
constexpr float resting_glow = 0.75f;
constexpr float spark_drag = 3;
constexpr int place_sparks = 10, won_sparks = 3;

float share_of(double done, double whole) {
    return static_cast<float>(std::clamp(done / whole, 0.0, 1.0));
}

bool still(const kinetra::ui::Motion &motion) {
    return kinetra::transition_seconds(flip_seconds, motion) <= 0;
}

MomentKind result(const Match &match) {
    const auto end = match.result();
    if (end == Result::drawn)
        return MomentKind::drew;
    return end == Result::won ? MomentKind::won : MomentKind::lost;
}
}

Effects::Effects(const Table &table)
    : seed_(table.match().settings().seed), moves_(table.match().moves().size()),
      take_backs_(table.match().take_backs()),
      placed_(kinetra::feedback_tight.pulse_seconds, kinetra::feedback_tight.pulse_growth,
              kinetra::feedback_tight.pulse_ring),
      breath_(breath_seconds), pointed_at_(square_count, kinetra::Transition(grow_seconds)),
      sparks_(table.match().settings().seed, {}, spark_drag) {
}

void Effects::follow(const Table &table) {
    const std::size_t moves = table.match().moves().size();
    const bool new_game = table.match().settings().seed != seed_ ||
                          (moves < moves_ && table.match().take_backs() == take_backs_);
    if (new_game || table.match().take_backs() != take_backs_) {
        *this = Effects(table);
        since_ = new_game ? 0 : start_seconds;
        return;
    }
    if (table.match().given_up() && !given_up_) {
        given_up_ = true;
        settled_ = false;
    }
    if (moves == moves_)
        return;
    moves_ = moves;
    since_ = 0;
    settled_ = false;
    const Move move = table.newest_turn().move;
    if (move.is_pass())
        return;
    placed_.trigger();
    moments_.push_back({MomentKind::place, move.square});
}

void Effects::advance(double elapsed, const Table &table, const kinetra::ui::Motion &motion) {
    moments_.clear();
    const double passed = std::isfinite(elapsed) && elapsed > 0 ? elapsed : 0;
    placed_.advance(passed);
    if (motion.particle_scale <= 0)
        sparks_.clear();
    sparks_.advance(passed);
    breathe(passed, motion);
    for (Square square = 0; square < square_count; ++square) {
        auto &grown = pointed_at_[square];
        grown.set_open(pointed_ == square);
        grown.advance(passed, motion);
    }
    const double before = since_;
    since_ += passed;
    const Turned &turned = table.newest_turn();
    for (Square square = 0; square < square_count; ++square) {
        if ((turned.flipped & square_bit(square)) == 0)
            continue;
        const int steps = steps_between(turned.move.square, square);
        if (before < flip_start(steps) && since_ >= flip_start(steps))
            moments_.push_back({MomentKind::flip, square, steps});
    }
    if (settled_ || since_ < turn_seconds(turned))
        return;
    settled_ = true;
    if (table.stage() == Stage::passing)
        moments_.push_back({MomentKind::pass});
    else if (table.stage() == Stage::over)
        moments_.push_back({result(table.match())});
}

void Effects::breathe(double elapsed, const kinetra::ui::Motion &motion) {
    if (still(motion))
        breath_.close();
    else if (breath_.settled())
        breath_.toggle();
    breath_.advance(elapsed, motion);
}

DiscPose Effects::disc(Square square, const Table &table, const kinetra::ui::Motion &motion) const {
    const Position &position = table.match().position();
    const Bitboard bit = square_bit(square);
    DiscPose pose{.side = (position.of(Side::black) & bit) != 0 ? Side::black : Side::white};
    const Turned &turned = table.newest_turn();
    if ((turned.flipped & bit) != 0) {
        if (still(motion)) {
            pose.marked = since_ < turn_seconds(turned);
            return pose;
        }
        const double start = flip_start(steps_between(turned.move.square, square));
        const float turn = kinetra::ease_in_out_cubic(share_of(since_ - start, flip_seconds));
        pose.open = std::abs(1 - 2 * turn);
        if (turn < 0.5f)
            pose.side = opponent(turned.side);
    } else if (!turned.move.is_pass() && turned.move.square == square) {
        pose.swell = placed_.scale(motion);
    } else if (moves_ == 0 && !still(motion)) {
        const int before = disc_count(~position.empty() & (bit - 1));
        const float flown = share_of(since_ - before * flight_step_seconds, flight_seconds);
        if (flown < 1)
            pose.flight = kinetra::ease_out_cubic(flown);
    }
    return pose;
}

float Effects::ring_scale(Square square) const {
    return 1 + breath_growth * kinetra::ease_in_out_cubic(breath_.progress()) +
           pointed_growth * kinetra::ease_out_cubic(pointed_at_[square].progress());
}

float Effects::glow(const kinetra::ui::Motion &motion) const {
    return resting_glow + (1 - resting_glow) * placed_.envelope(motion);
}

bool Effects::end_shown(const Table &table) const {
    return table.stage() == Stage::over && since_ >= turn_seconds(table.newest_turn()) + end_hold_seconds;
}

void Effects::throw_sparks(const Table &table, const Layout &layout, const kinetra::Camera2D &camera,
                           const kinetra::ui::Motion &motion) {
    const float cell = camera.world_length(layout.square(0).size.x);
    const auto burst = [&](Square square, int count) {
        sparks_.emit({.position = camera.screen_to_world(layout.square(square).center()),
                      .count = count,
                      .min_speed = 2 * cell,
                      .max_speed = 5 * cell,
                      .min_life = 0.25f,
                      .max_life = 0.60f,
                      .size = 0.08f * cell,
                      .color = board_color::choice},
                     motion);
    };
    for (const Moment &moment : moments_)
        if (moment.kind == MomentKind::place)
            burst(moment.square, place_sparks);
        else if (moment.kind == MomentKind::won)
            for (Square square = 0; square < square_count; ++square)
                if ((table.match().position().of(table.match().settings().human) & square_bit(square)) != 0)
                    burst(square, won_sparks);
}
}
