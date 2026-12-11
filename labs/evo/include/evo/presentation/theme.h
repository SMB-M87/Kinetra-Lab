#pragma once
// Evo's look (SMB-M87/Kinetra-Lab#482): Kinetra's Calm theme with what makes it Evo's. The
// user picked the accents (set B, soft) and the extras from the mockups on 2026-12-11; the four
// accents stay apart for every color vision (view/color_vision.h, tested with the launcher's registrations).

#include <kinetra/view/ui/theme.h>

namespace evo {

/// Evo's theme, a mint accent. The band under the pointer is the panel's surface 22% of the way to the
/// accent, so a lit row is the lab's color, not Calm's blue. The session hands it to the Runtime every frame
/// (kinetra_lab::apply_accessibility()), so Kinetra's overlays and Evo's own panels draw in it
/// wherever Evo starts; the launcher's registration also passes it, for Evo's row.
constexpr kinetra::ui::Theme theme() {
    kinetra::ui::Theme look = kinetra::ui::default_theme();
    look.colors.accent = {0.41f, 0.87f, 0.72f};
    look.colors.band = {0.142f, 0.255f, 0.250f};
    return look;
}

} // namespace evo
