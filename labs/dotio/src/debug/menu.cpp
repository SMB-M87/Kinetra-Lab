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
using kinetra_lab::RowCard;

constexpr RowCard simulation_cards[]{{"RUNNING", "dotio.menu.running"},
                                     {"SINGLE TICK", "dotio.menu.single_tick"},
                                     {"UPS", "dotio.menu.ups"},
                                     {"FPS", "dotio.menu.fps"},
                                     {"INVULNERABLE", "dotio.menu.invulnerable"},
                                     {"ZOOM", "dotio.menu.zoom"},
                                     {"GHOST CAMERA", "dotio.menu.ghost_camera"}};
constexpr RowCard layer_cards[]{{"VELOCITY", "dotio.layer.velocity"},
                                {"FORCES", "dotio.layer.forces"},
                                {"STATE", "dotio.layer.state"},
                                {"PASSING", "dotio.layer.passing"},
                                {"SEPARATION", "dotio.layer.separation"},
                                {"RESULT", "dotio.layer.result"},
                                {"AIDS", "dotio.layer.aids"},
                                {"ENCOUNTER", "dotio.layer.encounter"},
                                {"WANTED", "dotio.layer.wanted"},
                                {"TRAIL", "dotio.layer.trail"},
                                {"SENSING", "dotio.layer.sensing"},
                                {"ALL BODIES", "dotio.layer.all_bodies"},
                                {"PATHS", "dotio.layer.paths"},
                                {"WANDER", "dotio.layer.wander"},
                                {"PURSUE", "dotio.layer.pursue"},
                                {"KAMIKAZE", "dotio.layer.kamikaze"},
                                {"RECOVERY", "dotio.layer.recovery"},
                                {"PLAN", "dotio.layer.plan"},
                                {"COLLISION SHAPES", "dotio.layer.collision_shapes"},
                                {"ACTIVE AGENTS", "dotio.layer.active_agents"},
                                {"AI STATES", "dotio.layer.ai_states"},
                                {"HIDING HITS", "dotio.layer.hiding_hits"}};
constexpr RowCard enemy_cards[]{{"MOVE SPEED", "dotio.menu.move_speed"},
                                {"FIRE INTERVAL", "dotio.menu.fire_interval"},
                                {"ARROW SPEED", "dotio.menu.arrow_speed"},
                                {"PREDICTION", "dotio.menu.prediction"},
                                {"PURSUIT CYCLES", "dotio.menu.pursuit_cycles"},
                                {"HITS", "dotio.menu.hits"},
                                {"WANDER FORCE", "dotio.menu.wander_force"},
                                {"ATTACK FORCE", "dotio.menu.attack_force"},
                                {"PURSUE FORCE", "dotio.menu.pursue_force"},
                                {"RECOVER FORCE", "dotio.menu.recover_force"},
                                {"KAMIKAZE FORCE", "dotio.menu.kamikaze_force"},
                                {"STRENGTH", "dotio.menu.strength"},
                                {"PASSING", "dotio.menu.passing"}};
constexpr RowCard spawning_cards[]{{"ACTIVE LIMIT", "dotio.menu.active_limit"},
                                   {"SPAWN RATE", "dotio.menu.spawn_rate"},
                                   {"CROWD LOAD", "dotio.menu.crowd_load"},
                                   {"SPACING", "dotio.menu.spacing"}};
constexpr RowCard system_cards[]{{"MOVE PLAYER", "dotio.menu.move_player"},
                                 {"STREAM WINDOW", "dotio.menu.stream_window"},
                                 {"CONSTRAIN PLAYER", "dotio.menu.constrain_player"},
                                 {"SHOOT BOLT", "dotio.menu.shoot_bolt"},
                                 {"DECIDE", "dotio.menu.decide"},
                                 {"MOVE ENEMIES", "dotio.menu.move_enemies"},
                                 {"MOVE CRATES", "dotio.menu.move_crates"},
                                 {"MOVE BOLTS", "dotio.menu.move_bolts"},
                                 {"MOVE ARROWS", "dotio.menu.move_arrows"},
                                 {"CLAMP PLAYER", "dotio.menu.clamp_player"}};
constexpr RowCard bottom_cards[]{{"RESET PARAMETERS", "dotio.menu.reset_parameters"}};

void add_simulation_entries(Application &application, std::vector<kinetra::DebugEntry> &entries) {
    const auto first = entries.size();
    kinetra_lab::add_run_rows(entries, application.time());
    entries.push_back(kinetra_lab::ups_entry(application.ups));
    entries.push_back(application.frame_rate_setting.entry());
    entries.push_back(kinetra::debug_check("INVULNERABLE", application.invulnerable));
    entries.push_back(kinetra_lab::zoom_entry(application.zoom));
    entries.push_back(kinetra::debug_check("GHOST CAMERA", application.ghost));
    name_cards(entries, first, simulation_cards);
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
    entries.push_back(kinetra::debug_count("STRENGTH", tuning.strength, 0, max_strength));
    entries.push_back(
        {.label = "PASSING",
         .action =
             [&application] { application.simulation().set_passing(!application.simulation().passing()); },
         .kind = kinetra::DebugEntryKind::check,
         .active = [&application] { return application.simulation().passing(); },
         .depth = 1});
    name_cards(entries, first, enemy_cards);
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
    name_cards(entries, first, spawning_cards);
}
}

void add_layer_entries(Layers &layers, std::vector<kinetra::DebugEntry> &entries) {
    const auto first = entries.size();
    kinetra::add_layer_rows(entries, layers, layer_rows);
    name_cards(entries, first, layer_cards);
}

void add_layer_entries(Layers &layers, Layer &open, std::vector<kinetra::DebugEntry> &entries) {
    std::vector<kinetra::LayerRow<Layer>> shown;
    for (const auto &row : layer_rows)
        if (!Layers::is_part(row.layer) || Layers::parent(row.layer) == open)
            shown.push_back(row);
    const auto first = entries.size();
    kinetra::add_layer_rows(entries, layers, shown);
    name_cards(entries, first, layer_cards);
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
                       name_cards(rows, first, system_cards);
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
    name_cards(entries, first, bottom_cards);
    kinetra_lab::name_rows(entries, "dotio");
    return entries;
}
}
