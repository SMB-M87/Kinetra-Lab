// Window-free tests of Demo's explain cards (labs/demo/README.md, "On screen"): every scene,
// with its debug menu, inspector and settings panel, shows nothing without a card, and the
// tour starts by itself only in Learn's first scene.
#include "demo/application.h"
#include "demo/presentation/session.h"
#include "demo/testing/scenes.h"

#include <kinetra/runtime/settings_view.h>
#include <kinetra/runtime/ui/explain_mode.h>
#include <kinetra/view/synthetic_input.h>

#include <doctest/doctest.h>

#include <string>

namespace {
using kinetra::Key;
using kinetra::SyntheticInput;

/// The center of the `?` button, right of the toolbar's DEBUG cell.
constexpr kinetra::Vec2 help_button{kinetra::SettingsOverlay::debug_button_right + 12, 12};

/// Every element the last frame of `session` showed without a card of Demo's.
std::size_t unexplained(const demo::Session &session) {
    const auto missing = kinetra::ui::unexplained(session.explained(), session.cards());
    for (const auto &entry : missing)
        MESSAGE("no card for '" << entry.card << "' at " << entry.rect.corner.x << ","
                                << entry.rect.corner.y);
    return missing.size();
}

/// Advances `session` `frames` frames with `input`'s next frame each.
void run(demo::Session &session, SyntheticInput &input, kinetra::Camera2D &camera, int frames = 3) {
    for (int frame = 0; frame < frames; ++frame)
        session.advance(1.0 / 60, input.next_frame(), camera);
}
} // namespace

TEST_CASE("every scene shows nothing without an explain card") {
    for (std::size_t index = 0; index < demo::scenario_labels().size(); ++index) {
        const auto scenario = demo::scenario_at(index);
        INFO(demo::scenario_label(scenario));
        auto session = demo::create_session(8, 42, scenario);
        auto camera = demo::testing::session_camera();
        SyntheticInput input;
        input.move_to({640, 400});
        run(*session, input, camera);
        CHECK(session->explained().entries().size() > 1);
        CHECK(unexplained(*session) == 0);
        // Explain mode on, the debug menu shown, an agent selected for the inspector.
        input.move_to(help_button).click();
        run(*session, input, camera, 1);
        input.tap(Key::shift).tap(Key::control);
        run(*session, input, camera, 1);
        for (const auto &agent : session->application().simulation().population().agents())
            if (agent.active()) {
                const auto &world = session->application().simulation().bodies().world();
                input.move_to(camera.world_to_screen(world.body(agent.body()).position)).click();
                break;
            }
        run(*session, input, camera);
        CHECK(unexplained(*session) == 0);
        // The settings panel.
        input.tap(Key::control);
        run(*session, input, camera);
        CHECK(unexplained(*session) == 0);
    }
}

TEST_CASE("the tour starts by itself in Gravity and shows the layers") {
    auto session = demo::create_session(8, 42, demo::Scenario::gravity);
    auto camera = demo::testing::session_camera();
    SyntheticInput input;
    run(*session, input, camera);
    // The first step opened the LAYERS section, so its target, the VELOCITY row, is on screen.
    bool velocity = false;
    for (const auto &entry : session->explained().entries())
        velocity = velocity || (!entry.world && entry.card == "demo.layer.velocity");
    CHECK(velocity);
    CHECK(unexplained(*session) == 0);
}

TEST_CASE("the tour does not start by itself in Terrain") {
    auto session = demo::create_session(8, 42, demo::Scenario::terrain);
    auto camera = demo::testing::session_camera();
    SyntheticInput input;
    run(*session, input, camera);
    for (const auto &entry : session->explained().entries())
        CHECK(entry.card.rfind("demo.layer.", 0) != 0);
}
