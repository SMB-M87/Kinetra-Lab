#pragma once

#include "skatepark/park.h"

#include "kinetra_lab/scene_file.h"
#include "kinetra_lab/storage.h"

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace skatepark {

inline constexpr std::string_view park_format = "skatepark.park";
inline constexpr int park_version = 1;
inline constexpr std::size_t park_file_limit = std::size_t{2} << 20U;

struct KeptPark {
    std::string name;
    Park park;
    Spot start;
};

struct ParkText {
    std::string text;
    std::string message;
};

struct ParkFile {
    KeptPark kept;
    std::string message;
    std::vector<kinetra_lab::SceneProblem> problems;
    bool newer{}, unread{};

    [[nodiscard]] bool ridable() const { return message.empty(); }
};

[[nodiscard]] ParkText write_park(const KeptPark &kept);
[[nodiscard]] ParkText write_built_park(const KeptPark &kept);
[[nodiscard]] ParkFile read_park(std::string_view text);
[[nodiscard]] ParkFile read_park_from_outside(std::string_view bytes);
[[nodiscard]] std::string without_controls(std::string_view text);
[[nodiscard]] std::string handed_out_name(std::string_view name);

[[nodiscard]] std::string park_entry(std::string_view name);
[[nodiscard]] std::string save_park(kinetra_lab::Store &store, std::string_view entry, const KeptPark &kept);
[[nodiscard]] ParkFile load_park(const kinetra_lab::Store &store, std::string_view entry);

}
