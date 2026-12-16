#pragma once
// The mockups of the launcher as cards (SMB-M87/Kinetra-Lab#937): three layouts, each as the
// first page and Demo's page, put to the user before the build.
#include "capture/scenes/scenes.h"

#include <vector>

namespace capture {

/// The scenes of Gallery::style for #937, rendered only by name: `launcher-cards-<a|b|c>-labs`
/// and `launcher-cards-<a|b|c>-demo`, screenshots at 1920 x 1080.
std::vector<Scene> launcher_card_scenes();
} // namespace capture
