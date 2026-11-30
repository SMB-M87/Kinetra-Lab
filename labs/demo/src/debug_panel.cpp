#include "demo/debug_panel.h"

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

} // namespace

void DebugPanel::add_simulation_entries(std::vector<DebugEntry> &entries) {
    kinetra_lab::add_run_rows(entries, {.running = [this] { return !application_.paused(); },
                                        .toggle = [this] { pause_requested_ = true; },
                                        .single_tick =
                                            [this] {
                                                // A tick is only single in a scene that stands still.
                                                if (!application_.paused())
                                                    pause_requested_ = true;
                                                step_requested_ = true;
                                            }});
    entries.push_back(kinetra_lab::ups_entry(ups_));
    entries.push_back(frame_rate_.entry());
    entries.push_back(kinetra::debug_check("GRAVITY", gravity_));
}

void DebugPanel::add_layer_entries(std::vector<DebugEntry> &entries) {
    entries.push_back(kinetra::debug_layer("VELOCITY", layers_.vectors, layer_color::vectors));
    // As in i4sim and Dotio, a layer lists its parts only while it is on; FORCES is drawn in
    // the colors of its parts, so it shows no swatch of its own.
    entries.push_back(kinetra::debug_check("FORCES", layers_.forces));
    if (layers_.forces) {
        entries.push_back(kinetra::debug_layer("SEEK", layers_.seek_force, layer_color::seek_force, 2));
        entries.push_back(
            kinetra::debug_layer("AVOIDANCE", layers_.avoidance_force, layer_color::avoidance_force, 2));
        // Only legacy steering separates; reciprocal avoidance would draw nothing for it.
        if (!reciprocal_)
            entries.push_back(kinetra::debug_layer("SEPARATION", layers_.separation_force,
                                                   layer_color::separation_force, 2));
        entries.push_back(kinetra::debug_layer("RESULT", layers_.result_force, layer_color::result_force, 2));
    }
    // The aids explain one body's motion; ALL BODIES is a part like the others.
    entries.push_back(kinetra::debug_check("AIDS", layers_.aids));
    if (layers_.aids) {
        entries.push_back(kinetra::debug_layer("ENCOUNTER", layers_.encounter, layer_color::encounter, 2));
        entries.push_back(kinetra::debug_layer("WANTED", layers_.wanted, layer_color::wanted, 2));
        entries.push_back(kinetra::debug_layer("TRAIL", layers_.trail, layer_color::trail, 2));
        entries.push_back(kinetra::debug_layer("SENSING", layers_.sensing, layer_color::sensing, 2));
        entries.push_back(kinetra::debug_check("ALL BODIES", layers_.all_bodies, 2));
    }
    entries.push_back(kinetra::debug_layer("PATHS", layers_.paths, layer_color::paths));
    entries.push_back(kinetra::debug_layer("COLLISION SHAPES", layers_.collisions, layer_color::collisions));
    entries.push_back(
        kinetra::debug_layer("ACTIVE AGENTS", layers_.active_agents, layer_color::active_agents));
    entries.push_back(kinetra::debug_layer("HOME RANGE", layers_.home_range, layer_color::home_range));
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
    const auto &shown = application_.presentation();
    commands.debug = debug_mode;
    commands.ghost = ghost_;
    commands.forces = debug_mode && layers_.forces;
    commands.aids = !debug_mode || !layers_.aids ? AidedBodies::none
                    : layers_.all_bodies         ? AidedBodies::all
                                                 : AidedBodies::selected;
    commands.trails = commands.aids != AidedBodies::none && layers_.trail;
    commands.toggle_vectors = (debug_mode && layers_.vectors) != shown.vectors;
    commands.toggle_paths = (debug_mode && layers_.paths) != shown.paths;
    const auto &scene = application_.scene();
    const bool gravity_allowed = debug_mode || scene.scenario() == Scenario::gravity;
    commands.toggle_gravity = (gravity_allowed && gravity_) != (scene.world().gravity.y != 0);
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
