#include "dotio/record.h"

#include <cmath>
#include <cstddef>
#include <stdexcept>
#include <utility>

namespace dotio {
namespace {

std::size_t slot(Difficulty difficulty) {
    const auto index = static_cast<std::size_t>(difficulty);
    if (index >= difficulty_count)
        throw std::invalid_argument("Unsupported Dotio difficulty");
    return index;
}

bool beats(const RoundNumbers &round, const Record &record) {
    if (round.seconds_survived != record.seconds_survived)
        return round.seconds_survived > record.seconds_survived;
    return round.kills > record.kills;
}

} // namespace

const std::optional<Record> &RecordBook::best(Difficulty difficulty) const {
    return best_[slot(difficulty)];
}

void RecordBook::set(Difficulty difficulty, std::optional<Record> record) {
    best_[slot(difficulty)] = std::move(record);
}

bool RecordBook::offer(const RoundNumbers &round, bool counts, std::string date) {
    if (!std::isfinite(round.seconds_survived) || round.seconds_survived < 0 ||
        !std::isfinite(round.highest_bolt_speed) || round.highest_bolt_speed < 0 || round.kills < 0)
        throw std::invalid_argument("A Dotio round needs a finite, non-negative time, kills and bolt speed");
    auto &record = best_[slot(round.difficulty)];
    if (!counts || (record && !beats(round, *record)))
        return false;
    record = Record{.seconds_survived = round.seconds_survived,
                    .kills = round.kills,
                    .highest_bolt_speed = round.highest_bolt_speed,
                    .date = std::move(date)};
    return true;
}

} // namespace dotio
