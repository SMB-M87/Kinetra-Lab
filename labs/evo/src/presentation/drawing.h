#pragma once

#include <kinetra/runtime/engine.h>
#include <kinetra/simulation/math.h>
#include <kinetra/view/ui/layout.h>

#include <algorithm>
#include <cctype>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace evo {

inline kinetra::Color scaled(kinetra::Color color, float share) {
    return {color.r * share, color.g * share, color.b * share, color.a};
}

inline kinetra::Color see_through(kinetra::Color color, float alpha) {
    return {color.r, color.g, color.b, alpha};
}

inline void screen_line(kinetra::Runtime &runtime, kinetra::Vec2 from, kinetra::Vec2 to, float width,
                        kinetra::Color color) {
    const auto &camera = runtime.camera;
    runtime.renderer().line(camera.screen_to_world(from), camera.screen_to_world(to),
                            width / camera.pixels_per_unit, color);
}

inline std::string capitals(std::string_view name) {
    std::string shown(name);
    std::ranges::transform(shown, shown.begin(), [](char letter) {
        return static_cast<char>(std::toupper(static_cast<unsigned char>(letter)));
    });
    return shown;
}

void draw_ring(kinetra::Runtime &runtime, kinetra::Vec2 at, float radius, float share, float width,
               kinetra::Color full, kinetra::Color empty, bool from_top = false);
void draw_cell(kinetra::Runtime &runtime, kinetra::ui::Rect rect, std::string_view label, float scale,
               bool lit, bool available = true);
void draw_sheet_grip(kinetra::Runtime &runtime, kinetra::ui::Rect bounds);

inline constexpr kinetra::Color energy_color{0.41f, 0.87f, 0.72f};

inline kinetra::ui::Rect rect_of(kinetra::Aabb box) {
    return {box.min, box.max - box.min};
}

std::optional<kinetra::Aabb> nearest_free(kinetra::Vec2 wanted, kinetra::Vec2 size, const kinetra::Aabb &room,
                                          std::span<const kinetra::Aabb> taken);

}
