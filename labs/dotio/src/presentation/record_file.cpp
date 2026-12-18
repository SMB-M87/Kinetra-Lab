#include "dotio/presentation/record_file.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>

namespace dotio {
namespace {

constexpr std::array<Difficulty, difficulty_count> difficulties{Difficulty::easy, Difficulty::medium,
                                                                Difficulty::hard, Difficulty::legendary};
constexpr std::array<const char *, difficulty_count> difficulty_keys{"easy", "medium", "hard", "legendary"};

float non_negative(const nlohmann::json &record, const char *field) {
    const auto &number = record.at(field);
    if (!number.is_number())
        throw std::invalid_argument(std::string("A Dotio record's ") + field + " is a number");
    const auto value = number.get<float>();
    if (!std::isfinite(value) || value < 0)
        throw std::invalid_argument(std::string("A Dotio record needs a finite, non-negative ") + field);
    return value;
}

bool valid_date(const std::string &text) {
    if (text.size() != 10 || text[4] != '-' || text[7] != '-')
        return false;
    for (const std::size_t i : {0u, 1u, 2u, 3u, 5u, 6u, 8u, 9u})
        if (text[i] < '0' || text[i] > '9')
            return false;
    return true;
}

} // namespace

const kinetra_lab::Document &record_format() {
    static const kinetra_lab::Document format("dotio.record");
    return format;
}

nlohmann::json record_data(const RecordBook &book) {
    auto data = nlohmann::json::object();
    for (std::size_t i = 0; i < difficulties.size(); ++i)
        if (const auto &record = book.best(difficulties[i]))
            data[difficulty_keys[i]] = {{"seconds_survived", record->seconds_survived},
                                        {"kills", record->kills},
                                        {"highest_bolt_speed", record->highest_bolt_speed},
                                        {"date", record->date}};
    return data;
}

RecordBook record_book(const nlohmann::json &data) {
    if (!data.is_object())
        throw std::invalid_argument("A Dotio record book is an object");
    RecordBook book;
    for (std::size_t i = 0; i < difficulties.size(); ++i) {
        const auto found = data.find(difficulty_keys[i]);
        if (found == data.end())
            continue;
        const auto &kill_count = found->at("kills");
        if (!kill_count.is_number_integer() || kill_count.get<std::int64_t>() < 0 ||
            kill_count.get<std::int64_t>() > std::numeric_limits<int>::max())
            throw std::invalid_argument("A Dotio record needs a whole, non-negative number of kills");
        const auto kills = kill_count.get<int>();
        const auto &date = found->at("date");
        if (!date.is_string() || !valid_date(date.get<std::string>()))
            throw std::invalid_argument("A Dotio record's date is YYYY-MM-DD");
        book.set(difficulties[i], Record{.seconds_survived = non_negative(*found, "seconds_survived"),
                                         .kills = kills,
                                         .highest_bolt_speed = non_negative(*found, "highest_bolt_speed"),
                                         .date = date.get<std::string>()});
    }
    return book;
}

LoadedRecords load_records(kinetra_lab::Store &store) {
    auto result = record_format().read(store, record_entry, nlohmann::json::object());
    try {
        return {record_book(result.data), result.status};
    } catch (const std::exception &) {
        // Without room for the copy the entry stays where it is; save_records then keeps it.
        (void)kinetra_lab::Document::set_aside(store, record_entry);
        return {RecordBook{}, kinetra_lab::Document::Read::unreadable};
    }
}

bool save_records(kinetra_lab::Store &store, const RecordBook &book) {
    // A book that does not decode is set aside first; one the store had no room to set aside
    // is still there, and is never written over.
    if (load_records(store).status == kinetra_lab::Document::Read::unreadable && store.read(record_entry))
        return false;
    return record_format().write(store, record_entry, record_data(book));
}

} // namespace dotio
