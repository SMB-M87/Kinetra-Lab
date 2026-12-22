#include "skatepark/presentation/top_view.h"

#include "skatepark/look.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <initializer_list>
#include <ranges>
#include <vector>

namespace skatepark {
namespace {

using kinetra::Color;
using kinetra::Renderer;
using kinetra::Vec2;

constexpr std::array<Color, static_cast<std::size_t>(Surface::count)> surface_colors{
    Color{0.23f, 0.24f, 0.27f}, Color{0.58f, 0.57f, 0.55f}, Color{0.86f, 0.90f, 0.95f},
    Color{0.66f, 0.47f, 0.29f}, Color{0.32f, 0.50f, 0.22f}, Color{0.80f, 0.71f, 0.49f}};
constexpr Color outline{0.10f, 0.11f, 0.13f, 0.75f};
constexpr float outline_width = 0.04f, coping_width = 0.12f;
constexpr float darkest = 0.72f, lighter_per_metre = 0.16f, lightest = 1.45f;
constexpr float thinnest = 1.5f;
constexpr int strips = 12;
constexpr float marker_length = 0.8f, marker_width = 0.24f, least_marker = 18, closer_per_metre = 0.4f;
constexpr Color rider_color{0.98f, 0.45f, 0.12f}, front_color{1, 0.95f, 0.75f},
    fallen_color{0.85f, 0.12f, 0.15f};
constexpr Color shadow{0, 0, 0, 0.35f};

Color at_height(Surface surface, float height) {
    const auto color = surface_colors.at(static_cast<std::size_t>(surface));
    const float light = std::clamp(darkest + lighter_per_metre * height, darkest, lightest);
    return {std::min(color.r * light, 1.f), std::min(color.g * light, 1.f), std::min(color.b * light, 1.f),
            color.a};
}

constexpr Color metal = surface_colors[static_cast<std::size_t>(Surface::metal)];

struct Pen {
    Renderer &renderer;
    const Part &part;
    float pixel;

    void area(std::initializer_list<Vec2> corners, float height) const {
        std::vector<Vec2> placed;
        placed.reserve(corners.size());
        for (const auto corner : corners)
            placed.push_back(in_park(part, corner));
        renderer.polygon(placed, at_height(part.surface, part.base + height));
    }
    void box(kinetra::Aabb box, float height) const {
        area({box.min, {box.max.x, box.min.y}, box.max, {box.min.x, box.max.y}}, height);
    }
    void line(Vec2 from, Vec2 to, float width, Color color) const {
        renderer.line(in_park(part, from), in_park(part, to), std::max(width, thinnest * pixel), color);
    }
    void edge(kinetra::Aabb box) const {
        const Vec2 right_low{box.max.x, box.min.y}, left_high{box.min.x, box.max.y};
        line(box.min, right_low, outline_width, outline);
        line(right_low, box.max, outline_width, outline);
        line(box.max, left_high, outline_width, outline);
        line(left_high, box.min, outline_width, outline);
    }
    float size(Size which) const { return part.sizes[which]; }
};

float share(int step, int steps) {
    return static_cast<float>(step) / static_cast<float>(steps);
}

void ramp(const Pen &pen, kinetra::Aabb box, float from, float to) {
    const Vec2 start{box.min.x, from}, end{box.max.x, to};
    for (int strip = 0; strip < strips; ++strip) {
        const auto left = kinetra::lerp(start, end, share(strip, strips));
        const auto right = kinetra::lerp(start, end, share(strip + 1, strips));
        pen.box({{left.x, box.min.y}, {right.x, box.max.y}}, (left.y + right.y) / 2);
    }
}

void draw_terrain(const Pen &pen) {
    const auto &grid = pen.part.grid;
    for (std::size_t row = 0; row + 1 < grid.along.size(); ++row)
        for (std::size_t column = 0; column + 1 < grid.across.size(); ++column) {
            const float height = (grid.at(column, row) + grid.at(column + 1, row) + grid.at(column, row + 1) +
                                  grid.at(column + 1, row + 1)) /
                                 4;
            pen.box({{grid.across[column], grid.along[row]}, {grid.across[column + 1], grid.along[row + 1]}},
                    height);
        }
}

void draw_basin(const Pen &pen, float reach, Color color) {
    const float half_length = pen.size(Size::basin_length) / 2, half_width = pen.size(Size::basin_width) / 2;
    const float aside = pen.size(Size::basin_offset);
    const float angle = kinetra::signed_angle({1, 0}, in_park(pen.part, {1, 0}) - pen.part.place);
    const auto center = in_park(pen.part, {0, aside});
    pen.renderer.box(center, {half_length + reach, half_width}, angle, color);
    pen.renderer.box(center, {half_length, half_width + reach}, angle, color);
    for (const Vec2 corner : {Vec2{-half_length, -half_width}, Vec2{half_length, -half_width},
                              Vec2{half_length, half_width}, Vec2{-half_length, half_width}})
        pen.renderer.circle(in_park(pen.part, corner + Vec2{0, aside}), reach, color);
}

void draw_bowl(const Pen &pen, kinetra::Aabb box) {
    const float height = pen.size(Size::height), radius = pen.size(Size::radius);
    pen.box(box, height);
    draw_basin(pen, radius + coping_width / 2, metal);
    const float steepest = kinetra::asin(1);
    for (int strip = strips; strip >= 0; --strip) {
        const auto around = kinetra::unit_vector(steepest * share(strip, strips));
        draw_basin(pen, (radius - coping_width / 2) * around.y,
                   at_height(pen.part.surface, pen.part.base + height - radius * around.x));
    }
}

void draw_quarter(const Pen &pen, kinetra::Aabb box) {
    const float radius = pen.size(Size::radius), height = pen.size(Size::height);
    const float lip = box.min.x + pen.size(Size::deck);
    const float steepest = kinetra::asin(ramp_run(pen.part) / radius);
    pen.box({box.min, {lip, box.max.y}}, height);
    for (int strip = 0; strip < strips; ++strip) {
        const auto low = kinetra::unit_vector(steepest * share(strip, strips));
        const auto high = kinetra::unit_vector(steepest * share(strip + 1, strips));
        pen.box({{box.max.x - radius * high.y, box.min.y}, {box.max.x - radius * low.y, box.max.y}},
                radius - radius * (low.x + high.x) / 2);
    }
    pen.line({lip, box.min.y}, {lip, box.max.y}, coping_width, metal);
}

void draw_bank(const Pen &pen, kinetra::Aabb box) {
    const float height = pen.size(Size::height), lip = box.min.x + pen.size(Size::deck);
    pen.box({box.min, {lip, box.max.y}}, height);
    ramp(pen, {{lip, box.min.y}, box.max}, height, 0);
    pen.line({lip, box.min.y}, {lip, box.max.y}, outline_width, outline);
}

void draw_kicker(const Pen &pen, kinetra::Aabb box) {
    const float height = pen.size(Size::height), crest = box.min.x + pen.size(Size::crest);
    ramp(pen, {box.min, {crest, box.max.y}}, 0, height);
    ramp(pen, {{crest, box.min.y}, box.max}, height, 0);
    pen.line({crest, box.min.y}, {crest, box.max.y}, outline_width, outline);
}

void draw_funbox(const Pen &pen) {
    const auto whole = pieces(pen.part);
    const auto box = whole.front().box;
    const float ledge = box.min.x, deck = ledge + pen.size(Size::deck);
    const float height = pen.size(Size::height), half_deck = pen.size(Size::deck_width) / 2;
    pen.area({{ledge, box.min.y}, {box.max.x, box.min.y}, {deck, -half_deck}, {ledge, -half_deck}},
             height / 2);
    pen.area({{box.max.x, box.min.y}, box.max, {deck, half_deck}, {deck, -half_deck}}, height / 3);
    pen.area({box.max, {ledge, box.max.y}, {ledge, half_deck}, {deck, half_deck}}, height / 2);
    pen.box({{ledge, -half_deck}, {deck, half_deck}}, height);
    for (const auto &piece : whole | std::views::drop(1))
        pen.box(piece.box, piece.top);
    for (const auto &piece : whole)
        pen.edge(piece.box);
}

void draw_stairs(const Pen &pen, kinetra::Aabb box) {
    const int steps = static_cast<int>(pen.size(Size::steps));
    const float height = pen.size(Size::height), length = pen.size(Size::length);
    for (int step = 0; step < steps; ++step) {
        const float from = box.min.x + length * share(step, steps);
        pen.box({{from, box.min.y}, {box.min.x + length * share(step + 1, steps), box.max.y}},
                height * share(steps - step - 1, steps));
        pen.line({from, box.min.y}, {from, box.max.y}, outline_width, outline);
    }
}

void draw_going_down(const Pen &pen, kinetra::Aabb box) {
    const float bend = box.min.x + pen.size(Size::length), height = pen.size(Size::height);
    if (bend > box.min.x)
        pen.box({box.min, {bend, box.max.y}}, height);
    ramp(pen, {{bend, box.min.y}, box.max}, height, height - pen.size(Size::drop));
}

void draw_speed_bump(const Pen &pen, kinetra::Aabb box) {
    const float height = pen.size(Size::height);
    ramp(pen, {box.min, {0, box.max.y}}, 0, height);
    ramp(pen, {{0, box.min.y}, box.max}, height, 0);
}

bool on_the_floor(PartKind kind) {
    return kind == PartKind::ground || kind == PartKind::terrain;
}

void draw(Renderer &renderer, const Part &part, float pixel) {
    const Pen pen{renderer, part, pixel};
    const auto box = extent(part);
    switch (part.kind) {
    case PartKind::terrain:
        draw_terrain(pen);
        return;
    case PartKind::ground:
        pen.box(box, 0);
        return;
    case PartKind::bowl:
        draw_bowl(pen, box);
        break;
    case PartKind::quarter:
        draw_quarter(pen, box);
        break;
    case PartKind::bank:
        draw_bank(pen, box);
        break;
    case PartKind::kicker:
        draw_kicker(pen, box);
        break;
    case PartKind::funbox:
        draw_funbox(pen);
        return;
    case PartKind::stairs:
        draw_stairs(pen, box);
        break;
    case PartKind::down_ledge:
        draw_going_down(pen, box);
        break;
    case PartKind::square_rail:
    case PartKind::round_rail:
    case PartKind::down_rail:
        pen.line({box.min.x, 0}, {box.max.x, 0}, part.sizes[Size::width], metal);
        return;
    case PartKind::speed_bump:
        draw_speed_bump(pen, box);
        break;
    case PartKind::platform:
    case PartKind::pad:
    case PartKind::ledge:
        pen.box(box, part.sizes[Size::height]);
        break;
    case PartKind::count:
        return;
    }
    pen.edge(box);
}

}

void draw_from_above(Renderer &renderer, const Park &park, float pixel) {
    std::vector<const Part *> order;
    order.reserve(park.size());
    for (const auto &part : park)
        order.push_back(&part);
    const auto layer = [](const Part &part) {
        return part.kind == PartKind::terrain ? 0 : on_the_floor(part.kind) ? 1 : 2;
    };
    std::ranges::stable_sort(order, [&layer](const Part *a, const Part *b) {
        return layer(*a) != layer(*b) ? layer(*a) < layer(*b) : a->base < b->base;
    });
    for (const auto *part : order)
        draw(renderer, *part, pixel);
}

void draw_around(Renderer &renderer, const Surroundings &around, float pixel) {
    for (const auto &tree : around.trees)
        renderer.circle({tree.foot.x, tree.foot.y}, tree.crown,
                        tree.slender ? look::dark_leaves : look::leaves);
    for (const auto &tree : around.trees)
        renderer.circle({tree.foot.x, tree.foot.y}, std::max(tree.trunk_radius(), thinnest * pixel),
                        look::bark);
    for (const auto &house : around.houses) {
        const auto along = kinetra::rotated({1, 0, 0}, house.pose.rotation);
        renderer.box({house.pose.position.x, house.pose.position.y}, {house.half.x, house.half.y},
                     kinetra::signed_angle({1, 0}, {along.x, along.y}), look::walls);
    }
}

void draw_rider(Renderer &renderer, const Rider &rider, Vec2 at, float above, float pixel) {
    const auto &board = rider.state().board;
    const Vec2 ahead{board.forward().x, board.forward().y};
    const float size = std::max(1.f, least_marker * pixel / marker_length);
    const float lifted = size * (1 + closer_per_metre * above);
    const float angle = kinetra::length(ahead) > 0 ? kinetra::signed_angle({1, 0}, ahead) : 0;
    const Color color = rider.state().stance == Stance::fallen ? fallen_color : rider_color;
    renderer.circle(at, marker_length * size / 2, shadow);
    renderer.box(at, Vec2{marker_length, marker_width} * (lifted / 2), angle, color);
    renderer.circle(at + ahead * (rider.state().travel * marker_length * lifted / 2),
                    marker_width * lifted / 2, front_color);
}

}
