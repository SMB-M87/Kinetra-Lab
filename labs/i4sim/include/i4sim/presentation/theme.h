#pragma once
// i4sim's look (SMB-M87/Kinetra-Lab#482): Kinetra's Calm theme with what makes it i4sim's. The
// user picked the accents (set B, soft) and the extras from the mockups on 2026-12-11; the four
// accents stay apart for every color vision (view/color_vision.h, tested with the launcher's registrations).

#include <kinetra/view/ui/theme.h>

namespace i4sim {

/// i4sim's theme, tight and industrial: a soft amber accent, square corners, no shadow, shorter rows and less
/// padding. The band under the pointer is the panel's surface 22% of the way to the accent, so a lit row is
/// the lab's color, not Calm's blue. The session hands it to the Runtime every frame
/// (kinetra_lab::apply_accessibility()), so Kinetra's overlays and i4sim's own panels draw in it
/// wherever i4sim starts; the launcher's registration also passes it, for i4sim's row.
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

} // namespace i4sim
