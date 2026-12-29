#include "evo/presentation/brain_graph.h"

#include "drawing.h"
#include "evo/presentation/presentation.h"

#include <algorithm>

namespace evo {
namespace {
constexpr float heavy_weight = 0.35f, thinnest = 1.5f, thickest = 4;
}

void draw_brain_lines(kinetra::Runtime &runtime, const BrainGraph &graph, const BrainAtWork &brain,
                      float scale, float share) {
    const auto lines = [&](bool working) {
        const auto line = [&](kinetra::Vec2 from, kinetra::Vec2 to, float weight, float work) {
            const float strength = work < 0 ? -work : work;
            if (working && at_work(work))
                screen_line(runtime, from, to, std::min(thickest, thinnest + 2 * strength) * scale,
                            see_through(signed_color(work), share));
            else if (!working && (weight > heavy_weight || weight < -heavy_weight))
                screen_line(runtime, from, to, 1,
                            see_through(scaled(runtime.theme().colors.border, 0.9f), share));
        };
        for (std::size_t unit = 0; unit < hidden_count; ++unit) {
            for (std::size_t group = 0; group < graph.inputs.size(); ++group)
                line(graph.inputs[group], graph.hidden[unit], brain.weights_in[group][unit],
                     brain.work_in[group][unit]);
            for (std::size_t output = 0; output < output_count; ++output)
                line(graph.hidden[unit], graph.outputs[output], brain.weights_out[unit][output],
                     brain.work_out[unit][output]);
        }
    };
    lines(false);
    lines(true);
}

}
