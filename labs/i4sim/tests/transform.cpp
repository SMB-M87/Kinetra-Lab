#include "i4sim/testing/transform.h"

#include <kinetra/simulation/random.h>

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <numeric>
#include <random>
#include <stdexcept>
#include <utility>

namespace i4sim::test {
namespace {
/// Whether `length` is a whole number of `cell`s; the floors and offsets of the bundled
/// blueprints are integers of millimeters, so the division is exact.
bool whole_cells(float length, float cell) {
    const float cells = length / cell;
    return std::isfinite(cells) && cells >= 0 && cells == std::floor(cells);
}

/// The top-left corner of a box of size `size` with top-left corner `corner` on a floor of
/// height `height`, after one quarter turn: the box's other corner on the Y axis becomes its
/// new left edge.
Vec2 turned_corner(Vec2 corner, Vec2 size, float height) {
    return {height - corner.y - size.y, corner.x};
}

Vec2 turned_point(Vec2 point, float height) {
    return {height - point.y, point.x};
}

Vec2 swapped(Vec2 v) {
    return {v.y, v.x};
}

/// `blueprint` turned clockwise by one quarter turn.
Blueprint quarter_turn(Blueprint blueprint) {
    const float height = blueprint.dimension.y;
    const float extent = blueprint.mover_max_extent;
    for (auto &mover : blueprint.movers) {
        const auto size = mover_spec(mover.model).dimension;
        if (size.x != size.y)
            throw std::invalid_argument("A quarter turn needs square movers: " + model_name(mover.model) +
                                        " is not");
        mover.position = turned_corner(mover.position, size, height);
    }
    for (auto &producer : blueprint.producers) {
        producer.position = turned_point(producer.position, height);
        producer.processing_position = turned_corner(producer.processing_position, {extent, extent}, height);
    }
    for (auto &zone : blueprint.zones) {
        zone.position = turned_corner(zone.position, zone.dimension, height);
        zone.dimension = swapped(zone.dimension);
    }
    blueprint.dimension = swapped(blueprint.dimension);
    blueprint.cell_size = swapped(blueprint.cell_size);
    return blueprint;
}

/// The top-left corner of a box of size `size` with top-left corner `corner` on a floor of
/// size `dimension`, after a half turn.
Vec2 half_turned_corner(Vec2 corner, Vec2 size, Vec2 dimension) {
    return dimension - corner - size;
}

/// `blueprint` turned by a half turn, which keeps every footprint's sides: any mover may turn so.
Blueprint half_turn(Blueprint blueprint) {
    const auto dimension = blueprint.dimension;
    const float extent = blueprint.mover_max_extent;
    for (auto &mover : blueprint.movers)
        mover.position = half_turned_corner(mover.position, mover_spec(mover.model).dimension, dimension);
    for (auto &producer : blueprint.producers) {
        producer.position = dimension - producer.position;
        producer.processing_position =
            half_turned_corner(producer.processing_position, {extent, extent}, dimension);
    }
    for (auto &zone : blueprint.zones)
        zone.position = half_turned_corner(zone.position, zone.dimension, dimension);
    return blueprint;
}

/// `blueprint` moved by `offset`, on a floor grown by it whose new strips are forbidden.
Blueprint moved(Blueprint blueprint, Vec2 offset) {
    for (auto &mover : blueprint.movers)
        mover.position = mover.position + offset;
    for (auto &producer : blueprint.producers) {
        producer.position = producer.position + offset;
        producer.processing_position = producer.processing_position + offset;
    }
    for (auto &zone : blueprint.zones)
        zone.position = zone.position + offset;
    const auto dimension = blueprint.dimension + offset;
    // The strips go first, so that the original zones keep their order among themselves.
    std::vector<Zone> strips;
    if (offset.x > 0)
        strips.push_back({"translation strip x", {0, 0}, {offset.x, dimension.y}});
    if (offset.y > 0)
        strips.push_back({"translation strip y", {offset.x, 0}, {dimension.x - offset.x, offset.y}});
    blueprint.zones.insert(blueprint.zones.begin(), strips.begin(), strips.end());
    blueprint.dimension = dimension;
    return blueprint;
}

/// Throws unless `order` holds every index below `count` once.
void check_permutation(const std::vector<std::size_t> &order, std::size_t count) {
    if (order.size() != count)
        throw std::invalid_argument("A relabeling must name every mover once");
    std::vector<bool> seen(count);
    for (const auto index : order) {
        if (index >= count || seen[index])
            throw std::invalid_argument("A relabeling must name every mover once");
        seen[index] = true;
    }
}
} // namespace

Blueprint transformed(const Blueprint &blueprint, const FloorTransform &transform) {
    if (transform.quarter_turns < 0 || transform.quarter_turns > 3)
        throw std::invalid_argument("Quarter turns must be 0 to 3");
    if (transform.quarter_turns % 2 != 0 && (!whole_cells(blueprint.dimension.x, blueprint.cell_size.x) ||
                                             !whole_cells(blueprint.dimension.y, blueprint.cell_size.y)))
        throw std::invalid_argument("A quarter turn needs a floor of whole cells");
    auto result = blueprint;
    // A half turn at once, not two quarter turns: it rounds once, and needs no square movers.
    if (transform.quarter_turns >= 2)
        result = half_turn(std::move(result));
    if (transform.quarter_turns % 2 != 0)
        result = quarter_turn(std::move(result));
    if (!whole_cells(transform.offset.x, result.cell_size.x) ||
        !whole_cells(transform.offset.y, result.cell_size.y))
        throw std::invalid_argument("An offset must be a whole number of cells, at least zero");
    if (transform.offset != Vec2{})
        result = moved(std::move(result), transform.offset);
    if (!transform.order.empty()) {
        check_permutation(transform.order, blueprint.movers.size());
        std::vector<MoverDefinition> movers;
        for (const auto index : transform.order)
            movers.push_back(result.movers[index]);
        result.movers = std::move(movers);
    }
    return result;
}

Vec2 transformed_point(Vec2 point, Vec2 dimension, const FloorTransform &transform) {
    if (transform.quarter_turns >= 2)
        point = dimension - point;
    if (transform.quarter_turns % 2 != 0)
        point = turned_point(point, dimension.y);
    return point + transform.offset;
}

std::vector<std::size_t> reversed_order(std::size_t movers) {
    std::vector<std::size_t> order(movers);
    std::iota(order.rbegin(), order.rend(), std::size_t{0});
    return order;
}

std::vector<std::size_t> shuffled_order(std::size_t movers, std::uint32_t seed) {
    std::vector<std::size_t> order(movers);
    std::iota(order.begin(), order.end(), std::size_t{0});
    // Fisher-Yates with Kinetra's draw: std::shuffle may differ between standard libraries.
    std::mt19937 random(seed ^ 0x52454C42u);
    for (std::size_t i = movers; i > 1; --i)
        std::swap(order[i - 1], order[std::size_t(kinetra::uniform_index(random, int(i)))]);
    return order;
}

FloorTransform VariantTransform::floor(std::size_t movers, std::uint32_t seed) const {
    FloorTransform transform{quarter_turns, offset, {}};
    if (relabel == Relabel::reverse)
        transform.order = reversed_order(movers);
    else if (relabel == Relabel::shuffle)
        transform.order = shuffled_order(movers, seed);
    return transform;
}

VariantTransform parse_variant_transform(const std::string &json, const std::string &context) {
    const auto fail = [&](const std::string &what) { throw std::runtime_error(context + ": " + what); };
    nlohmann::json object;
    try {
        object = nlohmann::json::parse(json);
    } catch (const nlohmann::json::exception &e) {
        fail(std::string("not JSON: ") + e.what());
    }
    if (!object.is_object())
        fail("must be an object");
    VariantTransform transform;
    for (const auto &[key, value] : object.items()) {
        if (key == "rotate") {
            if (!value.is_number_integer() || value.get<int>() % 90 != 0 || value.get<int>() < 0 ||
                value.get<int>() > 270)
                fail("rotate must be 0, 90, 180 or 270");
            transform.quarter_turns = value.get<int>() / 90;
        } else if (key == "translate") {
            if (!value.is_object() || value.size() != 2 || !value.contains("x") || !value.contains("y") ||
                !value["x"].is_number() || !value["y"].is_number())
                fail("translate must be {\"x\": mm, \"y\": mm}");
            transform.offset = {value["x"].get<float>(), value["y"].get<float>()};
            if (!(transform.offset.x >= 0) || !(transform.offset.y >= 0) ||
                !std::isfinite(transform.offset.x) || !std::isfinite(transform.offset.y))
                fail("translate must be finite and at least zero");
        } else if (key == "relabel") {
            const auto text = value.is_string() ? value.get<std::string>() : std::string();
            if (text == "none")
                transform.relabel = VariantTransform::Relabel::none;
            else if (text == "reverse")
                transform.relabel = VariantTransform::Relabel::reverse;
            else if (text == "shuffle")
                transform.relabel = VariantTransform::Relabel::shuffle;
            else
                fail("relabel must be \"none\", \"reverse\" or \"shuffle\"");
        } else {
            fail("unknown property " + key);
        }
    }
    return transform;
}

VariantParts split_variant(const std::string &json) {
    // Text that is no JSON object is left to parse_motion_settings(), which names its fault.
    const auto object_or_null = nlohmann::json::parse(json, nullptr, false);
    if (!object_or_null.is_object())
        return {json, "{}", "{}"};
    auto object = object_or_null;
    VariantParts parts{{}, "{}", "{}"};
    if (const auto found = object.find("transform"); found != object.end()) {
        parts.transform = found->dump();
        object.erase(found);
    }
    if (const auto found = object.find("numerics"); found != object.end()) {
        parts.numerics = found->dump();
        object.erase(found);
    }
    parts.motion = object.dump();
    return parts;
}
} // namespace i4sim::test
