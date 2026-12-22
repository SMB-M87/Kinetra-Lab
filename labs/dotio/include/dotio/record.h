#pragma once

#include "dotio/difficulty.h"

#include <array>
#include <optional>
#include <string>
#include <string_view>

namespace dotio {

[[nodiscard]] bool valid_date(std::string_view text);

struct RoundNumbers {
    Difficulty difficulty{Difficulty::easy};
    float seconds_survived{};
    int kills{};
    float highest_bolt_speed{};
};

struct Record {
    float seconds_survived{};
    int kills{};
    float highest_bolt_speed{};
    std::string date;
    friend bool operator==(const Record &, const Record &) = default;
};

class RecordBook {
  public:
    [[nodiscard]] const std::optional<Record> &best(Difficulty difficulty) const;
    void set(Difficulty difficulty, std::optional<Record> record);

    bool offer(const RoundNumbers &round, bool counts, std::string date);

    friend bool operator==(const RecordBook &, const RecordBook &) = default;

  private:
    std::array<std::optional<Record>, difficulty_count> best_{};
};

}
