#pragma once

#include "i4sim/simulation/run_report.h"
#include <kinetra/runtime/settings_view.h>
#include <kinetra/runtime/ui/end_screen.h>
#include <kinetra/view/ui/layout.h>
#include <limits>
#include <optional>
#include <string>
#include <string_view>

namespace kinetra {
class Runtime;
}

namespace kinetra::ui {
class Frame;
}

namespace i4sim {

inline constexpr std::string_view report_screen_card = "i4sim.report.screen";
inline constexpr std::string_view report_button_card = "i4sim.report.button";
inline constexpr std::string_view report_button_label = "REPORT";

std::string clock_text(double seconds);
std::string short_clock(double seconds);
kinetra::ui::EndScreen end_report_screen(const RunReport &report, bool stall_causes = true);
kinetra::ui::EndScreen fitted_report_screen(const kinetra::ui::Frame &frame, kinetra::ui::Rect area,
                                            const RunReport &report);
inline constexpr float roomy_window = std::numeric_limits<float>::infinity();
struct RunToolbar {
    kinetra::ui::Rect report, compare, edit;
};
RunToolbar run_toolbar(kinetra::GifButton gif, float window_width);
kinetra::ui::Rect report_button_rect(kinetra::GifButton gif = kinetra::GifButton::hidden,
                                     float window_width = roomy_window);
std::optional<kinetra::ui::Rect> busiest_view(const kinetra::ui::Frame &frame, kinetra::ui::Rect area,
                                              const kinetra::ui::EndScreen &screen);
void draw_report_button(kinetra::Runtime &runtime, bool lit,
                        kinetra::GifButton gif = kinetra::GifButton::hidden);
void draw_busiest(kinetra::ui::Frame &frame, kinetra::ui::Rect view, const Presence &presence, float opacity);

}
