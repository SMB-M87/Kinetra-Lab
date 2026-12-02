#include "demo/debug_panel.h"

#include <iterator>
#include <string>
#include <utility>

namespace demo {
namespace {
using kinetra::DebugEntry;
using kinetra::DebugEntryKind;

const char *avoidance_name(bool reciprocal) {
    return reciprocal ? "RECIPROCAL" : "LEGACY";
}

const char *wander_name(WanderMode mode) {
    return mode == WanderMode::route ? "ROUTE" : "STEERING";
}

/// The rows of LAYERS, one per layer in the order of Layer. FORCES and AIDS are drawn in the
/// colors of their parts and ALL BODIES in none, so their rows show no swatch.
constexpr kinetra::LayerRow<Layer> layer_rows[]{
    {"VELOCITY", Layer::velocity, layer_color::vectors},
    {"FORCES", Layer::forces},
    {"SEEK", Layer::seek, layer_color::seek_force},
    {"AVOIDANCE", Layer::avoidance, layer_color::avoidance_force},
    {"SEPARATION", Layer::separation, layer_color::separation_force},
    {"RESULT", Layer::result, layer_color::result_force},
    {"AIDS", Layer::aids},
    {"ENCOUNTER", Layer::encounter, layer_color::encounter},
    {"WANTED", Layer::wanted, layer_color::wanted},
    {"TRAIL", Layer::trail, layer_color::trail},
    {"SENSING", Layer::sensing, layer_color::sensing},
    {"ALL BODIES", Layer::all_bodies},
    {"PATHS", Layer::paths, layer_color::paths},
    {"COLLISION SHAPES", Layer::collision_shapes, layer_color::collisions},
    {"ACTIVE AGENTS", Layer::active_agents, layer_color::active_agents},
    {"HOME RANGE", Layer::home_range, layer_color::home_range},
};
static_assert(std::size(layer_rows) == layer_count, "every layer has a row");

} // namespace

void DebugPanel::add_simulation_entries(std::vector<DebugEntry> &entries) {
    kinetra_lab::add_run_rows(entries, {.running = [this] { return !application_.paused(); },
                                        .toggle = [this] { pause_requested_ = true; },
                                        .single_tick =
                                            [this] {
                                                // A tick is only single in a simulation that stands still.
                                                if (!application_.paused())
                                                    pause_requested_ = true;
                                                step_requested_ = true;
                                            }});
    entries.push_back(kinetra_lab::ups_entry(ups_));
    entries.push_back(frame_rate_.entry());
    entries.push_back({.label = "GRAVITY",
                       .action = [this] { application_.set_gravity(!application_.gravity()); },
                       .kind = DebugEntryKind::check,
                       .active = [this] { return application_.gravity(); },
                       .depth = 1});
}

void DebugPanel::add_layer_entries(std::vector<DebugEntry> &entries) {
    // As in i4sim and Dotio, a layer lists its parts only while it is on. Only legacy steering
    // separates; reciprocal avoidance would draw nothing for SEPARATION, so its row is left out.
    std::vector<kinetra::LayerRow<Layer>> rows;
    for (const auto &row : layer_rows)
        if (row.layer != Layer::separation || !reciprocal_)
            rows.push_back(row);
    kinetra::add_layer_rows(entries, layers_, rows);
}

void DebugPanel::add_motion_entries(std::vector<DebugEntry> &entries) {
    auto &motion = application_.tuning().motion;
    folds_.choices<bool>(entries, {.label = "AVOIDANCE",
                                   .values = {true, false},
                                   .name = avoidance_name,
                                   .current = [this] { return reciprocal_; },
                                   .choose = [this](bool reciprocal) { reciprocal_ = reciprocal; }});
    entries.push_back(kinetra::debug_number("MAX SPEED", motion.max_speed, tuning_step::max_speed));
    entries.push_back(
        kinetra::debug_number("ACCELERATION", motion.max_acceleration, tuning_step::max_acceleration));
    entries.push_back(kinetra::debug_number("RESPONSE", motion.response_time, tuning_step::response_time));
    entries.push_back(kinetra::debug_number("CLEARANCE", motion.clearance, tuning_step::clearance));
    // Each model reads its own values; the other model's rows would change nothing.
    if (reciprocal_) {
        entries.push_back(kinetra::debug_number("HORIZON", motion.horizon, tuning_step::horizon));
        entries.push_back(
            kinetra::debug_number("PASSING BIAS", motion.passing_bias, tuning_step::passing_bias));
    } else {
        entries.push_back(kinetra::debug_number("LOOKAHEAD", motion.lookahead, tuning_step::lookahead));
        entries.push_back(
            kinetra::debug_number("SEPARATION", motion.separation_radius, tuning_step::separation_radius));
        entries.push_back(
            kinetra::debug_number("SEP WEIGHT", motion.separation_weight, tuning_step::separation_weight));
    }
}

void DebugPanel::add_agent_entries(std::vector<DebugEntry> &entries) {
    auto &wander = application_.tuning().wander;
    folds_.choices<WanderMode>(entries, {.label = "WANDER",
                                         .values = {WanderMode::steering, WanderMode::route},
                                         .name = wander_name,
                                         .current = [&wander] { return wander.mode; },
                                         .choose = [&wander](WanderMode mode) { wander.mode = mode; }});
    entries.push_back(kinetra::debug_number("HOME RANGE", wander.range, tuning_step::home_range));
    if (wander.mode == WanderMode::steering) {
        entries.push_back(kinetra::debug_number("WANDER REACH", wander.reach, tuning_step::wander_reach));
        entries.push_back(kinetra::debug_number("WANDER JITTER", wander.jitter, tuning_step::wander_jitter));
    }
    entries.push_back(kinetra::debug_check("CLICK SETS GOAL", click_sets_goal_));
    entries.push_back(kinetra::debug_check("PASSING", passing_));
}

void DebugPanel::reset_parameters() {
    application_.tuning() = Tuning{};
    reciprocal_ = true;
    passing_ = false;
    ups_ = real_time_ups;
}

std::vector<DebugEntry> DebugPanel::entries() {
    std::vector<DebugEntry> entries;
    folds_.sections(entries, {{"SIMULATION", [this](auto &rows) { add_simulation_entries(rows); }},
                              {"LAYERS", [this](auto &rows) { add_layer_entries(rows); }},
                              {"MOTION", [this](auto &rows) { add_motion_entries(rows); }},
                              {"AGENTS", [this](auto &rows) { add_agent_entries(rows); }}});
    entries.push_back(kinetra_lab::zoom_entry(zoom_));
    auto ghost = kinetra::debug_check("GHOST CAMERA", ghost_, 0);
    entries.push_back(std::move(ghost));
    entries.push_back({.label = "RESET PARAMETERS", .action = [this] { reset_parameters(); }});
    return entries;
}

void DebugPanel::apply(FrameCommands &commands, bool debug_mode, bool pointer_captured, float wheel) {
    // The ghost camera is a debug view; leaving debug mode returns the camera to the player.
    if (!debug_mode)
        ghost_ = false;
    const auto shown = layers(debug_mode);
    commands.debug = debug_mode;
    commands.ghost = ghost_;
    commands.forces = shown.selected(Layer::forces);
    commands.aids = !shown.selected(Layer::aids)     ? AidedBodies::none
                    : shown.shows(Layer::all_bodies) ? AidedBodies::all
                                                     : AidedBodies::selected;
    commands.trails = shown.shows(Layer::trail);
    commands.reciprocal_avoidance = reciprocal_;
    commands.passing = passing_;
    commands.ups = ups_;
    // The ZOOM row's steps are taken even outside debug mode, so none is left over for the
    // frame that switches it on.
    commands.zoom_steps = (debug_mode && !pointer_captured ? wheel : 0) + zoom_.take_steps();
    if (std::exchange(pause_requested_, false))
        commands.toggle_pause = !commands.toggle_pause;
    commands.single_step = std::exchange(step_requested_, false);
    if (pointer_captured)
        commands.pointer.reset();
    else if (commands.pointer && debug_mode && click_sets_goal_ &&
             commands.pointer->action == PointerAction::walk)
        commands.pointer->action = PointerAction::target_agents;
}
} // namespace demo
