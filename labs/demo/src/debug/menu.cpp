#include "demo/debug/menu.h"

#include "kinetra_lab/debug.h"

#include <cstddef>
#include <iterator>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace demo {
namespace {
using kinetra::DebugEntry;
using kinetra::DebugEntryKind;

/// A row's label and the id of its explain card (labs/demo/README.md, "On screen").
struct RowCard {
    std::string_view label, card;
};

/// Gives every row from `first` on that has no card yet the card of its label in `cards`. The
/// rows of the shared helpers (kinetra_lab/debug.h, kinetra::add_layer_rows) carry no card of
/// their own, and a label is unique only within its section, so each section names its own.
void name_cards(std::vector<DebugEntry> &entries, std::size_t first, std::span<const RowCard> cards) {
    for (auto row = entries.begin() + static_cast<std::ptrdiff_t>(first); row != entries.end(); ++row)
        for (const auto &named : cards)
            if (row->card.empty() && row->label == named.label)
                row->card = named.card;
}

constexpr RowCard simulation_cards[]{{"RUNNING", "demo.menu.running"},
                                     {"SINGLE TICK", "demo.menu.single_tick"},
                                     {"UPS", "demo.menu.ups"},
                                     {"FPS", "demo.menu.fps"}};

constexpr RowCard layer_cards[]{
    {"VELOCITY", "demo.layer.velocity"},
    {"FORCES", "demo.layer.forces"},
    {"SEEK", "demo.layer.seek"},
    {"AVOIDANCE", "demo.layer.avoidance"},
    {"SEPARATION", "demo.layer.separation"},
    {"RESULT", "demo.layer.result"},
    {"AIDS", "demo.layer.aids"},
    {"ENCOUNTER", "demo.layer.encounter"},
    {"WANTED", "demo.layer.wanted"},
    {"TRAIL", "demo.layer.trail"},
    {"SENSING", "demo.layer.sensing"},
    {"ALL BODIES", "demo.layer.all_bodies"},
    {"PATHS", "demo.layer.paths"},
    {"COLLISION SHAPES", "demo.layer.collision_shapes"},
    {"ACTIVE AGENTS", "demo.layer.active_agents"},
    {"HOME RANGE", "demo.layer.home_range"},
};

constexpr RowCard motion_cards[]{
    {"MAX SPEED", "demo.menu.max_speed"},  {"ACCELERATION", "demo.menu.acceleration"},
    {"RESPONSE", "demo.menu.response"},    {"CLEARANCE", "demo.menu.clearance"},
    {"HORIZON", "demo.menu.horizon"},      {"PASSING BIAS", "demo.menu.passing_bias"},
    {"LOOKAHEAD", "demo.menu.lookahead"},  {"SEPARATION", "demo.menu.separation"},
    {"SEP WEIGHT", "demo.menu.sep_weight"}};

constexpr RowCard agent_cards[]{{"HOME RANGE", "demo.menu.home_range"},
                                {"WANDER REACH", "demo.menu.wander_reach"},
                                {"WANDER JITTER", "demo.menu.wander_jitter"},
                                {"CLICK SETS GOAL", "demo.menu.click_sets_goal"},
                                {"PASSING", "demo.menu.passing"}};

constexpr RowCard system_cards[]{{"SHOWCASE RUNNER", "demo.menu.showcase_runner"},
                                 {"STEER AGENTS", "demo.menu.steer_agents"},
                                 {"STEER PLAYER", "demo.menu.steer_player"},
                                 {"STEP WORLD", "demo.menu.step_world"}};

constexpr RowCard bottom_cards[]{{"ZOOM", "demo.menu.zoom"},
                                 {"GHOST CAMERA", "demo.menu.ghost_camera"},
                                 {"RESET PARAMETERS", "demo.menu.reset_parameters"}};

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

void add_simulation_entries(Application &application, DebugChoices &choices,
                            std::vector<DebugEntry> &entries) {
    const auto first = entries.size();
    kinetra_lab::add_run_rows(entries, {.running = [&application] { return !application.paused(); },
                                        .toggle = [&choices] { choices.pause_requested = true; },
                                        .single_tick =
                                            [&application, &choices] {
                                                // A tick is only single in a simulation that stands still.
                                                if (!application.paused())
                                                    choices.pause_requested = true;
                                                choices.step_requested = true;
                                            }});
    entries.push_back(kinetra_lab::ups_entry(choices.ups));
    entries.push_back(choices.frame_rate.entry());
    entries.push_back({.label = "GRAVITY",
                       .action = [&application] { application.set_gravity(!application.gravity()); },
                       .kind = DebugEntryKind::check,
                       .active = [&application] { return application.gravity(); },
                       .depth = 1,
                       .card = "demo.menu.gravity"});
    name_cards(entries, first, simulation_cards);
}

void add_layer_entries(DebugChoices &choices, std::vector<DebugEntry> &entries) {
    // As in i4sim and Dotio, a layer lists its parts only while it is on. Only legacy steering
    // separates; reciprocal avoidance would draw nothing for SEPARATION, so its row is left out.
    const auto first = entries.size();
    std::vector<kinetra::LayerRow<Layer>> rows;
    for (const auto &row : layer_rows)
        if (row.layer != Layer::separation || !choices.reciprocal_avoidance)
            rows.push_back(row);
    kinetra::add_layer_rows(entries, choices.layers, rows);
    name_cards(entries, first, layer_cards);
}

void add_motion_entries(Application &application, DebugChoices &choices, std::vector<DebugEntry> &entries) {
    auto &motion = application.tuning().motion;
    const auto first = entries.size();
    choices.folds.choices<bool>(
        entries, {.label = "AVOIDANCE",
                  .values = {true, false},
                  .name = avoidance_name,
                  .current = [&choices] { return choices.reciprocal_avoidance; },
                  .choose = [&choices](bool reciprocal) { choices.reciprocal_avoidance = reciprocal; },
                  .card = "demo.menu.avoidance"});
    entries.push_back(kinetra::debug_number("MAX SPEED", motion.max_speed, tuning_step::max_speed));
    entries.push_back(
        kinetra::debug_number("ACCELERATION", motion.max_acceleration, tuning_step::max_acceleration));
    entries.push_back(kinetra::debug_number("RESPONSE", motion.response_time, tuning_step::response_time));
    entries.push_back(kinetra::debug_number("CLEARANCE", motion.clearance, tuning_step::clearance));
    // Each model reads its own values; the other model's rows would change nothing.
    if (choices.reciprocal_avoidance) {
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
    name_cards(entries, first, motion_cards);
}

void add_agent_entries(Application &application, DebugChoices &choices, std::vector<DebugEntry> &entries) {
    auto &wander = application.tuning().wander;
    const auto first = entries.size();
    choices.folds.choices<WanderMode>(entries, {.label = "WANDER",
                                                .values = {WanderMode::steering, WanderMode::route},
                                                .name = wander_name,
                                                .current = [&wander] { return wander.mode; },
                                                .choose = [&wander](WanderMode mode) { wander.mode = mode; },
                                                .card = "demo.menu.wander"});
    entries.push_back(kinetra::debug_number("HOME RANGE", wander.range, tuning_step::home_range));
    if (wander.mode == WanderMode::steering) {
        entries.push_back(kinetra::debug_number("WANDER REACH", wander.reach, tuning_step::wander_reach));
        entries.push_back(kinetra::debug_number("WANDER JITTER", wander.jitter, tuning_step::wander_jitter));
    }
    entries.push_back(kinetra::debug_check("CLICK SETS GOAL", choices.click_sets_goal));
    entries.push_back(kinetra::debug_check("PASSING", choices.passing));
    name_cards(entries, first, agent_cards);
}

void reset_parameters(Application &application, DebugChoices &choices) {
    application.tuning() = Tuning{};
    choices.reset_parameters();
    kinetra_lab::enable_systems(application.tick_pipeline(), tick_systems);
}
} // namespace

std::vector<DebugEntry> debug_menu(Application &application, DebugChoices &choices) {
    std::vector<DebugEntry> entries;
    choices.folds.sections(
        entries,
        {{"SIMULATION",
          [&application, &choices](auto &rows) { add_simulation_entries(application, choices, rows); },
          "demo.menu.simulation"},
         {"LAYERS", [&choices](auto &rows) { add_layer_entries(choices, rows); }, "demo.menu.layers"},
         {"MOTION", [&application, &choices](auto &rows) { add_motion_entries(application, choices, rows); },
          "demo.menu.motion"},
         {"AGENTS", [&application, &choices](auto &rows) { add_agent_entries(application, choices, rows); },
          "demo.menu.agents"},
         {std::string(kinetra_lab::systems_section),
          [&application](auto &rows) {
              const auto first = rows.size();
              kinetra_lab::add_system_rows(rows, application.tick_pipeline(), tick_systems);
              name_cards(rows, first, system_cards);
          },
          "demo.menu.systems"}});
    const auto first = entries.size();
    entries.push_back(kinetra_lab::zoom_entry(choices.zoom));
    auto ghost = kinetra::debug_check("GHOST CAMERA", choices.ghost, 0);
    entries.push_back(std::move(ghost));
    entries.push_back({.label = "RESET PARAMETERS",
                       .action = [&application, &choices] { reset_parameters(application, choices); }});
    name_cards(entries, first, bottom_cards);
    return entries;
}
} // namespace demo
