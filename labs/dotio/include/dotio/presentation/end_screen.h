#pragma once

#include "dotio/record.h"
#include "dotio/round.h"

#include <kinetra/runtime/ui/end_screen.h>
#include <kinetra/simulation/math.h>
#include <kinetra/view/camera.h>
#include <kinetra/view/scene_camera.h>
#include <kinetra/view/slowdown.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace dotio {

inline constexpr double end_slowdown_seconds = 1.0;
inline constexpr double end_hold_seconds = 0.3;
inline constexpr double end_lock_seconds = 0.5;
inline constexpr std::string_view end_screen_card = "dotio.hud.end_screen";

struct RoundTime {
    bool slowed{};
    bool stepped{};
};

struct RecordShown {
    std::optional<Record> before;
    bool new_record{};
    bool save_failed{};
};

kinetra::Slowdown end_slowdown(bool calm);
kinetra::ui::EndScreenState end_screen_state();

std::string hit_side(kinetra::Vec2 from);
std::string survival_time(float seconds);
std::vector<std::string> not_counted_reasons(const RoundEnd &end, RoundTime time);
bool counts(const RoundEnd &end, RoundTime time);
inline constexpr std::size_t seed_digits = 10;
inline constexpr std::string_view seed_label = "SEED";
inline constexpr std::string_view seed_tip = "Same seed, same maze. Empty or NEW: a new maze.";
inline constexpr std::string_view seed_refusal = "Not a seed: a whole number from 0 to 4294967295.";

struct SeedEntry {
    enum class Kind { random, seed, refused };
    Kind kind{Kind::random};
    std::uint32_t seed{};
};
SeedEntry parse_seed_entry(std::string_view text);
std::optional<std::size_t> seed_section(const kinetra::ui::EndScreen &screen);
void show_seed_refused(kinetra::ui::EndScreen &screen, bool refused);

struct SeedEntryLayout {
    kinetra::ui::Rect row, field, fresh;
    kinetra::Vec2 tip;
};
std::optional<SeedEntryLayout> seed_entry_layout(const kinetra::ui::Frame &frame, kinetra::ui::Rect area,
                                                 const kinetra::ui::EndScreen &screen);
void draw_seed_tip(kinetra::ui::Frame &frame, const SeedEntryLayout &layout,
                   const kinetra::ui::EndScreen &screen);
kinetra::ui::EndScreen without_seed_tip(kinetra::ui::EndScreen screen);

inline constexpr std::string_view launcher_label = "LAUNCHER";
kinetra::ui::Rect launcher_layout(const kinetra::ui::Frame &frame, kinetra::ui::Rect area,
                                  const kinetra::ui::EndScreen &screen);

inline constexpr std::string_view watch_button_label = "WATCH";
inline constexpr std::string_view replays_button_label = "REPLAYS";
struct ReplayButtons {
    kinetra::ui::Rect watch, list;
};
ReplayButtons replay_buttons_layout(const kinetra::ui::Frame &frame, kinetra::ui::Rect area,
                                    const kinetra::ui::EndScreen &screen, kinetra::ui::Rect launcher,
                                    bool watch);

inline constexpr float end_narrow_width = 480;
std::optional<std::size_t> button_row_section(const kinetra::ui::EndScreen &screen);
void fit_end_screen(kinetra::ui::EndScreen &screen, const kinetra::ui::Frame &frame, kinetra::ui::Rect area,
                    bool watch);

inline constexpr std::string_view killcam_label = "KILLCAM, LAST 5 SECONDS";
inline constexpr std::string_view killcam_whole_label = "KILLCAM, THE WHOLE RUN";
inline constexpr std::string_view killcam_health_label = "HEALTH, SAME SECONDS";
inline constexpr std::string_view killcam_chip = "KILLCAM";
inline constexpr float killcam_view_share = 0.5f;
inline constexpr float killcam_screen_share = 0.6f;

class Application;
std::optional<std::size_t> killcam_section(const kinetra::ui::EndScreen &screen);
void show_killcam(kinetra::ui::EndScreen &screen, double window_seconds);
float killcam_marker(double progress, double window_seconds);
void show_killcam_at(kinetra::ui::EndScreen &screen, double progress, double window_seconds);
std::optional<kinetra::ui::Rect> killcam_view(const kinetra::ui::Frame &frame, kinetra::ui::Rect area,
                                              const kinetra::ui::EndScreen &screen);
kinetra::Camera2D killcam_camera(Application &shown, kinetra::ui::Rect view, const kinetra::Camera2D &live);
void draw_killcam(kinetra::ui::Frame &frame, kinetra::ui::Rect view, Application &shown,
                  const kinetra::Camera2D &live, double progress, kinetra::SceneView scene = {});

kinetra::ui::EndScreen end_screen_of(const RoundEnd &end, RoundTime time, const RecordShown &record = {},
                                     std::optional<std::uint32_t> seed = {});

}
