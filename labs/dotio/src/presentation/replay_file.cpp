#include "dotio/presentation/replay_file.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <exception>
#include <string>

namespace dotio {

std::string replay_entry(std::string_view stamp, std::uint32_t seed) {
    return std::string(replay_folder) + std::string(stamp) + "-" + std::to_string(seed) + ".txt";
}

std::string best_replay_entry(Difficulty difficulty) {
    return std::string(replay_folder) + "best-" + std::string(difficulty_word(difficulty)) + ".txt";
}

std::vector<std::string> best_replay_entries() {
    std::vector<std::string> entries;
    for (std::size_t index = 0; index < difficulty_count; ++index)
        entries.push_back(best_replay_entry(static_cast<Difficulty>(index)));
    return entries;
}

kinetra_lab::Budget replay_budget(bool web) {
    return kinetra_lab::budgets::dotio_replays(web, best_replay_entries());
}

std::string replay_download_name(const OpenedReplay &replay) {
    std::string name = "dotio-replay-" + std::to_string(replay.seed);
    std::string date;
    for (const char letter : replay.date)
        if (std::isalnum(static_cast<unsigned char>(letter)) != 0 || letter == '-')
            date += letter;
    if (!date.empty())
        name += "-" + date;
    return name + ".txt";
}

bool is_run_of(const OpenedReplay &replay, const std::optional<Record> &record) {
    const double seconds = double(replay.last_tick - replay.first_tick) * Application::tick_seconds;
    return record && replay.kills == record->kills &&
           std::abs(seconds - double(record->seconds_survived)) < Application::tick_seconds / 2;
}

std::vector<ListedReplay> list_replays(const kinetra_lab::Store &store, const RecordBook &records) {
    std::vector<ListedReplay> listed;
    const auto pinned = best_replay_entries();
    const auto is_pinned = [&pinned](const std::string &entry) {
        return std::ranges::find(pinned, entry) != pinned.end();
    };
    for (const auto &entry : store.entries()) {
        if (!entry.name.starts_with(replay_folder) || entry.size > replay_file_limit)
            continue;
        std::optional<std::string> text;
        try {
            text = store.read(entry.name);
        } catch (const std::exception &) {
            continue;
        }
        if (!text)
            continue;
        const auto opening = open_replay(*text);
        if (!opening.replay)
            continue;
        const auto &replay = *opening.replay;
        listed.push_back(
            {.entry = entry.name,
             .seed = replay.seed,
             .difficulty = replay.difficulty,
             .kills = replay.kills,
             .ticks = replay.last_tick - replay.first_tick,
             .date = replay.date,
             .best = is_pinned(entry.name) && is_run_of(replay, records.best(replay.difficulty))});
    }
    const auto same_run = [](const ListedReplay &a, const ListedReplay &b) {
        return a.seed == b.seed && a.difficulty == b.difficulty && a.kills == b.kills && a.ticks == b.ticks &&
               a.date == b.date;
    };
    const auto all = listed;
    std::erase_if(listed, [&](const ListedReplay &run) {
        return !run.best && std::ranges::any_of(all, [&](const ListedReplay &other) {
            return (other.best || (is_pinned(run.entry) && !is_pinned(other.entry))) && same_run(run, other);
        });
    });
    std::ranges::stable_sort(listed, [](const ListedReplay &a, const ListedReplay &b) {
        if (a.best != b.best)
            return a.best;
        return a.best ? a.difficulty > b.difficulty : a.entry > b.entry;
    });
    return listed;
}

std::optional<OpenedReplay> best_replay(const kinetra_lab::Store &store, const RecordBook &records,
                                        std::uint32_t seed, Difficulty difficulty) {
    std::optional<std::string> text;
    try {
        text = store.read(best_replay_entry(difficulty));
    } catch (const std::exception &) {
        return std::nullopt;
    }
    if (!text || text->size() > replay_file_limit)
        return std::nullopt;
    auto opening = open_replay(*text);
    if (!opening.replay || opening.replay->seed != seed || opening.replay->difficulty != difficulty ||
        !is_run_of(*opening.replay, records.best(difficulty)))
        return std::nullopt;
    return std::move(opening.replay);
}

KeptReplay keep_replay(kinetra_lab::Store &store, bool web, std::string_view text, std::string_view stamp,
                       std::uint32_t seed, std::optional<Difficulty> best) {
    KeptReplay kept{.entry = replay_entry(stamp, seed)};
    const auto budget = replay_budget(web);
    try {
        if (best)
            kept.best_kept = kinetra_lab::write_within(store, budget, best_replay_entry(*best), text);
        kept.kept = kinetra_lab::write_within(store, budget, kept.entry, text);
    } catch (const std::exception &) {
        kept.kept = false;
    }
    return kept;
}

}
