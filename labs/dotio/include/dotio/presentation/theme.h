#pragma once

#include <kinetra/view/ui/theme.h>

namespace dotio {

constexpr kinetra::ui::Theme theme() {
    kinetra::ui::Theme look = kinetra::ui::default_theme();
    look.colors.accent = {0.88f, 0.52f, 0.63f};
    look.colors.band = {0.246f, 0.178f, 0.231f};
    look.font = kinetra::ui::FontStyle::pixel;
    return look;
}

}
