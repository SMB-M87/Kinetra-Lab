#include "evo/saves.h"

#include "evo/archive.h"

#include <cstdio>
#include <sstream>
#include <stdexcept>
#include <system_error>
#include <utility>

namespace evo::saves {

std::string generation_name(const std::string &stamp, std::uint32_t seed, std::uint64_t seconds) {
    char padded[24]{};
    std::snprintf(padded, sizeof padded, "%010llu", static_cast<unsigned long long>(seconds));
    return "evo/generations/" + stamp + "-seed" + std::to_string(seed) + "-" + padded + "s.evo";
}

std::string world_name(const std::string &stamp, std::uint64_t ticks) {
    char padded[24]{};
    std::snprintf(padded, sizeof padded, "%012llu", static_cast<unsigned long long>(ticks));
    return std::string(worlds_folder) + stamp + "-tick" + padded + ".world";
}

namespace {
std::string saved(kinetra_lab::Store &store, const std::string &name, const std::string &text) {
    return kinetra_lab::write_within(store, kinetra_lab::budgets::evo(), name, text) ? name : std::string{};
}
}

std::string save_generation(kinetra_lab::Store &store, const World &world, const std::string &stamp,
                            std::uint64_t seconds) {
    std::ostringstream text;
    write(text, snapshot(world, world.seed()));
    return saved(store, generation_name(stamp, world.seed(), seconds), text.str());
}

std::string save_world(kinetra_lab::Store &store, const World &world, const std::string &stamp) {
    std::ostringstream text;
    world.store(text);
    return saved(store, world_name(stamp, world.ticks()), text.str());
}

ObservationFolder::ObservationFolder(std::filesystem::path folder) : files_(std::move(folder)) {
}

void ObservationFolder::open(std::string_view file) {
    files_.open(file);
}

void ObservationFolder::line(std::string_view file, std::string_view text) {
    files_.line(file, text);
}

void ObservationFolder::flush() {
    files_.flush();
}

void ObservationFolder::close() {
    files_.flush();
    if (!files_.written())
        throw std::runtime_error("Cannot write the observatory in " +
                                 kinetra_lab::utf8_text(files_.folder().u8string()));
}

ObservedRuns::Run::Run(const std::filesystem::path &path, const World &world,
                       std::span<const std::string_view> tribes, kinetra::Log *log)
    : folder(path), observatory(folder, world, tribes, log) {
}

ObservedRuns::ObservedRuns(std::filesystem::path folder, std::span<const std::string_view> tribes,
                           kinetra::Log *log)
    : folder_(std::move(folder)), tribes_(tribes), log_(log) {
}

std::filesystem::path ObservedRuns::next_folder() const {
    if (running_.empty())
        return folder_;
    auto named = std::filesystem::absolute(folder_).lexically_normal();
    if (!named.has_filename())
        named = named.parent_path();
    std::error_code unknown;
    for (std::size_t number = 2;; ++number) {
        auto sibling = named;
        sibling += "-" + std::to_string(number);
        if (!std::filesystem::exists(std::filesystem::symlink_status(sibling, unknown)))
            return sibling;
    }
}

std::unique_ptr<ObservedRuns::Run> ObservedRuns::opened(const std::filesystem::path &folder,
                                                        const World &world) const {
    if (failure_)
        std::rethrow_exception(failure_);
    return std::make_unique<Run>(folder, world, tribes_, log_);
}

void ObservedRuns::begin(const World &world) {
    auto folder = next_folder();
    run_ = opened(folder, world);
    running_ = std::move(folder);
}

void ObservedRuns::tick(const World &world) {
    if (run_)
        run_->observatory.observe(world);
}

void ObservedRuns::restart(const World &ended, const World &begun) {
    auto folder = next_folder();
    auto run = opened(folder, begun);
    end(ended);
    run_ = std::move(run);
    running_ = std::move(folder);
}

void ObservedRuns::end(const World &world) noexcept {
    if (!run_)
        return;
    try {
        const auto run = std::move(run_);
        run->observatory.close(world);
        ended_.push_back({running_, run->observatory.observations()});
    } catch (...) {
        failure_ = std::current_exception();
    }
}

const std::vector<ObservedRuns::Ended> &ObservedRuns::ended() const {
    if (failure_)
        std::rethrow_exception(failure_);
    return ended_;
}

}
