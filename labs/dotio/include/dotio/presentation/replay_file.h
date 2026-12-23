#pragma once

#include "dotio/difficulty.h"
#include "dotio/record.h"
#include "dotio/replay.h"

#include "kinetra_lab/storage.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace dotio {

inline constexpr std::string_view replay_folder = "dotio/replays/";
inline constexpr std::size_t replay_file_limit = 8 * kinetra_lab::budgets::megabyte;

[[nodiscard]] std::string replay_entry(std::string_view stamp, std::uint32_t seed);
[[nodiscard]] std::string best_replay_entry(Difficulty difficulty);
[[nodiscard]] std::vector<std::string> best_replay_entries();
[[nodiscard]] kinetra_lab::Budget replay_budget(bool web);
[[nodiscard]] std::string replay_download_name(const OpenedReplay &replay);

struct ListedReplay {
    std::string entry;
    std::uint32_t seed{};
    Difficulty difficulty{Difficulty::medium};
    int kills{};
    std::uint64_t ticks{};
    std::string date;
    bool best{};
};

[[nodiscard]] bool is_run_of(const OpenedReplay &replay, const std::optional<Record> &record);
[[nodiscard]] std::vector<ListedReplay> list_replays(const kinetra_lab::Store &store,
                                                     const RecordBook &records);

[[nodiscard]] std::optional<OpenedReplay> best_replay(const kinetra_lab::Store &store,
                                                      const RecordBook &records, std::uint32_t seed,
                                                      Difficulty difficulty);

struct KeptReplay {
    std::string entry;
    bool kept{};
    bool best_kept{};
};

KeptReplay keep_replay(kinetra_lab::Store &store, bool web, std::string_view text, std::string_view stamp,
                       std::uint32_t seed, std::optional<Difficulty> best);

}
