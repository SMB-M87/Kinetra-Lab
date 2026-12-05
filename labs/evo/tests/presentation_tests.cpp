// Tests for the Evo presentation, read back from a real OpenGL context: the meadow's parts
// in their colors, and a click that selects a creature and opens its brain. The checks share
// one Runtime, because only one may exist at a time. CTest labels the suite `graphics`.
#include "evo/application.h"
#include "evo/presentation/presentation.h"
#include "evo/presentation/session.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/view/synthetic_input.h>

#include <doctest/doctest.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <random>
#include <vector>

namespace {
using kinetra::Vec2;

std::vector<evo::Founder> wanderers(std::uint8_t tribe) {
    std::mt19937 random(2);
    return {{evo::Brain::random(random, 0.6f), tribe}};
}

/// The frame's pixel at the screen point of world point `at`.
std::array<std::uint8_t, 4> pixel_at(const kinetra::Runtime &runtime, Vec2 at) {
    const auto &frame = runtime.reader().frame();
    const auto screen = runtime.camera.world_to_screen(at);
    const float scale = static_cast<float>(frame.width) / runtime.camera.viewport.x;
    return frame.pixel(static_cast<int>(std::lround(screen.x * scale)),
                       static_cast<int>(std::lround(screen.y * scale)));
}

/// Whether `pixel` is `color` at brightness `share`, within a few steps of 255.
bool is_color(const std::array<std::uint8_t, 4> &pixel, kinetra::Color color, float share = 1) {
    const auto near = [&](std::uint8_t value, float channel) {
        return std::abs(static_cast<float>(value) - channel * share * 255) <= 6;
    };
    return near(pixel[0], color.r) && near(pixel[1], color.g) && near(pixel[2], color.b);
}

/// Pixels of the frame inside the screen rectangle from `low` to `high` that are not black.
int lit_pixels(const kinetra::Runtime &runtime, Vec2 low, Vec2 high) {
    const auto &frame = runtime.reader().frame();
    const float scale = static_cast<float>(frame.width) / runtime.camera.viewport.x;
    int lit = 0;
    for (int y = static_cast<int>(low.y * scale); y < static_cast<int>(high.y * scale); ++y)
        for (int x = static_cast<int>(low.x * scale); x < static_cast<int>(high.x * scale); ++x) {
            const auto pixel = frame.pixel(x, y);
            lit += pixel[0] > 40 || pixel[1] > 40 || pixel[2] > 40;
        }
    return lit;
}
} // namespace

TEST_CASE("a session draws the meadow, and a click on a creature opens its brain") {
    kinetra::Runtime runtime("Evo presentation", 1280, 800);
    runtime.reader().read_back(true);
    auto session = evo::create_session(3, wanderers(1));
    auto &application = session->application();
    application.paused = true;
    application.statistics = false;
    kinetra::SyntheticInput input;
    const auto frame = [&] {
        REQUIRE(runtime.poll(false));
        session->advance(0, input.next_frame(), runtime.camera);
        session->render(runtime);
    };
    frame();
    const auto &world = application.world();
    const auto &settings = world.settings();

    SUBCASE("every part shows in its color") {
        // A founder holds half the energy that breeds: its tribe's color at 0.7.
        const auto &creature = world.creatures()[0];
        CHECK(is_color(
            pixel_at(runtime, creature.position - creature.facing * (settings.creature_radius * 0.6f)),
            evo::tribe_color(1), 0.7f));
        CHECK(!is_color(
            pixel_at(runtime, creature.position - creature.facing * (settings.creature_radius * 0.6f)),
            evo::tribe_color(0), 0.7f));
        const auto rock = world.rocks()[0];
        const auto stone = pixel_at(runtime, rock.position);
        // A creature or food may lie on a rock's center; the rock itself is gray.
        bool clear = true;
        for (const auto &other : world.creatures())
            clear &= kinetra::distance(other.position, rock.position) > 1;
        for (const auto piece : world.food())
            clear &= kinetra::distance(piece, rock.position) > 1;
        if (clear)
            CHECK(is_color(stone, {0.30f, 0.31f, 0.34f}));
        // Outside the walls nothing is drawn but the background.
        const auto outside = pixel_at(runtime, {settings.half_extents.x + 1.5f, 0});
        CHECK(outside[0] < 12);
        CHECK(outside[1] < 12);
    }

    SUBCASE("a click selects a creature and shows its brain at the right edge") {
        const Vec2 panel_low{1280 - 250 - 12, 150}, panel_high{1280 - 12, 150 + 300};
        // The panel's place lies over the meadow: count what the meadow alone lights there.
        const int before = lit_pixels(runtime, panel_low, panel_high);
        // A creature left of the panel, so the click cannot land on what the panel will cover.
        const evo::Creature *target = nullptr;
        for (const auto &creature : world.creatures())
            if (runtime.camera.world_to_screen(creature.position).x < 900)
                target = &creature;
        REQUIRE(target != nullptr);
        input.move_to(runtime.camera.world_to_screen(target->position)).click();
        frame();
        frame();
        REQUIRE(application.selected() != nullptr);
        CHECK(application.selected()->id == target->id);
        CHECK(lit_pixels(runtime, panel_low, panel_high) > before + 2000);
        CHECK(session->status().find("paused") != std::string::npos);
        CHECK(session->title() == "Evo");
    }
}
