#pragma once

#include "dotio/record.h"

#include "kinetra_lab/storage.h"

#include <nlohmann/json.hpp>

#include <string_view>

namespace dotio {

inline constexpr std::string_view record_entry = "dotio/record.json";

[[nodiscard]] const kinetra_lab::Document &record_format();

[[nodiscard]] nlohmann::json record_data(const RecordBook &book);
[[nodiscard]] RecordBook record_book(const nlohmann::json &data);

struct LoadedRecords {
    RecordBook book;
    kinetra_lab::Document::Read status{kinetra_lab::Document::Read::fresh};
};
[[nodiscard]] LoadedRecords load_records(kinetra_lab::Store &store);
bool save_records(kinetra_lab::Store &store, const RecordBook &book);

}
