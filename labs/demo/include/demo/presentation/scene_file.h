#pragma once

#include "demo/world/scene_layout.h"
#include "kinetra_lab/scene_file.h"
#include "kinetra_lab/storage.h"

#include <nlohmann/json.hpp>

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace demo {

inline constexpr std::string_view scene_lab = "demo";
inline constexpr std::string_view scene_format = "demo.scene";
inline constexpr int scene_version = 2;

inline constexpr std::size_t scene_most_agents = 200;
inline constexpr std::size_t scene_most_walls = 200;
inline constexpr double scene_smallest_radius = 0.2;
inline constexpr double scene_largest_radius = 2.0;
inline constexpr std::size_t scene_most_rules = 32;
inline constexpr int scene_most_entering = 50;
inline constexpr double scene_shortest_interval = 1;
inline constexpr double scene_longest_time = 3600;
inline constexpr int scene_most_times = 10000;

struct SceneFile {
    std::string name, summary;
    SceneLayout layout;
    std::vector<kinetra_lab::SceneProblem> problems;

    [[nodiscard]] bool playable() const { return problems.empty(); }
};

[[nodiscard]] std::vector<kinetra_lab::Document::Migration> scene_migrations();

[[nodiscard]] std::string scene_json(const SceneLayout &layout, std::string_view name,
                                     std::string_view summary);

[[nodiscard]] SceneFile read_scene(std::string_view text);

SceneLayout read_scene_data(const nlohmann::json &data, std::vector<kinetra_lab::SceneProblem> &problems);

}
