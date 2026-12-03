#include "bench/run_record.h"

#include <nlohmann/json.hpp>

#include <chrono>
#include <ctime>
#include <stdexcept>

namespace bench {
namespace {
using Json = nlohmann::ordered_json;

std::string text_field(const Json &root, const char *key, bool required) {
    if (!root.contains(key)) {
        if (required)
            throw std::runtime_error(std::string("run.json lacks ") + key);
        return "";
    }
    if (!root.at(key).is_string())
        throw std::runtime_error(std::string("run.json: ") + key + " must be a string");
    return root.at(key).get<std::string>();
}
} // namespace

std::string run_json(const RunRecord &record) {
    Json root;
    root["experiment"] = {{"file", record.experiment_file},
                          {"fingerprint", record.experiment_fingerprint},
                          {"text", record.experiment_text}};
    root["labCommit"] = record.lab_commit;
    root["kinetraCommit"] = record.kinetra_commit;
    root["buildType"] = record.build_type;
    root["compiler"] = record.compiler;
    root["jobs"] = record.jobs;
    root["hardwareThreads"] = record.hardware_threads;
    root["started"] = record.started;
    root["wallSeconds"] = record.wall_seconds;
    if (record.budget_seconds)
        root["budgetSeconds"] = *record.budget_seconds;
    root["runs"] = record.runs;
    return root.dump(2) + '\n';
}

RunRecord parse_run_json(std::string_view text) {
    Json root;
    try {
        root = Json::parse(text);
    } catch (const nlohmann::json::exception &e) {
        throw std::runtime_error(std::string("run.json is not JSON: ") + e.what());
    }
    if (!root.is_object() || !root.contains("experiment") || !root.at("experiment").is_object())
        throw std::runtime_error("run.json lacks the experiment");
    const auto &experiment = root.at("experiment");
    RunRecord record;
    record.experiment_file = text_field(experiment, "file", true);
    record.experiment_fingerprint = text_field(experiment, "fingerprint", true);
    record.experiment_text = text_field(experiment, "text", true);
    record.lab_commit = text_field(root, "labCommit", false);
    record.kinetra_commit = text_field(root, "kinetraCommit", false);
    record.build_type = text_field(root, "buildType", false);
    record.compiler = text_field(root, "compiler", false);
    record.started = text_field(root, "started", false);
    if (root.contains("jobs") && root.at("jobs").is_number_unsigned())
        record.jobs = root.at("jobs").get<unsigned>();
    if (root.contains("hardwareThreads") && root.at("hardwareThreads").is_number_unsigned())
        record.hardware_threads = root.at("hardwareThreads").get<unsigned>();
    if (root.contains("wallSeconds") && root.at("wallSeconds").is_number())
        record.wall_seconds = root.at("wallSeconds").get<double>();
    if (root.contains("budgetSeconds") && root.at("budgetSeconds").is_number())
        record.budget_seconds = root.at("budgetSeconds").get<double>();
    if (root.contains("runs") && root.at("runs").is_number_unsigned())
        record.runs = root.at("runs").get<std::size_t>();
    return record;
}

std::string utc_now() {
    const auto now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    std::tm utc{};
#ifdef _WIN32
    gmtime_s(&utc, &now);
#else
    gmtime_r(&now, &utc);
#endif
    char text[32];
    std::strftime(text, sizeof text, "%Y-%m-%dT%H:%M:%SZ", &utc);
    return text;
}
} // namespace bench
