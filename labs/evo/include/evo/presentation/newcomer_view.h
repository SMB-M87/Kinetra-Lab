#pragma once

#include "evo/application.h"
#include "evo/newcomer.h"
#include "evo/presentation/end_screen.h"
#include "evo/presentation/hand_controls.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/ui/end_screen.h>
#include <kinetra/runtime/ui/frame.h>
#include <kinetra/view/input.h>
#include <kinetra/view/scene_camera.h>
#include <kinetra/view/ui/layout.h>
#include <kinetra/view/ui/theme.h>

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace evo {

struct NewcomerTell {
    std::uint8_t tribe{};
    std::string name;
    std::string time;
    std::size_t living{};
    bool died_out{}, lasted{};
};
std::vector<NewcomerTell> newcomer_tells(std::span<const NewcomerLine> lines, const World &world);

struct NewcomerRow {
    kinetra::ui::Rect bounds, swatch;
    std::string words, beside;
};
struct NewcomerPanel {
    kinetra::ui::Rect bounds;
    float scale{1};
    std::string title;
    std::vector<NewcomerTell> tells;
    std::vector<NewcomerRow> rows;
};
inline constexpr float newcomer_panel_width = 180;
std::optional<NewcomerPanel> newcomer_panel(const Application &application, const kinetra::SceneCamera &eye,
                                            const HandControls *controls, const kinetra::ui::Theme &theme);

std::vector<kinetra::ui::Rect> panel_places(const Application &application, const kinetra::SceneCamera &eye,
                                            const HandControls *controls, const kinetra::ui::Theme &theme);

struct NewcomerPress {
    bool taken{};
    std::optional<std::uint32_t> follow;
};
NewcomerPress press_newcomers(const Application &application, const kinetra::Input &input,
                              const kinetra::SceneCamera &eye, const HandControls *controls,
                              const kinetra::ui::Theme &theme);
std::optional<std::uint32_t> pressed_name(const Application &application, const kinetra::SceneCamera &eye,
                                          kinetra::Vec2 at, float touch_minimum,
                                          const HandControls *controls = nullptr);
void draw_newcomers(kinetra::Runtime &runtime, const Application &application,
                    const kinetra::SceneCamera &eye, const HandControls *controls);
void explain_newcomers(kinetra::ui::Frame &frame, const Application &application,
                       const kinetra::SceneCamera &eye, const HandControls *controls);

inline constexpr std::string_view go_on_label = "KEEP WATCHING";
std::string family_of(std::string_view name);
std::string line_end_title(const NewcomerEnd &end, bool brief = false);
std::string line_end_reason(const NewcomerEnd &end, const WorldSettings &settings);
kinetra::ui::EndScreen line_end_screen(const NewcomerEnd &end, const WorldSettings &settings);
std::vector<EndButton> line_end_buttons();
void fit_line_end(kinetra::ui::EndScreen &screen, const kinetra::ui::Frame &frame, kinetra::ui::Rect area,
                  const NewcomerEnd &end, std::vector<EndButton> &buttons);
void explain_line_end(kinetra::ui::Frame &frame, const kinetra::ui::EndScreenLayout &layout);

}
