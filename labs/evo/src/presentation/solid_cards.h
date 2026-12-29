#pragma once

#include "evo/picking.h"
#include "evo/presentation/presentation.h"

#include <kinetra/runtime/ui/frame.h>
#include <kinetra/simulation/math.h>

#include <optional>
#include <vector>

namespace evo {

void explain_solids(kinetra::ui::Frame &frame, const Application &application, TerrainLook &look,
                    kinetra::Aabb floor, bool with_creatures, std::vector<LiveObject> *live,
                    const std::optional<BrainPlace> &brain);

}
