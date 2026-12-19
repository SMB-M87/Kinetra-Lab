#include "bench/tables.h"
#include "bench/experiment_file.h"

#include <algorithm>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace bench {
namespace {
constexpr std::string_view timing_columns = ",elapsed_ms,ticks_per_second,replay";
constexpr std::string_view log_columns = ",events,event_log";
constexpr std::size_t key_columns = 3;

using Rows = std::vector<std::pair<std::string, std::vector<std::string>>>;

struct Table {
    std::vector<std::string> names;
    Rows rows;
};

bool part_of(const std::vector<std::string> &header, const std::vector<std::string> &full) {
    if (header.size() < key_columns || !std::equal(full.begin(), full.begin() + key_columns, header.begin()))
        return false;
    auto at = full.begin();
    for (const auto &name : header) {
        at = std::find(at, full.end(), name);
        if (at == full.end())
            return false;
        ++at;
    }
    return true;
}

Table read_table(std::string_view text, std::string_view header, const std::string &which,
                 bool partial = false) {
    Table table;
    auto &rows = table.rows;
    std::istringstream in{std::string(text)};
    std::string line;
    const auto next = [&] {
        if (!std::getline(in, line))
            return false;
        if (line.ends_with('\r'))
            line.pop_back();
        return true;
    };
    const bool read = next();
    if (read && line == header)
        table.names = csv_fields(header);
    else if (read && partial && part_of(csv_fields(line), csv_fields(header)))
        table.names = csv_fields(line);
    else
        throw std::runtime_error("The " + which + " does not start with the experiment's header");
    const auto columns = table.names.size();
    while (next()) {
        if (line.empty())
            continue;
        auto fields = csv_fields(line);
        if (fields.size() != columns)
            throw std::runtime_error("A line of the " + which + " has " + std::to_string(fields.size()) +
                                     " fields: " + line);
        rows.emplace_back(fields[0] + '/' + fields[1] + '/' + fields[2], std::move(fields));
    }
    return table;
}

std::vector<std::string> compare_tables(const Table &before, const Table &now,
                                        const std::vector<std::string> &compared, bool whole,
                                        const std::string &earlier) {
    std::vector<std::pair<std::size_t, std::size_t>> columns;
    for (std::size_t c = key_columns; c < before.names.size(); ++c)
        if (std::find(compared.begin(), compared.end(), before.names[c]) != compared.end())
            columns.emplace_back(c,
                                 std::size_t(std::find(now.names.begin(), now.names.end(), before.names[c]) -
                                             now.names.begin()));
    std::vector<std::string> differences;
    for (const auto &[key, fields] : now.rows) {
        const auto match = std::find_if(before.rows.begin(), before.rows.end(),
                                        [&](const auto &row) { return row.first == key; });
        if (match == before.rows.end()) {
            differences.push_back(key + ": not in the " + earlier);
            continue;
        }
        for (const auto &[c, n] : columns)
            if (match->second[c] != fields[n])
                differences.push_back(key + ": " + before.names[c] + " " + match->second[c] + " -> " +
                                      fields[n]);
    }
    if (whole)
        for (const auto &[key, fields] : before.rows)
            if (std::none_of(now.rows.begin(), now.rows.end(),
                             [&](const auto &row) { return row.first == key; }))
                differences.push_back(key + ": not run now");
    return differences;
}

std::vector<std::string> missing_columns(std::string_view table, std::string_view earlier) {
    const auto names = csv_fields(table), had = csv_fields(earlier);
    std::vector<std::string> missing;
    for (std::size_t c = key_columns; c < names.size(); ++c)
        if (std::find(had.begin(), had.end(), names[c]) == had.end())
            missing.push_back(names[c]);
    return missing;
}

std::string first_line(std::string_view text) {
    auto line = std::string(text.substr(0, text.find('\n')));
    if (line.ends_with('\r'))
        line.pop_back();
    return line;
}
}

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
    for (auto &row : read_table(runs_csv, runs_header(columns), which).rows)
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
    return compare_tables(read_table(earlier, header, "earlier runs.csv", true),
                          read_table(current, header, "current runs.csv"), csv_fields(columns), whole,
                          "earlier output");
}

std::vector<std::string> unrecorded_columns(std::string_view columns, std::string_view earlier) {
    return missing_columns(columns, first_line(earlier));
}

std::string recording(std::string_view columns, std::string_view runs_csv,
                      std::span<const std::filesystem::path> event_logs) {
    const auto rows = read_table(runs_csv, runs_header(columns), "runs.csv").rows;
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
        const auto log = read_file(event_logs[i]);
        const auto lines = std::uint64_t(std::count(log.begin(), log.end(), '\n'));
        out << (lines > 0 ? lines - 1 : 0) << ',' << fingerprint(log) << '\n';
    }
    return out.str();
}

std::vector<std::string> compare_recordings(std::string_view columns, std::string_view recorded,
                                            std::string_view current, bool whole) {
    const auto header = recording_header(columns);
    return compare_tables(read_table(recorded, header, "recording", true),
                          read_table(current, header, "current recording"), csv_fields(header), whole,
                          "recording");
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
}
