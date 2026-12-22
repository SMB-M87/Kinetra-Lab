#include "capture/scenes/reversi.h"

#include "capture/stage.h"

#include "reversi/match.h"
#include "reversi/opponents.h"
#include "reversi/presentation/layout.h"
#include "reversi/presentation/session.h"
#include "reversi/presentation/table.h"
#include "reversi/review.h"

#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string_view>
#include <utility>
#include <vector>

namespace capture {
namespace {
using kinetra::Key;
using kinetra::Vec2;
using reversi::Match;
using reversi::MatchSettings;
using reversi::Opponent;
using reversi::Side;

constexpr Opponent sensible = Opponent::alpha_beta;
constexpr int turn_step_limit = 60 * Stage::steps_per_second;
constexpr int look_back_limit_seconds = 30;

reversi::Move human_move(const Match &match, Opponent like) {
    const auto draw = capture_seed + static_cast<std::uint32_t>(match.moves().size());
    return reversi::answer(like, match.position(), draw).move;
}

Match played(MatchSettings settings, Opponent like) {
    Match match(settings);
    while (match.turn() != reversi::Turn::over)
        match.play(match.turn() == reversi::Turn::opponent ? match.opponent_answer().move
                                                           : human_move(match, like));
    return match;
}

std::vector<Match> earlier_games() {
    return {played({.seed = 1, .opponent = Opponent::random}, sensible),
            played({.seed = 2, .opponent = Opponent::greedy}, Opponent::minimax),
            played({.seed = 3, .opponent = Opponent::greedy, .human = Side::white}, sensible),
            played({.seed = 4, .opponent = Opponent::minimax}, sensible),
            played({.seed = 5, .opponent = Opponent::strategist}, sensible),
            played({.seed = 6, .opponent = Opponent::alpha_beta, .human = Side::white}, sensible)};
}

reversi::Layout layout(const Stage &stage) {
    return reversi::layout_for(stage.viewport(), stage.reversi().insight().view() != reversi::View::closed);
}

void rest_pointer(Stage &stage) {
    stage.aim(stage.viewport() - Vec2{2, 2});
}

void wait_for_turn(Stage &stage) {
    for (int step = 0; stage.reversi().table().stage() != reversi::Stage::choosing; ++step) {
        if (step == turn_step_limit || stage.reversi().table().stage() == reversi::Stage::over)
            throw std::runtime_error("A Reversi scene waited for a turn that never came");
        stage.step();
    }
}

void place(Stage &stage) {
    wait_for_turn(stage);
    const auto move = human_move(stage.reversi().table().match(), sensible);
    stage.click(layout(stage).square(move.square).center());
    stage.step();
    rest_pointer(stage);
}

void start(Stage &stage, Opponent opponent, std::size_t moves, Side human = Side::black) {
    stage.start_reversi({.seed = capture_seed, .opponent = opponent, .human = human}, earlier_games());
    stage.step();
    play_reversi_until(stage, moves);
    stage.wait(1);
}

constexpr std::size_t middle_game = 16;

void reversi_play(Stage &stage) {
    start(stage, Opponent::strategist, middle_game);
    stage.shot();
}

void reversi_look_inside(Stage &stage) {
    start(stage, Opponent::strategist, middle_game);
    stage.press(Key::v);
    stage.press(Key::v);
    stage.press(Key::h);
    stage.wait(3);
    if (!stage.reversi().insight().hint())
        throw std::runtime_error("The scene reversi-look-inside has no hint yet");
    stage.shot();
}

const reversi::GamesScreen &games(const Stage &stage) {
    const auto *shown = stage.reversi().games();
    if (!shown)
        throw std::runtime_error("A Reversi scene does not show YOUR GAMES");
    return *shown;
}

void reversi_games(Stage &stage) {
    start(stage, Opponent::strategist, 0);
    stage.press(Key::g);
    stage.wait(1);
    for (int second = 0; !games(stage).review() || !games(stage).review()->done(); ++second) {
        if (second == look_back_limit_seconds)
            throw std::runtime_error("The scene reversi-games has no judgement yet");
        stage.wait(1);
    }
    stage.press(Key::m);
    stage.step();
    stage.shot();
}

struct Beat {
    enum class Act : std::uint8_t { rest, place, square, button, key } act{};
    double seconds{};
    reversi::Square square{};
    kinetra::ui::Rect reversi::Layout::*button{};
    Key key{};
};

Beat rest(double seconds) {
    return {.act = Beat::Act::rest, .seconds = seconds};
}
Beat place_well(double seconds = 0) {
    return {.act = Beat::Act::place, .seconds = seconds};
}
Beat place_at(reversi::Square square, double seconds) {
    return {.act = Beat::Act::square, .seconds = seconds, .square = square};
}
Beat press_button(kinetra::ui::Rect reversi::Layout::*button, double seconds) {
    return {.act = Beat::Act::button, .seconds = seconds, .button = button};
}
Beat press_key(Key key, double seconds) {
    return {.act = Beat::Act::key, .seconds = seconds, .key = key};
}

class Performer {
  public:
    Performer(Stage &stage, std::vector<Beat> beats) : stage_(stage), beats_(std::move(beats)) {}

    bool done() const { return beat_ == beats_.size(); }

    void frame() {
        stage_.hold({});
        stage_.hold_button(false);
        const Beat &beat = beats_[beat_];
        const bool on_board = beat.act == Beat::Act::place || beat.act == Beat::Act::square;
        if (on_board && !pressed_ && stage_.reversi().table().stage() == reversi::Stage::over) {
            ++beat_;
            return;
        }
        if (on_board && !pressed_ && stage_.reversi().table().stage() != reversi::Stage::choosing)
            return;
        if (!pressed_ && !act(beat, on_board))
            return;
        if (frame_++ < frames(beat.seconds))
            return;
        frame_ = 0;
        pressed_ = false;
        ++beat_;
    }

  private:
    static constexpr double aim_seconds = 0.5;

    int frames(double seconds) const { return static_cast<int>(seconds * stage_.frames_per_second()); }

    bool act(const Beat &beat, bool on_board) {
        const bool pointed = on_board || beat.act == Beat::Act::button;
        if (pointed && frame_ == 0) {
            const auto places = layout(stage_);
            const auto &match = stage_.reversi().table().match();
            const auto square =
                beat.act == Beat::Act::place ? human_move(match, sensible).square : beat.square;
            stage_.aim((on_board ? places.square(square) : places.*beat.button).center());
        }
        if (pointed && frame_++ < frames(aim_seconds))
            return false;
        if (pointed)
            stage_.hold_button(true);
        if (beat.act == Beat::Act::key)
            stage_.hold({beat.key});
        frame_ = 0;
        pressed_ = true;
        return true;
    }

    Stage &stage_;
    std::vector<Beat> beats_;
    std::size_t beat_{};
    int frame_{};
    bool pressed_{};
};

constexpr int longest_clip_seconds = 60;

void perform(Stage &stage, std::vector<Beat> beats) {
    Performer performer(stage, std::move(beats));
    stage.record_until(
        longest_clip_seconds * stage.frames_per_second(), [&](int) { performer.frame(); },
        [&] { return performer.done(); });
    if (!performer.done())
        throw std::runtime_error("A Reversi clip did not reach its last beat");
}

struct Mistake {
    std::size_t moves{};
    reversi::Square square{};
};

Mistake corner_given_away(MatchSettings settings) {
    constexpr reversi::Bitboard corners =
        reversi::square_bit(0) | reversi::square_bit(7) | reversi::square_bit(56) | reversi::square_bit(63);
    Match match(settings);
    while (match.turn() != reversi::Turn::over) {
        if (match.turn() == reversi::Turn::opponent) {
            match.play(match.opponent_answer().move);
            continue;
        }
        for (reversi::Square square = 0; square < reversi::square_count; ++square) {
            if ((match.choices() & reversi::square_bit(square)) == 0)
                continue;
            Match tried = match;
            tried.play({square});
            if (tried.turn() != reversi::Turn::opponent)
                continue;
            const auto answer = tried.opponent_answer().move;
            if (!answer.is_pass() && (reversi::square_bit(answer.square) & corners) != 0)
                return {match.moves().size(), square};
        }
        match.play(human_move(match, sensible));
    }
    throw std::runtime_error("No move of the Reversi scene gives a corner away");
}

constexpr MatchSettings film_match{.seed = capture_seed, .opponent = Opponent::strategist};

void reversi_clip(Stage &stage) {
    const auto mistake = corner_given_away(film_match);
    start(stage, film_match.opponent, mistake.moves > 4 ? mistake.moves - 4 : 0);
    perform(stage, {place_well(), place_well(), place_at(mistake.square, 2.5),
                    press_button(&reversi::Layout::take_back, 1), place_well(2.5)});
}

void reversi_turn(Stage &stage) {
    stage.film();
    start(stage, film_match.opponent, middle_game);
    perform(stage, {rest(1), place_well(), place_well(), place_well(3)});
}

void reversi_take_back(Stage &stage) {
    const auto mistake = corner_given_away(film_match);
    stage.film();
    start(stage, film_match.opponent, mistake.moves);
    perform(stage, {rest(1), place_at(mistake.square, 3.5), press_button(&reversi::Layout::take_back, 2),
                    place_well(3)});
}

void reversi_inside(Stage &stage) {
    stage.film();
    start(stage, film_match.opponent, middle_game);
    perform(stage, {rest(1), press_button(&reversi::Layout::look_inside, 4),
                    press_button(&reversi::Layout::look_inside, 4), press_button(&reversi::Layout::hint, 4)});
}

void reversi_ladder(Stage &stage) {
    constexpr MatchSettings won{.seed = capture_seed, .opponent = Opponent::minimax};
    constexpr std::size_t last_moves = 5;
    stage.film();
    start(stage, won.opponent, played(won, sensible).moves().size() - last_moves);
    perform(stage, {rest(1), place_well(), place_well(), place_well(), place_well(), place_well(), rest(5),
                    press_key(Key::r, 3)});
}

void reversi_look_back(Stage &stage) {
    stage.film();
    start(stage, Opponent::strategist, 0);
    perform(stage, {rest(1), press_key(Key::g, 7), press_key(Key::m, 4), press_key(Key::right, 1),
                    press_key(Key::right, 1), press_key(Key::right, 2)});
}

constexpr int desktop_width = 1280, desktop_height = 800, phone_width = 390, phone_height = 844,
              clip_width = 960, clip_height = 540, film_width = 1920, film_height = 1080;

Scene film(std::string_view name, void (*script)(Stage &)) {
    return {name, SceneKind::clip, film_width, film_height, script, Gallery::style};
}
}

void play_reversi_until(Stage &stage, std::size_t moves) {
    wait_for_turn(stage);
    while (stage.reversi().table().match().moves().size() < moves) {
        place(stage);
        wait_for_turn(stage);
    }
}

std::vector<Scene> reversi_scenes() {
    return {
        {"reversi", SceneKind::screenshot, desktop_width, desktop_height, reversi_play},
        {"reversi-phone", SceneKind::screenshot, phone_width, phone_height, reversi_play},
        {"reversi-look-inside", SceneKind::screenshot, desktop_width, desktop_height, reversi_look_inside},
        {"reversi-games", SceneKind::screenshot, desktop_width, desktop_height, reversi_games},
        {"reversi-clip", SceneKind::clip, clip_width, clip_height, reversi_clip},
        film("reversi-turn-clip", reversi_turn),
        film("reversi-take-back-clip", reversi_take_back),
        film("reversi-inside-clip", reversi_inside),
        film("reversi-ladder-clip", reversi_ladder),
        film("reversi-look-back-clip", reversi_look_back)};
}
}
