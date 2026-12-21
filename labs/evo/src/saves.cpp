#include "evo/saves.h"

#include "evo/archive.h"

#include <cstdio>
#include <sstream>
#include <stdexcept>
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
    return "evo/worlds/" + stamp + "-tick" + padded + ".world";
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

}
