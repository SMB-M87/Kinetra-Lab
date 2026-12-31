#include "capture/scenes/film_takes.h"
#include "capture/stage.h"

#include "reversi/opponents.h"
#include "reversi/presentation/insight_view.h"
#include "reversi/presentation/layout.h"
#include "reversi/presentation/screen.h"
#include "reversi/presentation/theme.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/ui/frame.h>
#include <kinetra/view/synthetic_input.h>

#include <algorithm>
#include <cstdint>
#include <stdexcept>

namespace capture {
namespace {
namespace ui = kinetra::ui;
using kinetra::Vec2;
using reversi::Opponent;

constexpr reversi::MatchSettings guessed_match{.seed = capture_seed, .opponent = Opponent::strategist};
constexpr float text_square = 26;
constexpr int longest_wait_steps = 60 * Stage::steps_per_second;

reversi::Move sensible_move(const reversi::Match &match) {
    const auto draw = capture_seed + static_cast<std::uint32_t>(match.moves().size());
    return reversi::answer(Opponent::strategist, match.position(), draw).move;
}

reversi::Layout board_only(Vec2 corner, float square) {
    constexpr ui::Rect unseen{{-4096, -4096}, {256, 128}};
    return {.board = {corner, Vec2{square, square} * float(reversi::board_side)},
            .human = unseen,
            .opponent = unseen,
            .status = unseen,
            .insight = unseen,
            .hint = unseen,
            .look_inside = unseen,
            .take_back = {},
            .new_game = unseen,
            .swap_color = unseen,
            .give_up = unseen,
            .beside = true,
            .game_buttons = false};
}
}

Guess::Guess(std::size_t moves) : table_(guessed_match, reversi::think_at_once), effects_(table_) {
    open_.turn_view();
    for (int step = 0; table_.match().moves().size() < moves; ++step) {
        if (step == longest_wait_steps)
            throw std::runtime_error("The film's Reversi game does not get under way");
        play_on();
        this->step();
    }
}

void Guess::play_on() {
    if (table_.stage() == reversi::Stage::choosing)
        table_.place(sensible_move(table_.match()).square);
}

double Guess::speed(int picture) {
    if (picture <= player_moves_at)
        return 1;
    return picture <= turned_by ? turning : thinking;
}

void Guess::step(double speed) {
    const double elapsed = Stage::step_seconds * speed;
    effects_.advance(elapsed, table_, reversi::theme().motion);
    table_.advance(elapsed);
    open_.advance(elapsed, table_);
    effects_.follow(table_);
}

const std::vector<reversi::Move> &Guess::expected() const {
    const auto *newest = table_.newest_answer();
    if (!newest)
        throw std::logic_error("The film's Reversi opponent has not moved yet");
    return newest->answer.principal_variation;
}

reversi::Move Guess::better_move() const {
    return reversi::answer(Opponent::solver, table_.match().position(), 0).move;
}

void Guess::unfold() {
    if (table_.stage() != reversi::Stage::choosing || !open_.on_board(table_))
        throw std::logic_error("The film unfolds a line that is not there");
    unfolded_ = std::min(unfolded_ + 1, expected().size() / 2);
}

void Guess::leave_the_line() {
    const auto move = better_move();
    if (std::ranges::find(expected(), move) != expected().end())
        throw std::logic_error("The film's Reversi player plays a move the opponent expected");
    if (!table_.place(move.square))
        throw std::logic_error("The film's Reversi player cannot play its move");
    effects_.follow(table_);
    unfolded_ = 0;
}

void Guess::draw(kinetra::Runtime &runtime, const Staging &staging) const {
    const ui::Theme look = reversi::theme();
    const Vec2 viewport = runtime.camera.viewport;
    const float square = viewport.y / staging.squares_high;
    const Vec2 corner = viewport / 2 - staging.middle * square;
    const kinetra::Input still = kinetra::SyntheticInput{}.next_frame();
    ui::FrameState state;
    const auto draw_board = [&](Vec2 at, bool with_line) {
        runtime.begin();
        const auto layout = board_only(at, square);
        ui::Frame frame(still, look, square / text_square, state, &runtime);
        reversi::play_screen(frame, layout, table_, effects_, {}, closed_, false);
        if (with_line)
            reversi::insight_marks(frame, layout, table_, open_);
    };
    runtime.set_theme(look);
    draw_board(corner, false);
    for (std::size_t own = 0; own < unfolded_; ++own) {
        const auto place = board_only(corner, square).square(expected()[2 * own + 1].square);
        kinetra::Camera2D inset;
        inset.viewport = place.size;
        runtime.draw_into(place, inset, [&] {
            draw_board(corner - place.corner, true);
            runtime.end();
        });
    }
    runtime.end();
}
}
