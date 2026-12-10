#pragma once
// The style mockup of the UI kit (SMB-M87/Kinetra-Lab#701): one screen of the kit's widgets in
// the Calm look, which the user picked on 2026-12-10 from three mockups (#745) and which
// Kinetra's default_theme() takes over.
#include "capture/scenes/scenes.h"

#include <kinetra/view/ui/theme.h>

#include <vector>

namespace capture {

/// The Calm look: the kit's slate blue, slightly round corners and a soft shadow. Kinetra's
/// default_theme() since SMB-M87/Kinetra#317, so this returns it.
kinetra::ui::Theme calm_theme();

/// The mockup's scene, `style-calm`, a screenshot of Gallery::style rendered only by name.
std::vector<Scene> style_scenes();
} // namespace capture
