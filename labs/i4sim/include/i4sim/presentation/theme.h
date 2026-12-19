#pragma once

#include <kinetra/view/ui/theme.h>

namespace i4sim {

constexpr kinetra::ui::Theme theme() {
    kinetra::ui::Theme look = kinetra::ui::default_theme();
    look.colors.accent = {0.89f, 0.71f, 0.41f};
    look.colors.band = {0.248f, 0.220f, 0.182f};
    auto &m = look.metrics;
    m.corner_radius = 0;
    m.shadow = {0, 0, 0, 0};
    m.row_height = 13;
    m.padding = 5;
    m.gap = 3;
    return look;
}

}
