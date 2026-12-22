#pragma once

#include "reversi/board.h"
#include "reversi/opponents.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <random>

namespace reversi::testing {
struct Score {
    int won{};
    int drawn{};
    int lost{};
    int discs{};
    std::uint64_t most_nodes{};

    int games() const { return won + drawn + lost; }
    double points() const { return (won + 0.5 * drawn) / games(); }
};

inline Position seeded_opening(std::mt19937 &random, int plies) {
    Position position;
    for (int ply = 0; ply < plies; ++ply) {
        const auto seed = static_cast<std::uint32_t>(random());
        position = play(position, answer(Opponent::random, position, seed).move);
    }
    return position;
}

inline Score tournament(Opponent higher, Opponent lower, int openings, std::uint32_t seed) {
    constexpr int opening_plies = 8;
    std::mt19937 random(seed);
    Score score;
    for (int round = 0; round < openings; ++round) {
        const Position opening = seeded_opening(random, opening_plies);
        for (const Side side : {Side::black, Side::white}) {
            Position position = opening;
            while (!finished(position)) {
                const bool higher_moves = position.to_move == side;
                const auto move_seed = static_cast<std::uint32_t>(random());
                const Answer chosen = answer(higher_moves ? higher : lower, position, move_seed);
                if (higher_moves)
                    score.most_nodes = std::max(score.most_nodes, chosen.nodes);
                position = play(position, chosen.move);
            }
            const int ahead = side == Side::black ? disc_difference(position) : -disc_difference(position);
            score.won += ahead > 0 ? 1 : 0;
            score.drawn += ahead == 0 ? 1 : 0;
            score.lost += ahead < 0 ? 1 : 0;
            score.discs += ahead;
        }
    }
    return score;
}
}
