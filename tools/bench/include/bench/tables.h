#pragma once
// The tables kinetra_bench writes and compares, whatever the lab: runs.csv, a line per run, and
// recording.csv, what of runs.csv no machine changes plus a fingerprint of each run's event log.
//
// A lab names its compared columns, a comma-separated header whose first three columns are the
// key of a run (its variant, scenario and seed) and whose others are the run's results, which
// are equal whenever the run is. runs.csv adds `elapsed_ms`, `ticks_per_second` and `replay`,
// which are not compared; recording.csv adds `events` and `event_log`.
#include <cstdint>
#include <filesystem>
#include <ostream>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace bench {
/// Writes `field` as one CSV field, quoted when it holds a comma, a quote or a line break.
void write_csv_field(std::ostream &out, std::string_view field);

/// Splits one CSV line into its fields, undoing write_csv_field()'s quotes.
std::vector<std::string> csv_fields(std::string_view line);

/// The header of runs.csv for a lab's compared `columns`.
std::string runs_header(std::string_view columns);

/// The header of recording.csv for a lab's compared `columns`.
std::string recording_header(std::string_view columns);

/// The lines of a runs.csv text under `columns` but its header, each split into its fields, in
/// the order of the file; `which` names the table in an error. Throws std::runtime_error when
/// the header is not runs_header(`columns`) or a line has the wrong number of fields.
std::vector<std::vector<std::string>> runs_lines(std::string_view columns, std::string_view runs_csv,
                                                 const std::string &which = "runs.csv");

/// A 64-bit FNV-1a fingerprint of `text`'s bytes without carriage returns, in sixteen
/// hexadecimal digits: the same for a file checked out on Windows as on Linux.
std::string fingerprint(std::string_view text);

/// Compares an earlier runs.csv text with the current one, run by run, keyed by the first three
/// columns: every compared column must be equal, the times and the replay command may differ.
/// The earlier text may have only some of the columns, in their order and with the key, as an
/// output written before the lab added columns: those it has are compared, by name
/// (unrecorded_columns() names the others). Returns one line per difference: a column that
/// differs (`key: column before -> now`), a run missing from the earlier output, and, when
/// `whole`, a run of the earlier output that this one did not run. Throws std::runtime_error
/// when the current header is not runs_header(`columns`), the earlier one not part of it, or
/// a line has the wrong number of fields.
std::vector<std::string> compare_runs(std::string_view columns, std::string_view earlier,
                                      std::string_view current, bool whole);

/// The text of recording.csv: what a run with event logs gives whatever machine ran it, small
/// enough to commit, so that later runs compare with it without the earlier output. A header
/// and one line per line of `runs_csv` (a runs.csv text under `columns`): its compared columns,
/// then `events`, the number of lines but the header in the run's event log, and `event_log`, a
/// 64-bit FNV-1a fingerprint of the log's bytes without carriage returns, in sixteen hexadecimal
/// digits. `event_logs` holds the log of each line, in order. Throws std::runtime_error when
/// `runs_csv` is not under `columns`, its runs and the logs differ in number, or a log cannot be
/// read.
std::string recording(std::string_view columns, std::string_view runs_csv,
                      std::span<const std::filesystem::path> event_logs);

/// Compares a recording with the current one as compare_runs() does, in every column the
/// recording has: one line per column that differs, per run missing from the recording, and,
/// when `whole`, per run of the recording that was not run now. A recording made before the
/// lab added columns has only some of them, in their order and with the key; the others are
/// not compared (unrecorded_columns() names them) until the recording is made anew. Throws
/// std::runtime_error when the current header is not recording_header(`columns`), the
/// recording's not part of it, or a line has the wrong number of fields.
std::vector<std::string> compare_recordings(std::string_view columns, std::string_view recorded,
                                            std::string_view current, bool whole);

/// The lab's compared `columns` after the key that the earlier table `earlier` (a runs.csv or a
/// recording text) does not have, which compare_runs() and compare_recordings() therefore do
/// not compare; empty for a table with every column.
std::vector<std::string> unrecorded_columns(std::string_view columns, std::string_view earlier);

/// Compares the event logs `files`, relative paths, under two directories byte for byte; one
/// line per log that differs or is missing in either.
std::vector<std::string> compare_event_logs(std::span<const std::filesystem::path> files,
                                            const std::filesystem::path &earlier,
                                            const std::filesystem::path &current);
} // namespace bench
