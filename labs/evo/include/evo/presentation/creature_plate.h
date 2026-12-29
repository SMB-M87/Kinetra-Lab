#pragma once

#include "evo/application.h"
#include "evo/inspection.h"
#include "evo/picking.h"
#include "evo/presentation/hand_controls.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/ui/frame.h>
#include <kinetra/view/scene_camera.h>

#include <cstdint>
#include <optional>
#include <string>

namespace evo {

struct CreaturePlate {
    const Creature *creature{};
    CreatureDetails details;
    std::string title;
    float share{};
    bool small{};
    kinetra::Aabb box;
};
std::optional<CreaturePlate> creature_plate(const Application &application, const kinetra::SceneCamera &eye,
                                            const std::optional<BrainPlace> &brain,
                                            const HandControls *controls = nullptr);
void draw_creature_plate(kinetra::Runtime &runtime, const CreaturePlate &plate);
void explain_creature_plate(kinetra::ui::Frame &frame, const Application &application,
                            const CreaturePlate &plate);

struct LooseNames {
    std::optional<std::uint32_t> on_plate{};
    float left{1};

    float share(std::uint32_t creature) const { return on_plate == creature ? left : 1; }
};
LooseNames loose_names(const Application &application, const kinetra::SceneCamera &eye);

}
