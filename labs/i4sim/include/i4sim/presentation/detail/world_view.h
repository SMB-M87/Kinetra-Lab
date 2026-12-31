#pragma once
#include "i4sim/presentation/detail/feedback.h"
#include "i4sim/presentation/theme.h"
#include "i4sim/simulation/simulation.h"
#include "i4sim/simulation/view.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/ui/frame.h>
#include <kinetra/simulation/geometry.h>
#include <kinetra/view/scene_camera.h>
#include <kinetra/view/trail.h>
#include <kinetra/view/ui/theme.h>

#include <array>
#include <cstddef>
#include <functional>
#include <optional>
#include <vector>

namespace i4sim {
inline constexpr kinetra::Color world_background{0.045f, 0.055f, 0.07f};

namespace plan_color {
inline constexpr kinetra::Color floor{0.13f, 0.15f, 0.18f}, blocked_cell{0.065f, 0.075f, 0.09f},
    grid_line{0.3f, 0.35f, 0.4f}, border{1, 0.4f, 0.1f};
}

namespace force_color {
inline constexpr auto categories = kinetra::ui::default_theme().colors.categories;
inline constexpr kinetra::Color seek = categories[2], collision = categories[5], border = categories[0],
                                predictive = categories[6], result{1, 1, 1}, velocity = categories[1];
inline constexpr std::array all{seek, collision, border, predictive, result, velocity};
}

namespace aid_color {
inline constexpr kinetra::Color encounter{0.4f, 0.9f, 0.4f}, wanted{0.6f, 0.5f, 1}, trail{0.8f, 0.8f, 0.8f},
    sensing{1, 0.9f, 0.7f};
inline constexpr std::array all{encounter, wanted, trail, sensing};
}

namespace mover_color {
inline constexpr kinetra::Color normal{.7f, .7f, .7f}, alert{1, 0, 0}, selection{1, 1, 0};
inline constexpr std::array all{normal, alert, selection};
}

namespace producer_color {
inline constexpr kinetra::Color kuka{.75f, .375f, 0}, staubli{.8f, .7f, .1f}, viper{1, 1, 1},
    manual{0.55f, 0.8f, 0.9f}, blocked{0.85f, 0.5f, 0.4f};
inline constexpr std::array all{kuka, staubli, viper, manual, blocked};
}

namespace traffic_color {
inline constexpr kinetra::Color junction{0, 0.8f, 1}, corridor{0.2f, 0.5f, 1}, exit_reservation{0.6f, 1, 0};
inline constexpr std::array all{junction, corridor, exit_reservation};
}

namespace target_color {
inline constexpr kinetra::Color route{0.15f, 0.3f, 1}, retreat{0.6f, 0.4f, 0.65f}, passing{0.7f, 0.15f, 0.8f};
inline constexpr std::array all{route, retreat, passing};
}

namespace disruption_color {
inline constexpr kinetra::Color closed{0.42f, 0.46f, 0.55f}, barrier{0.6f, 0.6f, 1}, rush{0, 1, 1};
inline constexpr std::array all{closed, barrier, rush};
}

namespace feedback_color {
inline constexpr kinetra::Color blocked = mover_color::alert, freed = mover_color::normal,
                                order_done = theme().colors.accent;
inline constexpr std::array all{blocked, freed, order_done};
}

struct ReservedStretch {
    std::size_t mover{};
    float ahead{};
    kinetra::Vec2 from, to;
};

struct ReservedEnd {
    std::size_t mover{};
    kinetra::Vec2 position;
};

struct ReservationBands {
    std::vector<ReservedStretch> stretches;
    std::vector<ReservedEnd> ends;
};

ReservationBands reservation_bands(const Simulation &simulation);
kinetra::ConvexShape reserved_outline(const Simulation &simulation, const ReservedStretch &stretch);
kinetra::Color reservation_color(std::size_t mover);
kinetra::Color reservation_color(std::size_t mover, float ahead);

kinetra::Color heatmap_color(float share);
kinetra::Color station_color(Model model);
kinetra::Color stop_color(kinetra::Color station);

inline constexpr float arrow_reference_extents = 1;
inline float arrow_reference(const Simulation &simulation) {
    return arrow_reference_extents * simulation.blueprint().mover_max_extent;
}

using MoverTrails = std::function<const kinetra::Trail *(std::size_t)>;

void draw_world(kinetra::Runtime &runtime, const Simulation &simulation, const ViewLayers &layers,
                std::optional<std::size_t> selected_mover, const MoverTrails &trails = {},
                kinetra::SceneView view = {});
void draw_world(kinetra::Runtime &runtime, const Simulation &simulation, const ViewLayers &layers,
                std::optional<std::size_t> selected_mover, float blend, const MoverTrails &trails = {},
                kinetra::SceneView view = {});

void draw_feedback(kinetra::Runtime &runtime, const Simulation &simulation, const Feedback &feedback,
                   kinetra::SceneView view = {});

void draw_selected_aisle(kinetra::Runtime &runtime, const Simulation &simulation, int origin,
                         kinetra::SceneView view = {});

void explain_world(kinetra::ui::Frame &frame, const Simulation &simulation, const kinetra::SceneCamera &eye);

std::optional<kinetra::Color> layer_color(Layer layer);
}
