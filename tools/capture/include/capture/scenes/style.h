#pragma once
// The style mockups of the UI kit (SMB-M87/Kinetra-Lab#701): one screen of the kit's widgets
// drawn in three looks, two cartoony and one calmer, from which the user picks the kit's
// default_theme().
#include "capture/scenes/scenes.h"

#include <kinetra/view/ui/theme.h>

#include <array>
#include <string_view>
#include <vector>

namespace capture {

/// One look of the mockups: the scene's name and its theme.
struct StyleLook {
    std::string_view scene;
    kinetra::ui::Theme theme;
};

/// The three looks, in the order the mockups show them: `style-calm`, `style-soft` (cartoony,
/// rounded and pastel) and `style-bold` (cartoony, thick outlines and hard shadows).
std::array<StyleLook, 3> style_looks();

/// The mockups' scenes, screenshots of Gallery::style named after their look, rendered only by
/// name.
std::vector<Scene> style_scenes();
} // namespace capture
