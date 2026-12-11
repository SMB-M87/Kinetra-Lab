#pragma once
// Dotio's look (SMB-M87/Kinetra-Lab#482): Kinetra's Calm theme with what makes it Dotio's. The
// user picked the accents (set B, soft) and the extras from the mockups on 2026-12-11; the four
// accents stay apart for every color vision (view/color_vision.h, tested with the launcher's registrations).

#include <kinetra/view/ui/theme.h>

namespace dotio {

/// Dotio's theme, playful: a rose accent, and the 5x7 pixel font for all its text, to go with its pixel art.
/// The band under the pointer is the panel's surface 22% of the way to the accent, so a lit row is the lab's
/// color, not Calm's blue. The session hands it to the Runtime every frame
/// (kinetra_lab::apply_accessibility()), so Kinetra's overlays and Dotio's own panels draw in it
/// wherever Dotio starts; the launcher's registration also passes it, for Dotio's row.
constexpr kinetra::ui::Theme theme() {
    kinetra::ui::Theme look = kinetra::ui::default_theme();
    look.colors.accent = {0.88f, 0.52f, 0.63f};
    look.colors.band = {0.246f, 0.178f, 0.231f};
    look.font = kinetra::ui::FontStyle::pixel;
    return look;
}

} // namespace dotio
