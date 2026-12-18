#pragma once
#include <kinetra/runtime/engine.h>
#include <kinetra/simulation/math.h>

#include <cstdint>
#include <string_view>
#include <vector>

namespace capture {
struct Canvas {
    int width{}, height{};
    std::vector<std::uint8_t> rgb;

    Canvas(int width, int height);
    kinetra::Color pixel(int x, int y) const;
};

inline constexpr int glyph_cell_width = 6, glyph_height = 7;

int text_width(std::string_view text, int scale);

void fill(Canvas &canvas, kinetra::Vec2 corner, kinetra::Vec2 size, kinetra::Color color);

void draw_text(Canvas &canvas, std::string_view text, kinetra::Vec2 corner, int scale, kinetra::Color color);

void draw_ring(Canvas &canvas, kinetra::Vec2 center, float radius, float thickness, kinetra::Color color);

inline constexpr int pointer_width = 24, pointer_height = 38;

void draw_pointer(Canvas &canvas, kinetra::Vec2 tip);

inline constexpr int keycap_height = 34, keycap_padding = 10;

int keycap_width(std::string_view label);

void draw_keycap(Canvas &canvas, std::string_view label, kinetra::Vec2 corner, float strength);

void dim(Canvas &canvas, float brightness);
}
