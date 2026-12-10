#pragma once
// The captures in docs/media: every screenshot and clip, with its size and its script.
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

/// Blueprint of the i4sim screenshots and clips, relative to the catalog: the largest
/// original floor that stays readable at clip size, with 29 movers and 18 producers.
inline constexpr std::string_view i4sim_capture_blueprint = "4320x2400.json";
/// Blueprint of the launcher's i4sim preview: the small original floor, with four producers
/// and few enough movers that the whole floor stays calm and sharp at the still's size.
inline constexpr std::string_view i4sim_preview_blueprint = "1680x960+.json";
/// Seconds of the preview floor, from Space, that are searched for the moment most of its
/// movers drive.
inline constexpr int i4sim_preview_search_seconds = 60;
/// The rows, by label, that give the i4sim captures their motion settings, starting from
/// the menu of a newly loaded blueprint (SIMULATION open): the Reciprocal profile, which
/// steers most evenly, and plain A*, whose routes are straight lines instead of detours
/// around crowds. PROFILE and PLANNER each open a list below them that the next click
/// chooses from.
inline constexpr std::array<std::string_view, 5> i4sim_motion_clicks{"MOTION", "PROFILE", "RECIPROCAL",
                                                                     "PLANNER", "A*"};
/// The section the i4sim debug screenshot opens in the menu i4sim_motion_clicks leaves behind.
inline constexpr std::string_view i4sim_layers_click = "LAYERS";

/// Runs the action of the first row labelled `label` in `menu`, the rows of `application`'s
/// debug menu as the click finds it: what a session does for a click on that row.
/// Throws std::runtime_error that names the application when no row has the label (and
/// lists the rows) or the row has no action: the menu changed, and the clicks here must
/// follow.
void apply_menu_click(std::span<const kinetra::DebugEntry> menu, std::string_view label,
                      std::string_view application);

/// The rows, by label, that give the Dotio debug scenes their view, starting from the menu
/// of a new session (SIMULATION open): INVULNERABLE, then the LAYERS section and every layer
/// in it but AIDS, which explains one selected enemy and draws nothing without one. FORCES
/// and PATHS each open their four parts right below them; the parts of FORCES start on and
/// are left so, those of PATHS are clicked on. GHOST CAMERA stays off.
inline constexpr std::array<std::string_view, 13> dotio_debug_clicks{
    "INVULNERABLE", "LAYERS",   "VELOCITY",         "FORCES",        "PATHS",     "WANDER",     "PURSUE",
    "KAMIKAZE",     "RECOVERY", "COLLISION SHAPES", "ACTIVE AGENTS", "AI STATES", "HIDING HITS"};
/// The section the Demo debug screenshot opens in the debug menu of a new Demo session
/// (SIMULATION open): MOTION, whose rows are the values that can be tuned while it runs.
inline constexpr std::string_view demo_motion_click = "MOTION";

/// What a scene writes.
enum class SceneKind {
    /// One PNG file, `<scene>.png`.
    screenshot,
    /// A directory of numbered PNG frames, `<scene>/frame-NNNN.png`, that the media script
    /// turns into `<scene>.gif`.
    clip,
};

/// The README whose media a scene belongs to.
enum class Gallery {
    /// Kinetra-Lab's docs/media: the applications and the launcher's pages.
    lab,
    /// Kinetra's docs/media (external/Kinetra/docs/media): the shared UI, captured from Demo.
    kinetra,
    /// No README: the clips only the vertical shorts film (tools/capture/shorts), rendered by
    /// name and never by capture_media.sh.
    shorts,
    /// No README: the screenshots of Evo's UI study (labs/evo/docs/ui-study.md), each one
    /// debug layer group or panel of a lab alone, rendered by name and never by
    /// capture_media.sh.
    study,
    /// No README: the style mockup of the UI kit (#701, scenes/style.h), one screen of its
    /// widgets in the look the user picked, and Demo's explain mode for the release video,
    /// rendered only by name.
    style,
};

/// Whether `gallery`'s scenes go into a README's docs/media, and so render without names: Lab's
/// and Kinetra's, not the shorts, the UI study or the style mockup.
constexpr bool in_docs_media(Gallery gallery) {
    return gallery == Gallery::lab || gallery == Gallery::kinetra;
}

/// The subdirectory of the tool's output that holds `gallery`'s files: the output itself for
/// Lab's, `kinetra` for Kinetra's, which capture_media.sh copies to external/Kinetra/docs/media.
std::filesystem::path output_subdirectory(Gallery gallery);

/// One capture: a name that is also its file name, its window size and its script.
struct Scene {
    /// File name without extension, as used in its gallery's docs/media.
    std::string_view name;
    /// Whether the scene writes a screenshot or the frames of a clip.
    SceneKind kind;
    /// Window size in logical pixels.
    int width, height;
    /// Starts a session on the stage, drives it and writes the scene's file or frames.
    void (*script)(Stage &stage);
    /// The README whose media the scene belongs to.
    Gallery gallery{Gallery::lab};
};

/// Every scene, in the order the galleries show them: the launcher pages, then Demo, Dotio
/// and i4sim with their screenshots and clips, then the shared UI for Kinetra's README, then
/// the shorts' clips (shorts.h), then the UI study's screenshots.
const std::vector<Scene> &scenes();

/// The scenes named in `names`, in that order, or, when `names` is empty, every scene of
/// docs/media (in_docs_media()); the others are rendered only by name.
/// Throws std::invalid_argument for a name that is not a scene.
std::vector<const Scene *> select_scenes(std::span<const std::string> names);
} // namespace capture
