#include "dotio/debug/menu.h"

#include "dotio/application.h"
#include "kinetra_lab/debug.h"

#include <kinetra/view/layer_set.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <string>
#include <vector>

namespace dotio {
namespace {
using kinetra_lab::name_cards;

void add_simulation_entries(Application &application, std::vector<kinetra::DebugEntry> &entries) {
    const auto first = entries.size();
    kinetra_lab::add_run_rows(entries, application.time());
    entries.push_back(kinetra_lab::ups_entry(application.ups));
    entries.push_back(application.frame_rate_setting.entry());
    entries.push_back(kinetra::debug_check("INVULNERABLE", application.invulnerable));
    entries.push_back(kinetra_lab::zoom_entry(application.zoom));
    entries.push_back(kinetra::debug_check("GHOST CAMERA", application.ghost));
    name_cards(entries, first, "dotio.menu");
}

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
    {"PLAN", Layer::plan, layer_color::plan},
    {"COLLISION SHAPES", Layer::collision_shapes, layer_color::collisions},
    {"ACTIVE AGENTS", Layer::active_agents, layer_color::active_agents},
    {"AI STATES", Layer::ai_states},
    {"HIDING HITS", Layer::hiding_hits, layer_color::hiding_hits},
}};

void add_enemy_entries(Application &application, std::vector<kinetra::DebugEntry> &entries) {
    using kinetra::debug_number;
    auto &settings = application.simulation().settings();
    auto &tuning = application.simulation().enemy_tuning();
    const auto first = entries.size();
    const auto wander_name = [](dotio::WanderMode mode) {
        return mode == dotio::WanderMode::path ? "PATH" : "STEERING";
    };
    application.folds.choices<dotio::WanderMode>(
        entries, {.label = "WANDER",
                  .values = {dotio::WanderMode::steering, dotio::WanderMode::path},
                  .name = wander_name,
                  .current = [&tuning] { return tuning.wander; },
                  .choose = [&tuning](dotio::WanderMode mode) { tuning.wander = mode; },
                  .card = "dotio.menu.wander"});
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
    entries.push_back(debug_number("HUNT FORCE", tuning.hunt_force, tuning_step::state_force));
    entries.push_back(kinetra::debug_count("STRENGTH", tuning.strength, 0, max_strength));
    entries.push_back(
        {.label = "PASSING",
         .action =
             [&application] { application.simulation().set_passing(!application.simulation().passing()); },
         .kind = kinetra::DebugEntryKind::check,
         .active = [&application] { return application.simulation().passing(); },
         .depth = 1});
    name_cards(entries, first, "dotio.menu");
}

void add_spawning_entries(Application &application, std::vector<kinetra::DebugEntry> &entries) {
    auto &settings = application.simulation().settings();
    const auto first = entries.size();
    entries.push_back(kinetra::debug_count("ACTIVE LIMIT", settings.active_spawn_limit,
                                           tuning_step::smallest_spawn_limit,
                                           tuning_step::largest_spawn_limit));
    entries.push_back(
        kinetra::debug_number("SPAWN RATE", settings.spawn_rate_multiplier, tuning_step::spawn_rate));
    entries.push_back(
        kinetra::debug_number("CROWD LOAD", settings.crowd_load_multiplier, tuning_step::crowd_load));
    entries.push_back(kinetra::debug_number("SPACING", settings.spawn_spacing, tuning_step::spawn_spacing));
    name_cards(entries, first, "dotio.menu");
}
}

void add_layer_entries(Layers &layers, std::vector<kinetra::DebugEntry> &entries) {
    const auto first = entries.size();
    kinetra::add_layer_rows(entries, layers, layer_rows);
    name_cards(entries, first, "dotio.layer");
}

void add_layer_entries(Layers &layers, Layer &open, std::vector<kinetra::DebugEntry> &entries) {
    std::vector<kinetra::LayerRow<Layer>> shown;
    for (const auto &row : layer_rows)
        if (!Layers::is_part(row.layer) || Layers::parent(row.layer) == open)
            shown.push_back(row);
    const auto first = entries.size();
    kinetra::add_layer_rows(entries, layers, shown);
    name_cards(entries, first, "dotio.layer");
    for (const auto &row : layer_rows) {
        const bool holds_parts = std::ranges::any_of(layer_rows, [&row](const auto &part) {
            return Layers::is_part(part.layer) && Layers::parent(part.layer) == row.layer;
        });
        if (!holds_parts)
            continue;
        for (auto entry = entries.begin() + static_cast<std::ptrdiff_t>(first); entry != entries.end();
             ++entry)
            if (entry->label == row.label && entry->depth == 1)
                entry->action = [&layers, &open, layer = row.layer] {
                    if (open == layer || !layers.selected(layer))
                        layers.toggle(layer);
                    if (layers.selected(layer))
                        open = layer;
                };
    }
}

std::vector<kinetra::DebugEntry> debug_menu(Application &application) {
    std::vector<kinetra::DebugEntry> entries;
    application.folds.sections(
        entries, {{"SIMULATION", [&application](auto &rows) { add_simulation_entries(application, rows); },
                   "dotio.menu.simulation"},
                  {"LAYERS", [&application](auto &rows) { add_layer_entries(application.layers, rows); },
                   "dotio.menu.layers"},
                  {"ENEMIES", [&application](auto &rows) { add_enemy_entries(application, rows); },
                   "dotio.menu.enemies"},
                  {"SPAWNING", [&application](auto &rows) { add_spawning_entries(application, rows); },
                   "dotio.menu.spawning"},
                  {std::string(kinetra::systems_section),
                   [&application](auto &rows) {
                       const auto first = rows.size();
                       kinetra::add_system_rows(rows, application.game_tick(), game_systems, "dotio.systems");
                       name_cards(rows, first, "dotio.menu");
                   },
                   "dotio.menu.systems"}});
    const auto first = entries.size();
    entries.push_back({.label = "RESET PARAMETERS",
                       .action =
                           [&application] {
                               application.simulation().reset_tuning();
                               application.simulation().set_passing(false);
                               application.ups = Application::real_time_ups;
                               kinetra::enable_systems(application.game_tick(), game_systems);
                           },
                       .rule_above = true});
    name_cards(entries, first, "dotio.menu");
    kinetra_lab::name_rows(entries, "dotio");
    return entries;
}
}
