#include "reversi/presentation/ladder_file.h"

#include <cstddef>
#include <cstdint>
#include <exception>
#include <stdexcept>
#include <string>

namespace reversi {
namespace {
using kinetra_lab::Document;

int games(const nlohmann::json &tally, const char *field) {
    const auto &number = tally.at(field);
    if (!number.is_number_integer() || number.get<std::int64_t>() < 0 ||
        number.get<std::int64_t>() > Ladder::most_games)
        throw std::invalid_argument(std::string("A Reversi tally needs a whole, non-negative ") + field);
    return number.get<int>();
}

struct LoadedColor {
    Side color{Side::black};
    Document::Read status{Document::Read::fresh};
};

Document::Result read_entry(const Document &format, kinetra_lab::Store &store, std::string_view entry) {
    try {
        return format.read(store, entry, nlohmann::json::object());
    } catch (const std::exception &) {
        return {nlohmann::json::object(), Document::Read::unreadable};
    }
}

void set_aside(kinetra_lab::Store &store, std::string_view entry) {
    try {
        (void)Document::set_aside(store, entry);
    } catch (const std::exception &) {
        return;
    }
}

bool write_entry(const Document &format, kinetra_lab::Store &store, std::string_view entry,
                 const nlohmann::json &data) {
    try {
        return format.write(store, entry, data);
    } catch (const std::exception &) {
        return false;
    }
}

LoadedColor load_color(kinetra_lab::Store &store) {
    const auto result = read_entry(settings_format(), store, settings_entry);
    try {
        if (!result.data.is_object())
            throw std::invalid_argument("Reversi's settings are an object");
        const auto found = result.data.find("color");
        if (found == result.data.end())
            return {Side::black, result.status};
        return {side_named(found->get<std::string>()), result.status};
    } catch (const std::exception &) {
        set_aside(store, settings_entry);
        return {Side::black, Document::Read::unreadable};
    }
}

bool blocked(const kinetra_lab::Store &store, std::string_view entry, Document::Read status) {
    try {
        return status == Document::Read::newer || (status == Document::Read::unreadable && store.read(entry));
    } catch (const std::exception &) {
        return true;
    }
}
}

const Document &ladder_format() {
    static const Document format("reversi.ladder");
    return format;
}

const Document &settings_format() {
    static const Document format("reversi.settings");
    return format;
}

nlohmann::json ladder_data(const Ladder &ladder) {
    auto opponents = nlohmann::json::object();
    for (std::size_t rung = 0; rung < opponent_count; ++rung) {
        const Tally &tally = ladder.tally(static_cast<Opponent>(rung));
        if (tally != Tally{})
            opponents[std::string(opponent_cards.at(rung).key)] = {
                {"won", tally.won}, {"drawn", tally.drawn}, {"lost", tally.lost}};
    }
    return {{"opponents", std::move(opponents)}};
}

Ladder ladder_from(const nlohmann::json &data) {
    Ladder ladder;
    if (!data.is_object())
        throw std::invalid_argument("A Reversi ladder is an object");
    const auto opponents = data.find("opponents");
    if (opponents == data.end())
        return ladder;
    if (!opponents->is_object())
        throw std::invalid_argument("A Reversi ladder's opponents are an object");
    for (std::size_t rung = 0; rung < opponent_count; ++rung) {
        const auto found = opponents->find(std::string(opponent_cards.at(rung).key));
        if (found != opponents->end())
            ladder.set(static_cast<Opponent>(rung), {.won = games(*found, "won"),
                                                     .drawn = games(*found, "drawn"),
                                                     .lost = games(*found, "lost")});
    }
    return ladder;
}

LoadedLadder load_ladder(kinetra_lab::Store &store) {
    const auto result = read_entry(ladder_format(), store, ladder_entry);
    try {
        return {ladder_from(result.data), result.status};
    } catch (const std::exception &) {
        set_aside(store, ladder_entry);
        return {Ladder{}, Document::Read::unreadable};
    }
}

std::optional<Ladder> keep_results(kinetra_lab::Store &store, std::span<const OpponentResult> results) {
    auto [ladder, status] = load_ladder(store);
    if (blocked(store, ladder_entry, status))
        return std::nullopt;
    for (const auto &[opponent, result] : results)
        ladder.record(opponent, result);
    if (!write_entry(ladder_format(), store, ladder_entry, ladder_data(ladder)))
        return std::nullopt;
    return ladder;
}

std::optional<Ladder> keep_result(kinetra_lab::Store &store, Opponent opponent, Result result) {
    const OpponentResult one{opponent, result};
    return keep_results(store, {&one, 1});
}

Side saved_color(kinetra_lab::Store &store) {
    return load_color(store).color;
}

bool save_color(kinetra_lab::Store &store, Side color) {
    const auto saved = load_color(store);
    if (saved.color == color || blocked(store, settings_entry, saved.status))
        return false;
    return write_entry(settings_format(), store, settings_entry, {{"color", std::string(side_key(color))}});
}
}
