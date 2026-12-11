// Every set of colors that carries meaning in a lab passes Kinetra's color-vision check:
// each pair at least kinetra::distinct_distance apart under normal, protan, deutan and
// tritan vision (SMB-M87/Kinetra-Lab#501).
#include "demo/presentation/renderer.h"
#include "dotio/ai/state.h"
#include "dotio/presentation/presentation.h"

#include <doctest/doctest.h>
#include <kinetra/view/color_vision.h>

#include <span>
#include <string>
#include <vector>

namespace {
/// Fails naming the pair and the vision when two of `colors` clash.
void check_palette(std::span<const kinetra::Color> colors) {
    const auto clash = kinetra::find_clash(colors);
    INFO((clash ? "colors " + std::to_string(clash->first) + " and " + std::to_string(clash->second) +
                      " under " + std::string(kinetra::vision_name(clash->vision)) + ", distance " +
                      std::to_string(clash->distance)
                : std::string("no clash")));
    CHECK_FALSE(clash.has_value());
}
} // namespace

TEST_CASE("Dotio's enemy states are told apart under every color vision") {
    check_palette(dotio::state_color::all);
}

TEST_CASE("Dotio's player stands apart from every enemy state under every color vision") {
    std::vector<kinetra::Color> bodies(dotio::state_color::all.begin(), dotio::state_color::all.end());
    bodies.push_back(dotio::player_color);
    check_palette(bodies);
}

TEST_CASE("Dotio's HUD bars are told apart under every color vision") {
    check_palette(dotio::hud_bar_colors);
}

TEST_CASE("Demo's motion colors are told apart under every color vision") {
    check_palette(demo::motion_color::all);
}
