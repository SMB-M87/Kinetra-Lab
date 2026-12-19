#pragma once
#include <cstdint>
#include <filesystem>
#include <ostream>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace bench {
void write_csv_field(std::ostream &out, std::string_view field);

std::vector<std::string> csv_fields(std::string_view line);

std::string runs_header(std::string_view columns);

std::string recording_header(std::string_view columns);

std::vector<std::vector<std::string>> runs_lines(std::string_view columns, std::string_view runs_csv,
                                                 const std::string &which = "runs.csv");

std::string fingerprint(std::string_view text);

std::vector<std::string> compare_runs(std::string_view columns, std::string_view earlier,
                                      std::string_view current, bool whole);

std::string recording(std::string_view columns, std::string_view runs_csv,
                      std::span<const std::filesystem::path> event_logs);

std::vector<std::string> compare_recordings(std::string_view columns, std::string_view recorded,
                                            std::string_view current, bool whole);

std::vector<std::string> unrecorded_columns(std::string_view columns, std::string_view earlier);

std::vector<std::string> compare_event_logs(std::span<const std::filesystem::path> files,
                                            const std::filesystem::path &earlier,
                                            const std::filesystem::path &current);
}
