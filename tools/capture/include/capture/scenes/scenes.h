#pragma once
#include <kinetra/view/debug_menu.h>

#include <array>
#include <cstddef>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace capture {
class Stage;

inline constexpr std::string_view i4sim_capture_blueprint = "4320x2400.json";
inline constexpr std::array<std::string_view, 5> i4sim_motion_clicks{"MOTION", "PROFILE", "RECIPROCAL",
                                                                     "PLANNER", "A*"};
inline constexpr std::string_view i4sim_layers_click = "LAYERS";

void apply_menu_click(std::span<const kinetra::DebugEntry> menu, std::string_view label,
                      std::string_view application);

inline constexpr std::array<std::string_view, 14> dotio_debug_clicks{
    "INVULNERABLE", "LAYERS",   "VELOCITY", "FORCES",           "PATHS",         "WANDER",    "PURSUE",
    "KAMIKAZE",     "RECOVERY", "PLAN",     "COLLISION SHAPES", "ACTIVE AGENTS", "AI STATES", "HIDING HITS"};
inline constexpr std::string_view demo_motion_click = "MOTION";

enum class SceneKind {
    screenshot,
    clip,
};

enum class Gallery {
    lab,
    kinetra,
    shorts,
    study,
    style,
    film,
};

constexpr bool in_docs_media(Gallery gallery) {
    return gallery == Gallery::lab || gallery == Gallery::kinetra;
}

std::filesystem::path output_subdirectory(Gallery gallery);

struct Scene {
    std::string_view name;
    SceneKind kind;
    int width, height;
    void (*script)(Stage &stage);
    Gallery gallery{Gallery::lab};
};

const std::vector<Scene> &scenes();

std::vector<const Scene *> select_scenes(std::span<const std::string> names);
}
