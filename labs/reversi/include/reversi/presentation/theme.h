#pragma once

#include <kinetra/view/input.h>
#include <kinetra/view/ui/theme.h>

#include <array>

namespace reversi {
constexpr kinetra::ui::Theme theme() {
    kinetra::ui::Theme look = kinetra::ui::default_theme();
    look.colors.accent = {0.64f, 0.43f, 0.96f};
    look.colors.band = {0.205f, 0.180f, 0.300f};
    return look;
}

namespace board_color {
inline constexpr kinetra::Color square{0.11f, 0.35f, 0.28f};
inline constexpr kinetra::Color lit_square{0.16f, 0.45f, 0.36f};
inline constexpr kinetra::Color line{0.05f, 0.17f, 0.13f};
inline constexpr kinetra::Color black{0.06f, 0.07f, 0.10f};
inline constexpr kinetra::Color white{0.93f, 0.95f, 0.97f};
inline constexpr kinetra::Color rim{0.56f, 0.61f, 0.69f};
inline constexpr kinetra::Color choice{0.80f, 0.72f, 1.00f};
inline constexpr kinetra::Color newest{0.93f, 0.45f, 0.35f};
inline constexpr std::array all{square, black, white, choice, newest};
}
}
