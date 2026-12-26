#include "demo/presentation/renderer.h"
#include "dotio/ai/ally_state.h"
#include "dotio/ai/state.h"
#include "dotio/debug/layers.h"
#include "dotio/presentation/feedback.h"
#include "dotio/presentation/ghost_view.h"
#include "dotio/presentation/hunter_view.h"
#include "dotio/presentation/presentation.h"
#include "evo/presentation/presentation.h"
#include "i4sim/presentation/detail/world_view.h"
#include "reversi/presentation/theme.h"

#include <doctest/doctest.h>
#include <kinetra/view/color_vision.h>

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace {
void check_palette(std::span<const kinetra::Color> colors) {
    const auto clash = kinetra::find_clash(colors);
    INFO((clash ? "colors " + std::to_string(clash->first) + " and " + std::to_string(clash->second) +
                      " under " + std::string(kinetra::vision_name(clash->vision)) + ", distance " +
                      std::to_string(clash->distance)
                : std::string("no clash")));
    CHECK_FALSE(clash.has_value());
}
}

TEST_CASE("Dotio's enemy states are told apart under every color vision") {
    check_palette(dotio::state_color::all);
}

TEST_CASE("Dotio's player stands apart from every enemy state under every color vision") {
    std::vector<kinetra::Color> bodies(dotio::state_color::all.begin(), dotio::state_color::all.end());
    bodies.push_back(dotio::player_color);
    check_palette(bodies);
}

TEST_CASE("Dotio's feedback rings are told apart under every color vision") {
    check_palette(dotio::feedback_color::rings);
}

TEST_CASE("Dotio's PLAN stands apart from every state, body and other layer under every color vision") {
    using namespace dotio::layer_color;
    std::vector<kinetra::Color> others(dotio::state_color::all.begin(), dotio::state_color::all.end());
    others.insert(others.end(),
                  {dotio::player_color, vectors, collisions, active_agents, hiding_hits, state_force,
                   passing_force, separation_force, result_force, encounter, wanted, trail, sensing});
    for (const auto &other : others)
        check_palette(std::array{plan, plan_player, other});
}

TEST_CASE("Dotio's gifts are told apart under every color vision (#478)") {
    check_palette(std::array{dotio::gift_color::mana, dotio::gift_color::health});
}

TEST_CASE(
    "the hits a Dotio elite has left and the spent ones are told apart under every color vision (#479)") {
    check_palette(std::array{dotio::elite_color::left, dotio::elite_color::spent});
}

TEST_CASE(
    "the mark and the ring of Dotio's hunter are told apart from its body and the floor under every color "
    "vision (#479)") {
    check_palette(std::array{dotio::state_color::hunt, dotio::hunter_mark_color, dotio::state_color::floor});
}

TEST_CASE("Dotio's ally stands apart from the player and every enemy state under every color vision (#480)") {
    std::vector<kinetra::Color> bodies(dotio::state_color::all.begin(), dotio::state_color::all.end());
    bodies.push_back(dotio::player_color);
    bodies.push_back(dotio::ally_color::ally);
    check_palette(bodies);
}

TEST_CASE("Dotio's cage and the creature in it are told apart under every color vision (#480)") {
    check_palette(std::array{dotio::ally_color::cage, dotio::ally_color::held, dotio::state_color::floor});
}

TEST_CASE("Dotio's lines ahead of and behind the best run are told apart under every color vision (#1120)") {
    check_palette(std::array{dotio::ghost_ahead_color, dotio::ghost_behind_color});
}

TEST_CASE("Dotio's HUD bars are told apart under every color vision") {
    check_palette(dotio::hud_bar_colors);
}

TEST_CASE("Demo's motion colors are told apart under every color vision") {
    check_palette(demo::motion_color::all);
    check_palette(demo::motion_color::rings);
}

TEST_CASE("Rush Hour's groups, its player and its walls are told apart under every color vision (#911)") {
    const demo::Simulation scene(0, 42, demo::Scenario::rush_hour);
    std::vector<kinetra::Color> drawn{demo::motion_color::fixed, demo::motion_color::player};
    for (std::size_t rule = 0; rule < scene.rules().rules().size(); ++rule)
        if (!scene.rules().rules()[rule].open)
            drawn.push_back(demo::group_color(scene.rules(), rule));
    REQUIRE(drawn.size() == 4);
    check_palette(drawn);
}

TEST_CASE(
    "Demo's door is told apart open, shut and from the wall it lies on under every color vision (#911)") {
    check_palette(std::array{demo::rule_color::open, demo::rule_color::shut, demo::motion_color::fixed});
}

TEST_CASE(
    "i4sim's arrows, AIDS, route, targets and body of a mover are told apart under every color vision") {
    std::vector<kinetra::Color> drawn(i4sim::force_color::all.begin(), i4sim::force_color::all.end());
    drawn.insert(drawn.end(), i4sim::aid_color::all.begin(), i4sim::aid_color::all.end());
    drawn.insert(drawn.end(), i4sim::target_color::all.begin(), i4sim::target_color::all.end());
    drawn.push_back(i4sim::mover_color::normal);
    check_palette(drawn);
}

TEST_CASE("i4sim's mover states are told apart under every color vision") {
    check_palette(i4sim::mover_color::all);
}

TEST_CASE("i4sim's feedback rings are told apart under every color vision") {
    check_palette(i4sim::feedback_color::all);
}

TEST_CASE("i4sim's producers, a blocked producer and the route that ends at one are told apart") {
    std::vector<kinetra::Color> drawn(i4sim::producer_color::all.begin(), i4sim::producer_color::all.end());
    drawn.push_back(i4sim::target_color::route);
    check_palette(drawn);
}

TEST_CASE("i4sim's traffic zones and the route and targets in them are told apart under every color vision") {
    std::vector<kinetra::Color> drawn(i4sim::traffic_color::all.begin(), i4sim::traffic_color::all.end());
    drawn.insert(drawn.end(), i4sim::target_color::all.begin(), i4sim::target_color::all.end());
    check_palette(drawn);
}

TEST_CASE("i4sim's closed aisle, its barrier and a rushed mover are told apart from the movers and routes") {
    std::vector<kinetra::Color> drawn(i4sim::disruption_color::all.begin(),
                                      i4sim::disruption_color::all.end());
    drawn.insert(drawn.end(), i4sim::mover_color::all.begin(), i4sim::mover_color::all.end());
    drawn.push_back(i4sim::target_color::route);
    check_palette(drawn);
}

TEST_CASE("i4sim's heatmap grows lighter with the weight under every color vision") {
    constexpr int steps = 16;
    for (const auto vision : kinetra::color_visions) {
        INFO(std::string(kinetra::vision_name(vision)));
        float previous = -1;
        for (int step = 0; step <= steps; ++step) {
            const auto color =
                kinetra::simulate(i4sim::heatmap_color(static_cast<float>(step) / steps), vision);
            const float lightness = kinetra::to_oklab(color).l;
            CHECK(lightness > previous);
            previous = lightness;
        }
    }
}

TEST_CASE("Evo's tribes are told apart under every color vision") {
    std::vector<kinetra::Color> tribes;
    for (std::uint8_t tribe = 0; tribe < kinetra::ui::default_theme().colors.categories.size(); ++tribe)
        tribes.push_back(evo::tribe_color(tribe));
    check_palette(tribes);
}

TEST_CASE("Evo's brain panel and a selected creature's lines are told apart under every color vision") {
    check_palette(evo::brain_color::all);
}

TEST_CASE("Evo's positive and negative values stay apart at every size under every color vision") {
    for (const float size : {0.1f, 0.25f, 0.5f, 0.75f, 1.f}) {
        INFO("size " << size);
        const std::array pair{evo::signed_color(size), evo::signed_color(-size)};
        check_palette(pair);
    }
}

TEST_CASE("Reversi's board, discs and marks are told apart under every color vision") {
    check_palette(reversi::board_color::all);
}
