#pragma once
// The screen-space text of an i4sim frame: statistics, messages, inspection and scene
// description, and the RUN button of a blueprint that awaits its start.
#include "i4sim/controller.h"
#include "i4sim/simulation/simulation.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/ui/frame.h>
#include <kinetra/runtime/ui/touch_controls.h>
#include <kinetra/simulation/math.h>

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace i4sim {
/// What the HUD shows besides the simulation's own state. The views are read during
/// draw_hud only.
struct HudContent {
    /// Whether the two statistics lines at the bottom show.
    bool statistics{true};
    /// Producer to inspect, by index into the producer list.
    std::optional<std::size_t> selected_producer;
    /// One line about the scene that runs; empty for none.
    std::string_view description;
    /// A message for the operator, such as a rejected goal; empty for none.
    std::string_view message;
    /// Ticks per second the clock reached, shown before the UPS it asks for (`UPS 9800/1000000`): lower when
    /// the processor cannot keep up or the run is paused.
    double measured_ups{};
    /// The on-screen controls, when the session has them: while they show
    /// (kinetra::ui::TouchControls::shown()), all the text moves between them (hud_place()).
    const kinetra::ui::TouchControls<FactoryAction> *controls{};
};

/// i4sim's on-screen controls for touch: the move stick bottom left, which pans the camera;
/// bottom right the pause button `||` in the corner, then the restart button `R` above it.
/// The session's explain mode gives the controls their cards in this order: keep the two the
/// same.
kinetra::ui::TouchControls<FactoryAction> touch_controls();

/// Where the HUD's text lies across the viewport: the left edge of every line and its scale.
struct HudPlace {
    /// Left edge of the text in screen pixels.
    float left{};
    /// Screen pixels per font pixel.
    float scale{};
    /// Width in font pixels (at scale 1) that a line may take: where the message wraps.
    float width{};
    /// The top of HUD line `line` (1 is the lowest) at this scale in `viewport`: exactly
    /// kinetra::hud::line_top() at kinetra::hud::text_scale.
    float line_top(kinetra::Vec2 viewport, int line) const;
};
/// Where draw_hud() puts its text for `content`: at the left margin at kinetra::hud::text_scale,
/// a line as wide as the viewport allows (kinetra::hud::line_width()). While the content's
/// controls show, centered between the inner edges of the left corner's controls and the right
/// corner's, and scaled down where the widest line of the statistics, the inspection and the
/// description would not fit there.
HudPlace hud_place(kinetra::Vec2 viewport, const Simulation &simulation, const HudContent &content);

/// One counter of a statistics line, such as `CONTACTS 3`, and its explain card.
struct HudCounter {
    std::string text;
    std::string_view card;
};

/// HUD lines of the text above the statistics, counted from the bottom of the viewport as
/// kinetra::hud::line_top() counts them (1 is the lowest).
struct HudLines {
    /// Lowest line of the message, directly above the two statistics lines.
    int message{};
    /// The inspection of the selected producer, directly above the message.
    int inspection{};
    /// The scene description, one empty line above the inspection.
    int description{};
};

/// Where the HUD puts its text when the message takes `message_lines` lines (zero for none):
/// the statistics keep lines 1 and 2 even when hidden, the message comes next, and the
/// inspection and the description move up by its lines. Throws std::invalid_argument for a
/// negative count.
HudLines hud_lines(int message_lines);

/// Draws the HUD inside a frame that the caller began, in logical screen pixels, in the
/// shared HUD style (kinetra/runtime/hud_text.h): the statistics on the two bottom lines, the
/// message in red directly above them, wrapped to the line's width and at most four lines, then
/// the inspection of the selection and the description, placed by hud_lines() and hud_place().
/// Reads the simulation only. Throws std::out_of_range for a selected index outside its list.
void draw_hud(kinetra::Runtime &runtime, const Simulation &simulation, const HudContent &content);

/// Top of the highest line draw_hud() draws for `content` in a viewport of `viewport` logical
/// pixels, in screen pixels: the description, else the producer inspection, else the message,
/// else the two statistics lines, which keep their place even when hidden. What lies above it,
/// such as the hint strip, covers no HUD text.
float hud_top(kinetra::Vec2 viewport, const Simulation &simulation, const HudContent &content);

/// Registers with `frame`, for explain mode, what draw_hud() shows for the same content in a
/// viewport of `viewport` logical pixels: each counter of the statistics lines as its own
/// element (labs/i4sim/docs/cards.md, "The HUD"), the message, the producer inspection and the
/// description.
void explain_hud(kinetra::ui::Frame &frame, kinetra::Vec2 viewport, const Simulation &simulation,
                 const HudContent &content);
/// Registers the RUN button in `box`, as draw_start_button() draws it.
void explain_start_button(kinetra::ui::Frame &frame, kinetra::Aabb box);

/// Draws the RUN button in `box`, screen pixels from start_button(), inside a frame that
/// the caller began: a panel with a play mark, RUN and CLICK OR SPACE in one row centered in
/// the box (the hint left out when the box is too narrow for it), in the accent color when
/// `lit` because the pointer is over it.
void draw_start_button(kinetra::Runtime &runtime, kinetra::Aabb box, bool lit);
} // namespace i4sim
