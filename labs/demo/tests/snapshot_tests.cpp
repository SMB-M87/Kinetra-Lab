// Tests for the Demo's snapshot (demo/snapshot.h): an application stored as its recipe and
// journal, restored, goes on as the one that ran on (SMB-M87/Kinetra#426).
#include "demo/snapshot.h"
#include "demo/world/scene_layout.h"

#include <doctest/doctest.h>
#include <kinetra/simulation/fingerprint.h>
#include <kinetra/view/camera.h>

#include <cmath>
#include <cstdint>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

using demo::Application;
using demo::FrameCommands;

/// The commands of frame `frame`: the player walks a circle, with a click now and then.
FrameCommands commands_at(int frame) {
    FrameCommands commands;
    const float angle = float(frame) * 0.04f;
    commands.player.direction = {std::cos(angle), std::sin(angle)};
    commands.player.turn_left = frame % 11 == 0;
    if (frame % 45 == 20)
        commands.pointer = demo::PointerCommand{demo::PointerAction::target_agents, {700, 380}};
    if (frame % 45 == 40)
        commands.pointer = demo::PointerCommand{demo::PointerAction::walk, {500, 420}};
    return commands;
}

/// Runs frames [from, to) on `application`, changing what the debug menu changes on the way.
void drive(Application &application, kinetra::Camera2D &camera, int from, int to) {
    for (int frame = from; frame < to; ++frame) {
        auto commands = commands_at(frame);
        if (frame == 30)
            application.tuning().motion.max_speed *= 1.25f;
        if (frame == 50)
            application.tick_pipeline().disable(application.tick_pipeline().size - 1);
        if (frame == 70)
            application.tick_pipeline().enable(application.tick_pipeline().size - 1);
        if (frame == 60)
            application.set_gravity(!application.gravity());
        commands.debug = frame >= 80;
        commands.passing = frame >= 90;
        commands.ups = frame >= 100 ? 180 : demo::real_time_ups;
        application.advance(frame % 3 == 0 ? 1.0 / 30 : 1.0 / 90, commands, camera);
    }
}

std::string snapshot_of(const Application &application) {
    std::ostringstream out;
    demo::store_snapshot(out, application);
    return out.str();
}

std::unique_ptr<Application> restored(const std::string &text) {
    std::istringstream in(text);
    return demo::restored_snapshot(in);
}

/// Stores `application` after its drive, restores it, and runs both on alike.
void check_goes_on(Application &application) {
    kinetra::Camera2D camera;
    drive(application, camera, 0, 130);
    const auto text = snapshot_of(application);
    CHECK(text.starts_with("kinetra-snapshot 1 demo 1 tick " + std::to_string(application.ticks_total()) +
                           " "));
    const auto again = restored(text);
    REQUIRE(again->fingerprint() == application.fingerprint());
    CHECK(snapshot_of(*again) == text);
    CHECK(again->gravity() == application.gravity());
    auto again_camera = camera;
    std::vector<std::uint64_t> ran_on, went_on;
    for (int frame = 130; frame < 250; ++frame) {
        application.advance(1.0 / 60, commands_at(frame), camera);
        again->advance(1.0 / 60, commands_at(frame), again_camera);
        ran_on.push_back(application.fingerprint());
        went_on.push_back(again->fingerprint());
    }
    CHECK_FALSE(kinetra::first_difference(ran_on, went_on).has_value());
}

} // namespace

TEST_CASE("a Demo snapshot of a scenario restores the scene, which goes on with the same fingerprints") {
    for (const auto scenario : {demo::Scenario::terrain, demo::Scenario::crossing}) {
        CAPTURE(int(scenario));
        Application application(12, 17, scenario);
        check_goes_on(application);
    }
}

TEST_CASE("a Demo snapshot of a scene file's layout keeps its walls, homes and script") {
    for (const auto scenario : {demo::Scenario::fleet, demo::Scenario::rally, demo::Scenario::swarm}) {
        CAPTURE(int(scenario));
        Application application(5, demo::builtin_layout(scenario), "a scene\nfile");
        check_goes_on(application);
    }
}

TEST_CASE("a Demo snapshot refuses what is not one, and a journal that does not lead to it") {
    Application application(6, 3, demo::Scenario::crossing);
    kinetra::Camera2D camera;
    drive(application, camera, 0, 40);
    const auto text = snapshot_of(application);
    const auto replaced = [&text](const std::string &from, const std::string &to) {
        auto changed = text;
        const auto at = changed.find(from);
        REQUIRE(at != std::string::npos);
        return changed.replace(at, from.size(), to);
    };
    const auto last = text.rfind("frame ");
    const auto end = text.find('\n', last);
    CHECK_THROWS_WITH_AS(restored(text.substr(0, last) + text.substr(end + 1)),
                         doctest::Contains("fingerprint"), std::runtime_error);
    CHECK_THROWS_WITH_AS(restored(replaced(" demo 1 ", " dotio 1 ")), doctest::Contains("not of demo"),
                         std::runtime_error);
    CHECK_THROWS_WITH_AS(restored(replaced("demo-journal 1", "demo-journal 3")), doctest::Contains("journal"),
                         std::runtime_error);
    CHECK_THROWS_WITH_AS(restored(replaced("\nend\n", "\n")), doctest::Contains("ends early"),
                         std::runtime_error);
    CHECK_THROWS_WITH_AS(restored(replaced("\nframe ", "\nfly ")), doctest::Contains("unknown command"),
                         std::runtime_error);
    CHECK_THROWS_AS(restored(replaced("\nscenario 6 3 ", "\nscenario 6 3 99 ")), std::runtime_error);
}
