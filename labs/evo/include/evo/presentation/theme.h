#pragma once

#include <kinetra/view/ui/theme.h>

namespace evo {

constexpr kinetra::ui::Theme theme() {
    kinetra::ui::Theme look = kinetra::ui::default_theme();
    look.colors.accent = {0.41f, 0.87f, 0.72f};
    look.colors.band = {0.142f, 0.255f, 0.250f};
    return look;
}

}
