#pragma once

#include "dotio/presentation/replay_file.h"
#include "dotio/replay.h"

#include <kinetra/runtime/debug_menu.h>
#include <kinetra/runtime/ui/frame.h>
#include <kinetra/runtime/ui/widgets.h>
#include <kinetra/view/actions.h>
#include <kinetra/view/camera.h>
#include <kinetra/view/debug_menu.h>
#include <kinetra/view/input.h>
#include <kinetra/view/scene_camera.h>
#include <kinetra/view/zoom_control.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace kinetra {
class Runtime;
}

namespace dotio {

inline constexpr std::string_view studio_card = "dotio.replay.studio";
inline constexpr std::string_view studio_bar_card = "dotio.replay.bar";
inline constexpr std::string_view studio_debug_card = "dotio.replay.debug";
inline constexpr std::string_view replays_card = "dotio.replay.list";
inline constexpr std::array<double, 6> studio_speeds{0.25, 0.5, 1, 2, 4, 8};
inline constexpr float ghost_pan_pixels_per_second = 500;
inline constexpr float studio_widest_view = 2560;
inline constexpr std::string_view not_kept_note =
    "Not kept: it does not fit with the other replays; DOWNLOAD keeps it.";

inline constexpr std::size_t longest_list_note = 240;

std::string speed_text(double speed);
std::string replay_length(std::uint64_t ticks);
std::string replay_card_text(const OpenedReplay &replay);
std::string divergence_text(const OpenedReplay &replay, const kinetra::RunDivergence &divergence);
std::array<std::string, 2> listed_lines(const ListedReplay &listed);
std::string listed_text(const ListedReplay &listed);
double next_speed(double speed);

struct StudioNote {
    std::string text;
    bool bad{};
};

enum class StudioChoice { none, back, download };

class ReplayStudio {
  public:
    explicit ReplayStudio(OpenedReplay replay);

    void advance(double elapsed, const kinetra::Input &input, kinetra::Camera2D &camera,
                 kinetra::SceneView view, std::optional<kinetra::SceneView> settled = {});
    StudioChoice frame(kinetra::ui::Frame &frame, kinetra::ui::Rect area, bool drawn_only);
    void render(kinetra::Runtime &runtime, kinetra::SceneView view);

    ReplayPlayer &player() { return player_; }
    const ReplayPlayer &player() const { return player_; }
    bool following() const { return !ghost_; }
    bool debug_open() const { return menu_.visible; }
    std::vector<kinetra::DebugEntry> debug_entries();
    void set_note(StudioNote note) { note_ = std::move(note); }
    const StudioNote &note() const { return note_; }

  private:
    void toggle_debug_panel();
    void toggle_ghost();
    void press_follow();
    bool on_controls(kinetra::Vec2 point) const;
    kinetra::Vec2 dragged(const kinetra::Input &input) const;
    void seek_on_bar(kinetra::ui::Frame &frame, kinetra::ui::Rect bar);
    void move_camera(double elapsed, const kinetra::Input &input, kinetra::Camera2D &camera,
                     kinetra::SceneView view, kinetra::SceneView settled);

    ReplayPlayer player_;
    kinetra::DebugMenu menu_;
    kinetra::DebugFolds folds_{"VIEW"};
    kinetra::ZoomControl zoom_;
    kinetra::Actions<> actions_;
    std::vector<kinetra::ui::Rect> controls_;
    Layer open_layer_{Layer::paths};
    bool ghost_{};
    bool frame_scene_{};
    kinetra::Vec2 center_{};
    float pixels_per_unit_{};
    std::optional<std::uint64_t> bar_tick_;
    std::optional<std::uint64_t> sought_tick_;
    StudioNote note_;
};

enum class ListAction { none, back, play, download, open };

struct ListChoice {
    ListAction action{ListAction::none};
    std::size_t index{};
};

class ReplayList {
  public:
    ReplayList(std::vector<ListedReplay> replays, bool can_open, bool dialog = false)
        : replays_(std::move(replays)), can_open_(can_open), dialog_(dialog) {}

    ListChoice frame(kinetra::ui::Frame &frame, kinetra::ui::Rect area, bool drawn_only);
    std::string hint() const;
    const std::vector<ListedReplay> &replays() const { return replays_; }
    void set_note(const StudioNote &note);
    const StudioNote &note() const { return note_; }

  private:
    std::vector<ListedReplay> replays_;
    bool can_open_{};
    bool dialog_{};
    kinetra::ui::ListState state_;
    StudioNote note_;
};

}
