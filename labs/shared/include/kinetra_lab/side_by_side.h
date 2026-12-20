#pragma once

#include <kinetra/view/ui/layout.h>

#include <algorithm>
#include <cstdint>
#include <ios>
#include <sstream>
#include <stdexcept>
#include <string>

namespace kinetra_lab {

inline constexpr float between_column = 190, between_column_narrow = 150, narrow_window = 1000,
                       between_band = 120;

struct SideBySide {
    kinetra::ui::Rect a, b, between;
    bool upright{};
};

inline SideBySide side_by_side(kinetra::ui::Rect area) {
    using kinetra::Vec2;
    if (!(area.size.x > 0) || !(area.size.y > 0))
        throw std::invalid_argument("A side-by-side view needs a nonempty area");
    if (area.size.y > area.size.x) {
        const float band = std::min(between_band, area.size.y / 3);
        const float half = (area.size.y - band) / 2;
        return {.a = {area.corner, {area.size.x, half}},
                .b = {area.corner + Vec2{0, half + band}, {area.size.x, area.size.y - half - band}},
                .between = {area.corner + Vec2{0, half}, {area.size.x, band}},
                .upright = true};
    }
    const float wanted = area.size.x < narrow_window ? between_column_narrow : between_column;
    const float column = std::min(wanted, area.size.x / 3);
    const float half = (area.size.x - column) / 2;
    return {.a = {area.corner, {half, area.size.y}},
            .b = {area.corner + Vec2{half + column, 0}, {area.size.x - half - column, area.size.y}},
            .between = {area.corner + Vec2{half, 0}, {column, area.size.y}},
            .upright = false};
}

template <class Ticks, class Step> std::uint64_t lockstep(std::uint64_t leader, Ticks ticks, Step step) {
    std::uint64_t taken = 0;
    for (std::uint64_t now = ticks(); now < leader; ++taken) {
        step();
        const std::uint64_t next = ticks();
        if (next <= now)
            break;
        now = next;
    }
    return taken;
}

struct PairedMeasure {
    std::string name;
    double a{}, b{};
    bool lower_better{true};
};

enum class Better { neither, a, b };

inline Better better(const PairedMeasure &measure) {
    if (measure.a == measure.b)
        return Better::neither;
    return (measure.a < measure.b) == measure.lower_better ? Better::a : Better::b;
}

inline std::string measure_text(double value) {
    std::ostringstream text;
    text.setf(std::ios::fixed);
    const double tenths = value * 10;
    const bool whole =
        !(tenths > -1e15 && tenths < 1e15) ||
        (tenths == double(static_cast<std::int64_t>(tenths)) && static_cast<std::int64_t>(tenths) % 10 == 0);
    text.precision(whole ? 0 : 1);
    text << value;
    return text.str();
}
}
