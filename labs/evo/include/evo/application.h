#pragma once

#include "evo/clusters.h"
#include "evo/hand.h"
#include "evo/ladder.h"
#include "evo/overlays.h"
#include "evo/world.h"

#include <kinetra/simulation/clock.h>
#include <kinetra/view/camera.h>
#include <kinetra/view/debug_menu.h>
#include <kinetra/view/frame_rate.h>
#include <kinetra/view/time_control.h>
#include <kinetra/view/zoom_control.h>

#include <cstdint>
#include <limits>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace evo {

/// What a frame's input asks of the application, without keys or a window.
struct Commands {
    /// A world point that was clicked: selects the creature there, or none.
    std::optional<kinetra::Vec2> select{};
    /// A world point the hand is used at with the selected tool (Application::hand_tool),
    /// also while paused.
    std::optional<kinetra::Vec2> hand{};
    /// A tool the toolbar or a digit key picks (picked_tool()); applied before `hand`.
    std::optional<HandTool> pick{};
    /// Wheel steps of zoom, positive inward.
    float zoom_steps{};
    /// Direction the camera pans in, in world axes; zero stands still.
    kinetra::Vec2 pan{};
    /// How far a finger dragged the meadow this frame, in logical window pixels (Y down): the
    /// camera follows, so the ground under the finger stays under it (#1053).
    kinetra::Vec2 drag{};
    bool toggle_camera_lock{};
    /// G, or NEXT GROUP under the map: centers the camera on the next group of creatures
    /// (Application::clusters()), largest first (#631).
    bool next_cluster{};
    /// A world point the map was pressed or dragged at: centers the camera there.
    std::optional<kinetra::Vec2> look_at{};
};

struct DebugLayers {
    bool velocity{}, senses{}, goals{}, terrain{};
};

/// Visible world rectangle, with Y increasing upward.
kinetra::Aabb camera_view(const kinetra::Camera2D &camera);

/// Up to 24 displayable letters, digits, spaces or hyphens from typed text.
std::string creature_name(std::string_view text);

/// Where and which way the window draws a creature (Application::drawn()).
struct Pose {
    kinetra::Vec2 position;
    /// Unit vector of the way it faces.
    kinetra::Vec2 facing{1, 0};
    /// How far it leans into its turn (lean_of()) and swings its tail (swing_of()), each a
    /// share in [-1, 1], positive to its left; zero going straight (#652).
    float lean{};
    float swing{};
};

/// How far a body leans into a turn whose centripetal acceleration, toward its left, is
/// `lateral_acceleration`: that as a share of its `largest_push`, within [-1, 1]. Zero going
/// straight, growing with the turn and keeping its sign. Drawing only: no rule reads it.
float lean_of(float lateral_acceleration, float largest_push);
/// How far a long body's tail swings at `angular_velocity` (radians a second, positive to its
/// left): that as a share of its `turn_rate`, within [-1, 1]. Drawing only.
float swing_of(float angular_velocity, float turn_rate);
/// `creature`'s pose with its lean and swing (#652). Under Movement::body its centripetal
/// acceleration is its speed times its angular velocity, and its tail swings by that angular
/// velocity. Under Movement::glide both come from the change since `tick_before`, its
/// velocity and facing a tick earlier: the change of velocity across its facing and the turn
/// of its facing, over a tick; with no `tick_before` it neither leans nor swings.
Pose posed(const Creature &creature, const WorldSettings &settings, const Pose *tick_before,
           kinetra::Vec2 velocity_before);

/// The radius of the wheel that a creature's gait turns like (#652): its phase, in radians, is
/// the distance it travelled divided by this, so a cycle of legs, fins or sway covers a stride
/// of 2 pi times it. It follows the body's size: a larger body takes longer strides.
float gait_radius(const Body &body, float creature_radius);
/// A gait's phase `phase` after `distance` more at `radius` (gait_radius()), in [-pi, pi]
/// (kinetra::wrapped_angle). It stands still for a body at rest and turns twice as fast at
/// twice the speed. Drawing only: no rule reads it.
float gait_advance(float phase, float distance, float radius);

/// One line of a meadow's history, taken once per simulated second.
struct HistorySample {
    std::uint16_t population{};
    float mean_generation{};
    /// Hunters among them.
    std::uint16_t hunters{};
    /// Births and deaths (by starving, age and hunters) since the world began (Tally).
    std::uint64_t births{}, deaths{};
};

/// What the flows panel draws under Ecology::flow (#653 step 3): the flows of one whole
/// simulated minute of the world, which minute it was (counted from the world's start, the
/// first is 1), and the energy the grazers and hunters held at its end.
struct MinuteFlows {
    std::uint64_t minute{};
    Flows flows;
    double grazers{}, hunters{};
};

/// A meadow that runs in a session: the world, its clock and speed, the camera's fit, pan
/// and zoom, the selected creature, the history the window graphs and the rows of the debug
/// menu. Headless: it needs no window, so it is tested without one.
class Application {
  public:
    /// Ticks per second at which a meadow runs in real time: one per WorldSettings::tick_seconds.
    static constexpr std::uint64_t real_time_ups = 60;
    /// Samples the history keeps: ten simulated minutes.
    static constexpr std::size_t history_limit = 600;
    /// Screen pixels per second the camera pans at.
    static constexpr float pan_pixels_per_second = 600;

    /// A session's meadow for `seed` from `founders`; throws as World does.
    Application(std::uint32_t seed, std::vector<Founder> founders, const WorldSettings &settings = {});
    /// A session of `world` as it stands, such as World::restored() gave: it goes on from the
    /// world's tick, its seed, founders and settings are the world's, and restart() goes
    /// back to the world as it was given.
    explicit Application(World world);
    Application(const Application &) = delete;
    Application &operator=(const Application &) = delete;

    /// The settings panel's flags. The ticks per second the meadow runs at (the UPS row), the
    /// base rate that slow motion (time()) is a factor on, and the most ticks one advance() may
    /// run follow below.
    bool statistics{true}, debug{}, frame_times{};
    /// Whether the open world's map is folded to its title row (map_layout(), #1053).
    bool map_folded{};
    /// The hand's selected tool, which a right click uses; FOOD until another is picked.
    HandTool hand_tool{HandTool::food};
    /// Gives the hand the hunter founder its HUNTERS releases copies of (World::release_hunters),
    /// apart from the world's founders, so no hunter rescue starts from it (#694). Each
    /// program that opens a window gives the one it makes for its seed; a restart keeps it.
    /// Throws std::invalid_argument for a founder that is no hunter, and as World does for a
    /// mind in a world of reflex brains.
    void give_hunter_founder(Founder founder);
    /// The hunter founder give_hunter_founder() gave; nullopt when none was given.
    const std::optional<Founder> &hunter_founder() const { return hunter_founder_; }
    /// Whether the world offers `tool`: FIRE and STONE in a settling world, which has camps
    /// and hearths; HUNTERS where a hunter founder was given (give_hunter_founder()); FOOD and
    /// DROUGHT everywhere.
    bool tool_available(HandTool tool) const;
    /// tool_available() for each tool of hand_tools, in its order, as picked_tool() takes it.
    HandToolFlags available_tools() const;
    /// What the selected tool shows at world point `point` before a right click: for FOOD the
    /// ring the food scatters in, for FIRE the camp whose cold hearth a click would light, or
    /// a small ring and "NO COLD HEARTH HERE" where it would light none, for STONE the camp a
    /// click would give stone to, or a small ring and "NO CAMP HERE", for DROUGHT no ring, as
    /// it has no target, and "RIGHT CLICK: DROUGHT", or "A DROUGHT RUNS" while one does, for
    /// HUNTERS the ring the pack lands in with its size (World::pack_size()) and "RIGHT CLICK:
    /// HUNTERS", or a small ring and "NO ROOM HERE" where no hunter fits.
    HandPreview hand_preview(kinetra::Vec2 point) const;
    /// The last fire attempt's result for the HUD, FIRE LIT or FIND A COLD HEARTH, while FIRE
    /// stays selected; empty before an attempt.
    std::string_view fire_feedback() const;
    /// The running drought's countdown for the HUD, whatever tool is selected, such as
    /// "DROUGHT 42 S" with the seconds left rounded up; empty while none runs.
    std::string drought_countdown() const;
    /// The statistics' touched counter, naming each tool of the hand as its button does, such
    /// as "TOUCHED BY HAND: FOOD 12  FIRE 1  STONE 4  DROUGHT 1  HUNTERS 3"; a tool not used
    /// is left out, and an untouched run gives an empty string.
    std::string touched() const;
    std::uint64_t ups{real_time_ups};
    std::uint64_t tick_limit{std::numeric_limits<std::uint64_t>::max()};
    /// The FPS row and the ZOOM row of the debug menu.
    kinetra::FrameRateSetting frame_rate_setting;
    kinetra::ZoomControl zoom;
    DebugLayers layers;
    /// The overlays the OVERLAYS rows switch on (overlays.h), and what their legend keeps: whether
    /// it is open, and the labels of the rows pressed off, whose colors it hides. Both outlast
    /// restart() and a world started again, as the switches of the overlays do; a tribe's row is
    /// known by its name, so a tribe pressed off stays hidden in another world with that name.
    OverlayChoice overlays;
    bool legend_open{true};
    std::set<std::string> legend_hidden;
    /// Who was where in the last minute, observed after every tick; restart() forgets it.
    const Territory &territory() const { return territory_; }
    /// The groups of the living (creature_clusters()), as they stood at the last whole
    /// simulated second: advance() finds them again once a simulated second, and on its first
    /// call and after restart(). Nothing in the world reads them.
    const std::vector<CreatureCluster> &clusters() const { return clusters_; }

    /// One frame: applies `commands`, fits the camera on the first call, after restart(),
    /// when a fitted view expands through the rift, and when a lock taken from the overview of
    /// an enclosed habitat ends without a pan in between. Runs the ticks due in `elapsed` at
    /// `ups` times time()'s speed, none while time() is paused but its queued single tick, and
    /// moves each gait on (gait_phase()); a locked camera follows its creature where it is
    /// drawn (drawn()). Commands::next_cluster and Commands::look_at end a lock, as a pan does,
    /// and center the camera: on the next group of clusters(), largest first and around again,
    /// or on the point. Throws std::invalid_argument for a zero `ups` and for a negative or
    /// nonfinite `elapsed`.
    void advance(double elapsed, const Commands &commands, kinetra::Camera2D &camera);
    /// Ticks the last advance() ran.
    std::uint64_t ticks_run() const { return run_.ticks(); }
    /// Where the creature with `id` stood when the last advance() that ran ticks began them,
    /// if it lived then: the start of the trail the window draws behind a creature that went
    /// far in one frame (#627). Empty after restart() until ticks run.
    std::optional<kinetra::Vec2> trail_start(std::uint32_t id) const;
    /// Where the window draws `creature`, a living creature of world(): between its pose a tick
    /// before the last and the pose the last tick left, at the share of the next tick the clock
    /// has accumulated (kinetra::RunClock::interpolation()), so never ahead of the last tick;
    /// its facing turns by a normalized blend. Exactly its pose at a share of one (a paused or
    /// single-stepped frame) and for a creature with no earlier pose, such as one just born.
    /// The earlier poses are taken just before the last tick of a frame that runs ticks, kept
    /// through frames that run none, and paired with the living by id (#652). Its lean and
    /// swing (posed()) blend the same way, the earlier ones from the tick before that.
    Pose drawn(const Creature &creature) const;
    /// The share of the next tick at which drawn() blends.
    float interpolation() const { return static_cast<float>(run_.interpolation()); }
    /// The phase of the gait of the creature with `id` while it lives (gait_advance()): it
    /// starts at zero and follows the distance between its drawn positions from frame to frame.
    std::optional<float> gait_phase(std::uint32_t id) const;
    /// The run's time: the pause, a queued single tick and the slow-motion speed, which the
    /// time keys, the toolbar's buttons, the debug menu's RUNNING and SINGLE TICK rows and
    /// the settings panel's pause all write. The next advance() reads it; restart()
    /// keeps it.
    kinetra::TimeControl &time() { return time_; }
    const kinetra::TimeControl &time() const { return time_; }
    /// Starts the meadow again: from its founders with the next seed, or, for a session of
    /// a world that already stood, as that world stood.
    void restart();

    const World &world() const { return world_; }
    std::uint32_t seed() const { return seed_; }
    /// The selected creature while it lives; a selection ends with its creature.
    const Creature *selected() const;
    /// The name of the creature with `id`, given this run, or an empty view. Valid until the
    /// name changes or the run restarts.
    std::string_view name_of(std::uint32_t id) const;
    /// The selected creature's name, or an empty view. Valid until the name changes, the
    /// creature dies or the run restarts.
    std::string_view selected_name() const;
    /// Gives the selected creature a name for this run. Filters text like creature_name()
    /// and trims spaces. A blank name clears it. Does nothing without a live selection.
    void rename_selected(std::string_view text);
    bool camera_locked() const { return camera_locked_; }
    void clear_selection() {
        selected_.reset();
        camera_locked_ = false;
        following_line_ = false;
    }
    /// Selects the living creature with `id` and locks the camera on it, as a click on it does;
    /// clears the selection when none lives with that id.
    void follow(std::uint32_t id);

    /// Whether this world is one line (Configuration::one_line, #1032), which the session
    /// follows by itself: on the first advance() it names the founder line_name(seed()), follows
    /// it and zooms in (line_zoom); it names its first child BO when it is born (first_child()); and
    /// when the creature it follows dies, it follows the oldest living grazer, named from a
    /// short list (TOLA first) if it has no name. A click, a pan, a jump or the lock button
    /// hands the camera to the user, and the session follows by itself no more.
    bool one_line() const;
    /// Whether the selected creature is followed by the session (one_line()) rather than chosen
    /// by a click: the window then keeps its brain panel and senses closed.
    bool following_line() const { return following_line_; }
    /// The name the seed gave the line's founder (evo::line_name(), #1050) once the line is
    /// taken up, in capitals; empty before that and in other worlds.
    std::string_view line_name() const { return line_name_; }
    /// The creature the user chose with a click, whose brain panel the window shows and whose
    /// area takes the pointer: selected(), or null while the session follows the line.
    const Creature *chosen() const { return following_line_ ? nullptr : selected(); }
    /// The rungs a world of one line has reached, read after every tick; empty elsewhere.
    const Ladder &ladder() const { return ladder_; }
    /// A world of one line's first child: its id, where and in which tick it was born, once born.
    struct Birth {
        std::uint32_t id{};
        kinetra::Vec2 at;
        std::uint64_t tick{};
    };
    const std::optional<Birth> &first_child() const { return first_child_; }
    /// Pixels per unit of the camera that follows a line's founder from the first frame.
    static constexpr float line_zoom = 44;
    /// The history, oldest first, at most history_limit samples.
    const std::vector<HistorySample> &history() const { return history_; }
    /// Under Ecology::flow, the flows of the last whole simulated minute that ran in this
    /// session; nothing before one has, after restart(), and in a world of pieces. A minute
    /// starts on a whole minute of the world's time, so a world restored mid-minute shows its
    /// first at the end of the next whole one.
    const std::optional<MinuteFlows> &minute_flows() const { return minute_flows_; }
    /// The zoom at which the whole meadow fits a window of `viewport` logical pixels, with
    /// room for the statistics below it.
    float fit_zoom(kinetra::Vec2 viewport) const;

    /// The current rows of the debug menu. They borrow this application.
    std::vector<kinetra::DebugEntry> debug_entries();
    /// One line on the run, for tests and diagnostics.
    std::string status() const;

  private:
    std::uint32_t seed_;
    std::vector<Founder> founders_;
    /// The hand's hunter founder (give_hunter_founder()).
    std::optional<Founder> hunter_founder_;
    WorldSettings settings_;
    /// The world a session of a standing world began with; restart() goes back to it.
    std::optional<World> began_;
    World world_;
    Territory territory_;
    kinetra::RunClock run_{static_cast<double>(real_time_ups)};
    kinetra::TimeControl time_;
    bool fitted_{}, camera_locked_{};
    /// The lock was taken from the overview of an enclosed habitat and the user has not panned
    /// since: when it ends, the camera goes back to the overview.
    bool return_to_overview_{};
    std::optional<bool> fire_lit_by_hand_;
    kinetra::DebugFolds folds_;
    std::optional<std::uint32_t> selected_;
    std::unordered_map<std::uint32_t, std::string> names_;
    /// One line (one_line()): its ladder, whether the line was taken up, whether the session
    /// still follows it, its founder and its name, its first child, and the names given at hand-overs.
    Ladder ladder_;
    bool line_taken_{}, following_line_{};
    std::uint32_t line_founder_{};
    std::string_view line_name_;
    std::optional<Birth> first_child_;
    std::size_t hand_overs_{};
    /// Takes up a world of one line on the first advance(), names its first child once born,
    /// and hands the camera on when the followed creature died (one_line()).
    void take_up_line(kinetra::Camera2D &camera);
    /// Names the founder's first child BO in the tick it is born.
    void find_first_child();
    void follow_line();
    std::vector<HistorySample> history_;
    std::uint64_t next_sample_tick_{};
    std::vector<CreatureCluster> clusters_;
    /// The tick at which advance() finds the groups again, and the place in clusters() of the
    /// group the next jump goes to; it walks on through recomputations.
    std::uint64_t next_cluster_tick_{};
    std::size_t next_cluster_{};
    /// Under flow, the ledger at the start of the minute running, once one started in this
    /// session, and the flows of the last whole one.
    std::optional<Ledger> minute_start_;
    std::optional<MinuteFlows> minute_flows_;
    /// At a whole minute of the world's time: closes the minute running and starts the next.
    void turn_minute();
    /// Ids and places of the living when the last advance() that ran ticks began them, in
    /// the world's order, which is by id (trail_start()).
    std::vector<std::pair<std::uint32_t, kinetra::Vec2>> trail_starts_;
    /// A living creature's pose and velocity at a tick, by id.
    struct Earlier {
        std::uint32_t id{};
        Pose pose{};
        kinetra::Vec2 velocity{};
    };
    /// The living a tick before the last that ran, by id (drawn()), and the world's tick then.
    std::vector<Earlier> previous_;
    std::optional<std::uint64_t> previous_tick_{};
    /// The living a tick before previous_, when a frame ran two ticks or more, so that the
    /// earlier pose has its own lean and swing (posed()), and the world's tick then.
    std::vector<Earlier> older_;
    std::optional<std::uint64_t> older_tick_{};
    /// The gait of each living creature, by id: where it was drawn in the last frame and its
    /// phase. `gait_spare_` keeps its storage for the next frame.
    struct Stride {
        std::uint32_t id{};
        kinetra::Vec2 at;
        float phase{};
    };
    std::vector<Stride> gait_, gait_spare_;

    void select(kinetra::Vec2 point);
    void sample();
    /// Takes the poses of the living as the earlier poses drawn() blends from.
    void remember_poses();
    /// Takes the velocities and facings of the living as older_, before the tick before the last.
    void remember_older();
    /// Moves each living creature's gait on by how far its drawn position went.
    void follow_gait();
    /// Where Commands::look_at or Commands::next_cluster send the camera this frame, if anywhere;
    /// a jump moves the place of the next one on.
    std::optional<kinetra::Vec2> jump_target(const Commands &commands);
};

} // namespace evo
