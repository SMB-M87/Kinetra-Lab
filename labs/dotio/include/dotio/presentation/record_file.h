#pragma once

#include "dotio/record.h"

#include "kinetra_lab/storage.h"

#include <nlohmann/json.hpp>

#include <string_view>

/// Where Dotio's record book is kept: the entry `dotio/record.json` of a Lab store, in the
/// format `dotio.record`.
namespace dotio {

/// The store entry that holds Dotio's record book.
inline constexpr std::string_view record_entry = "dotio/record.json";

/// The record book's format, `dotio.record`, version 1: `data` holds an object per difficulty
/// with a record (`easy`, `medium`, `hard`, `legendary`), each with `seconds_survived`, `kills`,
/// `highest_bolt_speed` and `date`.
[[nodiscard]] const kinetra_lab::Document &record_format();

/// The record book as the `data` of its format.
[[nodiscard]] nlohmann::json record_data(const RecordBook &book);
/// The record book in `data`. Throws nlohmann::json::exception or std::invalid_argument for data
/// that is no record book: a missing or mistyped field (kills not a whole number, a date not
/// `YYYY-MM-DD`), or a negative or nonfinite number.
[[nodiscard]] RecordBook record_book(const nlohmann::json &data);

/// A record book read from a store, and what the read found.
struct LoadedRecords {
    RecordBook book;
    kinetra_lab::Document::Read status{kinetra_lab::Document::Read::fresh};
};
/// The record book saved in `store`, or an empty one: when there is none, when a newer build
/// saved it (kept as it is), or when it cannot be read (set aside as `<entry>.unreadable`, or
/// kept where it is when the store has no room for the copy).
[[nodiscard]] LoadedRecords load_records(kinetra_lab::Store &store);
/// Saves `book` into `store`; returns false when a newer build's book is kept instead, when an
/// unreadable book could not be set aside, or when the store has no room.
bool save_records(kinetra_lab::Store &store, const RecordBook &book);

} // namespace dotio
