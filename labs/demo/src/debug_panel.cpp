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
                                        .toggle = [this] { choices_.pause_requested = true; },
                                        .single_tick =
                                            [this] {
                                                // A tick is only single in a simulation that stands still.
                                                if (!application_.paused())
                                                    choices_.pause_requested = true;
                                                choices_.step_requested = true;
                                            }});
    entries.push_back(kinetra_lab::ups_entry(choices_.ups));
    entries.push_back(choices_.frame_rate.entry());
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
        if (row.layer != Layer::separation || !choices_.reciprocal_avoidance)
            rows.push_back(row);
    kinetra::add_layer_rows(entries, choices_.layers, rows);
}

void DebugPanel::add_motion_entries(std::vector<DebugEntry> &entries) {
    auto &motion = application_.tuning().motion;
    choices_.folds.choices<bool>(entries, {.label = "AVOIDANCE",
                                   .values = {true, false},
                                   .name = avoidance_name,
                                   .current = [this] { return choices_.reciprocal_avoidance; },
                                   .choose = [this](bool reciprocal) { choices_.reciprocal_avoidance = reciprocal; }});
    entries.push_back(kinetra::debug_number("MAX SPEED", motion.max_speed, tuning_step::max_speed));
    entries.push_back(
        kinetra::debug_number("ACCELERATION", motion.max_acceleration, tuning_step::max_acceleration));
    entries.push_back(kinetra::debug_number("RESPONSE", motion.response_time, tuning_step::response_time));
    entries.push_back(kinetra::debug_number("CLEARANCE", motion.clearance, tuning_step::clearance));
    // Each model reads its own values; the other model's rows would change nothing.
    if (choices_.reciprocal_avoidance) {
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
    choices_.folds.choices<WanderMode>(entries, {.label = "WANDER",
                                         .values = {WanderMode::steering, WanderMode::route},
                                         .name = wander_name,
                                         .current = [&wander] { return wander.mode; },
                                         .choose = [&wander](WanderMode mode) { wander.mode = mode; }});
    entries.push_back(kinetra::debug_number("HOME RANGE", wander.range, tuning_step::home_range));
    if (wander.mode == WanderMode::steering) {
        entries.push_back(kinetra::debug_number("WANDER REACH", wander.reach, tuning_step::wander_reach));
        entries.push_back(kinetra::debug_number("WANDER JITTER", wander.jitter, tuning_step::wander_jitter));
    }
    entries.push_back(kinetra::debug_check("CLICK SETS GOAL", choices_.click_sets_goal));
    entries.push_back(kinetra::debug_check("PASSING", choices_.passing));
}

void DebugPanel::reset_parameters() {
    application_.tuning() = Tuning{};
    choices_.reset_parameters();
}

std::vector<DebugEntry> DebugPanel::entries() {
    std::vector<DebugEntry> entries;
    choices_.folds.sections(entries, {{"SIMULATION", [this](auto &rows) { add_simulation_entries(rows); }},
                              {"LAYERS", [this](auto &rows) { add_layer_entries(rows); }},
                              {"MOTION", [this](auto &rows) { add_motion_entries(rows); }},
                              {"AGENTS", [this](auto &rows) { add_agent_entries(rows); }}});
    entries.push_back(kinetra_lab::zoom_entry(choices_.zoom));
    auto ghost = kinetra::debug_check("GHOST CAMERA", choices_.ghost, 0);
    entries.push_back(std::move(ghost));
    entries.push_back({.label = "RESET PARAMETERS", .action = [this] { reset_parameters(); }});
    return entries;
}
} // namespace demo
