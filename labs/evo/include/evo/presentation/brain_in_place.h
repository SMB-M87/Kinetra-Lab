#pragma once

#include "evo/application.h"
#include "evo/inspection.h"
#include "evo/presentation/brain_graph.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/ui/frame.h>
#include <kinetra/simulation/math.h>
#include <kinetra/view/scene_camera.h>

#include <optional>

namespace evo {

struct BrainPlace {
    const Creature *creature{};
    float share{}, radius{}, height{};
    kinetra::Vec2 center, body, front;

    kinetra::Aabb box() const {
        return {body - kinetra::Vec2{radius, height}, body + kinetra::Vec2{radius, height}};
    }
};
std::optional<BrainPlace> brain_place(const Application &application, const kinetra::SceneCamera &eye);

struct BrainInPlace {
    BrainPlace place;
    BrainGraph graph;
    BrainAtWork brain;
};
std::optional<BrainInPlace> brain_in_place(const Application &application, const kinetra::SceneCamera &eye);
void draw_brain_in_place(kinetra::Runtime &runtime, const BrainInPlace &shown);
void explain_brain_in_place(kinetra::ui::Frame &frame, const BrainInPlace &shown);

}
