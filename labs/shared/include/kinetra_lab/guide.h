#pragma once

// Contract of the shared guide (issue 500, step 1): the `?` button, the hint strip, the tour and
// explain mode of Kinetra's UI kit, run in the kit's frame order for any Lab session. Demo's
// session wires these by hand today (labs/demo/src/presentation/session.cpp); step 1 moves that
// wiring here so i4sim and Dotio use the same code. The definitions follow in step 1.

#include <kinetra/runtime/ui/explain_mode.h>
#include <kinetra/runtime/ui/frame.h>
#include <kinetra/runtime/ui/hints.h>
#include <kinetra/runtime/ui/tour.h>
#include <kinetra/view/camera.h>
#include <kinetra/view/input.h>
#include <kinetra/view/ui/explain.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace kinetra_lab {

/// What the guide remembers across the sessions of one launcher run, kept by the launcher per
/// application: a skipped tour or a gone hint stays gone in every scene of that application.
struct GuideMemory {
    /// Whether the tour still starts by itself where the application asks for it: until it has
    /// started once, or ended (Skip or DONE) after `?` started it.
    bool tour_due{true};
    /// The hints that went this run: done, dismissed, or skipped with the tour.
    kinetra::ui::HintState hints{};
};

/// The UI kit's helpers for one Lab session. The session keeps one, registers everything it
/// draws with the frame that frame() hands to its `screen` callback, and calls frame() twice per
/// frame: from advance() without a runtime (acts on presses) and from render() with one, over
/// shown_input() (draws, without presses).
class Guide {
  public:
    /// `catalog` holds the application's cards; `help_card` and `hints_card` are the card ids of
    /// the `?` button and the hint strip; `memory` is the launcher's, or a fresh one.
    Guide(kinetra::ui::CardCatalog catalog, std::shared_ptr<GuideMemory> memory, std::string help_card,
          std::string hints_card);

    /// The tour's steps and the hints, in the order they show.
    void set_steps(std::vector<kinetra::ui::TourStep> steps);
    void set_hints(std::vector<kinetra::ui::Hint> hints);
    /// Starts the tour when `here` and the memory says it is still due; it is then no longer due.
    void start_tour_if_due(bool here);

    /// `pointer` for everything under the guide: without its presses where they land on `?`, on
    /// the current hint (unless `modal`) or on last frame's tour card; with them otherwise.
    kinetra::Input world_input(const kinetra::Input &pointer, const kinetra::Camera2D &camera,
                               bool modal) const;

    /// One frame of the kit over `input`: covers the tour card, lets `screen` register what the
    /// session shows, then the `?` button, the hints (not while `modal`), the tour and explain
    /// mode. Draws with `runtime`, or nothing without one. Keeps what was registered.
    void frame(const kinetra::Input &input, const kinetra::Camera2D &camera, double elapsed,
               kinetra::Runtime *runtime, bool modal,
               const std::function<void(kinetra::ui::Frame &)> &screen);

    /// Remembers `pointer` without its presses (buttons held stay held) for render()'s frame().
    void remember_shown(const kinetra::Input &pointer);
    const kinetra::Input &shown_input() const;

    /// What the last frame registered, and the cards it is checked against (ui::unexplained).
    const kinetra::ui::ExplainRegistry &explained() const;
    const kinetra::ui::CardCatalog &cards() const;
    /// Whether explain mode is on, for a hint's `done`.
    bool explaining() const;
};

} // namespace kinetra_lab
