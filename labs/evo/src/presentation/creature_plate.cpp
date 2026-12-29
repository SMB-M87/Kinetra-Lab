#include "evo/presentation/creature_plate.h"

#include "drawing.h"
#include "evo/newcomer.h"
#include "evo/presentation/lab_view.h"
#include "evo/presentation/newcomer_view.h"
#include "evo/presentation/presentation.h"
#include "evo/presentation/theme.h"
#include "evo/presentation/zoom_bar.h"
#include "evo/zoom_levels.h"
#include "world_drawing.h"

#include <kinetra/runtime/bitmap_text.h>
#include <kinetra/runtime/overlay_style.h>
#include <kinetra/simulation/math3.h>

#include <algorithm>
#include <cstdio>
#include <limits>
#include <span>
#include <string_view>
#include <vector>

namespace evo {
namespace {
using kinetra::Aabb;
using kinetra::Color;
using kinetra::Vec2;

struct PlateLook {
    float name_scale, text_scale, pad, width, height, first_row, second_row, bar_from, bar_to;
};
constexpr PlateLook wide_look{2, 1.4f, 10, 220, 78, 36, 56, 68, 52},
    small_look{1, 1, 6, 120, 46, 19, 32, 46, 32};
constexpr float small_window = 600;
constexpr float clear_of_ring = 1.65f, clear_of_line_ring = 2.05f;
constexpr float plate_gap = 6, value_gap = 5, plate_strength = 0.88f, low_energy = 0.25f;
constexpr Color age_color{0.93f, 0.80f, 0.45f}, empty_bar{0.22f, 0.26f, 0.28f};

const PlateLook &look_of(const CreaturePlate &plate) {
    return plate.small ? small_look : wide_look;
}

Aabb name_row(const CreaturePlate &plate) {
    const auto &look = look_of(plate);
    return {plate.box.min, {plate.box.max.x, plate.box.min.y + look.first_row - look.pad / 2}};
}
}

std::optional<Aabb> nearest_free(Vec2 wanted, Vec2 size, const Aabb &room, std::span<const Aabb> taken) {
    const Vec2 last = room.max - size;
    if (last.x < room.min.x || last.y < room.min.y)
        return std::nullopt;
    const auto inside = [&](Vec2 at) {
        const auto corner = kinetra::overlay::snapped(
            {std::max(room.min.x, std::min(at.x, last.x)), std::max(room.min.y, std::min(at.y, last.y))});
        return Aabb{corner, corner + size};
    };
    std::vector<float> columns{wanted.x}, rows{wanted.y};
    for (const auto &box : taken) {
        columns.insert(columns.end(), {box.min.x - size.x, box.max.x});
        rows.insert(rows.end(), {box.min.y - size.y, box.max.y});
    }
    const auto first = inside(wanted);
    std::optional<Aabb> found;
    float nearest = std::numeric_limits<float>::infinity();
    for (const float x : columns)
        for (const float y : rows) {
            const auto box = inside({x, y});
            const auto covers = [&](const Aabb &other) { return box.overlaps(other.expanded({-1, -1})); };
            const float away = kinetra::distance(box.min, first.min);
            if (away < nearest && std::ranges::none_of(taken, covers)) {
                nearest = away;
                found = box;
            }
        }
    return found;
}

std::optional<CreaturePlate> creature_plate(const Application &application, const kinetra::SceneCamera &eye,
                                            const std::optional<BrainPlace> &brain,
                                            const HandControls *controls) {
    const auto *creature = application.creature_up_close(eye.camera());
    if (!creature)
        return std::nullopt;
    const auto &settings = application.world().settings();
    const auto shape = creature_shape(application, *creature);
    const auto top_of_body = kinetra::at_height(shape.pose.position, shape.rise.body.top());
    const auto center = eye.screen(top_of_body);
    if (!center)
        return std::nullopt;
    const auto viewport = eye.camera().viewport;
    CreaturePlate plate{.creature = creature,
                        .details = creature_details(application.world(), *creature),
                        .title = creature_title(application, *creature),
                        .share = zoom_shares(eye.camera().pixels_per_unit).rays,
                        .small = std::min(viewport.x, viewport.y) < small_window,
                        .box = {}};
    const auto &look = look_of(plate);
    const Vec2 size{std::max(look.width, kinetra::text_width(plate.title) * look.name_scale + 2 * look.pad),
                    look.height};
    const float radius = std::max(shape.outer(), settings.creature_radius * shown_size(*creature, settings)) *
                         eye.pixels_per_unit(top_of_body);
    const float reach = (application.one_line() ? clear_of_line_ring : clear_of_ring) * radius;
    std::vector<Aabb> panels;
    const auto clear_of = [](const Aabb &box) { return box.expanded({plate_gap, plate_gap}); };
    const auto take_panel = [&](const kinetra::ui::Rect &panel) {
        panels.push_back(clear_of({panel.corner, panel.corner + panel.size}));
    };
    for (const auto &panel : panel_places(application, eye, controls, theme()))
        take_panel(panel);
    if (const auto lines = newcomer_panel(application, eye, controls, theme()))
        take_panel(lines->bounds);
    if (const auto levels = zoom_bar(application, eye, controls, theme()))
        take_panel(levels->bounds);
    auto taken = panels;
    if (brain && brain->creature == creature)
        for (const auto &thing : {brain->carried, brain->spark})
            if (thing)
                taken.push_back(clear_of(*thing));
    const Vec2 wanted{center->x - size.x / 2, center->y - reach - size.y};
    const Aabb window{{plate_gap, clock_bottom(application, viewport) + plate_gap},
                      viewport - Vec2{plate_gap, plate_gap}};
    auto free = nearest_free(wanted, size, {window.min, {window.max.x, center->y - radius}}, taken);
    if (!free) {
        taken.push_back(brain && brain->creature == creature
                            ? brain->box()
                            : Aabb{*center - Vec2{radius, radius}, *center + Vec2{radius, radius}});
        free = nearest_free(wanted, size, window, taken);
    }
    if (!free)
        free = nearest_free(wanted, size, window, panels);
    if (!free)
        free = nearest_free(wanted, size, window, {});
    plate.box = free.value_or(Aabb{window.min, window.min + size});
    return plate;
}

void draw_creature_plate(kinetra::Runtime &runtime, const CreaturePlate &plate) {
    const auto &colors = runtime.theme().colors;
    const auto &look = look_of(plate);
    const auto corner = plate.box.min, size = plate.box.max - corner;
    const auto shown = [&](Color color) { return see_through(color, plate.share); };
    kinetra::overlay::draw_rectangle(runtime, corner, size,
                                     see_through(background, plate_strength * plate.share));
    kinetra::overlay::draw_outline(runtime, corner, size, 1, shown(colors.border));
    kinetra::draw_text(runtime, plate.title, corner + Vec2{look.pad, look.pad}, look.name_scale,
                       shown(colors.bright));
    const auto row = [&](float y, std::string_view word, float part, const std::string &value, Color color) {
        const Vec2 from = corner + Vec2{look.bar_from, y};
        const Vec2 bar{size.x - look.bar_from - look.bar_to, 7 * look.text_scale};
        kinetra::draw_text(runtime, word, corner + Vec2{look.pad, y}, look.text_scale, shown(colors.dim));
        kinetra::overlay::draw_rectangle(runtime, from, bar, shown(empty_bar));
        if (part > 0)
            kinetra::overlay::draw_rectangle(runtime, from, {bar.x * part, bar.y}, shown(color));
        kinetra::draw_text(runtime, value, from + Vec2{bar.x + value_gap, 0}, look.text_scale,
                           shown(colors.text));
    };
    const auto &details = plate.details;
    char percent[8];
    std::snprintf(percent, sizeof percent, "%.0f%%", static_cast<double>(100 * details.energy));
    row(look.first_row, "ENERGY", details.energy, percent,
        details.energy < low_energy ? colors.danger : energy_color);
    row(look.second_row, "AGE", details.lived, std::to_string(static_cast<int>(details.seconds)) + " S",
        age_color);
}

void explain_creature_plate(kinetra::ui::Frame &frame, const Application &application,
                            const CreaturePlate &plate) {
    if (plate.share < explained_share)
        return;
    frame.explain(rect_of(plate.box), "evo.zoom.plate");
    const auto &world = application.world();
    if (application.name_of(plate.creature->id).empty())
        return;
    const bool sent = !application.one_line() && !carried_name(world, plate.creature->id).empty();
    frame.explain(rect_of(name_row(plate)), sent ? "evo.newcomer.name" : "evo.object.name");
}

LooseNames loose_names(const Application &application, const kinetra::SceneCamera &eye) {
    const auto *creature = application.creature_up_close(eye.camera());
    if (!creature)
        return {};
    return {creature->id,
            std::max(0.f, 1 - zoom_shares(eye.camera().pixels_per_unit).rays / explained_share)};
}

}
