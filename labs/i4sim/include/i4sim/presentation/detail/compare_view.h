#pragma once
#include "i4sim/control/blueprint_session.h"
#include "i4sim/control/compare.h"
#include "i4sim/presentation/end_report.h"
#include "i4sim/simulation/run_report.h"
#include "i4sim/simulation/simulation.h"
#include "kinetra_lab/side_by_side.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/view/camera.h>
#include <kinetra/view/input.h>
#include <kinetra/view/scene_camera.h>
#include <kinetra/view/ui/layout.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace i4sim {

inline constexpr float compare_panel_width = 320, compare_panel_margin = 8, compare_row_pitch = 38,
                       compare_row_pitch_least = 26, compare_row_gap = 4, compare_panel_title = 46,
                       compare_start_height = 36;
inline constexpr double compare_refresh_seconds = 0.5;
inline constexpr std::string_view compare_button_card = "i4sim.compare.button",
                                  compare_chooser_card = "i4sim.compare.chooser",
                                  compare_view_card = "i4sim.compare.view";

kinetra::ui::Rect compare_button_rect(kinetra::GifButton gif = kinetra::GifButton::hidden,
                                      float window_width = roomy_window);
void draw_compare_button(kinetra::Runtime &runtime, bool comparing, bool lit,
                         kinetra::GifButton gif = kinetra::GifButton::hidden);

struct ChooserLayout {
    kinetra::ui::Rect panel;
    std::vector<kinetra::ui::Rect> rows;
    kinetra::ui::Rect start;
};
ChooserLayout chooser_layout(kinetra::Vec2 viewport, kinetra::GifButton gif = kinetra::GifButton::hidden);

class CompareChooser {
  public:
    bool shown() const { return shown_; }
    void show(bool shown);
    void place_beside(kinetra::GifButton gif) { gif_ = gif; }
    std::size_t selected() const { return selected_; }
    CompareChoice choice() const { return compare_choices.at(selected_); }
    std::optional<CompareChoice> update(const kinetra::Input &input, kinetra::Vec2 viewport);
    bool covers(kinetra::Vec2 point, kinetra::Vec2 viewport) const;
    void draw(kinetra::Runtime &runtime, const MotionSettings &leader) const;

  private:
    kinetra::GifButton gif_{kinetra::GifButton::hidden};
    bool shown_{};
    std::size_t selected_{};
    std::optional<std::size_t> lit_;
    bool start_lit_{};
};

kinetra::ui::Rect compare_area(kinetra::Vec2 viewport);
std::vector<kinetra_lab::PairedMeasure> compare_measures(const RunReport &a, const RunReport &b);
std::string compare_tag(CompareChoice choice, const MotionSettings &settings);
std::string compare_tag(CompareChoice choice, const MotionSettings &shown, const MotionSettings &other);

struct CompareSelection {
    std::optional<std::size_t> mover;
    std::optional<int> aisle;
};

class CompareView {
  public:
    bool comparing() const { return run_.has_value(); }
    const ComparedRun *run() const { return run_ ? &*run_ : nullptr; }
    CompareChooser &chooser() { return chooser_; }
    const CompareChooser &chooser() const { return chooser_; }

    void start(const BlueprintSession &leader, CompareChoice choice);
    void end();
    void keep_up(const BlueprintSession &leader);
    void advance(const BlueprintSession &leader, double elapsed);
    const std::vector<kinetra_lab::PairedMeasure> &measures() const { return measures_; }
    const std::string &heading() const { return heading_; }
    void draw(kinetra::Runtime &runtime, const Simulation &leader, const kinetra::Camera2D &half,
              CompareSelection selection = {}, kinetra::SceneView view = {}) const;

  private:
    void refresh(const Simulation &leader);

    CompareChooser chooser_;
    std::optional<ComparedRun> run_;
    std::vector<kinetra_lab::PairedMeasure> measures_;
    std::string heading_;
    double since_refresh_{};
    std::uint64_t refreshed_ticks_{};
};
}
