#pragma once
#include "i4sim/simulation/disruption.h"
#include "i4sim/simulation/simulation.h"

#include <kinetra/view/actions.h>
#include <kinetra/view/camera.h>
#include <kinetra/view/scene_camera.h>
#include <kinetra/view/ui/layout.h>
#include <kinetra/view/ui/theme.h>

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace kinetra {
class Runtime;
}

namespace i4sim {
inline constexpr std::string_view disruption_chip_card = "i4sim.disruption.chip";
inline constexpr std::string_view recovery_panel_card = "i4sim.disruption.recovery";

struct DisruptionChip {
    kinetra::ui::Rect rect;
    std::string label;
    Disruption disruption;
};

std::string disruption_chip_label(Disruption next, kinetra::Device device);
struct RecoveryPanel {
    kinetra::ui::Rect rect;
    std::vector<std::string> lines;
};

std::vector<std::string> recovery_lines(const Simulation &simulation);
kinetra::ui::Rect recovery_panel_rect(kinetra::Vec2 viewport, std::size_t lines, float line_height,
                                      float widest);
std::optional<DisruptionChip> place_disruption_chip(const Simulation &simulation, Disruption next,
                                                    const kinetra::Camera2D &camera, kinetra::Device device,
                                                    float density, float text_width,
                                                    std::optional<kinetra::ui::Rect> avoid,
                                                    kinetra::SceneView view = {});
std::vector<DisruptionChip> place_disruption_chips(const Simulation &simulation,
                                                   std::span<const Disruption> all,
                                                   const kinetra::Camera2D &camera, kinetra::Device device,
                                                   float density, float text_width,
                                                   std::optional<kinetra::ui::Rect> avoid,
                                                   kinetra::SceneView view = {});
bool disruption_chip_hit(const DisruptionChip &chip, kinetra::Vec2 point, kinetra::Device device,
                         float density);

std::optional<RecoveryPanel> recovery_panel(const kinetra::ui::Theme &theme, kinetra::Vec2 viewport,
                                            const Simulation &simulation);
std::optional<DisruptionChip> disruption_chip(const kinetra::ui::Theme &theme, const Simulation &simulation,
                                              std::optional<Disruption> next, const kinetra::Camera2D &camera,
                                              kinetra::Device device, float density,
                                              std::optional<kinetra::ui::Rect> avoid,
                                              kinetra::SceneView view = {});
std::vector<DisruptionChip> disruption_chips(const kinetra::ui::Theme &theme, const Simulation &simulation,
                                             std::span<const Disruption> next,
                                             const kinetra::Camera2D &camera, kinetra::Device device,
                                             float density, std::optional<kinetra::ui::Rect> avoid,
                                             kinetra::SceneView view = {});
void draw_disruption_chip(kinetra::Runtime &runtime, const DisruptionChip &chip, bool lit);
void draw_recovery_panel(kinetra::Runtime &runtime, const RecoveryPanel &panel);
}
