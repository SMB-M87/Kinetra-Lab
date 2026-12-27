#pragma once
#include "i4sim/blueprint/blueprint.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace i4sim::test {
struct FloorTransform {
    int quarter_turns{};
    Vec2 offset{};
    std::vector<std::size_t> order;

    bool identity() const { return quarter_turns == 0 && offset == Vec2{} && order.empty(); }
};

Blueprint transformed(const Blueprint &blueprint, const FloorTransform &transform);

Vec2 transformed_point(Vec2 point, Vec2 dimension, const FloorTransform &transform);

Blueprint with_shifted_starts(const Blueprint &blueprint, float farthest, std::uint32_t seed);

std::vector<std::size_t> reversed_order(std::size_t movers);

std::vector<std::size_t> shuffled_order(std::size_t movers, std::uint32_t seed);

struct VariantTransform {
    enum class Relabel { none, reverse, shuffle };
    int quarter_turns{};
    Vec2 offset{};
    Relabel relabel{Relabel::none};
    float shift_starts{};

    bool identity() const {
        return quarter_turns == 0 && offset == Vec2{} && relabel == Relabel::none && shift_starts == 0;
    }
    FloorTransform floor(std::size_t movers, std::uint32_t seed) const;
    Blueprint of(const Blueprint &blueprint, std::uint32_t seed) const;
};
VariantTransform parse_variant_transform(const std::string &json, const std::string &context);

struct VariantParts {
    std::string motion, transform, numerics, geometry, planning;
};
VariantParts split_variant(const std::string &json);
}
