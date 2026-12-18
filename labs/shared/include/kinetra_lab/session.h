#pragma once

#include "kinetra_lab/debug.h"
#include "kinetra_lab/sound.h"
#include <kinetra/runtime/debug_menu.h>
#include <kinetra/runtime/session.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/simulation/clock.h>
#include <kinetra/simulation/log.h>
#include <kinetra/view/actions.h>
#include <kinetra/view/debug_menu.h>
#include <kinetra/view/ui/explain.h>

#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace kinetra_lab {
/// Height in logical pixels that every Lab session keeps free at the bottom of the window
/// for its statistics lines: the inspector ends above it (kinetra::inspector_area).
inline constexpr float statistics_space = 70;

/// Base of every Lab session. Lab applications leave through their settings panel (the
/// application's SCENARIOS, DIFFICULTY or BLUEPRINTS, or EXIT), the LAUNCHER button of the
/// page that leads to, an end screen's own LAUNCHER (Dotio's, #1056, which Escape takes too while
/// the card shows), or the window's close button; Escape never closes the window, because their
/// screens use it themselves.
class Session : public kinetra::Session {
  public:
    bool close_on_escape() const override { return false; }
    /// One-line summary of the session's state (pause, counters, last action) for tests
    /// and diagnostics. The window title shows only the application's name, so this text
    /// is never on screen.
    virtual std::string status() = 0;
    /// The rows of the session's debug menu as they stand, top to bottom, whether the menu
    /// shows or not; empty when the session has none at the moment. For tools and tests
    /// that click a row by its label instead of its number. The rows change with every
    /// click that opens a section or a list, so ask again after one.
    virtual std::vector<kinetra::DebugRowLabel> debug_rows() { return {}; }
    /// What the last frame showed, for explain mode (kinetra_lab/guide.h): every element and
    /// world object with the id of its card. A test requires that each id is among cards().
    /// Empty for a session without the guide.
    virtual const kinetra::ui::ExplainRegistry &explained() const {
        static const kinetra::ui::ExplainRegistry none;
        return none;
    }
    /// The device the user acted with last, as the guide saw it in the latest frame
    /// (Guide::device()): its kind chooses the hints' words. None until the session overrides
    /// it.
    virtual kinetra::Device device() const { return kinetra::Device::none; }
    /// The sound effects queued since the last render(), oldest first (SoundCues::pending(),
    /// labs/README.md, "Sound"): for tests, which see a moment's effect without a sound device.
    /// Empty for a session that plays none.
    virtual std::span<const SoundCues::Cue> sounds() const { return {}; }
    /// Every explain card of the application, from the card blocks of its cards page
    /// (`labs/<lab>/docs/cards.md`).
    virtual const kinetra::ui::CardCatalog &cards() const {
        static const kinetra::ui::CardCatalog none;
        return none;
    }
    /// From now on, every frame runs all the ticks that fell due, whatever they cost.
    ///
    /// By default a frame runs at most the ticks that fit in tick_share of its interval, at
    /// the cost the earlier ticks took in wall-clock time (kinetra::TickBudget), and drops
    /// the rest, so a slow machine slows the simulation down instead of the window. That
    /// cost differs between runs, and with it the ticks a frame runs. A tool that must draw
    /// the same picture on every run, such as the capture tool, calls this right after it
    /// creates the session; the frame then takes as long as its ticks need.
    void run_every_due_tick() { every_due_tick_ = true; }
    /// Whether run_every_due_tick() was called.
    bool runs_every_due_tick() const { return every_due_tick_; }
    /// Gives the session the run's log (kinetra_lab::RunLog), which the program owns and keeps
    /// alive while the session runs; null, the default, logs nothing. The launcher attaches it
    /// to every lab session it starts (launcher::Options::log). With it, the session sets the
    /// log's time every frame (log_time()), writes every change made through its debug menu as
    /// a swap record (logged()) and, in i4sim and Evo, its events, as the runs without a window
    /// do.
    void attach_log(kinetra::Log *log) { log_ = log; }
    /// The log attach_log() gave; null for none.
    kinetra::Log *log() const { return log_; }

  protected:
    /// The most ticks a frame of `interval` seconds may run: what `budget` allows in
    /// tick_share of it, or no limit after run_every_due_tick(). Throws
    /// std::invalid_argument for a negative or non-finite interval, as TickBudget does.
    std::uint64_t frame_tick_limit(const kinetra::TickBudget &budget, double interval) const {
        const auto allowed = budget.ticks(tick_share * interval);
        return every_due_tick_ ? std::numeric_limits<std::uint64_t>::max() : allowed;
    }

    /// Sets the attached log's time to `ticks`, the ticks the simulation has run, and the
    /// session's frame, which counts up by one per call: call it once per frame before the
    /// frame's input acts, and the records of a change made through the menu then carry the tick
    /// the change takes effect before. Does nothing without a log.
    void log_time(std::uint64_t ticks) {
        if (log_)
            log_->set_time({ticks, frame_});
        ++frame_;
    }
    /// `rows`, a debug menu's rows with their ids (kinetra_lab::name_rows()), each change
    /// through them written to the attached log as a `debug.swap` record at the log's time
    /// (kinetra::log_swaps()); `rows` unchanged without a log. Wrap the rows a click acts on.
    std::vector<kinetra::DebugEntry> logged(std::vector<kinetra::DebugEntry> rows) const {
        if (log_)
            kinetra::log_swaps(rows, *log_);
        return rows;
    }

  private:
    bool every_due_tick_{};
    kinetra::Log *log_{};
    std::uint64_t frame_{};
};

/// Where a click acts on the debug-menu row labelled `label` among `rows` (a session's
/// Session::debug_rows()), with the menu where the settings panel places it
/// (kinetra::SettingsOverlay::debug_menu_origin) in a window of `viewport` logical pixels: on
/// its label (kinetra::DebugMenu::row_point), or at panel x `panel_x` when given, such as a
/// stepper button. For tools and tests that click a row by its label. Throws
/// std::runtime_error when no row has `label` (debug_row, which lists the rows) or when the
/// row lies below the window's bottom edge, where a click would miss it: the open sections
/// make the menu longer than the window.
inline kinetra::Vec2 debug_row_point(kinetra::Vec2 viewport, std::span<const kinetra::DebugRowLabel> rows,
                                     std::string_view label, std::optional<float> panel_x = std::nullopt) {
    const std::size_t row = debug_row(rows, label);
    kinetra::DebugMenu menu;
    menu.screen_origin = kinetra::SettingsOverlay::debug_menu_origin;
    const auto point = panel_x ? menu.row_point(viewport, row, *panel_x) : menu.row_point(viewport, row);
    if (point.y >= viewport.y)
        throw std::runtime_error("The debug-menu row '" + std::string(label) + "' is row " +
                                 std::to_string(row) + ", below the bottom of a window " +
                                 std::to_string(int(viewport.y)) + " pixels high: close a section first");
    return point;
}

} // namespace kinetra_lab
