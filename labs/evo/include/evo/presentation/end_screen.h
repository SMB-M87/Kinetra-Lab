#pragma once

#include "evo/application.h"
#include "evo/run_end.h"

#include <kinetra/runtime/settings_view.h>
#include <kinetra/runtime/ui/end_screen.h>
#include <kinetra/runtime/ui/frame.h>
#include <kinetra/view/slowdown.h>
#include <kinetra/view/ui/layout.h>
#include <kinetra/view/ui/tree_rows.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace evo {

inline constexpr double end_hold_seconds = 1, end_lock_seconds = 0.5;
inline constexpr float end_narrow_width = 480;
inline constexpr std::string_view look_label = "LOOK IN LAB", brief_look_label = "LAB",
                                  launcher_label = "LAUNCHER", send_label = "SEND", earlier_label = "EARLIER";

enum class EndChoice : std::uint8_t { none, again, lab, launcher, send, go_on };

struct EndButton {
    std::string full, brief;
    std::string_view card;
    EndChoice choice{EndChoice::none};
    std::string label{full};
};
std::vector<EndButton> end_buttons(std::string_view leaver = {});

std::string_view end_card(Ending ending);
std::string end_title(const RunEnd &end, std::string_view line);
std::string end_reason(const RunEnd &end, std::string_view line, const WorldSettings &settings);
kinetra::ui::EndScreen end_screen_of(const RunEnd &end, std::string_view line, const WorldSettings &settings);

void fit_end_screen(kinetra::ui::EndScreen &screen, const kinetra::ui::Frame &frame, kinetra::ui::Rect area,
                    std::vector<EndButton> &buttons);
void fit_end_screen(kinetra::ui::EndScreen &screen, const kinetra::ui::Frame &frame, kinetra::ui::Rect area);

std::vector<kinetra::ui::TreeNode> family_nodes(const std::vector<Kin> &family);
std::vector<std::pair<std::size_t, std::size_t>> second_lines(const std::vector<Kin> &family,
                                                              std::span<const kinetra::ui::TreePlace> places);
std::optional<std::size_t> last_to_die(const std::vector<Kin> &family,
                                       const std::vector<kinetra::ui::TreePlace> &places);

class EndCard {
  public:
    void follow(const Application &application, double elapsed, bool modal);
    const kinetra::ui::EndScreen *screen() const { return screen_ ? &*screen_ : nullptr; }
    EndChoice frame(kinetra::ui::Frame &frame, kinetra::Vec2 viewport,
                    const kinetra::SettingsOverlay &settings, bool explaining);
    void refuse(std::string reason);
    void clear() { *this = {}; }

  private:
    void place_family(kinetra::ui::Rect view);
    void draw_family(kinetra::ui::Frame &frame, kinetra::ui::Rect view);
    void explain(kinetra::ui::Frame &frame, const kinetra::ui::EndScreenLayout &layout) const;

    kinetra::Slowdown hold_{0, end_hold_seconds};
    std::optional<kinetra::ui::EndScreen> screen_;
    kinetra::ui::EndScreenState state_;
    std::vector<EndButton> buttons_;
    std::vector<Rung> rungs_;
    std::vector<Kin> family_;
    bool won_{};
    std::optional<NewcomerEnd> newcomer_;
    kinetra::ui::Rect placed_in_{};
    std::vector<kinetra::ui::TreePlace> places_;
};

}
