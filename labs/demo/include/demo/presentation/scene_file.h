#pragma once

#include "demo/world/scene_layout.h"
#include "kinetra_lab/scene_file.h"

#include <nlohmann/json.hpp>

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

/// Demo's scene as a file a person edits (#502): a SceneLayout in the shared scene envelope
/// (kinetra_lab/scene_file.h), format `demo.scene`. Its JSON mapping is presentation; the
/// layout it reads is logic's data, which Simulation's constructor of a layout builds a world
/// from. The format and its limits are in labs/demo/README.md, "Scene files".
namespace demo {

/// The lab name of Demo's scene entries: a person's scenes are `demo/scenes/<slug>.json`.
inline constexpr std::string_view scene_lab = "demo";
/// The envelope's format of a Demo scene file, and its current version.
inline constexpr std::string_view scene_format = "demo.scene";
inline constexpr int scene_version = 1;

/// The most agents and walls a scene file holds: the engine's comfortable range, so a friend's
/// file cannot stall the program.
inline constexpr std::size_t scene_most_agents = 200;
inline constexpr std::size_t scene_most_walls = 200;
/// The range of an agent's radius in a scene file, in world units.
inline constexpr double scene_smallest_radius = 0.2;
inline constexpr double scene_largest_radius = 2.0;

/// What read_scene() found in a scene file.
struct SceneFile {
    /// The envelope's name and summary.
    std::string name, summary;
    /// The layout the file holds; only meaningful when `problems` is empty.
    SceneLayout layout;
    /// Every problem of the envelope and the data, each with its JSON pointer.
    std::vector<kinetra_lab::SceneProblem> problems;

    /// Whether the scene plays: the file has no problem.
    [[nodiscard]] bool playable() const { return problems.empty(); }
};

/// The text of a scene file holding `layout`, named `name` with `summary`: the envelope of
/// kinetra_lab::encode_scene(), every number the shortest decimal that reads back to the same
/// float, so that read_scene() gives an equal layout and the same world.
[[nodiscard]] std::string scene_json(const SceneLayout &layout, std::string_view name,
                                     std::string_view summary);

/// Reads a scene file's text: the envelope (kinetra_lab::decode_scene()) and its data
/// (read_scene_data()). Never throws for what the text holds.
[[nodiscard]] SceneFile read_scene(std::string_view text);

/// Reads the `data` of a Demo scene file into a layout, adding every problem to `problems`:
/// an unknown or misspelt field, a wrong type, a value out of range, more than
/// scene_most_agents agents or scene_most_walls walls, a point outside the field
/// (Simulation::scenario_area), a radius outside scene_smallest_radius to
/// scene_largest_radius, a pause or speed that is not positive where it must be, and stops or
/// slots that are not one per agent. A layout read without problems builds a world without
/// throwing. As a kinetra_lab::SceneCheck it lists a person's scenes (user_scenes()).
SceneLayout read_scene_data(const nlohmann::json &data, std::vector<kinetra_lab::SceneProblem> &problems);

} // namespace demo
