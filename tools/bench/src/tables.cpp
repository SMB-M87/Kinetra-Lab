#include "bench/tables.h"
#include "bench/experiment_file.h"

#include <algorithm>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace bench {
namespace {
/// The columns runs.csv adds after the compared ones; they differ between two runs of the same
/// experiment.
constexpr std::string_view timing_columns = ",elapsed_ms,ticks_per_second,replay";
/// The columns recording.csv adds after the compared ones.
constexpr std::string_view log_columns = ",events,event_log";
/// The key of a run: its variant, scenario and seed.
constexpr std::size_t key_columns = 3;

using Rows = std::vector<std::pair<std::string, std::vector<std::string>>>;

/// The runs of a table under `header` by key, in their order; `which` names the table in an
/// error. A line may end in a carriage return, as a checkout on Windows can give a recording.
Rows table_rows(std::string_view text, std::string_view header, const std::string &which) {
    Rows rows;
    std::istringstream in{std::string(text)};
    std::string line;
    const auto next = [&] {
        if (!std::getline(in, line))
            return false;
        if (line.ends_with('\r'))
            line.pop_back();
        return true;
    };
    if (!next() || line != header)
        throw std::runtime_error("The " + which + " does not start with the experiment's header");
    const auto columns = csv_fields(header).size();
    while (next()) {
        if (line.empty())
            continue;
        auto fields = csv_fields(line);
        if (fields.size() != columns)
            throw std::runtime_error("A line of the " + which + " has " + std::to_string(fields.size()) +
                                     " fields: " + line);
        rows.emplace_back(fields[0] + '/' + fields[1] + '/' + fields[2], std::move(fields));
    }
    return rows;
}

/// The differences between two tables of runs under `header`, in their columns after the key up
/// to `columns`: one line per column that differs, per run of `now` that `before` lacks, and,
/// when `whole`, per run of `before` that `now` lacks. `earlier` names `before` in those lines.
std::vector<std::string> compare_rows(const Rows &before, const Rows &now, std::string_view header,
                                      std::size_t columns, bool whole, const std::string &earlier) {
    const auto names = csv_fields(header);
    std::vector<std::string> differences;
    for (const auto &[key, fields] : now) {
        const auto match =
            std::find_if(before.begin(), before.end(), [&](const auto &row) { return row.first == key; });
        if (match == before.end()) {
            differences.push_back(key + ": not in the " + earlier);
            continue;
        }
        for (std::size_t c = key_columns; c < columns; ++c)
            if (match->second[c] != fields[c])
                differences.push_back(key + ": " + names[c] + " " + match->second[c] + " -> " + fields[c]);
    }
    if (whole)
        for (const auto &[key, fields] : before)
            if (std::none_of(now.begin(), now.end(), [&](const auto &row) { return row.first == key; }))
                differences.push_back(key + ": not run now");
    return differences;
}
} // namespace

void write_csv_field(std::ostream &out, std::string_view field) {
    if (field.find_first_of(",\"\r\n") == std::string_view::npos) {
        out << field;
        return;
    }
    out << '"';
    for (const char c : field) {
        if (c == '"')
            out << '"';
        out << c;
    }
    out << '"';
}

std::vector<std::string> csv_fields(std::string_view line) {
    std::vector<std::string> fields(1);
    bool quoted = false;
    for (std::size_t i = 0; i < line.size(); ++i) {
        const char c = line[i];
        if (quoted) {
            if (c == '"' && i + 1 < line.size() && line[i + 1] == '"') {
                fields.back() += '"';
                ++i;
            } else if (c == '"') {
                quoted = false;
            } else {
                fields.back() += c;
            }
        } else if (c == '"') {
            quoted = true;
        } else if (c == ',') {
            fields.emplace_back();
        } else {
            fields.back() += c;
        }
    }
    return fields;
}

std::string runs_header(std::string_view columns) {
    return std::string(columns) + std::string(timing_columns);
}

std::string recording_header(std::string_view columns) {
    return std::string(columns) + std::string(log_columns);
}

std::vector<std::vector<std::string>> runs_lines(std::string_view columns, std::string_view runs_csv,
                                                 const std::string &which) {
    std::vector<std::vector<std::string>> lines;
    for (auto &row : table_rows(runs_csv, runs_header(columns), which))
        lines.push_back(std::move(row.second));
    return lines;
}

std::string fingerprint(std::string_view text) {
    std::uint64_t hash = 0xcbf29ce484222325;
    for (const char c : text) {
        if (c == '\r')
            continue;
        hash = (hash ^ std::uint8_t(c)) * 0x100000001b3;
    }
    std::ostringstream out;
    out << std::hex << std::setw(16) << std::setfill('0') << hash;
    return out.str();
}

std::vector<std::string> compare_runs(std::string_view columns, std::string_view earlier,
                                      std::string_view current, bool whole) {
    const auto header = runs_header(columns);
    return compare_rows(table_rows(earlier, header, "earlier runs.csv"),
                        table_rows(current, header, "current runs.csv"), header, csv_fields(columns).size(),
                        whole, "earlier output");
}

std::string recording(std::string_view columns, std::string_view runs_csv,
                      std::span<const std::filesystem::path> event_logs) {
    const auto rows = table_rows(runs_csv, runs_header(columns), "runs.csv");
    if (rows.size() != event_logs.size())
        throw std::runtime_error("runs.csv has " + std::to_string(rows.size()) + " runs, but there are " +
                                 std::to_string(event_logs.size()) + " event logs");
    const auto compared = csv_fields(columns).size();
    std::ostringstream out;
    out << recording_header(columns) << '\n';
    for (std::size_t i = 0; i < rows.size(); ++i) {
        for (std::size_t c = 0; c < compared; ++c) {
            write_csv_field(out, rows[i].second[c]);
            out << ',';
        }
        // The log's lines but the header, and its fingerprint; carriage returns are left out of
        // both, so a log written on Windows gives the same two values.
        const auto log = read_file(event_logs[i]);
        const auto lines = std::uint64_t(std::count(log.begin(), log.end(), '\n'));
        out << (lines > 0 ? lines - 1 : 0) << ',' << fingerprint(log) << '\n';
    }
    return out.str();
}

std::vector<std::string> compare_recordings(std::string_view columns, std::string_view recorded,
                                            std::string_view current, bool whole) {
    const auto header = recording_header(columns);
    return compare_rows(table_rows(recorded, header, "recording"),
                        table_rows(current, header, "current recording"), header, csv_fields(header).size(),
                        whole, "recording");
}

std::vector<std::string> compare_event_logs(std::span<const std::filesystem::path> files,
                                            const std::filesystem::path &earlier,
                                            const std::filesystem::path &current) {
    std::vector<std::string> differences;
    for (const auto &file : files) {
        const auto before = earlier / file, now = current / file;
        if (!std::filesystem::exists(before)) {
            differences.push_back(file.generic_string() + ": no event log in the earlier output");
            continue;
        }
        if (!std::filesystem::exists(now)) {
            differences.push_back(file.generic_string() + ": no event log in this output");
            continue;
        }
        if (read_file(before) != read_file(now))
            differences.push_back(file.generic_string() + ": the event logs differ");
    }
    return differences;
}
} // namespace bench
