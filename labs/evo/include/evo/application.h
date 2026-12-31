#pragma once

#include "evo/births_deaths.h"
#include "evo/clusters.h"
#include "evo/director.h"
#include "evo/hand.h"
#include "evo/ladder.h"
#include "evo/lineage.h"
#include "evo/migrations.h"
#include "evo/newcomer.h"
#include "evo/observatory.h"
#include "evo/overlays.h"
#include "evo/rules.h"
#include "evo/run_end.h"
#include "evo/territories.h"
#include "evo/world.h"
#include "evo/zoom_levels.h"

#include <kinetra/simulation/clock.h>
#include <kinetra/view/camera.h>
#include <kinetra/view/debug_menu.h>
#include <kinetra/view/frame_rate.h>
#include <kinetra/view/motion.h>
#include <kinetra/view/scene_camera.h>
#include <kinetra/view/time_control.h>
#include <kinetra/view/timing.h>
#include <kinetra/view/zoom_control.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace evo {

struct Choice {
    std::optional<std::uint32_t> creature{};
};

struct HandUse {
    HandTool tool{};
    kinetra::Vec2 point;
    std::optional<std::uint32_t> creature{};
};

struct Commands {
    std::optional<kinetra::Vec2> select{};
    std::optional<Choice> choose{};
    std::optional<HandUse> hand{};
    float zoom_steps{};
    kinetra::Vec2 pan{};
    kinetra::Vec2 drag{};
    kinetra::Vec2 drag_at{};
    kinetra::SceneView view{};
    bool toggle_camera_lock{};
    bool next_cluster{};
    std::optional<kinetra::Vec2> look_at{};
    std::optional<ZoomLevel> level{};
};

std::string hand_command(HandTool tool, kinetra::Vec2 point,
                         std::optional<std::uint32_t> creature = std::nullopt);
std::string rule_command(LiveRule rule, float value);
inline constexpr std::string_view reset_rules_command = "rule reset";
std::string documentary_command(bool on);

struct ShownScene {
    const Scene *scene{};
    const Creature *subject{};
    kinetra::Vec2 place;
};

struct DebugLayers {
    bool velocity{}, senses{true}, goals{true}, terrain{};
};

enum class View : std::uint8_t { play, lab };
enum class LabTab : std::uint8_t { senses, goal, brain };
inline constexpr std::size_t lab_tab_count = 3;

enum class SeeLayer : std::uint8_t { senses, goals, trails, family, density, bonds, ground };
inline constexpr std::array<SeeLayer, 5> see_layers{SeeLayer::senses, SeeLayer::goals, SeeLayer::trails,
                                                    SeeLayer::family, SeeLayer::density};
std::string_view see_label(SeeLayer layer);

kinetra::Aabb camera_view(const kinetra::Camera2D &camera);

std::string creature_name(std::string_view text);

struct Pose {
    kinetra::Vec2 position;
    kinetra::Vec2 facing{1, 0};
    float lean{};
    float swing{};
};

float lean_of(float lateral_acceleration, float largest_push);
float swing_of(float angular_velocity, float turn_rate);
Pose posed(const Creature &creature, const WorldSettings &settings, const Pose *tick_before,
           kinetra::Vec2 velocity_before);

float gait_radius(const Body &body, float creature_radius);
float gait_advance(float phase, float distance, float radius);

struct HistorySample {
    std::uint16_t population{};
    float mean_generation{};
    std::uint16_t hunters{}, night_hunters{};
    std::uint64_t births{}, deaths{};
    std::array<std::uint64_t, 3> ends{};
};

struct MinuteFlows {
    std::uint64_t minute{};
    Flows flows;
    double grazers{}, hunters{};
};

class Application {
  public:
    static constexpr std::uint64_t real_time_ups = 60;
    static constexpr std::size_t history_limit = 600;
    static constexpr float pan_pixels_per_second = 600;

    Application(std::uint32_t seed, std::vector<Founder> founders, const WorldSettings &settings = {});
    explicit Application(World world);
    ~Application();
    Application(const Application &) = delete;
    Application &operator=(const Application &) = delete;

    bool statistics{}, debug{}, frame_times{}, gif_button{};
    std::optional<bool> rules_open{};
    bool map_folded{};
    void give_hunter_founder(Founder founder);
    const std::optional<Founder> &hunter_founder() const { return hunter_founder_; }
    bool tool_available(HandTool tool) const;
    HandPreview hand_preview(HandTool tool, kinetra::Vec2 point,
                             std::optional<std::uint32_t> creature = std::nullopt) const;
    std::string touch_refusal(HandTool tool, kinetra::Vec2 point,
                              std::optional<std::uint32_t> creature = std::nullopt) const;
    void touch(HandTool tool, kinetra::Vec2 point, std::optional<std::uint32_t> creature = std::nullopt);
    const HandCharges &charges() const { return charges_; }
    std::string drought_countdown() const;
    std::uint64_t drought_seconds() const;
    std::string flood_countdown() const;
    std::uint64_t flood_seconds() const;
    std::vector<std::pair<HandTool, std::uint64_t>> touched() const;
    double update_rate() const { return update_rate_.rate(); }
    double set_rate() const { return static_cast<double>(ups) * speed(); }
    std::function<void(std::string_view)> executed{};
    void watch(std::shared_ptr<WorldWatcher> watcher);

    float rule(LiveRule rule) const;
    float own_rule(LiveRule rule) const;
    bool rule_counts(LiveRule rule) const { return rule != LiveRule::hunters || world_.settings().night.on; }
    std::string rule_text(LiveRule rule) const;
    void change_rule(LiveRule rule, float value);
    void reset_rules();
    double speed() const { return time_.speed_index() != 0 ? time_.speed() : fast_; }

    std::uint64_t ups{real_time_ups};
    std::uint64_t tick_limit{std::numeric_limits<std::uint64_t>::max()};
    kinetra::FrameRateSetting frame_rate_setting;
    kinetra::ZoomControl zoom;
    DebugLayers layers;
    OverlayChoice overlays;
    bool legend_open{true};
    std::set<std::string> legend_hidden;
    const Territory &territory() const { return territory_; }
    const Walks &walks() const { return walks_; }
    const RoadLines &road_lines() const { return road_lines_; }
    const Migrations &migrations() const { return migrations_; }

    View view() const { return view_; }
    bool lab() const { return view_ == View::lab; }
    void set_view(View view);
    bool sees(SeeLayer layer) const;
    void toggle(SeeLayer layer);
    LabTab lab_tab{LabTab::brain};
    float see_scroll{};
    void close_panel() {
        give_camera_back();
        panel_open_ = false;
    }
    const Creature *inspected() const { return lab() ? selected() : chosen(); }
    const Creature *whole_brain() const { return debug ? inspected() : nullptr; }
    const Creature *panel_creature() const { return lab() && !debug && panel_open_ ? selected() : nullptr; }
    const std::vector<CreatureCluster> &clusters() const { return clusters_; }

    void advance(double elapsed, const Commands &commands, kinetra::Camera2D &camera);
    std::uint64_t ticks_run() const { return run_.ticks(); }
    std::uint32_t worlds_begun() const { return worlds_begun_; }
    std::optional<kinetra::Vec2> trail_start(std::uint32_t id) const;
    Pose drawn(const Creature &creature) const;
    float interpolation() const { return static_cast<float>(run_.interpolation()); }
    std::optional<float> gait_phase(std::uint32_t id) const;
    kinetra::TimeControl &time() { return time_; }
    const kinetra::TimeControl &time() const { return time_; }
    void restart();
    void play_again();

    bool stop_at_end{};
    const std::optional<RunEnd> &run_end() const { return run_end_; }
    bool ended() const { return stop_at_end && (run_end_ || line_end()) && !lab(); }

    std::span<const NewcomerLine> newcomers() const { return newcomers_.lines(); }
    const NewcomerEnd *line_end() const { return newcomers_.untold(); }
    void tell_line_end() { newcomers_.tell(); }

    const World &world() const { return world_; }
    std::uint32_t seed() const { return seed_; }
    const Creature *selected() const;
    std::string_view name_of(std::uint32_t id) const;
    const BirthsDeaths &births_deaths() const { return births_deaths_; }
    std::span<const Carcass> bodies() const { return births_deaths_.bodies(world_); }
    std::string_view selected_name() const;
    void rename_selected(std::string_view text);
    void send(const Newcomer &newcomer);
    const Creature *leaver() const { return line_taken_ ? leaver_.of(world_) : nullptr; }
    void send_to(World world, std::optional<Founder> hunter, const Newcomer &newcomer);
    bool camera_locked() const { return camera_locked_; }
    void clear_selection() {
        selected_.reset();
        camera_locked_ = false;
        line_camera_ = LineCamera::released;
    }
    void follow(std::uint32_t id);
    std::optional<std::uint32_t> creature_near(
        kinetra::Vec2 point,
        const std::function<bool(const Creature &)> &counts = [](const Creature &) { return true; }) const;

    bool one_line() const;
    bool following_line() const { return line_camera_ == LineCamera::shows; }
    std::string_view line_name() const { return line_name_; }
    const Creature *chosen() const { return following_line() ? nullptr : selected(); }
    const Ladder &ladder() const { return ladder_; }
    struct Birth {
        std::uint32_t id{};
        kinetra::Vec2 at;
        std::uint64_t tick{};
    };
    const std::optional<Birth> &first_child() const { return first_child_; }
    static constexpr float line_zoom = 44;
    const std::vector<HistorySample> &history() const { return history_; }
    const std::optional<MinuteFlows> &minute_flows() const { return minute_flows_; }
    float fit_zoom(kinetra::Vec2 viewport) const;
    float world_zoom(kinetra::Vec2 viewport) const;
    kinetra::ZoomLimits zoom_limits(kinetra::Vec2 viewport) const;
    bool gliding() const { return level_glide_.has_value(); }
    const Territories &tribe_lands() const { return tribe_lands_; }
    const Creature *creature_up_close(const kinetra::Camera2D &camera) const;

    static constexpr double glide_seconds = 1.5;
    bool calm{};
    bool documentary() const { return documentary_; }
    void set_documentary(bool on);
    void give_camera_back() { set_documentary(false); }
    const Scene *scene() const { return director_.scene(); }
    const Creature *scene_subject() const;
    kinetra::Vec2 scene_place() const { return scene_place_; }
    ShownScene shown_scene() const;
    bool told(const Story &story) const { return director_.told(story); }
    kinetra::Vec2 place_in_scene(const Story &story, kinetra::Vec2 before) const;
    void look_at_scene(kinetra::Vec2 place, kinetra::Camera2D &camera) const;

    std::vector<kinetra::DebugEntry> debug_entries();
    std::string status() const;

  private:
    std::uint32_t seed_;
    std::vector<Founder> founders_;
    std::optional<Founder> hunter_founder_;
    WorldSettings settings_;
    std::optional<World> began_;
    World world_;
    std::shared_ptr<WorldWatcher> watcher_;
    Territory territory_;
    Walks walks_;
    RoadLines road_lines_;
    Migrations migrations_;
    View view_{View::play};
    bool panel_open_{true};
    bool trails_{}, family_{}, density_{}, bonds_{}, ground_{};
    kinetra::RunClock run_{static_cast<double>(real_time_ups)};
    kinetra::TimeControl time_;
    kinetra::RateCounter update_rate_{1};
    double fast_{1};
    void set_rule(LiveRule rule, float value);
    bool fitted_{}, camera_locked_{};
    bool return_to_overview_{};
    HandCharges charges_;
    bool use_hand(HandTool tool, kinetra::Vec2 point, std::optional<std::uint32_t> creature);
    HandPreview move_preview(kinetra::Vec2 point, std::optional<std::uint32_t> creature) const;
    void forget_way_here(std::uint32_t id);
    kinetra::DebugFolds folds_;
    std::optional<std::uint32_t> selected_;
    Names names_;
    BirthsDeaths births_deaths_;
    Ladder ladder_;
    Lineage lineage_;
    Leaver leaver_;
    NewcomerWatch newcomers_;
    std::optional<RunEnd> run_end_;
    std::uint64_t line_began_{};
    std::uint32_t worlds_begun_{};
    void begin_again(World begun, std::uint32_t seed);
    void begin(World begun, std::uint32_t seed);
    bool line_taken_{};
    enum class LineCamera : std::uint8_t { released, shows, chosen };
    LineCamera line_camera_{LineCamera::released};
    std::uint32_t line_founder_{};
    std::string_view line_name_;
    std::optional<Birth> first_child_;
    std::size_t hand_overs_{};
    void take_up_line(kinetra::Camera2D &camera);
    void find_first_child();
    void follow_line();
    std::vector<HistorySample> history_;
    std::uint64_t next_sample_tick_{};
    std::vector<CreatureCluster> clusters_;
    std::uint64_t next_cluster_tick_{};
    std::size_t next_cluster_{};
    std::optional<Ledger> minute_start_;
    std::optional<MinuteFlows> minute_flows_;
    void turn_minute();
    std::vector<std::pair<std::uint32_t, kinetra::Vec2>> trail_starts_;
    struct Earlier {
        std::uint32_t id{};
        Pose pose{};
        kinetra::Vec2 velocity{};
    };
    std::vector<Earlier> previous_;
    std::optional<std::uint64_t> previous_tick_{};
    std::vector<Earlier> older_;
    std::optional<std::uint64_t> older_tick_{};
    struct Stride {
        std::uint32_t id{};
        kinetra::Vec2 at;
        float phase{};
    };
    std::vector<Stride> gait_, gait_spare_;

    bool documentary_{};
    Director director_;
    kinetra::Vec2 scene_place_;
    kinetra::Camera2D glide_from_;
    kinetra::Transition glide_{glide_seconds, true};
    struct LevelGlide {
        ZoomLevel level{};
        kinetra::Camera2D from;
        float to{};
        int steps{};
        kinetra::Vec2 place;
        kinetra::Transition passed{0};
    };
    std::optional<LevelGlide> level_glide_;
    std::optional<kinetra::Aabb> land_;
    Territories tribe_lands_;
    std::optional<std::uint64_t> tribe_lands_tick_;
    double tribe_lands_age_{};
    kinetra::Aabb land() const { return land_.value_or(world_.bounds()); }
    void glide_to(ZoomLevel level, const kinetra::Camera2D &camera);
    void glide(double elapsed, kinetra::Camera2D &camera);
    const Creature *nearest_creature(kinetra::Vec2 point) const;
    std::vector<NamedCreature> named_creatures() const;
    void begin_documentary();
    void film(double elapsed, bool running, kinetra::Camera2D &camera);

    void choose(Choice choice);
    void sample();
    void remember_poses();
    void forget_poses();
    void remember_older();
    void follow_gait();
    std::optional<kinetra::Vec2> jump_target(const Commands &commands);
};

}
