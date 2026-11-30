#include "dotio/debug/menu.h"

#include "dotio/application.h"
#include "kinetra_lab/debug.h"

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

void add_layer_entries(Application &application, std::vector<kinetra::DebugEntry> &entries) {
    entries.push_back(kinetra::debug_layer("VELOCITY", application.layers.vectors, layer_color::vectors));
    // As in i4sim and Demo, a layer lists its parts only while it is on; FORCES is drawn
    // in the colors of its parts, so it shows no swatch of its own.
    entries.push_back(kinetra::debug_check("FORCES", application.layers.forces));
    if (application.layers.forces) {
        using kinetra::debug_layer;
        entries.push_back(
            debug_layer("STATE", application.layers.force_parts.state, layer_color::state_force, 2));
        entries.push_back(
            debug_layer("PASSING", application.layers.force_parts.passing, layer_color::passing_force, 2));
        entries.push_back(debug_layer("SEPARATION", application.layers.force_parts.separation,
                                      layer_color::separation_force, 2));
        entries.push_back(
            debug_layer("RESULT", application.layers.force_parts.result, layer_color::result_force, 2));
    }
    // The aids explain one enemy's motion; ALL BODIES is a part like the others.
    entries.push_back(kinetra::debug_check("AIDS", application.layers.aids));
    if (application.layers.aids) {
        using kinetra::debug_layer;
        entries.push_back(
            debug_layer("ENCOUNTER", application.layers.aid_parts.encounter, layer_color::encounter, 2));
        entries.push_back(debug_layer("WANTED", application.layers.aid_parts.wanted, layer_color::wanted, 2));
        entries.push_back(debug_layer("TRAIL", application.layers.aid_parts.trail, layer_color::trail, 2));
        entries.push_back(
            debug_layer("SENSING", application.layers.aid_parts.sensing, layer_color::sensing, 2));
        entries.push_back(kinetra::debug_check("ALL BODIES", application.layers.aid_parts.all_bodies, 2));
    }
    entries.push_back(kinetra::debug_check("PATHS", application.layers.paths[0]));
    // Each part of PATHS is drawn in the color of its AI state.
    if (application.layers.paths[0]) {
        entries.push_back(
            kinetra::debug_layer("WANDER", application.layers.paths[1], state_color::wander, 2));
        entries.push_back(
            kinetra::debug_layer("PURSUE", application.layers.paths[2], state_color::pursue, 2));
        entries.push_back(
            kinetra::debug_layer("KAMIKAZE", application.layers.paths[3], state_color::kamikaze, 2));
        entries.push_back(
            kinetra::debug_layer("RECOVERY", application.layers.paths[4], state_color::recover, 2));
    }
    entries.push_back(
        kinetra::debug_layer("COLLISION SHAPES", application.layers.collisions, layer_color::collisions));
    entries.push_back(
        kinetra::debug_layer("ACTIVE AGENTS", application.layers.active_agents, layer_color::active_agents));
    entries.push_back(kinetra::debug_check("AI STATES", application.layers.ai));
    entries.push_back(
        kinetra::debug_layer("HIDING HITS", application.layers.paths[5], layer_color::hiding_hits));
}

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
        entries, {{"SIMULATION", [&application](auto &rows) { add_simulation_entries(application, rows); }},
                  {"LAYERS", [&application](auto &rows) { add_layer_entries(application, rows); }},
                  {"ENEMIES", [&application](auto &rows) { add_enemy_entries(application, rows); }},
                  {"SPAWNING", [&application](auto &rows) { add_spawning_entries(application, rows); }}});
    entries.push_back(kinetra_lab::zoom_entry(application.zoom));
    entries.push_back(kinetra::debug_check("GHOST CAMERA", application.ghost, 0));
    entries.push_back({.label = "RESET PARAMETERS", .action = [&application] {
                           application.simulation().reset_tuning();
                           application.simulation().set_passing(false);
                           application.ups = Application::real_time_ups;
                       }});
    return entries;
}
} // namespace dotio
