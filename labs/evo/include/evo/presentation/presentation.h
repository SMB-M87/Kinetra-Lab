#pragma once

#include "evo/application.h"

#include <kinetra/runtime/debug_menu.h>
#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/settings_view.h>

#include <cstdint>
#include <optional>
#include <string_view>

namespace evo {

/// The body color of a creature of `tribe` at full energy; one hue per tribe, repeating
/// after eight.
kinetra::Color tribe_color(std::uint8_t tribe);
/// The color of a creature of `tribe` with `body` at full energy: its tribe's color turned
/// around the color wheel by its hue (evo::Body::hue), with the same saturation and value;
/// exactly its tribe's color at a hue of 0.
kinetra::Color creature_color(std::uint8_t tribe, const Body &body);

struct BrainPanel {
    kinetra::Aabb bounds, camera_button, name_button;
};

/// Screen rectangles shared by the rendered panel and its pointer controls.
BrainPanel brain_panel(kinetra::Vec2 viewport);

/// Builds the Evo settings panel, borrowing flags from `application` for its lifetime.
kinetra::SettingsOverlay make_settings(Application &application);

/// Draws one frame of `application`: the meadow and everything in it, the selected
/// creature's senses and brain, the statistics lines and the population graph while
/// Application::statistics is on, the frame times, the debug menu and the settings panel.
/// `name_draft`, when present, is the text being entered in the selected creature's name field.
void render(kinetra::Runtime &runtime, Application &application, const kinetra::SettingsOverlay &settings,
            const kinetra::DebugMenu &menu, std::optional<std::string_view> name_draft = std::nullopt);

} // namespace evo
