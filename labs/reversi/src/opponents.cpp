#include "reversi/opponents.h"

#include "reversi/search.h"

#include <kinetra/simulation/random.h>

#include <algorithm>
#include <random>
#include <stdexcept>
#include <string>

namespace reversi {
namespace {
Move draw(const std::vector<Move> &moves, std::uint32_t seed) {
    std::mt19937 random(seed);
    const int index = kinetra::uniform_index(random, static_cast<int>(moves.size()));
    return moves[static_cast<std::size_t>(index)];
}

Answer greedy_answer(const Position &position, const std::vector<Move> &moves, std::uint32_t seed) {
    Answer result{.depth = 1, .nodes = moves.size()};
    int most = -1;
    std::vector<Move> best;
    for (const Move move : moves) {
        const int flipped = disc_count(flips(position, position.to_move, move.square));
        result.values.push_back({move, disc_difference(play(position, move))});
        if (flipped > most) {
            most = flipped;
            best.clear();
        }
        if (flipped == most)
            best.push_back(move);
    }
    result.move = draw(best, seed);
    result.value = disc_difference(play(position, result.move));
    result.principal_variation = {result.move};
    return result;
}
}

Opponent opponent_named(std::string_view key) {
    std::string names;
    for (std::size_t rung = 0; rung < opponent_count; ++rung) {
        const std::string_view known = opponent_cards.at(rung).key;
        if (key == known)
            return static_cast<Opponent>(rung);
        names += rung == 0 ? "" : rung + 1 == opponent_count ? " or " : ", ";
        names += known;
    }
    throw std::invalid_argument("Opponent must be " + names);
}

Answer answer(Opponent opponent, const Position &position, std::uint32_t seed) {
    std::vector<Move> moves;
    Game{}.moves(position, moves);
    if (moves.empty())
        throw std::invalid_argument("reversi::answer: the game is over, no move to answer with");
    if (opponent == Opponent::random)
        return {.move = draw(moves, seed)};
    if (opponent == Opponent::greedy)
        return greedy_answer(position, moves, seed);
    const SearchPlan plan = search_plan(opponent, position).value();
    return answer_from(kinetra::alpha_beta_search(EvaluatedGame{plan.evaluation}, position, plan.settings));
}
}
