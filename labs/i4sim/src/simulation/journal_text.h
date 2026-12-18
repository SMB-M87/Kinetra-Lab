#pragma once
// The words of i4sim's journal (Simulation::store()): exact numbers as text, and the line of a
// motion setting. Private to the simulation's sources.

#include "i4sim/simulation/model.h"

#include <bit>
#include <charconv>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>

namespace i4sim::detail {

/// `bits` as 16 lowercase hexadecimal digits.
inline std::string hex_text(std::uint64_t bits) {
    std::string text(16, '0');
    for (std::size_t i = text.size(); i-- > 0; bits >>= 4)
        text[i] = "0123456789abcdef"[bits & 0xfu];
    return text;
}
/// The exact bits of `value`, as hex_text().
inline std::string float_text(float value) {
    return hex_text(std::bit_cast<std::uint32_t>(value));
}
inline std::string double_text(double value) {
    return hex_text(std::bit_cast<std::uint64_t>(value));
}
inline std::string point_text(Vec2 point) {
    return float_text(point.x) + ' ' + float_text(point.y);
}

/// The number `word` holds, in `base`; throws std::runtime_error naming `what` otherwise.
template <class Number> Number number_of(std::string_view word, std::string_view what, int base = 10) {
    Number value{};
    const auto [end, error] = std::from_chars(word.data(), word.data() + word.size(), value, base);
    if (word.empty() || error != std::errc{} || end != word.data() + word.size())
        throw std::runtime_error("i4sim journal: invalid " + std::string(what) + ": '" + std::string(word) + "'");
    return value;
}
inline float float_of(std::string_view word, std::string_view what) {
    if (word.size() != 16)
        throw std::runtime_error("i4sim journal: invalid " + std::string(what) + ": '" + std::string(word) + "'");
    const auto bits = number_of<std::uint64_t>(word, what, 16);
    if (bits > 0xffffffffu)
        throw std::runtime_error("i4sim journal: invalid " + std::string(what) + ": '" + std::string(word) + "'");
    return std::bit_cast<float>(static_cast<std::uint32_t>(bits));
}
inline double double_of(std::string_view word, std::string_view what) {
    if (word.size() != 16)
        throw std::runtime_error("i4sim journal: invalid " + std::string(what) + ": '" + std::string(word) + "'");
    return std::bit_cast<double>(number_of<std::uint64_t>(word, what, 16));
}

/// The journal line of `motion`: `motion` and every field of MotionSettings, in declaration
/// order. A new field of MotionSettings, NumericsSettings or GeometrySettings joins it and
/// motion_of(), and the journal's version goes up.
inline std::string motion_line(const MotionSettings &motion) {
    const auto flag = [](bool on) { return on ? std::string(" 1") : std::string(" 0"); };
    return "motion " + std::to_string(int(motion.profile)) + flag(motion.path_planning) + flag(motion.heatmap) +
           flag(motion.route_recovery) + flag(motion.parking_traffic) + flag(motion.junction_traffic) +
           flag(motion.corridor_traffic) + flag(motion.predictive_passing) + ' ' + double_text(motion.speed) + ' ' +
           double_text(motion.acceleration_limit) + ' ' + double_text(motion.horizon) + ' ' +
           std::to_string(motion.steps_per_second) + flag(motion.make_way) + flag(motion.departure_check) +
           flag(motion.right_of_way) + flag(motion.safety_stop) + flag(motion.geometry.exact_predicates) +
           flag(motion.geometry.guaranteed_avoidance) + ' ' + std::to_string(int(motion.geometry.guarantee_mutation));
}

} // namespace i4sim::detail
