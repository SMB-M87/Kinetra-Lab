#pragma once
// Demo's look (SMB-M87/Kinetra-Lab#482): Kinetra's Calm theme with what makes it Demo's. The
// user picked the accents (set B, soft) and the extras from the mockups on 2026-12-11; the four
// accents stay apart for every color vision (view/color_vision.h, tested with the launcher's registrations).

#include <kinetra/view/ui/theme.h>

namespace demo {

/// Demo's theme, neutral: Calm itself, its accent Calm's blue. The session hands it to the Runtime every
/// frame (kinetra_lab::apply_accessibility()), so Kinetra's overlays and Demo's own panels draw in it
/// wherever Demo starts; the launcher's registration also passes it, for Demo's row.
constexpr kinetra::ui::Theme theme() {
    return kinetra::ui::default_theme();
}

} // namespace demo
