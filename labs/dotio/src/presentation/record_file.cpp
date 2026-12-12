#include "dotio/presentation/record_file.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <stdexcept>
#include <string>
#include <utility>

namespace dotio {
namespace {

constexpr std::array<Difficulty, 3> difficulties{Difficulty::easy, Difficulty::medium, Difficulty::hard};
constexpr std::array<const char *, 3> difficulty_keys{"easy", "medium", "hard"};

float non_negative(const nlohmann::json &record, const char *field) {
    const auto value = record.at(field).get<float>();
    if (!std::isfinite(value) || value < 0)
        throw std::invalid_argument(std::string("A Dotio record needs a finite, non-negative ") + field);
    return value;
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
        const auto kills = found->at("kills").get<int>();
        if (kills < 0)
            throw std::invalid_argument("A Dotio record needs non-negative kills");
        book.set(difficulties[i], Record{.seconds_survived = non_negative(*found, "seconds_survived"),
                                         .kills = kills,
                                         .highest_bolt_speed = non_negative(*found, "highest_bolt_speed"),
                                         .date = found->at("date").get<std::string>()});
    }
    return book;
}

LoadedRecords load_records(kinetra_lab::Store &store) {
    auto result = record_format().read(store, record_entry, nlohmann::json::object());
    try {
        return {record_book(result.data), result.status};
    } catch (const std::exception &) {
        kinetra_lab::Document::set_aside(store, record_entry);
        return {RecordBook{}, kinetra_lab::Document::Read::unreadable};
    }
}

bool save_records(kinetra_lab::Store &store, const RecordBook &book) {
    return record_format().write(store, record_entry, record_data(book));
}

} // namespace dotio
