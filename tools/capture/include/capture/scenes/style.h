#pragma once
// The style mockup of the UI kit (SMB-M87/Kinetra-Lab#701): one screen of the kit's widgets in
// the Calm look, which the user picked on 2026-12-10 from three mockups (#745) and which
// Kinetra's default_theme() takes over. Also the kit at work: Demo's explain mode, a clip for
// the release video.
#include "capture/scenes/scenes.h"

#include <kinetra/view/ui/theme.h>

#include <vector>

namespace capture {

/// The Calm look: the kit's slate blue, slightly round corners and a soft shadow. Kinetra's
/// default_theme() since SMB-M87/Kinetra#317, so this returns it.
kinetra::ui::Theme calm_theme();

/// The scenes of Gallery::style, rendered only by name: the mockup `style-calm`, a screenshot,
/// and `demo-explain-clip`, a clip of explain mode in Demo's Doorway at capture_seed.
std::vector<Scene> style_scenes();
} // namespace capture
