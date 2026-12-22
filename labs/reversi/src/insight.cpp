#include "reversi/insight.h"
#include "reversi/search.h"

#include <cstddef>
#include <utility>

namespace reversi {
namespace {
std::optional<Evaluation> parts_at_the_end(Opponent by, const Position &position, const Answer &answer) {
    const std::optional<SearchPlan> plan = search_plan(by, position);
    if (!plan)
        return std::nullopt;
    Position end = position;
    for (const Move move : answer.principal_variation)
        end = play(end, move);
    const Evaluation parts = plan->evaluation(end);
    if (finished(end) || parts.total() != answer.value)
        return std::nullopt;
    return parts;
}
}

Seen seen_by(Opponent by, const Position &position, Answer answer) {
    const std::optional<Evaluation> parts = parts_at_the_end(by, position, answer);
    return {.by = by, .position = position, .answer = std::move(answer), .parts = parts};
}

std::string square_name(Square square) {
    return {static_cast<char>('a' + square % board_side), static_cast<char>('1' + square / board_side)};
}

std::string move_name(Move move) {
    return move.is_pass() ? "pass" : square_name(move.square);
}

std::string value_text(kinetra::GameValue value_for_you) {
    if (ends_game(value_for_you))
        return value_for_you > 0 ? "win " + std::to_string(value_for_you / final_disc_value)
                                 : "lose " + std::to_string(-value_for_you / final_disc_value);
    return (value_for_you > 0 ? "+" : "") + std::to_string(value_for_you);
}

std::string value_text(const Answer &answer, kinetra::GameValue value, Side you) {
    return answer.proven && value == 0 ? "draw" : value_text(value_for(you, value));
}

std::string grouped_digits(std::uint64_t count) {
    std::string digits = std::to_string(count);
    for (std::size_t place = digits.size(); place > 3;) {
        place -= 3;
        digits.insert(place, 1, ',');
    }
    return digits;
}
}
