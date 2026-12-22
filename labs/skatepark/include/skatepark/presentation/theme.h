#pragma once

#include <kinetra/view/ui/theme.h>

namespace skatepark {

constexpr kinetra::ui::Theme theme() {
    kinetra::ui::Theme look = kinetra::ui::default_theme();
    look.colors.accent = {0.96f, 0.44f, 0.30f};
    look.colors.band = {0.27f, 0.17f, 0.16f};
    return look;
}

}
