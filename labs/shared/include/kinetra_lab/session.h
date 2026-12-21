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
inline constexpr float statistics_space = 70;

class Session : public kinetra::Session {
  public:
    bool close_on_escape() const override { return false; }
    virtual std::string status() = 0;
    virtual std::vector<kinetra::DebugRowLabel> debug_rows() { return {}; }
    virtual const kinetra::ui::ExplainRegistry &explained() const {
        static const kinetra::ui::ExplainRegistry none;
        return none;
    }
    virtual bool explaining() const { return false; }
    virtual kinetra::Device device() const { return kinetra::Device::none; }
    virtual std::span<const SoundCues::Cue> sounds() const { return {}; }
    virtual const kinetra::ui::CardCatalog &cards() const {
        static const kinetra::ui::CardCatalog none;
        return none;
    }
    void run_every_due_tick() { every_due_tick_ = true; }
    bool runs_every_due_tick() const { return every_due_tick_; }
    void attach_log(kinetra::Log *log) { log_ = log; }
    kinetra::Log *log() const { return log_; }

  protected:
    std::uint64_t frame_tick_limit(const kinetra::TickBudget &budget, double interval) const {
        const auto allowed = budget.ticks(tick_share * interval);
        return every_due_tick_ ? std::numeric_limits<std::uint64_t>::max() : allowed;
    }

    void log_time(std::uint64_t ticks) {
        if (log_)
            log_->set_time({ticks, frame_});
        ++frame_;
    }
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

}
