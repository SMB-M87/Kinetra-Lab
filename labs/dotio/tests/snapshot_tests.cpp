// Tests for Dotio's snapshot (dotio/snapshot.h): an application stored as its seed, balance and
// journal, restored, goes on as the one that ran on (SMB-M87/Kinetra#426).
#include "dotio/snapshot.h"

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

using dotio::Application;
using dotio::Commands;

/// The commands of frame `frame` of the test run: the player circles and shoots now and then.
Commands commands_at(int frame) {
    Commands commands;
    const float angle = float(frame) * 0.05f;
    commands.direction = {std::cos(angle), std::sin(angle)};
    commands.aim = {std::cos(angle) * 8, std::sin(angle) * 8};
    commands.shoot = frame % 7 == 0;
    return commands;
}

/// Runs frames [from, to) of the test run on `application`, changing settings on the way.
void drive(Application &application, kinetra::Camera2D &camera, int from, int to) {
    for (int frame = from; frame < to; ++frame) {
        if (frame == 40)
            application.simulation().settings().movement_multiplier *= 1.5f;
        if (frame == 60)
            application.simulation().set_passing(!application.simulation().passing());
        if (frame == 80)
            application.game_tick().disable(dotio::decide_system);
        if (frame == 95)
            application.game_tick().enable(dotio::decide_system);
        if (frame == 110) {
            application.debug = true;
            application.invulnerable = true;
        }
        if (frame == 130)
            application.ups = 90;
        // Frames of uneven length, so some run no tick and some two.
        application.advance(frame % 3 == 0 ? 1.0 / 30 : 1.0 / 90, commands_at(frame), camera);
    }
}

std::string snapshot_of(const Application &application) {
    std::ostringstream out;
    dotio::store_snapshot(out, application);
    return out.str();
}

std::unique_ptr<Application> restored(const std::string &text) {
    std::istringstream in(text);
    return dotio::restored_snapshot(in);
}

} // namespace

TEST_CASE("a Dotio snapshot restores the world, which goes on with the same fingerprints") {
    for (const auto difficulty : {dotio::Difficulty::medium, dotio::Difficulty::legendary}) {
        CAPTURE(int(difficulty));
        Application application(23, difficulty);
        kinetra::Camera2D camera;
        drive(application, camera, 0, 160);
        const auto text = snapshot_of(application);
        CHECK(text.starts_with("kinetra-snapshot 1 dotio 1 tick " +
                               std::to_string(application.ticks_total()) + " "));
        const auto again = restored(text);
        REQUIRE(again->fingerprint() == application.fingerprint());
        CHECK(snapshot_of(*again) == text);
        // The viewer's settings that the journal names come back too.
        CHECK(again->debug);
        CHECK(again->invulnerable);
        // Both go on alike under the same frames: the restored one's camera is the stored one's.
        auto again_camera = camera;
        again->ups = application.ups;
        std::vector<std::uint64_t> ran_on, went_on;
        for (int frame = 160; frame < 300; ++frame) {
            application.advance(1.0 / 60, commands_at(frame), camera);
            again->advance(1.0 / 60, commands_at(frame), again_camera);
            ran_on.push_back(application.fingerprint());
            went_on.push_back(again->fingerprint());
        }
        CHECK_FALSE(kinetra::first_difference(ran_on, went_on).has_value());
    }
}

TEST_CASE("a Dotio snapshot starts over at a restart") {
    Application application(5);
    kinetra::Camera2D camera;
    drive(application, camera, 0, 50);
    dotio::Balance balance(dotio::Difficulty::hard);
    balance.settings.enemy_hits += 2;
    application.restart(9, balance);
    drive(application, camera, 50, 70);
    const auto text = snapshot_of(application);
    CHECK(text.find("\nstart 9 2 ") != std::string::npos);
    CHECK(restored(text)->fingerprint() == application.fingerprint());
}

TEST_CASE("a Dotio snapshot refuses what is not one, and a journal that does not lead to it") {
    Application application(3);
    kinetra::Camera2D camera;
    drive(application, camera, 0, 30);
    const auto text = snapshot_of(application);
    const auto replaced = [&text](const std::string &from, const std::string &to) {
        auto changed = text;
        const auto at = changed.find(from);
        REQUIRE(at != std::string::npos);
        return changed.replace(at, from.size(), to);
    };
    // Without the last frame the restored world is not the stored one.
    const auto last = text.rfind("frame ");
    const auto end = text.find('\n', last);
    CHECK_THROWS_WITH_AS(restored(text.substr(0, last) + text.substr(end + 1)),
                         doctest::Contains("fingerprint"), std::runtime_error);
    CHECK_THROWS_WITH_AS(restored(replaced(" dotio 1 ", " i4sim 1 ")), doctest::Contains("not of dotio"),
                         std::runtime_error);
    CHECK_THROWS_WITH_AS(restored(replaced("dotio-journal 1", "dotio-journal 2")),
                         doctest::Contains("journal"), std::runtime_error);
    CHECK_THROWS_WITH_AS(restored(replaced("\nend\n", "\n")), doctest::Contains("ends early"),
                         std::runtime_error);
    CHECK_THROWS_WITH_AS(restored(replaced("\nframe ", "\nfly ")), doctest::Contains("unknown command"),
                         std::runtime_error);
    CHECK_THROWS_AS(restored(replaced("\nstart 3 ", "\nstart 3 9 ")), std::runtime_error);
}
