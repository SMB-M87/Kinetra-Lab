#include "dotio/debug/menu.h"

#include "dotio/application.h"
#include "kinetra_lab/debug.h"

#include <kinetra/view/layer_set.h>

#include <array>
#include <string>
#include <vector>

namespace dotio {
namespace {
void add_simulation_entries(Application &application, std::vector<kinetra::DebugEntry> &entries) {
    kinetra_lab::add_run_rows(entries,
                              {.running = [&application] { return !application.paused; },
                               .toggle = [&application] { application.paused = !application.paused; },
                               .single_tick = [&application] { application.request_single_tick(); }});
    entries.push_back(kinetra_lab::ups_entry(application.ups));
    entries.push_back(application.frame_rate_setting.entry());
    entries.push_back(kinetra::debug_check("INVULNERABLE", application.invulnerable));
}

/// The rows of LAYERS, in display order. As in i4sim and Demo, a layer lists its parts only
/// while it is on. FORCES and AIDS are drawn in the colors of their parts and PATHS in the
/// color of each enemy's AI state, so they show no swatch of their own; ALL BODIES is a part
/// of AIDS like the others, and draws nothing itself.
constexpr std::array<kinetra::LayerRow<Layer>, layer_count> layer_rows{{
    {"VELOCITY", Layer::velocity, layer_color::vectors},
    {"FORCES", Layer::forces},
    {"STATE", Layer::state_force, layer_color::state_force},
    {"PASSING", Layer::passing_force, layer_color::passing_force},
    {"SEPARATION", Layer::separation_force, layer_color::separation_force},
    {"RESULT", Layer::result_force, layer_color::result_force},
    {"AIDS", Layer::aids},
    {"ENCOUNTER", Layer::encounter, layer_color::encounter},
    {"WANTED", Layer::wanted, layer_color::wanted},
    {"TRAIL", Layer::trail, layer_color::trail},
    {"SENSING", Layer::sensing, layer_color::sensing},
    {"ALL BODIES", Layer::all_bodies},
    {"PATHS", Layer::paths},
    {"WANDER", Layer::wander_paths, state_color::wander},
    {"PURSUE", Layer::pursue_paths, state_color::pursue},
    {"KAMIKAZE", Layer::kamikaze_paths, state_color::kamikaze},
    {"RECOVERY", Layer::recover_paths, state_color::recover},
    {"COLLISION SHAPES", Layer::collision_shapes, layer_color::collisions},
    {"ACTIVE AGENTS", Layer::active_agents, layer_color::active_agents},
    {"AI STATES", Layer::ai_states},
    {"HIDING HITS", Layer::hiding_hits, layer_color::hiding_hits},
}};

void add_enemy_entries(Application &application, std::vector<kinetra::DebugEntry> &entries) {
    using kinetra::debug_number;
    auto &settings = application.simulation().settings();
    auto &tuning = application.simulation().enemy_tuning();
    const auto wander_name = [](dotio::WanderMode mode) {
        return mode == dotio::WanderMode::path ? "PATH" : "STEERING";
    };
    application.folds.choices<dotio::WanderMode>(
        entries, {.label = "WANDER",
                  .values = {dotio::WanderMode::steering, dotio::WanderMode::path},
                  .name = wander_name,
                  .current = [&tuning] { return tuning.wander; },
                  .choose = [&tuning](dotio::WanderMode mode) { tuning.wander = mode; }});
    entries.push_back(debug_number("MOVE SPEED", settings.movement_multiplier, tuning_step::movement));
    entries.push_back(
        debug_number("FIRE INTERVAL", settings.fire_interval_multiplier, tuning_step::fire_interval));
    entries.push_back(debug_number("ARROW SPEED", settings.projectile_speed, tuning_step::projectile_speed));
    entries.push_back(debug_number("PREDICTION", settings.prediction, tuning_step::prediction));
    entries.push_back(kinetra::debug_count("PURSUIT CYCLES", settings.pursuit_cycles,
                                           tuning_step::fewest_pursuit_cycles,
                                           tuning_step::most_pursuit_cycles));
    entries.push_back(
        kinetra::debug_count("HITS", settings.enemy_hits, tuning_step::fewest_hits, tuning_step::most_hits));
    entries.push_back(debug_number("WANDER FORCE", tuning.wander_force, tuning_step::state_force));
    entries.push_back(debug_number("ATTACK FORCE", tuning.attack_force, tuning_step::state_force));
    entries.push_back(debug_number("PURSUE FORCE", tuning.pursue_force, tuning_step::state_force));
    entries.push_back(debug_number("RECOVER FORCE", tuning.recover_force, tuning_step::state_force));
    entries.push_back(debug_number("KAMIKAZE FORCE", tuning.kamikaze_force, tuning_step::state_force));
    // How well the enemies think (#248): the levels that run, 0 the original game's pursuit.
    entries.push_back(kinetra::debug_count("STRENGTH", tuning.strength, 0, searched_strength));
    entries.push_back(
        {.label = "PASSING",
         .action =
             [&application] { application.simulation().set_passing(!application.simulation().passing()); },
         .kind = kinetra::DebugEntryKind::check,
         .active = [&application] { return application.simulation().passing(); },
         .depth = 1});
}

void add_spawning_entries(Application &application, std::vector<kinetra::DebugEntry> &entries) {
    auto &settings = application.simulation().settings();
    entries.push_back(kinetra::debug_count("ACTIVE LIMIT", settings.active_spawn_limit,
                                           tuning_step::smallest_spawn_limit,
                                           tuning_step::largest_spawn_limit));
    entries.push_back(
        kinetra::debug_number("SPAWN RATE", settings.spawn_rate_multiplier, tuning_step::spawn_rate));
    entries.push_back(
        kinetra::debug_number("CROWD LOAD", settings.crowd_load_multiplier, tuning_step::crowd_load));
    entries.push_back(kinetra::debug_number("SPACING", settings.spawn_spacing, tuning_step::spawn_spacing));
}
} // namespace

std::vector<kinetra::DebugEntry> debug_menu(Application &application) {
    std::vector<kinetra::DebugEntry> entries;
    application.folds.sections(
        entries,
        {{"SIMULATION", [&application](auto &rows) { add_simulation_entries(application, rows); }},
         {"LAYERS",
          [&application](auto &rows) { kinetra::add_layer_rows(rows, application.layers, layer_rows); }},
         {"ENEMIES", [&application](auto &rows) { add_enemy_entries(application, rows); }},
         {"SPAWNING", [&application](auto &rows) { add_spawning_entries(application, rows); }},
         {std::string(kinetra_lab::systems_section), [&application](auto &rows) {
              kinetra_lab::add_system_rows(rows, application.game_tick(), game_systems);
          }}});
    entries.push_back(kinetra_lab::zoom_entry(application.zoom));
    entries.push_back(kinetra::debug_check("GHOST CAMERA", application.ghost, 0));
    entries.push_back({.label = "RESET PARAMETERS", .action = [&application] {
                           application.simulation().reset_tuning();
                           application.simulation().set_passing(false);
                           application.ups = Application::real_time_ups;
                           kinetra_lab::enable_systems(application.game_tick(), game_systems);
                       }});
    return entries;
}
} // namespace dotio
