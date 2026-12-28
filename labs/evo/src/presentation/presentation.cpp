#include "evo/presentation/presentation.h"

#include "evo/configuration.h"
#include "evo/inspection.h"
#include "evo/presentation/births_deaths.h"
#include "evo/presentation/creature_files.h"
#include "evo/presentation/documentary_view.h"
#include "evo/presentation/lab_view.h"
#include "evo/presentation/newcomer_view.h"
#include "evo/presentation/road_look.h"
#include "evo/presentation/rule_panel.h"
#include "evo/presentation/zoom_bar.h"
#include "kinetra_lab/guide.h"
#include "kinetra_lab/input.h"
#include "kinetra_lab/settings.h"
#include "kinetra_lab/status.h"
#include "solid_cards.h"
#include "world_drawing.h"

#include <kinetra/runtime/bitmap_text.h>
#include <kinetra/runtime/debug_shapes.h>
#include <kinetra/runtime/frame_time_graph.h>
#include <kinetra/runtime/hud_text.h>
#include <kinetra/runtime/overlay_style.h>
#include <kinetra/runtime/scene.h>
#include <kinetra/runtime/ui/draw.h>
#include <kinetra/runtime/ui/grip.h>
#include <kinetra/runtime/ui/status_strip.h>
#include <kinetra/runtime/ui/widgets.h>
#include <kinetra/simulation/collision_grid.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>

namespace evo {
using kinetra::Color;
using kinetra::Runtime;
using kinetra::Vec2;

namespace {
constexpr float brain_width = 250, brain_row = 13, brain_top = 150, brain_pad = 12, brain_header = 76,
                brain_buttons = 21, brain_node = 9;
constexpr std::array<std::string_view, output_count> action_names{"FWD", "LEFT", "CALL"};
constexpr std::string_view naming_keys = "ENTER SAVE   ESC CANCEL";

constexpr auto tribe_colors = kinetra::ui::default_theme().colors.categories;

constexpr float end_share = 0.14f, end_glyph_width = 7;
constexpr Color drought_color{0.86f, 0.74f, 0.42f};
constexpr Color clock_by_night{0.95f, 0.75f, 0.35f};

std::optional<std::size_t> most_attended(const std::array<float, objects::slots> &attention) {
    std::optional<std::size_t> most;
    for (std::size_t slot = 0; slot < objects::slots; ++slot)
        if (attention[slot] > 0 && (!most || attention[slot] > attention[*most]))
            most = slot;
    return most;
}

struct AttentionLine {
    Vec2 from, to;
    float weight{};
};

std::optional<AttentionLine> attention_line(const World &world, const Creature &creature,
                                            const Objects &objects,
                                            const std::array<float, objects::slots> &attention) {
    const auto most = most_attended(attention);
    if (!most)
        return std::nullopt;
    const auto &object = objects[*most];
    const float radius = world.settings().creature_radius * creature.body.size;
    const float gap = (1 - object[objects::near]) * world.settings().sense.radii * radius;
    const bool body = object[objects::food] == 0 && object[objects::fire] == 0;
    const auto direction = to_world({object[objects::forward], object[objects::left]}, creature.facing);
    return AttentionLine{creature.position, creature.position + direction * (gap + (body ? radius : 0)),
                         attention[*most]};
}

struct BrainRows {
    float first{}, sense_x{}, action_x{};
    std::array<Vec2, output_count> actions{};
    Vec2 sense_at(std::size_t sense) const {
        return {sense_x, first + brain_row * static_cast<float>(sense)};
    }
};

BrainRows brain_rows(Vec2 viewport, float lowered) {
    const auto corner = brain_panel(viewport, lowered).bounds.min;
    BrainRows rows;
    rows.first = corner.y + brain_header + 12;
    rows.sense_x = corner.x + 64;
    rows.action_x = corner.x + 215;
    const float middle = rows.first + brain_row * static_cast<float>(senses::count - 1) / 2;
    rows.actions = {Vec2{rows.action_x, middle - brain_row * 6}, Vec2{rows.action_x, middle},
                    Vec2{rows.action_x, middle + brain_row * 6}};
    return rows;
}

std::string brain_title(const Creature &creature) {
    char title[64];
    std::snprintf(title, sizeof title, "%s %u  GEN %u  E %.1f",
                  creature.role == Role::hunter ? "HUNTER" : "BRAIN", creature.id, creature.generation,
                  static_cast<double>(creature.energy));
    return title;
}

std::string heard_by(const Creature &creature, std::size_t listeners) {
    if (listeners == 0 && creature.action.call <= 0)
        return {};
    return "HEARD BY " + std::to_string(listeners);
}

std::string surprise_text(const World &world, const Creature &creature) {
    const float surprise = creature.mind.surprise;
    if (creature.learned.kind() != BrainKind::mind || world.settings().reward_rate <= 0 || surprise == 0)
        return {};
    char text[24];
    std::snprintf(text, sizeof text, "TD %+.2f", static_cast<double>(surprise));
    return text;
}

void draw_attention(Runtime &runtime, const kinetra::SceneCamera &eye, const World &world,
                    const Creature &creature, const Objects &objects,
                    const std::array<float, objects::slots> &attention, float lowered) {
    constexpr std::array<std::string_view, objects::count - objects::food> kinds{"FOOD", "KIN", "STRANGER",
                                                                                 "HUNTER", "FIRE"};
    const auto most = most_attended(attention);
    if (const auto line = attention_line(world, creature, objects, attention)) {
        const auto from =
            eye.screen(kinetra::at_height(line->from, creature_rise(creature, world.settings()).top()));
        const auto to = eye.screen(kinetra::at_height(line->to, 0));
        if (from && to)
            screen_line(runtime, *from, *to, 1 + 6 * line->weight, attention_color);
    }
    const auto box = attention_panel(runtime.camera.viewport, lowered);
    const auto corner = box.min, size = box.max - box.min;
    kinetra::overlay::draw_rectangle(runtime, corner, size, scaled(runtime.theme().colors.surface, 0.9f));
    kinetra::overlay::draw_outline(runtime, corner, size, 1, runtime.theme().colors.border);
    kinetra::draw_text(runtime, "ATTENTION", corner + Vec2{brain_pad, 8}, 1, runtime.theme().colors.text);
    for (std::size_t slot = 0; slot < objects::slots; ++slot) {
        const float y = corner.y + 24 + brain_row * static_cast<float>(slot);
        const auto &object = objects[slot];
        std::string_view kind = "-";
        for (std::size_t flag = objects::food; flag < objects::count; ++flag)
            if (object[flag] > 0)
                kind = kinds[flag - objects::food];
        const auto color = most == slot ? attention_color : runtime.theme().colors.dim;
        char text[32];
        std::snprintf(text, sizeof text, "%zu %-8s %.2f", slot + 1, std::string(kind).c_str(),
                      static_cast<double>(attention[slot]));
        kinetra::draw_text(runtime, text, {corner.x + brain_pad, y}, 1, color);
        const float bar = 80 * attention[slot];
        if (bar > 0)
            kinetra::overlay::draw_rectangle(runtime, {corner.x + 150, y}, {bar, 7}, color);
    }
}

std::size_t listeners_of(const World &world, const Creature &caller) {
    return static_cast<std::size_t>(std::ranges::count(world.creatures(), caller.id, &Creature::heard_from));
}

void draw_brain(Runtime &runtime, const Application &application, const kinetra::SceneCamera &eye,
                const Creature &creature, std::optional<std::string_view> name_draft) {
    constexpr float node = brain_node, pad = brain_pad;
    constexpr float heavy = 0.35f;
    constexpr std::array<std::string_view, senses::count> labels{
        "GOAL F", "GOAL L", "GOAL N", "SPEED",  "HUNGER", "NB 0",   "NB 1",   "NB 2",
        "NB 3",   "NB 4",   "NB 5",   "NB 6",   "NB 7",   "ROCK 0", "ROCK 1", "ROCK 2",
        "ROCK 3", "ROCK 4", "ROCK 5", "ROCK 6", "ROCK 7", "HUNT 0", "HUNT 1", "HUNT 2",
        "HUNT 3", "HUNT 4", "HUNT 5", "HUNT 6", "HUNT 7", "HEAR F", "HEAR L", "HEAR N"};
    const float lowered = brain_lowered(application, runtime.camera.viewport);
    const auto panel = brain_panel(runtime.camera.viewport, lowered);
    const auto corner = panel.bounds.min, size = panel.bounds.max - corner;
    kinetra::overlay::draw_rectangle(runtime, corner, size, scaled(runtime.theme().colors.surface, 0.9f));
    kinetra::overlay::draw_outline(runtime, corner, size, 1, runtime.theme().colors.border);
    kinetra::draw_text(runtime, brain_title(creature), corner + Vec2{pad, 8}, 1, runtime.theme().colors.text);
    const auto button = panel.camera_button;
    const auto button_size = button.max - button.min;
    const bool locked = application.camera_locked();
    const auto button_color = locked ? attractor_color : runtime.theme().colors.border;
    kinetra::overlay::draw_outline(runtime, button.min, button_size, 1, button_color);
    kinetra::draw_text(runtime, locked ? "UNLOCK CAMERA" : "LOCK CAMERA", button.min + Vec2{8, 6}, 1,
                       locked ? attractor_color : runtime.theme().colors.text);
    if (const auto heard = heard_by(creature, listeners_of(application.world(), creature)); !heard.empty())
        kinetra::draw_text(runtime, heard, {button.max.x + 12, button.min.y + 6}, 1, call_color);

    const auto field = panel.name_button;
    const auto name = name_draft.value_or(application.selected_name());
    const auto label = !name_draft && name.empty() ? std::string("NAME CREATURE")
                                                   : "NAME  " + std::string(name) + (name_draft ? "_" : "");
    const auto field_color = name_draft ? attractor_color : runtime.theme().colors.border;
    kinetra::overlay::draw_outline(runtime, field.min, field.max - field.min, 1, field_color);
    kinetra::draw_text(runtime, label, field.min + Vec2{8, 6}, 1, runtime.theme().colors.text);
    if (name_draft)
        kinetra::draw_text(runtime, naming_keys, field.min + Vec2{0, 22}, 1, runtime.theme().colors.dim);

    const auto state = brain_state(application.world(), creature);
    const bool mind = state.mind;
    const auto &objects = state.objects;
    const auto &felt = state.felt;
    const auto &thought = state.thought;
    const auto held = mind ? hidden_values(creature.mind) : thought.hidden;
    const auto &genome = creature.learned.genome();
    const auto rows = brain_rows(runtime.camera.viewport, lowered);
    const auto sense_at = [&rows](std::size_t s) { return rows.sense_at(s); };
    const auto hidden_at = [&](std::size_t h) { return brain_unit(runtime.camera.viewport, h, lowered); };
    const auto &action_at = rows.actions;
    for (std::size_t h = 0; h < hidden_count; ++h) {
        for (std::size_t s = 0; s < senses::count; ++s) {
            const float weight = genome[h * (senses::count + 1) + s];
            if (weight > heavy || weight < -heavy)
                screen_line(runtime, sense_at(s), hidden_at(h), 1, scaled(signed_color(weight), 0.5f));
        }
        for (std::size_t o = 0; o < output_count; ++o) {
            const float weight = genome[(senses::count + 1) * hidden_count + o * (hidden_count + 1) + h];
            if (weight > heavy || weight < -heavy)
                screen_line(runtime, hidden_at(h), action_at[o], 1, scaled(signed_color(weight), 0.7f));
        }
    }
    const auto square = [&](Vec2 center, float value) {
        kinetra::overlay::draw_rectangle(runtime, center - Vec2{node / 2, node / 2}, {node, node},
                                         signed_color(value));
    };
    for (std::size_t s = 0; s < senses::count; ++s) {
        kinetra::draw_text(runtime, labels[s], {corner.x + pad, sense_at(s).y - 3}, 1,
                           runtime.theme().colors.dim);
        square(sense_at(s), felt[s]);
    }
    for (std::size_t h = 0; h < hidden_count; ++h) {
        square(hidden_at(h), held[h]);
        if (!mind)
            continue;
        const float small = node / 2;
        kinetra::overlay::draw_rectangle(runtime, hidden_at(h) + Vec2{node / 2 + 2, -small / 2},
                                         {small, small}, signed_color(thought.drive[h]));
        const float time = creature.learned.time_constant(h);
        if (time >= 2) {
            const float frame = node + 4;
            kinetra::overlay::draw_outline(runtime, hidden_at(h) - Vec2{frame / 2, frame / 2}, {frame, frame},
                                           1, slow_unit_color);
            char time_text[8];
            std::snprintf(time_text, sizeof time_text, "%.0f", static_cast<double>(time));
            kinetra::draw_text(runtime, time_text, hidden_at(h) + Vec2{-30, -3}, 1, slow_unit_color);
        }
    }
    square(action_at[0], thought.action.forward);
    square(action_at[1], thought.action.left);
    square(action_at[2], thought.action.call);
    for (std::size_t o = 0; o < output_count; ++o)
        kinetra::draw_text(runtime, action_names[o],
                           action_at[o] + Vec2{-kinetra::drawn_text_width(runtime, action_names[o]) / 2, 9},
                           1, runtime.theme().colors.dim);
    if (mind)
        draw_attention(runtime, eye, application.world(), creature, objects, thought.attention, lowered);
    if (const auto text = surprise_text(application.world(), creature); !text.empty()) {
        const auto flash = surprise_color(creature.mind.surprise, runtime.theme().motion.flashes);
        kinetra::overlay::draw_outline(runtime, corner, size, 3, flash);
        kinetra::draw_text(runtime, text, action_at[2] + Vec2{-24, 24}, 1, flash);
    }
}

std::string short_amount(double amount) {
    char text[24];
    if (amount >= 1e6)
        std::snprintf(text, sizeof text, "%.1fM", amount / 1e6);
    else if (amount >= 1e4)
        std::snprintf(text, sizeof text, "%.0fK", amount / 1e3);
    else if (amount >= 10)
        std::snprintf(text, sizeof text, "%.0f", amount);
    else
        std::snprintf(text, sizeof text, "%.1f", amount);
    return text;
}

std::string one_in(std::optional<double> share) {
    if (!share || *share <= 0)
        return "-";
    char text[24];
    std::snprintf(text, sizeof text, "1/%.0f", 1 / *share);
    return text;
}

void draw_flows(Runtime &runtime, const Application &application, const FlowsPanel &panel) {
    const auto &world = application.world();
    const auto *plants = world.plants();
    const auto &minute = application.minute_flows();
    const auto corner = panel.bounds.min;
    const auto day_ticks = static_cast<std::uint64_t>(plants->flow().day_seconds) *
                           static_cast<std::uint64_t>(ticks_per_second(world.settings()));
    char line[96];
    if (!minute) {
        const Vec2 foot{corner.x, panel.bounds.max.y - 20};
        kinetra::overlay::draw_rectangle(runtime, foot, {panel.bounds.max.x - corner.x, 20},
                                         scaled(runtime.theme().colors.surface, 0.9f));
        kinetra::draw_text(runtime, "ENERGY: AFTER THE FIRST WHOLE MINUTE", foot + Vec2{6, 6}, 1,
                           runtime.theme().colors.dim);
        return;
    }
    kinetra::overlay::draw_rectangle(runtime, corner, panel.bounds.max - corner,
                                     scaled(runtime.theme().colors.surface, 0.9f));
    const auto &flows = minute->flows;
    constexpr auto grazers = static_cast<std::size_t>(Level::grazers),
                   hunters = static_cast<std::size_t>(Level::hunters);
    const std::uint64_t day = world.ticks() / std::max<std::uint64_t>(day_ticks, 1) + 1;
    std::snprintf(line, sizeof line, "ENERGY, MINUTE %llu   DAY %llu   %.0f K",
                  static_cast<unsigned long long>(minute->minute), static_cast<unsigned long long>(day),
                  static_cast<double>(plants->star().temperature));
    kinetra::draw_text(runtime, line, corner + Vec2{6, 6}, 1, runtime.theme().colors.dim);

    const std::array<double, 3> along{flows.light, flows.intake[grazers], flows.intake[hunters]};
    const std::array<double, 3> died{flows.died, flows.returned[grazers], flows.returned[hunters]};
    const std::array<double, 3> burnt{flows.respired, flows.heat[grazers], flows.heat[hunters]};
    double largest = flows.decayed;
    for (const auto &list : {along, died, burnt})
        for (const double flow : list)
            largest = std::max(largest, flow);
    const auto band = [&](double flow) { return flows_band(flow, largest); };

    const auto &ledger = plants->ledger();
    const auto units = [](std::int64_t quanta) {
        return static_cast<double>(quanta) / static_cast<double>(quanta_per_unit);
    };
    const std::array<Color, 4> colors{light_flow_color, plants_flow_color, grazers_flow_color,
                                      hunters_flow_color};
    const std::array<const char *, 4> names{"LIGHT", "PLANTS", "GRAZERS", "HUNTERS"};
    char amount[24];
    std::snprintf(amount, sizeof amount, "%.0f/100", static_cast<double>(plants->star().light) * 100);
    const std::array<std::string, 4> stocks{amount, short_amount(units(ledger.plants + ledger.fruit)),
                                            short_amount(minute->grazers), short_amount(minute->hunters)};
    for (const auto &[bar, color, name] : {std::tuple{panel.litter, litter_flow_color, "LITTER"},
                                           std::tuple{panel.heat, heat_flow_color, "HEAT"}}) {
        kinetra::overlay::draw_rectangle(runtime, bar.min, bar.max - bar.min, scaled(color, 0.45f));
        kinetra::draw_text(runtime, name, {corner.x + 6, bar.min.y + 3}, 1, color);
    }
    std::snprintf(line, sizeof line, "%s HELD", short_amount(units(ledger.litter)).c_str());
    kinetra::draw_text(
        runtime, line,
        {panel.litter.max.x - kinetra::drawn_text_width(runtime, line) - 4, panel.litter.min.y + 3}, 1,
        runtime.theme().colors.dim);
    std::snprintf(
        line, sizeof line, "+%s THIS MINUTE",
        short_amount(flows.respired + flows.decayed + flows.heat[grazers] + flows.heat[hunters]).c_str());
    kinetra::draw_text(
        runtime, line,
        {panel.heat.max.x - kinetra::drawn_text_width(runtime, line) - 4, panel.heat.min.y + 3}, 1,
        runtime.theme().colors.dim);
    for (std::size_t box = 0; box < panel.boxes.size(); ++box) {
        const auto &area = panel.boxes[box];
        kinetra::overlay::draw_rectangle(runtime, area.min, area.max - area.min, scaled(colors[box], 0.3f));
        kinetra::overlay::draw_rectangle(runtime, area.min, {area.max.x - area.min.x, 2}, colors[box]);
        kinetra::draw_text(runtime, names[box], area.min + Vec2{4, 6}, 1, colors[box]);
        kinetra::draw_text(runtime, stocks[box], area.min + Vec2{4, 18}, 1, runtime.theme().colors.dim);
        if (box + 1 < panel.boxes.size()) {
            const auto &next = panel.boxes[box + 1];
            const float tall = band(along[box]), middle = (area.min.y + area.max.y) / 2;
            if (tall > 0)
                kinetra::overlay::draw_rectangle(runtime, {area.max.x, middle - tall / 2},
                                                 {next.min.x - area.max.x, tall}, colors[box]);
            const auto text = short_amount(along[box]);
            const float x = (area.max.x + next.min.x - kinetra::drawn_text_width(runtime, text)) / 2;
            if (tall >= 9)
                kinetra::draw_text(runtime, text, {x, middle - 3}, 1, scaled(colors[box], 0.2f));
            else
                kinetra::draw_text(runtime, text, {x, area.max.y + 4}, 1, colors[box]);
        }
        if (box == 0)
            continue;
        const float wide_died = band(died[box - 1]), wide_burnt = band(burnt[box - 1]);
        if (wide_died > 0)
            kinetra::overlay::draw_rectangle(runtime, {area.min.x + 10, area.max.y},
                                             {wide_died, panel.litter.min.y - area.max.y}, litter_flow_color);
        if (wide_burnt > 0)
            kinetra::overlay::draw_rectangle(runtime, {area.max.x - 10 - wide_burnt, area.max.y},
                                             {wide_burnt, panel.heat.min.y - area.max.y}, heat_flow_color);
        const auto died_text = short_amount(died[box - 1]), burnt_text = short_amount(burnt[box - 1]);
        kinetra::draw_text(
            runtime, died_text,
            {area.min.x + 8 - kinetra::drawn_text_width(runtime, died_text), panel.litter.min.y - 12}, 1,
            litter_flow_color);
        kinetra::draw_text(runtime, burnt_text, {area.max.x - 8, panel.litter.max.y + 4}, 1, heat_flow_color);
    }
    if (const float wide = band(flows.decayed); wide > 0)
        kinetra::overlay::draw_rectangle(runtime, {panel.litter.max.x - 4 - wide, panel.litter.max.y},
                                         {wide, panel.heat.min.y - panel.litter.max.y}, heat_flow_color);
    std::snprintf(line, sizeof line, "SOIL %lld GRAINS   +%lld WEATHERED   -%lld LOST",
                  static_cast<long long>(ledger.soil), static_cast<long long>(flows.weathered),
                  static_cast<long long>(flows.lost));
    kinetra::draw_text(runtime, line, {corner.x + 6, panel.heat.max.y + 6}, 1, runtime.theme().colors.dim);
    std::snprintf(line, sizeof line, "GRAZERS TOOK %s OF THE LIGHT, HUNTERS %s OF THAT",
                  one_in(flows.grazer_efficiency()).c_str(), one_in(flows.hunter_efficiency()).c_str());
    kinetra::draw_text(runtime, line, {corner.x + 6, panel.heat.max.y + 18}, 1, runtime.theme().colors.dim);
}

constexpr std::size_t kept_statistics = 1;
constexpr float strip_share = 0.12f, least_strip_room = 44, lowest_debug_ceiling = 0.55f;

std::string fixed(double value, int decimals) {
    char text[32];
    std::snprintf(text, sizeof text, "%.*f", decimals, value);
    return text;
}

struct StatisticsRows {
    std::vector<kinetra::ui::StatusRow> rows;
    std::vector<std::vector<std::string_view>> cards;
    void start() {
        rows.emplace_back();
        cards.emplace_back();
    }
    void add(kinetra::ui::StatusItem item, std::string_view card) {
        rows.back().push_back(std::move(item));
        cards.back().push_back(card);
    }
    void count(std::string name, std::uint64_t value, std::string_view card) {
        add({std::move(name), std::to_string(value)}, card);
    }
    void drop() {
        rows.pop_back();
        cards.pop_back();
    }
};

StatisticsRows statistics_rows(const Application &application, const kinetra::ui::Theme &theme) {
    constexpr std::string_view rate = "evo.hud.rate", counts = "evo.hud.counts";
    const auto &world = application.world();
    const auto &settings = world.settings();
    const auto count = census(world, Counted::residents);
    const auto &tally = world.tally();
    StatisticsRows result;
    result.start();
    result.add(kinetra_lab::running_item(theme, !application.time().paused()), rate);
    result.add(kinetra_lab::ups_item(application.update_rate(), application.set_rate()), rate);
    result.count("Seed", application.seed(), "evo.hud.seed");
    result.add({"Time", fixed(world.seconds(), 0) + " s"}, "evo.hud.time");
    result.start();
    result.count("Eaten", tally.eaten, counts);
    result.count("Calling", count.calling, counts);
    result.add({"Mean generation", fixed(static_cast<double>(count.mean_generation), 1)}, counts);
    result.add({"Mean energy", fixed(static_cast<double>(count.mean_energy), 2) + " / " +
                                   fixed(static_cast<double>(settings.energy_limit), 1)},
               counts);
    if (settings.settling)
        result.count("Delivered", tally.delivered, counts);
    if (settings.settling && tally.mines > 0)
        result.count("Stone mined", tally.mined, counts);
    if (settings.tools) {
        result.count("Stones", tally.stones_collected, counts);
        result.count("Wedges placed", tally.wedges_used, counts);
        result.count("Wedges helped", tally.useful_wedges, counts);
    }
    for (const auto &[tool, used] : application.touched())
        result.count(kinetra_lab::sentence_case(hand_tool_label(tool)) + " by hand", used, counts);
    return result;
}

StatisticsStrip fitted_strip(StatisticsRows statistics, const kinetra::ui::Theme &theme, Vec2 bottom_left,
                             float width, float room, float scale) {
    const auto placed = [&] {
        return kinetra::ui::status_strip_layout(theme, statistics.rows, bottom_left, width, scale);
    };
    scale = std::max(statistics_smallest_scale, scale);
    auto layout = placed();
    const auto fits = [&] { return layout.panel.size.y <= room; };
    while (!fits() && scale > statistics_smallest_scale) {
        scale = std::max(statistics_smallest_scale, scale * 0.95f);
        layout = placed();
    }
    while (!fits() && statistics.rows.size() > kept_statistics) {
        statistics.drop();
        layout = placed();
    }
    if (!fits()) {
        scale *= std::max(0.f, room) / layout.panel.size.y;
        layout = placed();
    }
    return {std::move(statistics.rows), std::move(statistics.cards), std::move(layout), scale};
}

bool touch_shown(const HandControls *controls) {
    return controls && controls->shown();
}

kinetra::ui::Rect tool_name_rect(const kinetra::ui::Theme &theme, float scale,
                                 const kinetra::ui::TouchControlState &button, std::string_view name) {
    const Vec2 size{kinetra::ui::text_width(theme, kinetra::ui::TextRole::small, name) * scale,
                    kinetra::ui::text_height(theme, kinetra::ui::TextRole::small) * scale};
    const float gap = theme.metrics.gap * scale;
    return {{button.center.x - button.radius - gap - size.x, button.center.y - size.y / 2}, size};
}

template <class Each> void for_each_tool_button(const HandControls &controls, Each each) {
    const auto states = controls.states();
    for (std::size_t index = 0; index < play_tool_count && index < states.size(); ++index)
        each(states[index], hand_tool_label(hand_tools[index]));
    const auto second = controls.lab_states();
    for (std::size_t index = 0; index < second.size(); ++index)
        each(second[index], hand_tool_label(hand_tools[play_tool_count + index]));
}

constexpr std::string_view statistics_card = "evo.hud.statistics",
                           statistics_close_card = "evo.hud.statistics_close", stats_card = "evo.hud.stats";

void draw_stats_button(Runtime &runtime, const Application &application) {
    kinetra::ui::draw_text_button(runtime, kinetra::ui::overlay_theme(runtime), stats_button(application),
                                  "STATS", 1, application.statistics);
}

constexpr std::array<kinetra::Glyph, craft_count> craft_icons{{{4, 12, 14, 27, 17, 27, 14},
                                                               {4, 14, 31, 17, 17, 21, 31},
                                                               {21, 21, 31, 0, 21, 21, 31},
                                                               {0, 14, 21, 31, 21, 14, 0},
                                                               {2, 2, 15, 31, 17, 17, 31},
                                                               {10, 31, 17, 27, 17, 31, 10},
                                                               {14, 17, 4, 4, 4, 4, 4}}};

}

void draw_census(Runtime &runtime, const Application &application, const CensusLayout &layout,
                 kinetra::ui::FrameState &state) {
    const auto &theme = kinetra::ui::overlay_theme(runtime);
    const float scale = kinetra::DebugMenu::scale(runtime.camera.viewport);
    const auto panel = census_panel(application);
    const kinetra::Input none{};
    kinetra::ui::Frame frame(none, theme, scale, state, &runtime);
    kinetra::ui::panel(frame, layout.bounds, "Census", "evo.hud.census");
    const auto population = static_cast<float>(panel.population);
    for (std::size_t row = 0; row < panel.tribes.size(); ++row) {
        const auto &tribe = panel.tribes[row];
        const auto color = census_color(theme, tribe.tribe);
        kinetra::ui::draw_frame(runtime, layout.swatches[row], {.fill = color, .radius = 1}, scale);
        kinetra::ui::named_bar(frame, layout.bars[row], tribe.name, static_cast<float>(tribe.grazers),
                               population, "grazers", scaled(color, 0.55f), "evo.hud.tribe");
        for (std::size_t rung = 0; rung < layout.crafts[row].size(); ++rung) {
            const bool known = (tribe.know_how & static_cast<std::uint8_t>(ladder[rung])) != 0;
            kinetra::draw_glyph(runtime, craft_icons[rung], layout.crafts[row][rung].corner, scale,
                                known ? color : theme.colors.border);
        }
    }
    if (layout.hunters) {
        kinetra::ui::draw_frame(runtime, *layout.hunters_swatch, {.fill = theme.colors.danger, .radius = 1},
                                scale);
        kinetra::ui::named_bar(frame, *layout.hunters, "Hunters", static_cast<float>(panel.hunters),
                               population, "hunters", scaled(theme.colors.danger, 0.55f), "evo.hud.hunters");
    }
    const auto rates = census_rates_text(panel);
    for (std::size_t row = 0; row < rates.size(); ++row)
        kinetra::ui::draw_text(runtime, theme, kinetra::ui::TextRole::body, rates[row],
                               {layout.rates[row].left() + theme.metrics.padding * scale,
                                layout.rates[row].center().y -
                                    kinetra::ui::text_height(theme, kinetra::ui::TextRole::body) * scale / 2},
                               scale, theme.colors.value);
    for (std::size_t end = 0; end < layout.ends.size(); ++end) {
        const auto place = layout.ends[end];
        const auto color = life_mark_color(census_ends[end]);
        const float height = kinetra::ui::text_height(theme, kinetra::ui::TextRole::body) * scale;
        kinetra::draw_glyph(runtime, births_deaths_look::cause_glyphs[end],
                            {place.left(), place.center().y - 3.5f * scale}, scale, color);
        const auto number = fixed(static_cast<double>(panel.ends_per_minute[end]), 0);
        const float left = place.left() + end_glyph_width * scale;
        const float wide = kinetra::ui::text_width(theme, kinetra::ui::TextRole::body, number) * scale;
        const float fit = std::min(1.f, (place.right() - left) / std::max(1.f, wide));
        kinetra::ui::draw_text(runtime, theme, kinetra::ui::TextRole::body, number,
                               {left, place.center().y - height * fit / 2}, scale * fit, color);
    }
}

namespace {

constexpr float legend_least_width = 160;
}

kinetra::Color surprise_color(float surprise, bool flashes) {
    const auto color = surprise > 0 ? surprise_better_color : surprise_worse_color;
    return flashes ? scaled(color, std::min(1.f, surprise < 0 ? -surprise : surprise)) : color;
}

float flame_flicker(std::uint64_t ticks, bool flashes) {
    return !flashes || (ticks / 6) % 2 == 0 ? 1.f : .82f;
}

Color signed_color(float value) {
    const float size = std::min(1.f, value < 0 ? -value : value);
    return scaled(value < 0 ? brain_color::negative : brain_color::positive, 0.15f + 0.85f * size);
}

Color tribe_color(std::uint8_t tribe) {
    return tribe_colors[tribe % tribe_colors.size()];
}

Color rim_color(const kinetra::ui::Theme &theme, const Creature &creature) {
    return creature.role == Role::hunter ? theme.colors.danger : tribe_color(creature.tribe);
}

Color creature_color(std::uint8_t tribe, const Body &body) {
    const auto color = tribe_color(tribe);
    if (body.hue == 0)
        return color;
    const float most = std::max({color.r, color.g, color.b}), least = std::min({color.r, color.g, color.b});
    const float range = most - least;
    float sixths = 0;
    if (range > 0)
        sixths = most == color.r   ? (color.g - color.b) / range
                 : most == color.g ? 2 + (color.b - color.r) / range
                                   : 4 + (color.r - color.g) / range;
    sixths += 6 * body.hue;
    while (sixths < 0)
        sixths += 6;
    while (sixths >= 6)
        sixths -= 6;
    const auto channel = [&](float offset) {
        float at = sixths + offset;
        while (at >= 6)
            at -= 6;
        const float rise = std::clamp(std::min(at, 4 - at), 0.f, 1.f);
        return most - range * rise;
    };
    return {channel(5), channel(3), channel(1), color.a};
}

Vec2 brain_unit(Vec2 viewport, std::size_t unit, float lowered) {
    const auto corner = brain_panel(viewport, lowered).bounds.min;
    const float first = corner.y + brain_header + 12;
    const float step =
        brain_row * static_cast<float>(senses::count - 1) / static_cast<float>(hidden_count - 1);
    return {corner.x + 150, first + step * static_cast<float>(unit)};
}

FlowsPanel flows_panel(Vec2 bottom_left) {
    constexpr float box_width = 56, box_height = 30, gap = 32;
    const float left = bottom_left.x, width = flows_panel_size.x, top = bottom_left.y - flows_panel_size.y;
    FlowsPanel panel;
    panel.bounds = {{left, top}, {left + width, bottom_left.y}};
    for (std::size_t box = 0; box < panel.boxes.size(); ++box) {
        const float x = left + 8 + static_cast<float>(box) * (box_width + gap);
        panel.boxes[box] = {{x, top + 22}, {x + box_width, top + 22 + box_height}};
    }
    panel.litter = {{left + 88, top + 118}, {left + width - 8, top + 132}};
    panel.heat = {{left + 88, top + 146}, {left + width - 8, top + 160}};
    return panel;
}

float flows_band(double flow, double largest) {
    if (!(flow > 0) || !(largest > 0))
        return 0;
    return std::max(flows_band_least,
                    flows_band_most * static_cast<float>(std::sqrt(std::min(1.0, flow / largest))));
}

std::string tribe_origin(const World &world, std::uint8_t tribe) {
    constexpr std::array<std::string_view, 3> labs{"Demo", "Dotio", "i4sim"};
    constexpr std::array<std::string_view, habitats.size()> schools{"Meadow", "Maze", "Rift", "Open"};
    const bool graduates = std::ranges::any_of(world.founders(), [&](const Founder &founder) {
        return founder.role == Role::grazer && founder.tribe >= labs.size();
    });
    if (graduates && tribe < schools.size())
        return std::string(schools[tribe]);
    if (!graduates && tribe < labs.size())
        return std::string(labs[tribe]);
    return "Tribe " + std::to_string(tribe);
}

std::string feed_origin(const Application &application, std::uint8_t tribe) {
    if (!application.line_name().empty())
        return written_name(application.line_name()) + "'s line";
    return tribe_origin(application.world(), tribe);
}

CensusPanel census_panel(const Application &application) {
    const auto &world = application.world();
    const auto count = census(world);
    CensusPanel panel;
    panel.population = count.population;
    panel.hunters = count.hunters;
    panel.food = count.food;
    if (world.settings().settling)
        panel.crafts =
            static_cast<std::size_t>(std::clamp(world.settings().crafts, 0, static_cast<int>(craft_count)));
    std::vector<std::uint8_t> know_how(count.tribes.size());
    for (const auto &creature : world.creatures())
        if (creature.role == Role::grazer && creature.tribe < know_how.size())
            know_how[creature.tribe] |= creature.know_how;
    for (std::size_t tribe = 0; tribe < count.tribes.size(); ++tribe)
        if (count.tribes[tribe] > 0) {
            const auto number = static_cast<std::uint8_t>(tribe);
            panel.tribes.push_back(
                {number, tribe_origin(world, number), count.tribes[tribe], know_how[tribe]});
        }
    const auto &history = application.history();
    if (history.size() >= 2) {
        const auto span = std::min<std::size_t>(history.size() - 1, 60);
        const auto &first = history[history.size() - 1 - span];
        const auto &last = history.back();
        const float per_minute = 60.f / static_cast<float>(span);
        panel.births_per_minute = static_cast<float>(last.births - first.births) * per_minute;
        panel.deaths_per_minute = static_cast<float>(last.deaths - first.deaths) * per_minute;
        for (std::size_t end = 0; end < panel.ends_per_minute.size(); ++end)
            panel.ends_per_minute[end] = static_cast<float>(last.ends[end] - first.ends[end]) * per_minute;
    }
    return panel;
}

std::array<std::string, 3> census_rates_text(const CensusPanel &panel) {
    return {kinetra::ui::named_bar_text("Food", static_cast<float>(panel.food), "pieces"),
            kinetra::ui::named_bar_text("Births", panel.births_per_minute, "per minute"),
            kinetra::ui::named_bar_text("Deaths", panel.deaths_per_minute, "per minute")};
}

CensusLayout census_layout(const CensusPanel &panel, const kinetra::ui::Theme &theme, float scale,
                           Vec2 bottom_left) {
    const auto &metrics = theme.metrics;
    const float row = metrics.row_height * scale, gap = metrics.gap * scale, pad = metrics.padding * scale;
    const std::size_t rows = panel.tribes.size() + (panel.hunters > 0 ? 1 : 0) + 3;
    const float height = row + 2 * pad + static_cast<float>(rows) * row + static_cast<float>(rows - 1) * gap;
    const float left = bottom_left.x, bottom = bottom_left.y, width = census_width * scale;
    CensusLayout layout;
    layout.bounds = {{left, bottom - height}, {width, height}};
    const float inner_left = left + pad, inner_width = width - 2 * pad;
    float top = bottom - height + row + pad;
    const float swatch = row - 6 * scale;
    const float icon_step = 8 * scale;
    const float icons = panel.crafts > 0 ? static_cast<float>(panel.crafts) * icon_step + gap : 0;
    const float bar_left = inner_left + swatch + gap;
    const float bar_width = inner_width - swatch - gap - icons;
    const auto next = [&] {
        const float at = top;
        top += row + gap;
        return at;
    };
    for (std::size_t index = 0; index < panel.tribes.size(); ++index) {
        const float at = next();
        layout.swatches.push_back({{inner_left, at + 3 * scale}, {swatch, swatch}});
        layout.bars.push_back({{bar_left, at}, {bar_width, row}});
        auto &rungs = layout.crafts.emplace_back();
        for (std::size_t rung = 0; rung < panel.crafts; ++rung)
            rungs.push_back({{bar_left + bar_width + gap + static_cast<float>(rung) * icon_step,
                              at + (row - 7 * scale) / 2},
                             {5 * scale, 7 * scale}});
    }
    if (panel.hunters > 0) {
        const float at = next();
        layout.hunters_swatch = kinetra::ui::Rect{{inner_left, at + 3 * scale}, {swatch, swatch}};
        layout.hunters = kinetra::ui::Rect{{bar_left, at}, {bar_width, row}};
    }
    for (auto &rate : layout.rates)
        rate = {{inner_left, next()}, {inner_width, row}};
    const auto &deaths = layout.rates.back();
    const float end_width = end_share * inner_width;
    for (std::size_t end = 0; end < layout.ends.size(); ++end)
        layout.ends[end] = {
            {deaths.right() - static_cast<float>(layout.ends.size() - end) * end_width, deaths.top()},
            {end_width - gap / 2, row}};
    return layout;
}

kinetra::Aabb attention_panel(Vec2 viewport, float lowered) {
    const auto below = brain_panel(viewport, lowered).bounds;
    const Vec2 corner{below.min.x, below.max.y + 4};
    return {corner, corner + Vec2{brain_width, 24 + brain_row * static_cast<float>(objects::slots) + 4}};
}

float brain_lowered(const Application &application, Vec2 viewport) {
    if (!application.whole_brain() || !application.lab())
        return 0;
    constexpr float two_rows = 2 * HandToolbar::cell_height + HandToolbar::gap + 2 * HandToolbar::inset;
    const float hand_bottom = chrome_bottom(application, viewport) + HandToolbar::margin + two_rows;
    return std::max(0.f, hand_bottom - (brain_top + brain_buttons));
}

BrainPanel brain_panel(Vec2 viewport, float lowered) {
    const Vec2 corner{std::max(brain_pad, viewport.x - brain_width - brain_pad), brain_top + lowered};
    const Vec2 size{brain_width, brain_header + brain_row * static_cast<float>(senses::count) + brain_pad};
    const Vec2 button = corner + Vec2{brain_pad, brain_buttons};
    const Vec2 name = corner + Vec2{brain_pad, 44};
    return {{corner, corner + size},
            {button, button + Vec2{96, 18}},
            {name, name + Vec2{brain_width - 2 * brain_pad, 18}}};
}

namespace {

Color hand_tool_color(const kinetra::ui::Theme &theme, HandTool tool) {
    switch (tool) {
    case HandTool::food:
        break;
    case HandTool::wood:
        return wood_color;
    case HandTool::fire:
        return flame_color;
    case HandTool::stone:
        return cobble_color;
    case HandTool::drought:
        return drought_color;
    case HandTool::hunters:
        return theme.colors.danger;
    }
    return food_color;
}

const char *hand_tool_card(HandTool tool, bool offered) {
    switch (tool) {
    case HandTool::food:
        break;
    case HandTool::wood:
        return offered ? "evo.hand.wood" : "evo.hand.after_camp";
    case HandTool::fire:
        return "evo.hand.fire";
    case HandTool::stone:
        return offered ? "evo.hand.stone" : "evo.hand.after_camp";
    case HandTool::drought:
        return "evo.hand.drought";
    case HandTool::hunters:
        return offered ? "evo.hand.hunters" : "evo.hand.hunters_absent";
    }
    return "evo.hand.food";
}

const char *tool_button_card(HandTool tool, bool offered) {
    switch (tool) {
    case HandTool::food:
        break;
    case HandTool::wood:
        return offered ? "evo.hand.wood_button" : "evo.hand.after_camp";
    case HandTool::fire:
        return "evo.hand.fire_button";
    case HandTool::stone:
        return offered ? "evo.hand.stone_button" : "evo.hand.after_camp";
    case HandTool::drought:
        return "evo.hand.drought_button";
    case HandTool::hunters:
        return offered ? "evo.hand.hunters_button" : "evo.hand.hunters_absent";
    }
    return "evo.hand.food_button";
}

constexpr Vec2 charge_dot{8, 6};
constexpr float charge_gap = 4, charge_line = 8, hand_text = 1.4f, hand_bar = 3, hand_pad = 3;

float charge_dots_width(float dot, float gap) {
    return static_cast<float>(HandCharges::full) * dot + (HandCharges::full - 1) * gap;
}

std::string hand_cell_text(std::size_t index) {
    return std::to_string(index + 1) + " " + std::string(hand_tool_label(hand_tools[index]));
}

static_assert(kinetra::text_width("6 HUNTERS") * hand_text <= HandToolbar::cell_width - 2 * hand_pad,
              "a tool's cell holds its digit and its name");
static_assert(7 * hand_text + charge_line + charge_dot.y + 2 * charge_line + hand_bar + hand_pad <=
                  HandToolbar::cell_height,
              "a play tool's charges fit under its name, above the refill bar");

void draw_charge_dots(Runtime &runtime, Vec2 start, Vec2 dot, float gap, int left, Color color) {
    for (int charge = 0; charge < HandCharges::full; ++charge) {
        const auto at =
            kinetra::overlay::snapped(start + Vec2{static_cast<float>(charge) * (dot.x + gap), 0});
        if (charge < left)
            kinetra::overlay::draw_rectangle(runtime, at, dot, color);
        else
            kinetra::overlay::draw_outline(runtime, at, dot, 1, color);
    }
}

void draw_hand_bar(Runtime &runtime, kinetra::Aabb cell, float share, Color color) {
    const float room = cell.max.x - cell.min.x - 2 * hand_pad;
    kinetra::overlay::draw_rectangle(runtime, {cell.min.x + hand_pad, cell.max.y - hand_pad - hand_bar},
                                     {room * std::clamp(share, 0.f, 1.f), hand_bar}, color);
}

void draw_hand_cell(Runtime &runtime, const Application &application, std::size_t index, kinetra::Aabb cell) {
    const auto &colors = runtime.theme().colors;
    const auto tool = hand_tools[index];
    const auto own = hand_tool_color(runtime.theme(), tool);
    const auto size = cell.max - cell.min;
    const bool selected = tool == application.hand_tool, offered = application.tool_available(tool);
    kinetra::overlay::draw_rectangle(runtime, cell.min, size, selected ? own : colors.button);
    kinetra::overlay::draw_outline(runtime, cell.min, size, 1, selected ? own : colors.border);
    const auto label = hand_cell_text(index);
    const float text_height = 7 * hand_text, block = text_height + charge_line + charge_dot.y;
    const float middle = (cell.min.x + cell.max.x) / 2, top = cell.min.y + (size.y - block) / 2;
    const float width = kinetra::drawn_text_width(runtime, label) * hand_text;
    kinetra::draw_text(runtime, label, kinetra::overlay::snapped({middle - width / 2, top}), hand_text,
                       selected  ? colors.surface
                       : offered ? colors.text
                                 : colors.dim);
    const Color mark = selected ? colors.surface : own;
    if (!play_tool(tool)) {
        kinetra::overlay::draw_rectangle(
            runtime, kinetra::overlay::snapped({middle - charge_dot.x / 2, top + text_height + charge_line}),
            charge_dot, offered ? mark : colors.rule);
    } else if (offered) {
        const auto &charges = application.charges();
        const float dots = charge_dots_width(charge_dot.x, charge_gap);
        draw_charge_dots(runtime, {middle - dots / 2, top + text_height + charge_line}, charge_dot,
                         charge_gap, charges.left(tool), mark);
        if (const float filled = charges.filled(tool); filled > 0)
            draw_hand_bar(runtime, cell, filled, mark);
    }
    if (tool == HandTool::drought && application.world().drought_ticks() > 0) {
        const auto &settings = application.world().settings();
        draw_hand_bar(runtime, cell,
                      static_cast<float>(application.world().drought_left()) /
                          std::max(settings.drought_seconds, settings.tick_seconds),
                      selected ? colors.surface : drought_color);
    }
}

void draw_hand_toolbar(Runtime &runtime, const Application &application, const HandControls *controls) {
    const auto toolbar =
        placed_hand(application, runtime.camera.viewport, controls, kinetra::ui::overlay_theme(runtime));
    const auto bounds = toolbar.bounds();
    kinetra::overlay::draw_rectangle(runtime, bounds.min, bounds.max - bounds.min,
                                     runtime.theme().colors.surface);
    kinetra::overlay::draw_outline(runtime, bounds.min, bounds.max - bounds.min, 1,
                                   runtime.theme().colors.border);
    for (std::size_t index = 0; index < toolbar.tools; ++index)
        draw_hand_cell(runtime, application, index, toolbar.button(index));
}

void draw_tool_column(Runtime &runtime, const Application &application, const HandControls &controls) {
    const auto &theme = kinetra::ui::overlay_theme(runtime);
    const float scale = kinetra::DebugMenu::scale(runtime.camera.viewport);
    std::size_t index = 0;
    for_each_tool_button(controls, [&](const kinetra::ui::TouchControlState &button, std::string_view name) {
        const auto tool = hand_tools[index++];
        const bool offered = application.tool_available(tool);
        const auto name_color = offered ? theme.colors.text : theme.colors.dim;
        const float dot = 4.5f * scale, gap = 3 * scale;
        const float dots = charge_dots_width(dot, gap);
        Vec2 dots_at{};
        if (controls.lab()) {
            const float fitting = button.radius / kinetra::text_width(name);
            const float letters = std::clamp(1.7f * fitting, std::clamp(2 * fitting, 0.8f, 1.f), 1.4f);
            const Vec2 size{kinetra::drawn_text_width(runtime, name) * letters, 7 * letters};
            kinetra::draw_text(runtime, name, kinetra::overlay::snapped(button.center - size / 2), letters,
                               name_color);
            dots_at = button.center + Vec2{-dots / 2, size.y / 2 + gap};
        } else {
            const auto name_rect = tool_name_rect(theme, scale, button, name);
            kinetra::ui::draw_text(runtime, theme, kinetra::ui::TextRole::small, name, name_rect.corner,
                                   scale, name_color);
            dots_at = {name_rect.right() - dots, name_rect.bottom() + gap};
        }
        if (offered && play_tool(tool))
            draw_charge_dots(runtime, dots_at, {dot, dot}, gap, application.charges().left(tool),
                             hand_tool_color(runtime.theme(), tool));
        if (tool != application.hand_tool)
            return;
        constexpr float ring = 3;
        const float radius = button.radius + ring;
        kinetra::ui::FrameStyle style;
        style.fill = {0, 0, 0, 0};
        style.border = hand_tool_color(runtime.theme(), tool);
        style.border_width = ring;
        style.radius = radius;
        kinetra::ui::draw_frame(runtime, {button.center - Vec2{radius, radius}, {2 * radius, 2 * radius}},
                                style, 1);
    });
}

bool pointer_on_world(Runtime &runtime, const Application &application, Vec2 mouse,
                      const HandControls *controls, bool brain_shown) {
    const kinetra::Aabb pointer{mouse, mouse};
    const auto &theme = kinetra::ui::overlay_theme(runtime);
    const auto sheet = statistics_sheet(application, runtime.camera.viewport, controls, theme);
    const bool on_hand =
        !touch_shown(controls) &&
        placed_hand(application, runtime.camera.viewport, controls, theme, sheet).over(mouse);
    return !on_hand && !(sheet && sheet->bounds.contains(mouse)) &&
           !on_lab_chrome(application, mouse, runtime.camera.viewport, controls, theme) &&
           !(brain_shown &&
             brain_panel(runtime.camera.viewport, brain_lowered(application, runtime.camera.viewport))
                 .bounds.overlaps(pointer));
}

void draw_drought_mark(Runtime &runtime, const Application &application, bool preview) {
    const bool running = application.world().drought_ticks() > 0;
    if (!running && !preview)
        return;
    const auto viewport = runtime.camera.viewport;
    switch (drought_look) {
    case DroughtLook::frame:
        kinetra::overlay::draw_outline(runtime, {0, 0}, viewport, running ? 4 : 2,
                                       running ? drought_color : see_through(drought_color, 0.6f));
        break;
    case DroughtLook::wash:
        kinetra::overlay::draw_rectangle(runtime, {0, 0}, viewport,
                                         see_through(drought_color, running ? 0.16f : 0.08f));
        break;
    case DroughtLook::quiet:
        break;
    }
}

Vec2 frame_times_origin(const Application &application, Vec2 viewport) {
    auto origin = kinetra::FrameTimeGraph::origin(viewport);
    const auto bar = top_bar(application, viewport);
    if (bar.two_rows || application.one_line())
        origin.y += clock_bottom(application, viewport);
    return origin;
}

float top_right_line(const Application &application, Vec2 viewport, int line) {
    const auto bar = top_bar(application, viewport);
    const float first = application.frame_times ? frame_times_origin(application, viewport).y +
                                                      kinetra::FrameTimeGraph::total_height + 4
                        : bar.two_rows || application.one_line() ? clock_bottom(application, viewport) + 6
                                                                 : 12.f;
    return first + 12.f * static_cast<float>(line);
}

float drought_countdown_top(const Application &application, Vec2 viewport) {
    return top_right_line(application, viewport, application.fire_feedback().empty() ? 0 : 1);
}

void draw_drought_countdown(Runtime &runtime, const Application &application) {
    const auto text = application.drought_countdown();
    if (text.empty())
        return;
    const float left = runtime.camera.viewport.x - kinetra::drawn_text_width(runtime, text) - 12;
    const float top = drought_countdown_top(application, runtime.camera.viewport);
    kinetra::draw_text(runtime, text, {left, top}, 1, drought_color);
}

void draw_pack(Runtime &runtime, const Application &application, const HandPreview &preview, Color color) {
    if (pack_look != PackLook::figures)
        return;
    const float body = application.world().settings().creature_radius;
    const float spacing =
        std::min(2.5f * parts::hunter_ring * body, 1.6f * preview.radius / static_cast<float>(preview.pack));
    for (int hunter = 0; hunter < preview.pack; ++hunter) {
        const float across =
            (static_cast<float>(hunter) - static_cast<float>(preview.pack - 1) / 2) * spacing;
        const Vec2 at = preview.center + Vec2{across, 0.45f * preview.radius};
        kinetra::draw_debug_circle(runtime, at, body * parts::hunter_ring, color);
        kinetra::draw_debug_circle(runtime, at, body * parts::hunter_hollow, color);
    }
}

void write_pack(Runtime &runtime, const kinetra::SceneCamera &eye, const HandPreview &preview, Color color,
                Vec2 hint_at) {
    switch (pack_look) {
    case PackLook::figures:
        break;
    case PackLook::number: {
        const auto size = std::to_string(preview.pack);
        if (const auto middle = eye.screen(kinetra::at_height(preview.center, 0)))
            kinetra::draw_text(
                runtime, size,
                kinetra::overlay::snapped(*middle - Vec2{kinetra::drawn_text_width(runtime, size), 7}), 2,
                color);
        break;
    }
    case PackLook::hint:
        kinetra::draw_text(runtime, "RIGHT CLICK: " + std::to_string(preview.pack) + " HUNTERS", hint_at, 1,
                           color);
        break;
    }
}

bool pointer_known(const kinetra::Input &input) {
    return input.touch_events == 0 && (input.mouse.x != 0 || input.mouse.y != 0);
}

void draw_hand_preview(Runtime &runtime, const Application &application, const kinetra::SceneCamera &eye,
                       const kinetra::Input &input, const HandControls *controls, bool brain_shown) {
    const auto mouse = input.mouse;
    if (!pointer_known(input) || !pointer_on_world(runtime, application, mouse, controls, brain_shown))
        return;
    const auto preview = application.hand_preview(eye.ground(mouse));
    const auto color =
        preview.ready ? hand_tool_color(runtime.theme(), application.hand_tool) : runtime.theme().colors.dim;
    {
        const auto scene = runtime.scene(eye.view());
        if (preview.radius > 0)
            kinetra::draw_debug_circle(runtime, preview.center, preview.radius, color);
        if (preview.pack > 0)
            draw_pack(runtime, application, preview, color);
    }
    const auto hint_at = kinetra::overlay::snapped(mouse + Vec2{16, 8});
    if (preview.pack > 0) {
        write_pack(runtime, eye, preview, color, hint_at);
        if (pack_look == PackLook::hint)
            return;
    }
    if (!preview.hint.empty())
        kinetra::draw_text(runtime, preview.hint, hint_at, 1, color);
}

void draw_habitat_title(Runtime &runtime, const Application &application) {
    const auto label = configuration_label(configuration_of(application.world().settings()));
    const auto box = top_bar(application, runtime.camera.viewport).title;
    const auto size = box.max - box.min;
    kinetra::overlay::draw_rectangle(runtime, box.min, size, runtime.theme().colors.surface);
    kinetra::overlay::draw_outline(runtime, box.min, size, 1, runtime.theme().colors.border);
    kinetra::draw_text(runtime, label, kinetra::overlay::snapped(box.min + Vec2{8, (size.y - 7) / 2}), 1,
                       runtime.theme().colors.text);
}

bool chips_hold_times(std::span<const kinetra::Aabb> chips) {
    return chips.front().max.x - chips.front().min.x >= kinetra::text_width("ACROSS 10:00") + 14;
}

std::string chip_text(const Ladder &ladder, Rung rung, float tick_seconds, bool timed) {
    std::string text(rung_name(rung));
    if (const auto &reached = ladder.reached(rung); reached && reached->tick && timed)
        text += " " + run_time(*reached->tick, tick_seconds);
    return text;
}

void draw_night_clock(Runtime &runtime, const Application &application) {
    const auto clock = application.world().night_clock();
    if (!clock)
        return;
    const auto text = night_clock_text(*clock);
    const auto rect = night_clock_rect(application, runtime.camera.viewport, text);
    kinetra::draw_text(runtime, text, kinetra::overlay::snapped(rect.min), 1,
                       clock->night ? clock_by_night : runtime.theme().colors.text);
}

void draw_ladder(Runtime &runtime, const Application &application) {
    const auto &colors = runtime.theme().colors;
    const auto &ladder = application.ladder();
    const auto rungs = rungs_of(application.world().settings().habitat);
    const auto chips = top_bar(application, runtime.camera.viewport).chips;
    const bool timed = chips_hold_times(chips);
    const auto next = ladder.next();
    for (const auto rung : rungs) {
        const auto &chip = chips.at(static_cast<std::size_t>(rung));
        const bool reached = ladder.reached(rung).has_value();
        const auto size = chip.max - chip.min;
        kinetra::overlay::draw_rectangle(runtime, chip.min, size, reached ? colors.accent : colors.surface);
        kinetra::overlay::draw_outline(runtime, chip.min, size, 1,
                                       rung == next ? colors.accent : colors.border);
        kinetra::draw_text(runtime,
                           chip_text(ladder, rung, application.world().settings().tick_seconds, timed),
                           kinetra::overlay::snapped(chip.min + Vec2{7, (size.y - 7) / 2}), 1,
                           reached        ? colors.surface
                           : rung == next ? colors.bright
                                          : colors.dim);
    }
}

}

void draw_ring(Runtime &runtime, Vec2 at, float radius, float share, float width, Color full, Color empty,
               bool from_top) {
    constexpr int steps = 72;
    const float half = width / runtime.camera.pixels_per_unit / 2;
    const float turn = (from_top ? -2 : 2) * std::numbers::pi_v<float>;
    const Vec2 start{0, from_top ? 1.f : -1.f};
    for (int step = 0; step < steps; ++step) {
        const float from = static_cast<float>(step) / steps, to = static_cast<float>(step + 1) / steps;
        const auto one = kinetra::rotated(start, from * turn), other = kinetra::rotated(start, to * turn);
        const std::array piece{at + one * (radius - half), at + one * (radius + half),
                               at + other * (radius + half), at + other * (radius - half)};
        runtime.renderer().polygon(piece, (from + to) / 2 <= share ? full : empty);
    }
}

namespace {}

void draw_hold_ring(Runtime &runtime, Vec2 at, float share) {
    constexpr float radius_pixels = 34, width_pixels = 5;
    const auto &colors = runtime.theme().colors;
    const auto &camera = runtime.camera;
    draw_ring(runtime, camera.screen_to_world(at), radius_pixels / camera.pixels_per_unit, share,
              width_pixels, colors.accent, scaled(colors.border, 0.8f));
}

bool on_tool_name(const HandControls &controls, const kinetra::ui::Theme &theme, Vec2 viewport, Vec2 at) {
    if (!controls.shown() || controls.lab())
        return false;
    const float scale = kinetra::DebugMenu::scale(viewport);
    bool on = false;
    for_each_tool_button(controls, [&](const kinetra::ui::TouchControlState &button, std::string_view name) {
        on = on || tool_name_rect(theme, scale, button, name).contains(at);
    });
    return on;
}

namespace {
std::vector<kinetra::ui::LegendRow> legend_rows(const Application &application,
                                                const kinetra::ui::Theme &theme, const OverlayView &shown) {
    std::vector<kinetra::ui::LegendRow> rows;
    if (!application.debug || !application.overlays.any())
        return rows;
    const auto &world = application.world();
    const auto colors = overlay_colors(theme);
    const auto row = [&](Color swatch, std::string label, std::string_view card, std::string nothing) {
        const bool on = !hidden(application, label);
        rows.push_back({swatch, std::move(label), std::string(card), on, std::move(nothing)});
    };
    const bool settling = world.settings().settling;
    if (shown.territory) {
        if (shown.territory->shown.empty())
            row(census_color(theme, 0), std::string(territory_row), "evo.overlay.territory",
                "no grazer stood here in the last minute");
        for (const auto tribe : shown.territory->shown)
            row(census_color(theme, tribe), tribe_origin(world, tribe), "evo.overlay.territory", {});
    }
    if (shown.food)
        row(colors.food, std::string(food_row), "evo.overlay.food",
            largest(*shown.food) > 0 ? "" : "no food lies here");
    if (shown.light)
        row(colors.light, std::string(light_row), "evo.overlay.light",
            !settling                   ? "this world has no camps"
            : largest(*shown.light) > 0 ? ""
                                        : "no fire burns here");
    if (shown.smoke)
        row(colors.smoke, std::string(smoke_row), "evo.overlay.smoke",
            !settling                   ? "this world has no camps"
            : largest(*shown.smoke) > 0 ? ""
                                        : "no kiln smokes here");
    if (application.overlays.hearing)
        row(colors.hearing, std::string(hearing_row), "evo.overlay.hearing",
            shown.calls.empty() ? "no creature heard a call" : "");
    if (application.overlays.energy) {
        const std::string nothing = world.creatures().empty() ? "no creature lives" : "";
        row(colors.low, std::string(low_row), "evo.overlay.energy", nothing);
        row(colors.full, std::string(full_row), "evo.overlay.energy", nothing);
    }
    return rows;
}
}

std::vector<kinetra::ui::LegendRow> overlay_legend_rows(const Application &application,
                                                        const kinetra::ui::Theme &theme, kinetra::Aabb view) {
    if (!application.debug || !application.overlays.any())
        return {};
    return legend_rows(application, theme, overlay_view(application, view));
}

float overlay_legend_width(const kinetra::ui::Theme &theme, std::span<const kinetra::ui::LegendRow> rows) {
    using kinetra::ui::TextRole;
    const auto &metrics = theme.metrics;
    float widest = metrics.padding + 5 + metrics.gap +
                   kinetra::ui::text_width(theme, TextRole::heading, "Overlays") + metrics.padding;
    for (const auto &row : rows) {
        float width = metrics.padding + kinetra::ui::text_height(theme, TextRole::body) + metrics.gap +
                      kinetra::ui::text_width(theme, TextRole::body, row.label) + metrics.gap + 5 +
                      metrics.padding;
        if (const auto note = kinetra::ui::legend_note(row); !note.empty())
            width += kinetra::ui::text_width(theme, TextRole::small, note) + metrics.gap;
        widest = std::max(widest, width);
    }
    return std::max(legend_least_width, widest);
}

kinetra::ui::Rect overlay_legend_rect(const Application &application, const kinetra::ui::Theme &theme,
                                      Vec2 viewport, std::span<const kinetra::ui::LegendRow> rows,
                                      const HandControls *controls) {
    const float scale = kinetra::DebugMenu::scale(viewport);
    const kinetra::Input none{};
    kinetra::ui::FrameState state;
    const kinetra::ui::Frame frame(none, theme, scale, state);
    const kinetra::ui::LegendState legend{application.legend_open};
    float top = map_clear_top(application, theme, viewport);
    const auto sheet = statistics_sheet(application, viewport, controls, theme);
    float bottom = std::min(sheet ? sheet->bounds.top() : viewport.y, viewport.y - 34 - 22 * scale);
    if (touch_shown(controls))
        for (const auto &control : controls->states())
            if (control.center.x < viewport.x / 2)
                bottom = std::min(bottom, control.center.y - control.radius);
    const float width = overlay_legend_width(theme, rows) * scale;
    if (const auto rules = rule_panel(application, viewport, controls, theme, sheet);
        rules && !rules->sheet && rules->bounds.left() < kinetra::hud::margin + width)
        top = std::max(top, rules->bounds.bottom() + 6);
    const auto stop_above = [&](float edge) {
        if (edge - 6 - top >= kinetra::ui::legend_height(frame, 1, legend))
            bottom = std::min(bottom, edge);
    };
    if (!touch_shown(controls))
        if (const auto hand = placed_hand(application, viewport, controls, theme, sheet).bounds();
            hand.min.x < kinetra::hud::margin + width)
            stop_above(hand.min.y);
    if (const auto see = see_row(application, viewport, controls, sheet); see && !see->strip)
        stop_above(see->bounds.top());
    bottom -= 6;
    const float height = std::min(kinetra::ui::legend_height(frame, rows.size(), legend), bottom - top);
    return {{kinetra::hud::margin, top}, {width, std::max(0.f, height)}};
}

bool press_overlay_legend(Application &application, const kinetra::Input &input,
                          const kinetra::SceneCamera &eye, const kinetra::ui::Theme &theme,
                          const HandControls *controls) {
    const auto viewport = eye.camera().viewport;
    const auto point = kinetra::ui_actions(input).point;
    if (!point.started && !input.right_clicked)
        return false;
    auto rows = overlay_legend_rows(application, theme, visible_floor(eye));
    if (rows.empty())
        return false;
    const auto rect = overlay_legend_rect(application, theme, viewport, rows, controls);
    if (!rect.contains(point.started ? point.position : input.mouse))
        return false;
    if (!point.started)
        return true;
    kinetra::ui::FrameState state;
    kinetra::ui::Frame frame(input, theme, kinetra::DebugMenu::scale(viewport), state);
    kinetra::ui::LegendState legend{application.legend_open};
    if (kinetra::ui::legend(frame, rect, "Overlays", rows, legend, "evo.overlay.legend"))
        for (const auto &row : rows) {
            if (row.on)
                application.legend_hidden.erase(row.label);
            else
                application.legend_hidden.insert(row.label);
        }
    application.legend_open = legend.open;
    return true;
}

namespace {
void draw_overlay_legend(Runtime &runtime, const Application &application, const OverlayView &shown,
                         const HandControls *controls) {
    const auto &theme = kinetra::ui::overlay_theme(runtime);
    auto rows = legend_rows(application, theme, shown);
    if (rows.empty())
        return;
    const auto viewport = runtime.camera.viewport;
    const auto rect = overlay_legend_rect(application, theme, viewport, rows, controls);
    const kinetra::Input none{};
    kinetra::ui::FrameState state;
    kinetra::ui::Frame frame(none, theme, kinetra::DebugMenu::scale(viewport), state, &runtime);
    kinetra::ui::LegendState legend{application.legend_open};
    kinetra::ui::legend(frame, rect, "Overlays", rows, legend, "evo.overlay.legend");
}
void draw_chronicle(Runtime &runtime, const Application &application, const FeedLayout &layout) {
    const auto &theme = kinetra::ui::overlay_theme(runtime);
    const float scale = kinetra::DebugMenu::scale(runtime.camera.viewport);
    const auto feed = chronicle_feed(application, theme.motion);
    const kinetra::Input none{};
    kinetra::ui::FrameState state;
    kinetra::ui::Frame frame(none, theme, scale, state, &runtime);
    kinetra::ui::panel(frame, layout.bounds, "Chronicle", "evo.hud.chronicle");
    const auto role = kinetra::ui::TextRole::body;
    float widest = 0;
    for (const auto &entry : feed)
        widest = std::max(widest, kinetra::ui::text_width(theme, role, feed_time(entry.seconds)));
    const float time_width = (widest + 2 * theme.metrics.gap) * scale;
    for (std::size_t index = 0; index < std::min(feed.size(), layout.rows.size()); ++index) {
        const auto &entry = feed[index];
        const auto &row = layout.rows[index];
        const float y = row.center().y - kinetra::ui::text_height(theme, role) * scale / 2;
        const auto faded = [&](Color color) { return see_through(color, color.a * entry.alpha); };
        kinetra::ui::draw_text(runtime, theme, role, feed_time(entry.seconds), {row.left(), y}, scale,
                               faded(theme.colors.dim));
        kinetra::ui::draw_text(runtime, theme, role,
                               (entry.teller.empty() ? feed_origin(application, entry.tribe) : entry.teller) +
                                   " " + entry.words,
                               {row.left() + time_width, y}, scale,
                               faded(entry.discovery ? theme.colors.accent : theme.colors.text));
    }
}

void draw_statistics(Runtime &runtime, const Application &application, const HandControls *controls,
                     kinetra::ui::FrameState &census) {
    const auto viewport = runtime.camera.viewport;
    const auto &theme = kinetra::ui::overlay_theme(runtime);
    const auto sheet = statistics_sheet(application, viewport, controls, theme);
    if (!sheet)
        return;
    const float scale = kinetra::DebugMenu::scale(viewport);
    const kinetra::Input none{};
    kinetra::ui::FrameState state;
    kinetra::ui::Frame frame(none, theme, scale, state, &runtime);
    auto backdrop = theme.colors.surface;
    backdrop.a = 1;
    kinetra::overlay::draw_rectangle(runtime, sheet->bounds.corner, sheet->bounds.size, backdrop);
    kinetra::ui::panel(frame, sheet->bounds, "Statistics", statistics_card);
    kinetra::ui::draw_icon_button(runtime, theme, sheet->close, kinetra::ui::Icon::close, scale, false);
    draw_statistics_picture(runtime, theme, sheet->picture);
    if (const auto &strip = sheet->strip)
        kinetra::ui::draw_status_strip(runtime, theme, strip->rows, strip->layout, strip->scale);
    if (sheet->census)
        draw_census(runtime, application, *sheet->census, census);
    if (sheet->flows)
        draw_flows(runtime, application, *sheet->flows);
    if (sheet->chronicle)
        draw_chronicle(runtime, application, *sheet->chronicle);
}
}

void explain_settings(kinetra::ui::Frame &frame, const kinetra::SettingsOverlay &settings, Vec2 viewport) {
    settings.explain(frame, viewport,
                     kinetra::SettingsCards{.panel = "evo.settings.panel",
                                            .settings_button = "evo.settings.settings_button",
                                            .debug_button = "evo.settings.debug_button",
                                            .gif_button = "evo.settings.gif_button",
                                            .leave = "evo.settings.habitats",
                                            .resume = "evo.settings.resume",
                                            .exit = "evo.settings.exit"});
}

std::string_view rung_card(Rung rung) {
    constexpr std::array<std::string_view, rung_count> cards{
        "evo.line.child", "evo.line.camp",   "evo.line.fire", "evo.line.hut",
        "evo.line.field", "evo.line.across", "evo.line.cart", "evo.line.mine"};
    return cards.at(static_cast<std::size_t>(rung));
}

std::vector<kinetra::SettingsRow>
settings_panel_rows(Application &application, kinetra::Accessibility &accessibility,
                    kinetra::SoundSettings &sound, std::vector<kinetra::ActionRow> my_data,
                    std::optional<kinetra::ChoiceRow> view, std::function<void()> let_one_in) {
    if (takes_creatures(application))
        my_data.push_back({.label = std::string(let_one_in_label),
                           .on_press = let_one_in ? std::move(let_one_in) : [] {},
                           .info = "FROM A FILE"});
    std::vector<std::string> sim_controls{
        "CLICK  FOLLOW A CREATURE", "1 / 2  PICK HAND TOOL", "RIGHT CLICK  USE HAND TOOL",
        "DRAG  FREE CAMERA",        "G  NEXT GROUP",         "C  CINEMA"};
    return kinetra_lab::with_cards(kinetra_lab::settings_rows(application.statistics, application.debug,
                                                              application.frame_times, accessibility, sound,
                                                              sim_controls, {}, std::move(my_data),
                                                              std::move(view)),
                                   "evo");
}

kinetra::SettingsOverlay make_settings(Application &application, kinetra::Accessibility &accessibility,
                                       kinetra::SoundSettings &sound, std::vector<kinetra::ActionRow> my_data,
                                       std::optional<kinetra::ChoiceRow> view,
                                       std::function<void()> let_one_in) {
    return kinetra::SettingsOverlay(settings_panel_rows(application, accessibility, sound, std::move(my_data),
                                                        std::move(view), std::move(let_one_in)),
                                    &application.debug,
                                    {"HABITATS", kinetra::SessionRequest::configurations});
}

void render(Runtime &runtime, Application &application, kinetra::SceneView view, TerrainLook &look,
            const kinetra::SettingsOverlay &settings, const kinetra::DebugMenu &menu,
            kinetra::ui::FrameState &census, const kinetra::Input &input,
            std::optional<std::string_view> name_draft, bool explaining,
            const std::function<void(const kinetra::Camera2D &)> &on_top, const HandControls *controls,
            std::optional<LiveRule> chosen_rule, const Caption *caption) {
    runtime.begin(background);
    const kinetra::SceneCamera eye{runtime.camera, view};
    std::optional<OverlayView> shown;
    if (overlays_shown(application))
        shown = overlay_view(application, visible_floor(eye));
    draw_world(runtime, application, eye, look, shown ? &*shown : nullptr);
    if (caption)
        draw_caption(runtime, *caption);
    const auto *whole = application.whole_brain();
    const bool of_line = application.one_line();
    const bool hand_shown =
        !settings.visible() && !name_draft && !explaining && !(caption && caption->box.contains(input.mouse));
    draw_drought_mark(runtime, application,
                      hand_shown && application.hand_tool == HandTool::drought &&
                          application.world().drought_ticks() == 0 &&
                          pointer_on_world(runtime, application, input.mouse, controls, whole != nullptr));
    const bool toolbar = !touch_shown(controls);
    if (application.statistics && toolbar)
        draw_statistics(runtime, application, controls, census);
    if (whole)
        draw_brain(runtime, application, eye, *whole, name_draft);
    draw_lab_panel(runtime, application, controls, name_draft);
    draw_rule_panel(runtime, application, controls, chosen_rule);
    if (hand_shown)
        draw_hand_preview(runtime, application, eye, input, controls, whole != nullptr);
    if (!settings.visible()) {
        draw_stats_button(runtime, application);
        draw_cinema_button(runtime, application);
        draw_rules_button(runtime, application, controls);
        draw_view_switch(runtime, application);
    }
    if (of_line) {
        draw_ladder(runtime, application);
        draw_night_clock(runtime, application);
    } else
        draw_habitat_title(runtime, application);
    draw_map(runtime, application, eye);
    draw_newcomers(runtime, application, eye, controls);
    if (shown)
        draw_overlay_legend(runtime, application, *shown, controls);
    if (!settings.visible()) {
        draw_see_row(runtime, application, controls);
        draw_zoom_bar(runtime, application, eye, controls);
    }
    if (const auto text = application.fire_feedback(); !text.empty()) {
        const float left = runtime.camera.viewport.x - kinetra::drawn_text_width(runtime, text) - 12;
        kinetra::draw_text(runtime, text, {left, top_right_line(application, runtime.camera.viewport, 0)}, 1,
                           flame_core);
    }
    draw_drought_countdown(runtime, application);
    if (application.frame_times)
        kinetra::draw_frame_times(runtime, runtime.pacer().frame_times(),
                                  frame_times_origin(application, runtime.camera.viewport));
    if (toolbar && !settings.visible() && !name_draft)
        draw_hand_toolbar(runtime, application, controls);
    if (controls) {
        controls->draw(runtime, runtime.theme());
        if (controls->shown())
            draw_tool_column(runtime, application, *controls);
    }
    if (application.statistics && !toolbar)
        draw_statistics(runtime, application, controls, census);
    if (menu.visible)
        menu.draw(runtime, application.debug_entries());
    if (on_top)
        on_top(runtime.camera);
    runtime.end();
}

namespace {
constexpr float line_reach = 3;

struct Overlays {
    std::vector<const Creature *> drawn;
    std::vector<const Creature *> listeners;
    std::optional<Vec2> at;
    float reach{};
    bool inspected{};
};

Overlays overlays_of(const Application &application, const kinetra::SceneCamera &eye, kinetra::Aabb floor,
                     const Creature *chosen) {
    const auto &world = application.world();
    const auto &settings = world.settings();
    const auto layers = shown_layers(application);
    Overlays overlays;
    overlays.reach = (1 + settings.sense.radii) * settings.creature_radius;
    const auto visible = floor.expanded({overlays.reach * size_range[1], overlays.reach * size_range[1]});
    if (creatures_shown(application, eye) && (layers.velocity || layers.senses || layers.goals)) {
        if (chosen && visible.overlaps({chosen->position, chosen->position}))
            overlays.drawn.push_back(chosen);
        for (const auto &creature : world.creatures())
            if (&creature != chosen && visible.overlaps({creature.position, creature.position}))
                overlays.drawn.push_back(&creature);
    }
    if (chosen) {
        overlays.at = application.drawn(*chosen).position;
        overlays.inspected = creatures_shown(application, eye) && (application.lab() || application.debug);
    }
    if (overlays.inspected) {
        for (const auto &creature : world.creatures())
            if (creature.heard_from == chosen->id)
                overlays.listeners.push_back(&creature);
    }
    return overlays;
}

bool is_flat(const kinetra::SceneCamera &eye) {
    return eye.view().mode == kinetra::ViewMode::flat;
}

template <class Visit>
void each_shown_tile(const OpenTerrain &terrain, TerrainLook &look, const kinetra::SceneCamera &eye,
                     kinetra::Aabb floor, Visit visit) {
    if (is_flat(eye))
        look.each_from_above(terrain, floor, visit);
    else
        look.each(terrain, floor, visit);
}

void explain_box(kinetra::ui::Frame &frame, kinetra::Aabb area, std::string_view card) {
    const std::array core{area.min, Vec2{area.max.x, area.min.y}, area.max, Vec2{area.min.x, area.max.y}};
    frame.explain_world(core, 0, card);
}

void explain_disc(kinetra::ui::Frame &frame, Vec2 center, float radius, std::string_view card) {
    const std::array core{center};
    frame.explain_world(core, radius, card);
}

void explain_ring(kinetra::ui::Frame &frame, const kinetra::SceneCamera &eye, Vec2 center, float radius,
                  float top, std::string_view card) {
    if (is_flat(eye)) {
        explain_disc(frame, center, radius, card);
        return;
    }
    constexpr int ring_parts = 24;
    const kinetra::Rotation part{kinetra::radians(360.f / ring_parts)};
    const float width = eye.camera().world_length(line_reach);
    Vec2 arm{radius, 0};
    for (int index = 0; index < ring_parts; ++index) {
        const Vec2 next = kinetra::rotated(arm, part);
        const std::array core{center + arm, center + next};
        frame.explain_world(core, width, {top, 0}, card);
        arm = next;
    }
}

void explain_discs(kinetra::ui::Frame &frame, const Application &application, const kinetra::SceneCamera &eye,
                   const Overlays &overlays, const Creature *chosen) {
    const auto &world = application.world();
    const auto &settings = world.settings();
    const auto disc = [&frame](Vec2 center, float radius, std::string_view card) {
        const std::array core{center};
        frame.explain_world(core, radius, card);
    };
    const auto layers = shown_layers(application);
    if (layers.senses)
        for (const auto *creature : overlays.drawn)
            disc(creature->position,
                 overlays.reach * creature->body.size * scale_of(*creature, settings).grown,
                 "evo.layer.senses");
    for (const auto *listener : overlays.listeners)
        explain_ring(frame, eye, listener->position, listener_ring * settings.creature_radius,
                     creature_rise(*listener, settings).top(), "evo.object.listener");
    if (chosen) {
        const float own = settings.creature_radius * chosen->body.size;
        if (overlays.inspected)
            disc(*overlays.at, own * scale_of(*chosen, settings).grown * (1 + settings.sense.radii),
                 "evo.object.reach");
        explain_ring(frame, eye, *overlays.at,
                     settings.creature_radius * shown_size(*chosen, settings) * 1.5f,
                     creature_rise(*chosen, settings).top(), "evo.object.selection");
    }
    if (layers.terrain && !world.open_terrain())
        for (const auto &rock : world.rocks())
            disc(rock.position, rock.radius + eye.camera().world_length(line_reach), "evo.layer.terrain");
}

void explain_lines(kinetra::ui::Frame &frame, const Application &application, const kinetra::SceneCamera &eye,
                   TerrainLook &look, kinetra::Aabb floor, const Overlays &overlays, const Creature *chosen) {
    const auto &world = application.world();
    const auto &settings = world.settings();
    const auto layers = shown_layers(application);
    const bool flat = is_flat(eye);
    const float width = eye.camera().world_length(line_reach);
    const auto segment = [&frame, width](Vec2 from, Vec2 to, std::string_view card) {
        const std::array core{from, to};
        frame.explain_world(core, width, card);
    };
    const auto segment_on = [&](const Creature &creature, Vec2 from, Vec2 to, std::string_view card) {
        if (flat) {
            segment(from, to, card);
            return;
        }
        const std::array core{from, to};
        frame.explain_world(core, width, {creature_rise(creature, settings).top(), 0}, card);
    };
    if (layers.terrain) {
        const auto outline = [&segment](kinetra::Aabb area) {
            const std::array corners{area.min, Vec2{area.max.x, area.min.y}, area.max,
                                     Vec2{area.min.x, area.max.y}};
            for (std::size_t corner = 0; corner < corners.size(); ++corner)
                segment(corners[corner], corners[(corner + 1) % corners.size()], "evo.layer.terrain");
        };
        if (const auto *terrain = world.open_terrain()) {
            each_shown_tile(*terrain, look, eye, floor, [&](const OpenTile &tile) { outline(tile.area); });
            if (world.has_regions())
                for (const auto &wall : region_walls(floor))
                    outline(wall);
        } else {
            for (const auto wall : world.walls())
                outline(wall);
        }
    }
    for (const auto *creature : overlays.drawn) {
        if (layers.goals)
            if (const auto goal = world.goal_of(*creature))
                segment(creature->position, *goal, "evo.layer.goals");
        if (layers.velocity) {
            const float own = overlays.reach * creature->body.size * scale_of(*creature, settings).grown;
            const auto arrow = kinetra::arrow_vector(
                creature->velocity, settings.max_speed * scale_of(creature->body).speed, own);
            segment_on(*creature, creature->position, creature->position + arrow, "evo.layer.velocity");
        }
    }
    const float ring = listener_ring * settings.creature_radius,
                arrow_length = listener_arrow * settings.creature_radius;
    for (const auto *listener : overlays.listeners) {
        segment(chosen->position, listener->position, "evo.object.listener");
        const auto direction = kinetra::normalized(listener->velocity);
        segment_on(*listener, listener->position + direction * ring,
                   listener->position + direction * (ring + arrow_length), "evo.object.listener");
    }
    if (creatures_shown(application, eye) && application.sees(SeeLayer::trails))
        each_walk(application, floor, [&](const Creature &, const std::vector<Vec2> &path) {
            for (std::size_t step = 1; step < path.size(); ++step)
                segment(path[step - 1], path[step], "evo.object.walk");
        });
    if (creatures_shown(application, eye) && application.sees(SeeLayer::family))
        each_family(application,
                    [&](Vec2 parent, Vec2 child, bool) { segment(parent, child, "evo.object.family"); });
    if (creatures_shown(application, eye))
        each_link(application, [&](Vec2 from, Vec2 to, const Link &link) {
            segment(from, to,
                    link.kind == LinkKind::family ? "evo.object.family"
                    : link.kind == LinkKind::bond ? "evo.object.bond"
                                                  : "evo.object.acquaintance");
        });
    if (chosen && overlays.inspected)
        if (const auto goal = world.goal_of(*chosen))
            segment(*overlays.at, *goal, "evo.object.goal");
    if (application.whole_brain()) {
        const auto state = brain_state(application.world(), *chosen);
        if (state.mind)
            if (const auto line = attention_line(world, *chosen, state.objects, state.thought.attention))
                segment(line->from, line->to, "evo.brain.attention");
    }
}

bool explains_lands(const Application &application, const kinetra::SceneCamera &eye) {
    return application.world().open_terrain() &&
           zoom_shares(eye.camera().pixels_per_unit).territory >= explained_share;
}

bool explains_rays(const kinetra::SceneCamera &eye) {
    return zoom_shares(eye.camera().pixels_per_unit).rays >= explained_share;
}

void explain_tribe_lands(kinetra::ui::Frame &frame, const Application &application,
                         const kinetra::SceneCamera &eye) {
    if (!explains_lands(application, eye))
        return;
    const auto view = visible_floor(eye);
    for (const auto &land : application.tribe_lands().tribes) {
        for (const auto &area : land.whole)
            if (area.overlaps(view))
                explain_box(frame, area, "evo.zoom.territory");
        for (const auto &piece : land.pieces)
            if (std::ranges::any_of(piece.outline(),
                                    [&](Vec2 corner) { return view.overlaps({corner, corner}); }))
                frame.explain_world(piece.outline(), 0, "evo.zoom.territory");
    }
}

void explain_camp_lights(kinetra::ui::Frame &frame, const Application &application,
                         const kinetra::SceneCamera &eye) {
    const auto &camera = eye.camera();
    if (!explains_lands(application, eye))
        return;
    for (const auto &light : camp_lights(application.world()))
        explain_disc(frame, light.at,
                     camera.world_length(light.burns ? fire_light_pixels : camp_light_pixels + line_reach),
                     "evo.zoom.camp_light");
}

void explain_rays(kinetra::ui::Frame &frame, const Application &application,
                  const kinetra::SceneCamera &eye) {
    if (!explains_rays(eye))
        return;
    if (const auto shown = creature_rays(application, eye))
        for (const auto &ray : shown->rays) {
            const std::array core{ray.from, ray.to};
            frame.explain_world(core, eye.camera().world_length(line_reach), "evo.zoom.rays");
        }
}

void explain_zoom_words(kinetra::ui::Frame &frame, const Application &application,
                        const kinetra::SceneCamera &eye) {
    if (explains_lands(application, eye))
        for (const auto &name : tribe_names(application, eye))
            frame.explain(rect_of(name.box), "evo.zoom.territory");
    if (!explains_rays(eye))
        return;
    if (const auto shown = creature_rays(application, eye))
        for (const auto &word : shown->words)
            frame.explain(rect_of(word.box), "evo.zoom.rays");
}

void explain_grass(kinetra::ui::Frame &frame, const World &world, const kinetra::SceneCamera &eye,
                   kinetra::Aabb floor) {
    for (const auto &blade : grass_blades(world, eye, floor)) {
        const std::array core{blade.from, blade.to};
        frame.explain_world(core, blade.width, "evo.object.grass");
    }
}

void explain_births_deaths(kinetra::ui::Frame &frame, const Application &application,
                           const kinetra::SceneCamera &eye, kinetra::Aabb floor) {
    const auto segment = [&](Vec2 from, Vec2 to, float half, std::string_view card) {
        const std::array core{from, to};
        frame.explain_world(core, half, card);
    };
    for (const auto &body : fallen_bodies(application, eye, floor)) {
        const auto card = body_card(body.carcass.cause, body.eaten_empty);
        frame.explain_world(body.core(), body.half_width, card);
        if (const auto &mark = body.mark) {
            const std::array box{mark->at({-1, -1}), mark->at({1, -1}), mark->at({1, 1}), mark->at({-1, 1})};
            frame.explain_world(box, 0, card);
        }
    }
    if (!creatures_shown(application, eye))
        return;
    for (const auto &child : young_children(application, floor)) {
        for (const auto &[from, linked] : child.parents)
            if (!linked && !application.sees(SeeLayer::family))
                segment(from, child.at, births_deaths_look::line_card, "evo.object.parent_line");
        if (!child.ring)
            continue;
        constexpr int ring_parts = 24;
        const kinetra::Rotation part{kinetra::radians(360.f / ring_parts)};
        Vec2 arm{births_deaths_look::ring_radius, 0};
        for (int index = 0; index < ring_parts; ++index) {
            const Vec2 next = kinetra::rotated(arm, part);
            segment(child.at + arm, child.at + next, births_deaths_look::line_card, "evo.object.birth_ring");
            arm = next;
        }
    }
}

void note_camp(const kinetra::ui::Frame &frame, std::vector<LiveObject> *live, std::size_t first,
               std::size_t camp) {
    if (live)
        for (auto entry = first; entry < frame.explained().entries().size(); ++entry)
            live->push_back({entry, true, static_cast<std::uint32_t>(camp)});
}

struct RoadUnder {
    bool everywhere{true}, somewhere{};
};

RoadUnder road_under(const Roads &roads, std::span<const Vec2> patch) {
    const float square = roads.settings().square;
    auto low = kinetra::grid_cell(patch.front(), square), high = low;
    for (const auto corner : patch.subspan(1)) {
        const auto [row, column] = kinetra::grid_cell(corner, square);
        low = {.row = std::min(low.row, row), .column = std::min(low.column, column)};
        high = {.row = std::max(high.row, row), .column = std::max(high.column, column)};
    }
    RoadUnder under;
    for (int row = low.row; row <= high.row; ++row)
        for (int column = low.column; column <= high.column; ++column) {
            const bool carries =
                roads.carries(kinetra::grid_cell_center({.row = row, .column = column}, square));
            under.everywhere = under.everywhere && carries;
            under.somewhere = under.somewhere || carries;
        }
    return under;
}

void explain_roads(kinetra::ui::Frame &frame, const Application &application, kinetra::Aabb floor) {
    constexpr int along = 4, across = 3;
    const auto *roads = application.world().roads();
    const auto &settings = application.world().settings().roads;
    const auto share = [](int at, int count) { return static_cast<float>(at) / static_cast<float>(count); };
    for (const auto &line : shown_roads(application, floor))
        for (const auto &part : line.parts) {
            const float wear = (part.from.wear + part.to.wear) / 2;
            const float half =
                (wear >= settings.road_from ? road_look::width(wear, settings) : road_look::trace_width) / 2;
            const float beyond = half / kinetra::distance(part.from.at, part.to.at);
            const float first = part.starts ? -beyond : 0, last = part.ends ? 1 + beyond : 1;
            const auto corner = [&](int step, int lane) {
                const float ahead = kinetra::lerp(first, last, share(step, along)),
                            aside = kinetra::lerp(-half, half, share(lane, across));
                return kinetra::lerp(part.from.at + part.from_side * aside, part.to.at + part.to_side * aside,
                                     ahead);
            };
            const auto patch = [&](int step, int lane, int steps, int lanes) {
                return std::array{corner(step, lane), corner(step + steps, lane),
                                  corner(step + steps, lane + lanes), corner(step, lane + lanes)};
            };
            const auto whole = patch(0, 0, along, across);
            const auto under = road_under(*roads, whole);
            frame.explain_world(whole, 0, under.everywhere ? "evo.object.road" : "evo.object.trace");
            if (under.everywhere || !under.somewhere)
                continue;
            for (int lane = 0; lane < across; ++lane)
                for (int step = 0; step < along;) {
                    int end = step;
                    while (end < along && road_under(*roads, patch(end, lane, 1, 1)).everywhere)
                        ++end;
                    if (end > step)
                        frame.explain_world(patch(step, lane, end - step, 1), 0, "evo.object.road");
                    step = end + 1;
                }
        }
}

void explain_camp_grounds(kinetra::ui::Frame &frame, const Application &application, kinetra::Aabb floor,
                          std::vector<LiveObject> *live) {
    const auto &world = application.world();
    const auto &settings = world.settings();
    for (std::size_t index = 0; index < world.camps().size(); ++index)
        if (const auto &camp = world.camps()[index]; camp.kiln && camp.kiln->working) {
            const auto first = frame.explained().entries().size();
            explain_disc(frame, camp.kiln->center, settings.smoke_reach, "evo.camp.smoke");
            note_camp(frame, live, first, index);
        }
    for (std::size_t index = 0; index < world.camps().size(); ++index)
        if (const auto &camp = world.camps()[index]; camp.fire) {
            const auto first = frame.explained().entries().size();
            explain_disc(frame, camp.center, settings.fire_glow, "evo.camp.glow");
            note_camp(frame, live, first, index);
        }
    explain_roads(frame, application, floor);
    for (std::size_t index = 0; index < world.camps().size(); ++index) {
        const auto &camp = world.camps()[index];
        const auto first = frame.explained().entries().size();
        explain_disc(frame, camp.center, settings.camp_radius, "evo.camp.ground");
        for (std::size_t hut = 0; hut < camp.hut_count; ++hut)
            explain_disc(frame, camp.huts[hut], settings.hut_shelter, "evo.camp.shelter");
        if (camp.field)
            explain_disc(frame, camp.field->center, settings.field_radius, "evo.camp.field");
        note_camp(frame, live, first, index);
    }
}

void explain_camps(kinetra::ui::Frame &frame, const World &world, std::vector<LiveObject> *live) {
    const auto &settings = world.settings();
    const float unit = settings.creature_radius;
    const auto centered = [](Vec2 center, Vec2 half) { return kinetra::Aabb{center - half, center + half}; };
    for (std::size_t index = 0; index < world.camps().size(); ++index) {
        const auto &camp = world.camps()[index];
        const auto first = frame.explained().entries().size();
        if (const auto pile = pile_box(camp, settings))
            explain_box(frame, *pile, "evo.camp.pile");
        if (camp.hearth)
            explain_disc(frame, camp.center, (parts::hearth_ring + parts::hearth_stone) * unit,
                         "evo.camp.hearth");
        if (camp.fire)
            explain_disc(frame, camp.center, parts::flame * unit, "evo.camp.fire");
        for (std::size_t hut = 0; hut < camp.hut_count; ++hut) {
            const auto at = camp.huts[hut];
            const float top = parts::roof_rise + parts::hut_roof.y;
            explain_box(frame,
                        {at - Vec2{parts::hut_roof.x, parts::hut_walls.y} * unit,
                         at + Vec2{parts::hut_roof.x, top} * unit},
                        "evo.camp.hut");
        }
        if (camp.kiln)
            explain_box(frame, centered(camp.kiln->center, parts::kiln * unit), "evo.camp.kiln");
        if (camp.mine)
            explain_box(frame, centered(camp.mine->center, parts::mine * unit), "evo.camp.mine");
        if (camp.store)
            explain_box(frame, store_box(*camp.store, settings), "evo.camp.store");
        if (const auto engine = engine_center(camp, settings))
            explain_box(frame, centered(*engine, parts::engine * unit), "evo.camp.engine");
        for (int cart = 0; cart < camp.carts; ++cart)
            explain_disc(frame, cart_center(camp, settings, cart), (parts::wheels + parts::wheel) * unit,
                         "evo.camp.cart");
        note_camp(frame, live, first, index);
    }
}

void explain_carried(kinetra::ui::Frame &frame, const Application &application, const Creature &creature,
                     float radius, float core) {
    const auto pose = application.drawn(creature);
    if ((creature.know_how & static_cast<std::uint8_t>(Craft::fire)) != 0 || creature.cart) {
        const auto spine = body_spine(pose, core, radius, application.gait_phase(creature.id).value_or(0));
        const auto [back, behind] = back_of(spine, core, pose.facing);
        if ((creature.know_how & static_cast<std::uint8_t>(Craft::fire)) != 0)
            explain_disc(frame, back + behind * (radius * parts::spark_behind), radius * parts::spark,
                         "evo.object.spark");
        if (creature.cart)
            explain_disc(frame, back + behind * (parts::cart_behind * radius),
                         (parts::wheels + parts::wheel) * radius, "evo.camp.cart");
    }
    const auto above = pose.position + Vec2{0, parts::carried_above * radius};
    if (creature.crafting.materials != Materials::empty)
        explain_box(frame, {above - parts::carried * radius, above + parts::carried * radius},
                    "evo.object.carried");
    const int load = creature.carried[0] + creature.carried[1];
    if (load > 0) {
        const auto first = above - Vec2{parts::load_start * radius, 0};
        const std::array line{first,
                              first + Vec2{parts::load_step * radius * static_cast<float>(load - 1), 0}};
        frame.explain_world(line, parts::load_reach * radius, "evo.object.load");
    }
}

constexpr std::array<std::string_view, sense_groups.size()> sense_group_cards{
    "evo.brain.goal",  "evo.brain.speed",   "evo.brain.hunger", "evo.brain.neighbors",
    "evo.brain.rocks", "evo.brain.hunters", "evo.brain.hear"};

void explain_brain(kinetra::ui::Frame &frame, const Application &application, const Creature &creature,
                   Vec2 viewport, bool naming) {
    const auto &world = application.world();
    const float lowered = brain_lowered(application, viewport);
    const auto panel = brain_panel(viewport, lowered);
    const auto corner = panel.bounds.min;
    const auto text = [&frame](Vec2 at, std::string_view line, std::string_view card) {
        frame.explain({at, {kinetra::text_width(line), 8}}, card);
    };
    frame.explain(rect_of(panel.bounds), "evo.brain.panel");
    text(corner + Vec2{brain_pad, 8}, brain_title(creature), "evo.brain.title");
    frame.explain(rect_of(panel.camera_button), "evo.brain.camera");
    if (const auto heard = heard_by(creature, listeners_of(world, creature)); !heard.empty())
        text({panel.camera_button.max.x + 12, panel.camera_button.min.y + 6}, heard, "evo.brain.heard_by");
    frame.explain(rect_of(panel.name_button), "evo.brain.name");
    if (naming)
        text(panel.name_button.min + Vec2{0, 22}, naming_keys, "evo.brain.naming");

    const auto rows = brain_rows(viewport, lowered);
    constexpr float half_row = brain_row / 2, half_node = brain_node / 2;
    const float last_row = rows.sense_at(senses::count - 1).y + half_row;
    frame.explain(
        {{rows.sense_x + half_node + 2, rows.first - half_row},
         {rows.action_x - half_node - rows.sense_x - half_node - 4, last_row - rows.first + half_row}},
        "evo.brain.weights");
    for (std::size_t group = 0; group < sense_groups.size(); ++group)
        frame.explain({{corner.x + brain_pad - 2, rows.sense_at(sense_groups[group].first).y - half_row},
                       {rows.sense_x + half_node + 2 - corner.x - brain_pad,
                        brain_row * static_cast<float>(sense_groups[group].count)}},
                      sense_group_cards[group]);
    const auto top = brain_unit(viewport, 0, lowered),
               bottom = brain_unit(viewport, hidden_count - 1, lowered);
    frame.explain(
        {{top.x - 32, top.y - half_node - 2}, {32 + brain_node + 4, bottom.y - top.y + brain_node + 4}},
        "evo.brain.hidden");
    constexpr std::array<std::string_view, output_count> action_cards{"evo.brain.forward", "evo.brain.left",
                                                                      "evo.brain.call"};
    for (std::size_t o = 0; o < output_count; ++o) {
        const float width = std::max(brain_node, kinetra::text_width(action_names[o]));
        const auto at = rows.actions[o];
        frame.explain({{at.x - width / 2, at.y - half_node}, {width, half_node + 17}}, action_cards[o]);
    }
    if (creature.learned.kind() == BrainKind::mind)
        frame.explain(rect_of(attention_panel(viewport, lowered)), "evo.brain.attention");
    if (const auto surprise = surprise_text(world, creature); !surprise.empty())
        text(rows.actions[2] + Vec2{-24, 24}, surprise, "evo.brain.surprise");
}
}

PlayAction tool_action(HandTool tool) {
    switch (tool) {
    case HandTool::food:
        break;
    case HandTool::wood:
        return PlayAction::wood;
    case HandTool::fire:
        return PlayAction::fire;
    case HandTool::stone:
        return PlayAction::stone;
    case HandTool::drought:
        return PlayAction::drought;
    case HandTool::hunters:
        return PlayAction::hunters;
    }
    return PlayAction::food;
}

const kinetra::Bindings<PlayAction> &bindings() {
    static const kinetra::Bindings<PlayAction> evo = [] {
        using kinetra::Key;
        kinetra::Bindings<PlayAction> result;
        result.move = {};
        result.pan = {};
        result.point = {};
        result.drag = {{}, {kinetra::MouseButton::left}};
        for (std::size_t index = 0; index < hand_tools.size(); ++index)
            result[tool_action(hand_tools[index])] = {{{tool_keys[index]}}, {}};
        result[PlayAction::next_cluster] = {{{Key::g}}, {}};
        result[PlayAction::cinema] = {{{Key::c}}, {}};
        return result;
    }();
    return evo;
}

HandControls touch_controls() {
    return {};
}

kinetra::ui::Rect stats_button(bool debug, kinetra::GifButton gif) {
    using Overlay = kinetra::SettingsOverlay;
    const auto debug_cell = Overlay::debug_cell(gif);
    const float left = debug ? debug_cell.right() : debug_cell.left();
    return {{left + Overlay::toolbar_inset, Overlay::toolbar_inset},
            {stats_button_width - 2 * Overlay::toolbar_inset,
             Overlay::toolbar_height - 2 * Overlay::toolbar_inset}};
}

kinetra::ui::Rect stats_button(const Application &application) {
    return stats_button(application.debug,
                        application.gif_button ? kinetra::GifButton::shown : kinetra::GifButton::hidden);
}

namespace {
constexpr float least_thumb_room = 130, least_beside_brain = 280;

std::optional<kinetra::ui::Rect> brain_area(const Application &application, Vec2 viewport) {
    const auto *creature = application.whole_brain();
    if (!creature)
        return std::nullopt;
    const float lowered = brain_lowered(application, viewport);
    auto area = brain_panel(viewport, lowered).bounds;
    if (creature->learned.kind() == BrainKind::mind)
        area = area.merged(attention_panel(viewport, lowered));
    return rect_of(area);
}

void place_details(StatisticsSheet &sheet, const Application &application, Vec2 viewport,
                   const kinetra::ui::Theme &theme, float side, float bottom, float ceiling) {
    const auto &world = application.world();
    const float scale = kinetra::DebugMenu::scale(viewport), margin = kinetra::hud::margin;
    const auto brain = attention_panel(viewport, brain_lowered(application, viewport));
    const auto on_brain = [&](float top, float edge) {
        return application.whole_brain() && top < brain.max.y + margin && edge > brain.min.x;
    };
    float left = side;
    auto census = census_layout(census_panel(application), theme, scale, {side, bottom});
    if (census.bounds.top() >= ceiling && census.bounds.right() + side <= viewport.x &&
        !on_brain(census.bounds.top(), census.bounds.right())) {
        left = census.bounds.right() + margin;
        sheet.census = std::move(census);
    }
    float right = viewport.x - side;
    const std::size_t of_world = world.settings().settling ? world.chronicle().size() : 0;
    const auto place_feed = [&] {
        const auto entries = world.chronicle().size() + application.births_deaths().told().size();
        const auto fewest = std::clamp<std::size_t>(of_world, 1, feed_length);
        for (auto rows = std::min(feed_length, entries); rows >= fewest && !sheet.chronicle; --rows) {
            auto feed = feed_layout(rows, theme, scale, {right, bottom});
            if (feed.bounds.top() >= ceiling && feed.bounds.left() >= left &&
                !on_brain(feed.bounds.top(), feed.bounds.right())) {
                right = feed.bounds.left() - margin;
                sheet.chronicle = std::move(feed);
            }
        }
    };
    if (of_world > 0)
        place_feed();
    const float flows_top = bottom - flows_panel_size.y, flows_right = left + flows_panel_size.x;
    if (world.plants() && flows_top >= ceiling && flows_right <= right && !on_brain(flows_top, flows_right))
        sheet.flows = flows_panel({left, bottom});
    if (of_world == 0 && !application.births_deaths().told().empty()) {
        if (sheet.flows)
            left = flows_right + margin;
        place_feed();
    }
}

float details_top(const StatisticsSheet &sheet, float bottom) {
    if (sheet.census)
        bottom = std::min(bottom, sheet.census->bounds.top());
    if (sheet.chronicle)
        bottom = std::min(bottom, sheet.chronicle->bounds.top());
    if (sheet.flows)
        bottom = std::min(bottom, sheet.flows->bounds.min.y);
    return bottom;
}
}

std::optional<StatisticsSheet> statistics_sheet(const Application &application, Vec2 viewport,
                                                const HandControls *controls,
                                                const kinetra::ui::Theme &theme) {
    if (!application.statistics)
        return std::nullopt;
    const float scale = kinetra::DebugMenu::scale(viewport);
    const float padding = theme.metrics.padding * scale, bar = theme.metrics.row_height * scale,
                margin = kinetra::hud::margin;
    const bool phone = touch_shown(controls);
    const bool lifts_thumbs = application.lab() && phone;
    float ceiling = chrome_bottom(application, viewport) + margin + (lifts_thumbs ? least_thumb_room : 0);
    if (phone && application.debug)
        ceiling = std::max(ceiling, std::min(map_clear_top(application, theme, viewport) + bar + padding,
                                             viewport.y * lowest_debug_ceiling));
    const float side = (phone ? 1.5f : 2.f) * padding, inside = bar + 2 * padding;
    StatisticsSheet sheet;
    const auto brain = brain_area(application, viewport);
    const float whole = viewport.x - 2 * side;
    const float beside = brain && brain->left() - margin - side >= least_beside_brain
                             ? std::min(whole, brain->left() - margin - side)
                             : whole;
    const auto width_beside = [&](float upper, float lower) {
        return brain && upper < brain->bottom() + margin && lower > brain->top() - margin ? beside : whole;
    };
    const auto strip_at = [&](float bottom, float width) {
        const float room = std::min(std::max(least_strip_room, viewport.y * strip_share),
                                    (viewport.y - ceiling - inside) / 3);
        return fitted_strip(statistics_rows(application, theme), theme, {side, bottom}, width, room, scale);
    };
    const float strip_height = application.debug ? strip_at(0, beside).layout.panel.size.y + padding : 0;
    const float highest = ceiling + bar + padding + strip_height, foot = viewport.y - padding;
    const auto picture_in = [&](float width, float upper) {
        return statistics_picture(application, theme,
                                  {{side, std::min(upper, viewport.y)}, {width, std::max(0.f, foot - upper)}},
                                  scale, viewport.y * statistics_sheet_share - inside);
    };
    sheet.picture = picture_in(whole, highest);
    if (const auto placed = sheet.picture.bounds; width_beside(placed.top(), placed.bottom()) < whole)
        sheet.picture = picture_in(beside, placed.top());
    float content = sheet.picture.bounds.top();
    if (application.debug) {
        sheet.strip = strip_at(content - padding, width_beside(content - strip_height, content));
        content = sheet.strip->layout.panel.top();
        if (!phone) {
            const float clear = std::max(ceiling, map_clear_top(application, theme, viewport));
            place_details(sheet, application, viewport, theme, side, content - padding,
                          clear + bar + padding);
            content = details_top(sheet, content);
        }
    }
    const float top = std::min(std::max(ceiling, content - bar - padding), viewport.y);
    sheet.bounds = {{0, top}, {viewport.x, viewport.y - top}};
    const kinetra::Input none{};
    kinetra::ui::FrameState state;
    kinetra::ui::Frame frame(none, theme, scale, state);
    const float title = width_beside(top, top + bar) < whole ? side + beside : viewport.x;
    sheet.close = kinetra::ui::title_button_rect(frame, {sheet.bounds.corner, {title, bar}}, 0);
    return sheet;
}

HandToolbar placed_hand(const Application &application, Vec2 viewport, const HandControls *controls,
                        const kinetra::ui::Theme &theme) {
    return placed_hand(application, viewport, controls, theme,
                       statistics_sheet(application, viewport, controls, theme));
}

HandToolbar placed_hand(const Application &application, Vec2 viewport, const HandControls *controls,
                        const kinetra::ui::Theme &theme, const std::optional<StatisticsSheet> &sheet) {
    constexpr float margin = HandToolbar::margin;
    const float ceiling = chrome_bottom(application, viewport) + margin;
    const auto see = see_row(application, viewport, controls, sheet);
    const float left = see && !see->strip ? see->bounds.right() : margin;
    const auto map = map_layout(application, theme, viewport);
    const float floor = sheet ? sheet->bounds.top() : viewport.y;
    const auto placed = [&](Vec2 far) {
        const auto on_sheet = [&](const HandToolbar &toolbar) {
            return sheet && toolbar.bounds().max.y > floor;
        };
        const auto on_map = [&](const HandToolbar &toolbar) {
            return map && toolbar.corner.x < map->bounds.right() && toolbar.corner.y < map->bounds.bottom();
        };
        Vec2 near{left, ceiling};
        auto toolbar = hand_toolbar(near, far, application.lab());
        for (int obstacle = 0; obstacle < 2; ++obstacle) {
            if (on_sheet(toolbar)) {
                far.x = std::min(far.x, sheet->close.left());
                toolbar = hand_toolbar(near, far, application.lab());
            }
            if (on_map(toolbar)) {
                near.x = std::max(left, map->bounds.right() + margin);
                toolbar = hand_toolbar(near, far, application.lab());
            }
        }
        return toolbar;
    };
    const auto corner = placed({viewport.x, floor});
    const auto area = brain_area(application, viewport);
    if (!area)
        return corner;
    const kinetra::Aabb brain{area->corner, area->corner + area->size};
    if (!corner.bounds().overlaps(brain))
        return corner;
    const auto beside = placed({brain.min.x, floor});
    if (!beside.bounds().overlaps(brain))
        return beside;
    return placed({viewport.x, std::min(floor, brain.min.y)});
}

StatisticsPress press_statistics(const Application &application, const kinetra::Input &input, Vec2 viewport,
                                 const HandControls *controls, const kinetra::ui::Theme &theme) {
    const auto actions = kinetra::ui_actions(input);
    StatisticsPress press;
    if (!actions.point.started)
        return press;
    const auto at = actions.point.position;
    const float minimum = kinetra::ui::touch_minimum(actions.device, input.density);
    const auto sheet = statistics_sheet(application, viewport, controls, theme);
    press.toggle =
        bar_button_at(application, at, minimum, viewport, controls, theme) == BarButton::statistics;
    if (sheet && !press.toggle)
        press.toggle = kinetra::ui::touch_hit(std::array{sheet->close}, at, minimum).has_value();
    press.taken = press.toggle || (sheet && sheet->bounds.contains(at));
    return press;
}

float feed_alpha(float age, const kinetra::ui::Motion &motion) {
    const float fade = feed_fade_seconds * motion.transition_scale;
    if (!(fade > 0) || age <= feed_hold_seconds)
        return 1;
    const float share = std::min(1.f, (age - feed_hold_seconds) / fade);
    return 1 - share * (1 - feed_faintest);
}

std::string_view event_card(EventKind kind) {
    switch (kind) {
    case EventKind::camp_founded:
        return "evo.chronicle.camp_founded";
    case EventKind::craft_found:
        return "evo.chronicle.craft_found";
    case EventKind::fire_lit:
        return "evo.chronicle.fire_lit";
    case EventKind::fire_out:
        return "evo.chronicle.fire_out";
    case EventKind::built:
        return "evo.chronicle.built";
    case EventKind::camp_left:
        return "evo.chronicle.camp_left";
    case EventKind::night_lit:
        return "evo.chronicle.night_lit";
    case EventKind::night_dark:
        return "evo.chronicle.night_dark";
    case EventKind::died_in_night:
        return "evo.chronicle.died_in_night";
    case EventKind::crossed:
        return "evo.chronicle.crossed";
    case EventKind::reached:
        return "evo.chronicle.reached";
    case EventKind::store_built:
        return "evo.chronicle.store_built";
    }
    return "evo.hud.chronicle";
}

namespace {
std::string crafts_in_words(std::uint8_t known, std::string_view none) {
    std::string words;
    for (std::size_t rung = 0; rung < craft_count; ++rung)
        if ((known & static_cast<std::uint8_t>(ladder[rung])) != 0)
            words += (words.empty() ? "" : ", ") + std::string(craft_words(ladder[rung]));
    return words.empty() ? std::string(none) : words;
}
}

std::vector<FeedEntry> chronicle_feed(std::span<const Event> chronicle, float now, float tick_seconds,
                                      const kinetra::ui::Motion &motion) {
    std::vector<FeedEntry> feed;
    const std::size_t shown = std::min(feed_length, chronicle.size());
    for (std::size_t index = chronicle.size(); index-- > chronicle.size() - shown;) {
        const auto &event = chronicle[index];
        std::string words;
        switch (event.kind) {
        case EventKind::camp_founded:
            words = "founded a camp";
            break;
        case EventKind::craft_found:
            words = "found " + std::string(craft_words(event.craft));
            break;
        case EventKind::fire_lit:
            words = "lit a fire";
            break;
        case EventKind::fire_out:
            words = "lost a fire";
            break;
        case EventKind::built: {
            const auto built = built_words(event.craft);
            words =
                std::string(built.verb) + " " + std::string(built.article) + " " + std::string(built.thing);
            break;
        }
        case EventKind::camp_left:
            words = "left a camp";
            break;
        case EventKind::night_lit:
            words = "kept a fire as night fell";
            break;
        case EventKind::night_dark:
            words = "had no fire as night fell: hunters come";
            break;
        case EventKind::crossed:
            words = "brought stone across the river";
            break;
        case EventKind::reached:
            words = "reached the " + std::string(region_name(event.region));
            break;
        case EventKind::store_built:
            words = "raised a store";
            break;
        case EventKind::died_in_night:
            words = "died out in the night: no fire kept the hunters off";
            break;
        }
        const float seconds =
            static_cast<float>(static_cast<double>(event.tick) * static_cast<double>(tick_seconds));
        feed.push_back({.seconds = seconds,
                        .alpha = feed_alpha(now - seconds, motion),
                        .tribe = event.tribe,
                        .words = std::move(words),
                        .card = event_card(event.kind),
                        .discovery = event.kind == EventKind::craft_found});
    }
    return feed;
}

std::string life_words(const LifeEvent &event) {
    if (event.death)
        return *event.death == Cause::starved ? "starved"
               : *event.death == Cause::aged  ? "died of old age"
                                              : "was caught by a hunter";
    if (event.children > 1)
        return "has had " + std::to_string(event.children) + " children";
    return "had a child" + (event.child.empty() ? std::string() : ", " + written_name(event.child));
}

std::vector<FeedEntry> chronicle_feed(const Application &application, const kinetra::ui::Motion &motion) {
    const auto &world = application.world();
    const auto now = static_cast<float>(world.seconds());
    const auto tick_seconds = static_cast<double>(world.settings().tick_seconds);
    auto feed = chronicle_feed(world.chronicle(), now, world.settings().tick_seconds, motion);
    for (const auto &event : application.births_deaths().told()) {
        const auto seconds = static_cast<float>(static_cast<double>(event.tick) * tick_seconds);
        const auto after =
            std::ranges::find_if(feed, [&](const FeedEntry &entry) { return entry.seconds <= seconds; });
        feed.insert(after, {.seconds = seconds,
                            .alpha = feed_alpha(now - seconds, motion),
                            .tribe = event.tribe,
                            .teller = written_name(event.name),
                            .words = life_words(event),
                            .card = event.death ? "evo.chronicle.named_death" : "evo.chronicle.named_birth"});
    }
    if (feed.size() > feed_length)
        feed.resize(feed_length);
    return feed;
}

std::string night_clock_text(const World::NightClock &clock) {
    const int left = clock.seconds_left;
    return (clock.night ? "NIGHT " : "DAY ") + std::to_string(clock.count) +
           (clock.night ? "  DAWN IN " : "  NIGHT IN ") + std::to_string(left / 60) + ":" +
           (left % 60 < 10 ? "0" : "") + std::to_string(left % 60);
}

kinetra::Aabb night_clock_rect(const Application &application, Vec2 viewport, std::string_view text) {
    const auto chips = top_bar(application, viewport).chips;
    const float width = kinetra::text_width(text);
    const float center = chips.empty() ? viewport.x / 2 : (chips.front().min.x + chips.back().max.x) / 2;
    const float top = chrome_bottom(application, viewport) + 3;
    return {{center - width / 2, top}, {center + width / 2, top + 8}};
}

float clock_bottom(const Application &application, Vec2 viewport) {
    const auto clock = application.world().night_clock();
    return application.one_line() && clock
               ? night_clock_rect(application, viewport, night_clock_text(*clock)).max.y
               : chrome_bottom(application, viewport);
}

float top_right_bottom(const Application &application, Vec2 viewport) {
    const int lines =
        (application.fire_feedback().empty() ? 0 : 1) + (application.drought_countdown().empty() ? 0 : 1);
    if (lines == 0 && !application.frame_times)
        return 0;
    return top_right_line(application, viewport, lines);
}

std::string feed_time(float seconds) {
    char text[32];
    std::snprintf(text, sizeof text, "%.0f s", static_cast<double>(seconds));
    return text;
}

FeedLayout feed_layout(std::size_t entries, const kinetra::ui::Theme &theme, float scale, Vec2 bottom_right) {
    const auto &metrics = theme.metrics;
    const float row = metrics.row_height * scale, gap = metrics.gap * scale, pad = metrics.padding * scale;
    const auto rows = static_cast<float>(entries);
    const float height = row + 2 * pad + rows * row + std::max(0.f, rows - 1) * gap;
    const float width = feed_width * scale, right = bottom_right.x, bottom = bottom_right.y;
    FeedLayout layout;
    layout.bounds = {{right - width, bottom - height}, {width, height}};
    float top = bottom - height + row + pad;
    for (std::size_t index = 0; index < entries; ++index, top += row + gap)
        layout.rows.push_back({{right - width + pad, top}, {width - 2 * pad, row}});
    return layout;
}

std::string live_values(const Application &application, const LiveObject &object) {
    const auto &world = application.world();
    const auto &rules = world.settings();
    char line[160];
    if (object.camp) {
        if (object.object >= world.camps().size())
            return {};
        const auto &camp = world.camps()[object.object];
        const char *fire = camp.fire ? "fire burns" : camp.hearth ? "hearth cold" : "no hearth yet";
        std::snprintf(line, sizeof line, "Camp of %s: %s. Store: %d wood, %d stone",
                      tribe_origin(world, camp.tribe).c_str(), fire,
                      camp.stock[static_cast<std::size_t>(Material::wood)],
                      camp.stock[static_cast<std::size_t>(Material::stone)]);
        std::string text = line;
        if (camp.kiln || camp.metal > 0)
            text += ", " + std::to_string(camp.metal) + " metal";
        return text + " pieces. Crafts made here: " + crafts_in_words(camp.shows, "none yet") + ".";
    }
    const auto creature = std::ranges::find_if(
        world.creatures(), [&object](const Creature &one) { return one.id == object.object; });
    if (creature == world.creatures().end())
        return {};
    std::string text;
    if (const auto name = application.name_of(creature->id); !name.empty())
        text = std::string(name) + ", ";
    std::snprintf(line, sizeof line, "%s of %s, generation %u. Age %.0f of %.0f s, energy %.1f of %.1f",
                  creature->role == Role::hunter ? "Hunter" : "Grazer",
                  tribe_origin(world, creature->tribe).c_str(), creature->generation,
                  static_cast<double>(creature->age), static_cast<double>(rules.lifespan),
                  static_cast<double>(creature->energy), static_cast<double>(most_energy(*creature, rules)));
    text += line;
    const int wood = creature->carried[static_cast<std::size_t>(Material::wood)],
              stone = creature->carried[static_cast<std::size_t>(Material::stone)];
    std::string carries;
    if (wood > 0)
        carries = std::to_string(wood) + " wood";
    if (stone > 0)
        carries += (carries.empty() ? "" : ", ") + std::to_string(stone) + " stone";
    if (creature->cart)
        carries += (carries.empty() ? "" : ", ") + std::string("a cart");
    text += ". Carries " + (carries.empty() ? std::string("nothing") : carries);
    if (rules.settling)
        text += ". Knows " + crafts_in_words(creature->know_how, "no craft");
    return text + ".";
}

namespace {
void explain_details(kinetra::ui::Frame &frame, const Application &application,
                     const StatisticsSheet &sheet) {
    if (const auto &census = sheet.census) {
        frame.explain(census->bounds, "evo.hud.census");
        for (std::size_t row = 0; row < census->bars.size(); ++row) {
            frame.explain(census->swatches[row], "evo.hud.tribe");
            frame.explain(census->bars[row], "evo.hud.tribe");
            for (const auto &rung : census->crafts[row])
                frame.explain(rung, "evo.hud.crafts");
        }
        if (census->hunters) {
            frame.explain(*census->hunters_swatch, "evo.hud.hunters");
            frame.explain(*census->hunters, "evo.hud.hunters");
        }
        for (std::size_t row = 0; row < census->rates.size(); ++row)
            frame.explain(census->rates[row], census_rate_cards[row]);
    }
    if (sheet.flows)
        frame.explain(rect_of(sheet.flows->bounds), "evo.hud.flows");
    if (sheet.chronicle) {
        const auto feed = chronicle_feed(application, frame.theme().motion);
        frame.explain(sheet.chronicle->bounds, "evo.hud.chronicle");
        for (std::size_t index = 0; index < std::min(feed.size(), sheet.chronicle->rows.size()); ++index)
            frame.explain(sheet.chronicle->rows[index], feed[index].card);
    }
}
}

void explain_screen(kinetra::ui::Frame &frame, Application &application,
                    const kinetra::SettingsOverlay &settings, const kinetra::DebugMenu &menu,
                    const kinetra::SceneCamera &eye, TerrainLook &look, bool naming,
                    std::vector<LiveObject> *live, const HandControls *controls, const Caption *caption) {
    const auto &world = application.world();
    const auto &rules = world.settings();
    const auto &camera = eye.camera();
    const auto viewport = camera.viewport;
    const bool flat = is_flat(eye);
    const auto floor = visible_floor(eye, flat ? 0 : tallest_solid(rules));
    const auto box = [&frame](kinetra::Aabb area, std::string_view card) {
        const std::array core{area.min, Vec2{area.max.x, area.min.y}, area.max, Vec2{area.min.x, area.max.y}};
        frame.explain_world(core, 0, card);
    };
    const auto circle = [&frame](Vec2 center, float radius, std::string_view card) {
        const std::array core{center};
        frame.explain_world(core, radius, card);
    };
    const auto land = world.open_terrain() ? floor : world.bounds();
    box(land, world_card(rules));
    if (application.sees(SeeLayer::ground))
        box(land, "evo.overlay.ground");
    if (const auto *terrain = world.open_terrain())
        each_shown_tile(*terrain, look, eye, floor, [&](const OpenTile &tile) {
            if (tile.shaded)
                box(tile.area, "evo.object.square");
        });
    if (const auto beyond = world.beyond_rift())
        box(*beyond, "evo.object.rift_beyond");
    for (const auto &patch : world.patches())
        circle(patch.center, rules.patch_radius, "evo.object.patch");
    explain_grass(frame, world, eye, floor);
    if (overlays_shown(application)) {
        const auto shown = overlay_view(application, visible_floor(eye));
        const auto cells = [&box](const Grid &grid, std::string_view card) {
            const Vec2 half{grid.cell_size() / 2, grid.cell_size() / 2};
            for (std::size_t index = 0; index < grid.size(); ++index)
                if (grid.values()[index] > 0) {
                    const auto center = grid.center(grid.cell(index));
                    box({center - half, center + half}, card);
                }
        };
        if (shown.territory)
            cells(shown.territory->freshness, "evo.overlay.territory");
        if (shown.food)
            cells(*shown.food, "evo.overlay.food");
        if (shown.density)
            cells(*shown.density, "evo.overlay.density");
        if (shown.light)
            cells(*shown.light, "evo.overlay.light");
        if (shown.smoke)
            cells(*shown.smoke, "evo.overlay.smoke");
        if (creatures_shown(application, eye) && !shown.calls.empty()) {
            std::unordered_map<std::uint32_t, Vec2> drawn;
            for (const auto &creature : world.creatures())
                drawn.emplace(creature.id, application.drawn(creature).position);
            for (const auto &call : shown.calls) {
                const std::array core{drawn.at(call.listener_id), drawn.at(call.caller_id)};
                frame.explain_world(core, line_reach / camera.pixels_per_unit, "evo.overlay.hearing");
            }
        }
    }
    const auto *chosen = application.inspected(), *whole = application.whole_brain();
    const bool of_line = application.one_line();
    const auto overlays = overlays_of(application, eye, floor, chosen);
    explain_discs(frame, application, eye, overlays, chosen);
    if (const auto gate = world.rift_gate(); gate && flat)
        box(*gate, "evo.object.rift_gate");
    explain_tribe_lands(frame, application, eye);
    explain_camp_lights(frame, application, eye);
    explain_rays(frame, application, eye);
    explain_camp_grounds(frame, application, floor, live);
    if (flat) {
        for (const auto &rock : world.rocks())
            circle(rock.position, rock.radius, "evo.object.rock");
        if (const auto *terrain = world.open_terrain())
            look.each_from_above(*terrain, floor, [&](const OpenTile &tile) {
                if (tile.rock.radius > 0)
                    circle(tile.rock.position, tile.rock.radius, "evo.object.rock");
            });
    }
    if (flat || world.river())
        for (const auto &wall : world.walls())
            box(wall, world.river() ? "evo.object.river" : "evo.object.wall");
    if (world.has_regions()) {
        if (flat)
            for (const auto &wall : region_stone_walls(floor))
                box(wall, "evo.object.wall");
        for (const auto &water : region_water(floor))
            box(water, "evo.object.river");
    }
    if (const auto *river = world.river())
        for (const auto ford : fords) {
            const auto slot = static_cast<std::size_t>(ford);
            box({{river->near_x, river->ford_low[slot]}, {river->far_x, river->ford_high[slot]}},
                ford == Ford::narrow ? "evo.object.narrow_ford" : "evo.object.wide_ford");
        }
    explain_births_deaths(frame, application, eye, floor);
    if (flat) {
        for (const auto piece : world.food())
            circle(piece, rules.food_radius, "evo.object.food");
        for (const auto stone : world.stones())
            circle(stone, 0.4f * rules.creature_radius, "evo.object.stone");
    }
    if (const auto sites = world.work_sites())
        for (const auto site : *sites)
            circle(site, 1.2f * rules.creature_radius, "evo.object.work_site");
    if (flat) {
        for (const auto &piece : world.materials())
            if (piece.kind == Material::wood)
                box({piece.position - parts::loose_wood * rules.creature_radius,
                     piece.position + parts::loose_wood * rules.creature_radius},
                    "evo.object.wood");
            else
                box({piece.position - parts::loose_stone * rules.creature_radius,
                     piece.position + parts::loose_stone * rules.creature_radius},
                    "evo.object.cobble");
        explain_camps(frame, world, live);
    }
    const bool with_creatures = creatures_shown(application, eye);
    for (const auto &creature : world.creatures()) {
        if (!with_creatures)
            break;
        const auto start = application.trail_start(creature.id);
        const auto end = application.drawn(creature).position;
        const float radius = rules.creature_radius;
        if (start && kinetra::distance(*start, end) > 2 * radius) {
            const std::array core{*start, end};
            frame.explain_world(core, trail_width * radius / 2, "evo.object.trail");
        }
    }
    explain_lines(frame, application, eye, look, floor, overlays, chosen);
    if (!flat)
        explain_solids(frame, application, look, floor, with_creatures, live);
    for (const auto &creature : world.creatures()) {
        if (!with_creatures)
            break;
        const auto pose = application.drawn(creature);
        const auto scale = scale_of(creature.body);
        const float shown = rules.creature_radius * shown_size(creature, rules);
        const float radius = shown * scale.width, core = shown * scale.length - radius;
        const float outer = creature.role == Role::hunter ? parts::hunter_ring : 1.f;
        if (creature.action.call > 0)
            explain_ring(frame, eye, pose.position,
                         (radius + core) * (call_circle + call_spread * creature.action.call),
                         creature_rise(creature, rules).top(), "evo.object.call");
        if (!flat)
            continue;
        const std::array spine{pose.position + pose.facing * std::max(0.f, core),
                               pose.position - pose.facing * std::max(0.f, core)};
        if (live)
            live->push_back({frame.explained().entries().size(), false, creature.id});
        frame.explain_world(spine, radius * outer,
                            creature.role == Role::hunter ? "evo.object.hunter" : "evo.object.grazer");
        explain_carried(frame, application, creature, radius, core);
    }
    explain_zoom_words(frame, application, eye);
    each_newcomer_name(application, eye,
                       [&](std::string_view, const kinetra::Aabb &name_box, bool, std::uint32_t) {
                           frame.explain(rect_of(name_box), "evo.newcomer.name");
                       });
    if (chosen && !of_line && carried_name(world, chosen->id).empty())
        if (const auto name = application.selected_name(); !name.empty())
            if (const auto top =
                    eye.screen(kinetra::at_height(chosen->position, creature_rise(*chosen, rules).top())))
                frame.explain({kinetra::overlay::snapped(*top + name_offset), {kinetra::text_width(name), 8}},
                              "evo.object.name");
    if (of_line) {
        if (const auto *followed = application.selected()) {
            const float radius = rules.creature_radius * shown_size(*followed, rules) * line_ring_radii;
            explain_ring(frame, eye, application.drawn(*followed).position,
                         radius + line_ring_pixels / camera.pixels_per_unit,
                         creature_rise(*followed, rules).top(), "evo.line.ring");
        }
        for (const auto &creature : world.creatures())
            if (const auto name = application.name_of(creature.id); !name.empty()) {
                const auto *followed = application.selected();
                if (const auto name_box =
                        line_name_box(eye, rules, application.drawn(creature).position, creature, name,
                                      followed && followed->id == creature.id))
                    frame.explain(rect_of(*name_box), "evo.object.name");
            }
        if (const auto age = first_child_age(application))
            if (const auto text = first_child_text(eye, application, *age))
                frame.explain(rect_of(*text), "evo.line.first_child");
    }
    if (caption)
        explain_caption(frame, *caption);
    const auto sheet = statistics_sheet(application, viewport, controls, frame.theme());
    if (sheet) {
        frame.explain(sheet->bounds, statistics_card);
        frame.explain(sheet->close, statistics_close_card);
        for (const auto &[rect, card] : sheet->picture.cards)
            frame.explain(rect, card);
        if (const auto &strip = sheet->strip)
            for (std::size_t row = 0; row < strip->cards.size(); ++row)
                for (std::size_t item = 0; item < strip->cards[row].size(); ++item)
                    frame.explain(strip->layout.rows[row][item].item, strip->cards[row][item]);
        explain_details(frame, application, *sheet);
    }
    if (const auto map = map_layout(application, frame.theme(), viewport)) {
        frame.explain(map->bounds, "evo.hud.map");
        frame.explain(map->fold, "evo.hud.map_fold");
        if (!map->folded) {
            frame.explain(map->map, "evo.hud.map");
            frame.explain(map->button, "evo.hud.next_group");
        }
    }
    explain_newcomers(frame, application, eye, controls);
    if (auto rows = overlay_legend_rows(application, frame.theme(), visible_floor(eye)); !rows.empty()) {
        const auto legend = overlay_legend_rect(application, frame.theme(), viewport, rows, controls);
        frame.explain(legend, "evo.overlay.legend");
        const kinetra::ui::LegendState state{application.legend_open};
        for (std::size_t row = 0; row < rows.size(); ++row)
            if (const auto at = kinetra::ui::legend_row(frame, legend, state, row); at.size.y > 0)
                frame.explain(at, rows[row].card);
    }
    if (whole)
        explain_brain(frame, application, *whole, viewport, naming);
    explain_lab_panel(frame, application, viewport, controls, naming);
    explain_rule_panel(frame, application, viewport, controls);
    if (application.frame_times)
        frame.explain(kinetra::FrameTimeGraph::bounds(frame_times_origin(application, viewport)),
                      "evo.hud.frame_times");
    if (!settings.visible() && !naming && !touch_shown(controls)) {
        const auto toolbar = placed_hand(application, viewport, controls, frame.theme());
        frame.explain(rect_of(toolbar.bounds()), "evo.hand.toolbar");
        for (std::size_t index = 0; index < toolbar.tools; ++index)
            frame.explain(rect_of(toolbar.button(index)),
                          hand_tool_card(hand_tools[index], application.tool_available(hand_tools[index])));
    }
    if (!settings.visible()) {
        frame.explain(stats_button(application), stats_card);
        explain_cinema_button(frame, application, viewport);
        explain_rules_button(frame, application, viewport);
        explain_view_switch(frame, application, viewport);
        explain_see_row(frame, application, viewport, controls);
        explain_zoom_bar(frame, application, eye, controls);
    }
    if (of_line) {
        const auto rungs = rungs_of(application.world().settings().habitat);
        const auto chips = top_bar(application, viewport).chips;
        for (const auto rung : rungs)
            frame.explain(rect_of(chips.at(static_cast<std::size_t>(rung))), rung_card(rung));
        if (const auto clock = application.world().night_clock())
            frame.explain(rect_of(night_clock_rect(application, viewport, night_clock_text(*clock))),
                          "evo.hud.night_clock");
    } else {
        frame.explain(rect_of(top_bar(application, viewport).title), world_card(rules));
    }
    if (const auto text = application.fire_feedback(); !text.empty()) {
        const float width = kinetra::text_width(text);
        frame.explain({{viewport.x - width - 12, top_right_line(application, viewport, 0)}, {width, 8}},
                      "evo.hand.feedback");
    }
    if (const auto text = application.drought_countdown(); !text.empty()) {
        const float width = kinetra::text_width(text);
        const float top = drought_countdown_top(application, viewport);
        frame.explain({{viewport.x - width - 12, top}, {width, 8}}, "evo.hand.drought_countdown");
    }
    if (touch_shown(controls)) {
        const auto above_sheet = [&](kinetra::ui::Rect rect, std::string_view card) {
            if (sheet)
                rect.size.y = std::min(rect.bottom(), sheet->bounds.top()) - rect.top();
            if (rect.size.y > 0)
                frame.explain(rect, card);
        };
        const auto button = [&](const kinetra::ui::TouchControlState &state, std::string_view card) {
            above_sheet(
                {state.center - Vec2{state.radius, state.radius}, Vec2{2 * state.radius, 2 * state.radius}},
                card);
        };
        std::size_t index = 0;
        for_each_tool_button(
            *controls, [&](const kinetra::ui::TouchControlState &state, std::string_view name) {
                const auto tool = hand_tools[index++];
                const auto card = tool_button_card(tool, application.tool_available(tool));
                button(state, card);
                if (!controls->lab())
                    above_sheet(tool_name_rect(frame.theme(), frame.scale(), state, name), card);
            });
        if (const auto states = controls->states(); states.size() > play_tool_count)
            button(states[play_tool_count], "evo.hud.next_group");
    }
    if (menu.visible)
        menu.explain(frame, viewport, application.debug_entries(), "evo.menu.panel");
    explain_settings(frame, settings, viewport);
}

}
