#include "evo/presentation/brain_in_place.h"

#include "drawing.h"
#include "evo/picking.h"
#include "evo/presentation/presentation.h"
#include "evo/zoom_levels.h"
#include "world_drawing.h"

#include <kinetra/runtime/bitmap_text.h>
#include <kinetra/runtime/overlay_style.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <span>
#include <string_view>

namespace evo {
namespace {
using kinetra::Color;
using kinetra::Vec2;

constexpr float node_size = 0.045f, node_rim = 1.25f;
constexpr float glass = 0.87f, glass_strength = 0.96f, front_eye = 0.1f;
constexpr float senses_at = -0.29f, actions_at = 0.42f;
constexpr float senses_reach = 0.6f, units_reach = 0.7f, actions_reach = 0.4f;
constexpr float glow_reach = 1.4f, glow_strength = 0.35f;
constexpr float text_radius = 78, least_text_radius = 64, label_gap = 0.065f;
constexpr float full_lines = 140, thinnest_lines = 0.5f, thickest_lines = 1.5f;
constexpr std::array<std::string_view, sense_groups.size()> sense_labels{"GOAL", "SPEED", "HUNGER", "NEAR",
                                                                         "ROCK", "HUNT",  "HEAR"};

void column(std::span<Vec2> nodes, Vec2 middle, float reach) {
    const float step = 2 * reach / static_cast<float>(nodes.size() - 1);
    for (std::size_t node = 0; node < nodes.size(); ++node)
        nodes[node] = middle + Vec2{0, step * static_cast<float>(node) - reach};
}

void screen_disc(kinetra::Runtime &runtime, Vec2 at, float radius, Color color) {
    runtime.renderer().circle(runtime.camera.screen_to_world(at), radius / runtime.camera.pixels_per_unit,
                              color);
}

float text_scale(float radius) {
    return radius < least_text_radius ? 0 : std::max(1.f, radius / text_radius);
}

kinetra::Aabb label_box(float radius, Vec2 node, std::string_view label, bool before) {
    const float scale = text_scale(radius), gap = label_gap * radius;
    const Vec2 size{kinetra::text_width(label) * scale, 7 * scale};
    const auto corner =
        kinetra::overlay::snapped({before ? node.x - gap - size.x : node.x + gap, node.y - size.y / 2});
    return {corner, corner + size};
}
}

std::optional<BrainPlace> brain_place(const Application &application, const kinetra::SceneCamera &eye) {
    const auto *creature = application.creature_up_close(eye.camera());
    if (!creature || (application.debug && (application.overlays.energy || application.layers.velocity)))
        return std::nullopt;
    const auto shape = creature_shape(application, *creature);
    const auto on_top = [&](Vec2 at) { return kinetra::at_height(at, shape.rise.top()); };
    const auto middle = on_top(shape.spine[shape.spine.size() / 2]);
    const auto center = eye.screen(on_top(shape.pose.position)), body = eye.screen(middle),
               front = eye.screen(on_top(shape.spine.front() + shape.pose.facing * shape.outer()));
    const float radius = shape.outer() * eye.pixels_per_unit(middle);
    const float share = brain_share(eye.camera().pixels_per_unit, radius);
    if (!center || !body || !front || share <= 0)
        return std::nullopt;
    return BrainPlace{creature, share, radius, *center, *body, *front};
}

std::optional<BrainInPlace> brain_in_place(const Application &application, const kinetra::SceneCamera &eye) {
    const auto place = brain_place(application, eye);
    if (!place)
        return std::nullopt;
    BrainInPlace shown{*place, {}, brain_now(application.world(), *place->creature)};
    const auto &[creature, share, radius, center, body, front] = *place;
    column(shown.graph.inputs, center + Vec2{senses_at * radius, 0}, senses_reach * radius);
    column(shown.graph.hidden, center, units_reach * radius);
    column(shown.graph.outputs, center + Vec2{actions_at * radius, 0}, actions_reach * radius);
    return shown;
}

void draw_brain_in_place(kinetra::Runtime &runtime, const BrainInPlace &shown) {
    const auto &colors = runtime.theme().colors;
    const auto &[place, graph, brain] = shown;
    const float radius = place.radius, share = place.share, node = node_size * radius;
    screen_disc(runtime, place.body, glass * radius, see_through(background, glass_strength * share));
    screen_disc(runtime, place.front, front_eye * radius, see_through(eye_color, share));
    draw_brain_lines(runtime, graph, brain, std::clamp(radius / full_lines, thinnest_lines, thickest_lines),
                     share);
    const auto neuron = [&](Vec2 at, float value) {
        const float strength = std::min(1.f, value < 0 ? -value : value);
        const auto color = signed_color(value);
        if (at_work(value))
            screen_disc(runtime, at, node * (1 + glow_reach * strength),
                        see_through(color, glow_strength * share));
        screen_disc(runtime, at, node * node_rim, see_through(colors.border, share));
        screen_disc(runtime, at, node, see_through(color, share));
    };
    const float scale = text_scale(radius);
    const auto label = [&](Vec2 at, std::string_view word, bool before, float value) {
        if (scale > 0)
            kinetra::draw_text(runtime, word, label_box(radius, at, word, before).min, scale,
                               see_through(at_work(value) ? colors.text : colors.dim, share));
    };
    for (std::size_t group = 0; group < graph.inputs.size(); ++group) {
        neuron(graph.inputs[group], brain.inputs[group]);
        label(graph.inputs[group], sense_labels[group], true, brain.inputs[group]);
    }
    for (std::size_t unit = 0; unit < graph.hidden.size(); ++unit)
        neuron(graph.hidden[unit], brain.hidden[unit]);
    for (std::size_t action = 0; action < graph.outputs.size(); ++action) {
        neuron(graph.outputs[action], brain.outputs[action]);
        label(graph.outputs[action], action_labels[action], false, brain.outputs[action]);
    }
}

void explain_brain_in_place(kinetra::ui::Frame &frame, const BrainInPlace &shown) {
    if (shown.place.share < explained_share)
        return;
    const auto &graph = shown.graph;
    const float radius = shown.place.radius, node = node_size * radius;
    const auto around = [&](Vec2 at) { return kinetra::Aabb{at - Vec2{node, node}, at + Vec2{node, node}}; };
    const auto between = [&](Vec2 left, Vec2 right) {
        const float reach = senses_reach * radius;
        frame.explain(rect_of({{left.x + 2 * node, shown.place.center.y - reach},
                               {right.x - 2 * node, shown.place.center.y + reach}}),
                      "evo.zoom.brain");
    };
    between(graph.inputs.front(), graph.hidden.front());
    between(graph.hidden.front(), graph.outputs.front());
    const auto labeled = [&](Vec2 at, std::string_view word, bool before, std::string_view card) {
        const auto box = around(at);
        frame.explain(rect_of(text_scale(radius) > 0 ? box.merged(label_box(radius, at, word, before)) : box),
                      card);
    };
    for (std::size_t group = 0; group < graph.inputs.size(); ++group)
        labeled(graph.inputs[group], sense_labels[group], true, sense_cards[group]);
    for (const auto unit : graph.hidden)
        frame.explain(rect_of(around(unit)), "evo.brain.hidden");
    for (std::size_t action = 0; action < graph.outputs.size(); ++action)
        labeled(graph.outputs[action], action_labels[action], false, action_cards[action]);
}

}
