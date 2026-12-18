#pragma once

#include "dotio/difficulty.h"

#include <array>
#include <optional>
#include <string>

/// Dotio's record: the best round per difficulty, and the rule that decides when a round beats
/// it. Headless and without storage: the file it is kept in is Dotio's presentation
/// (dotio/presentation/record_file.h).
namespace dotio {

/// The numbers of one finished round, as Dotio's game over reports them.
struct RoundNumbers {
    Difficulty difficulty{Difficulty::easy};
    /// Simulated seconds from the round's start to the player's death.
    float seconds_survived{};
    int kills{};
    /// The fastest bolt the player shot in the round.
    float highest_bolt_speed{};
};

/// The best round of one difficulty: its numbers and the day it was played.
struct Record {
    float seconds_survived{};
    int kills{};
    float highest_bolt_speed{};
    /// The day the round ended, `YYYY-MM-DD`.
    std::string date;
    /// Whether every field matches.
    friend bool operator==(const Record &, const Record &) = default;
};

/// The record of each difficulty.
class RecordBook {
  public:
    /// The record of `difficulty`, or nothing before a round of it counted.
    [[nodiscard]] const std::optional<Record> &best(Difficulty difficulty) const;
    /// Puts `record` as the record of `difficulty`, as loading a saved book does.
    void set(Difficulty difficulty, std::optional<Record> record);

    /// Takes `round` as the record of its difficulty when it `counts` and beats the record: a
    /// longer time survived, or the same time with more kills. The caller decides what counts
    /// (Dotio's game over: whether cheats or debug settings were on) and passes the day the
    /// round ended as `date`, because logic has no clock. Returns whether the record changed.
    /// Throws std::invalid_argument for a negative or nonfinite time or bolt speed, or negative
    /// kills.
    bool offer(const RoundNumbers &round, bool counts, std::string date);

    /// Whether every difficulty's record matches.
    friend bool operator==(const RecordBook &, const RecordBook &) = default;

  private:
    std::array<std::optional<Record>, difficulty_count> best_{};
};

} // namespace dotio
