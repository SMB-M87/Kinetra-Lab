#include "launcher/attract.h"

#include "demo/presentation/session.h"
#include "dotio/application.h"
#include "evo/presentation/session.h"
#include "kinetra_lab/guide.h"
#include "kinetra_lab/session.h"
#include "kinetra_lab/storage.h"

#include <kinetra/view/synthetic_input.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {
using launcher::Variant;
constexpr kinetra::Vec2 window{1280, 720};

launcher::Options run_options() {
    launcher::Options options{demo::default_agent_count, 42, dotio::default_difficulty};
    options.settings = std::make_shared<kinetra_lab::RunSettings>(options.store);
    return options;
}

kinetra_lab::Session &lab_of(kinetra::Session &scene) {
    if (auto *played = dynamic_cast<launcher::PlayedDotio *>(&scene))
        return played->game();
    return dynamic_cast<kinetra_lab::Session &>(scene);
}
}

TEST_CASE("attract mode has a scene of each lab, in the menu's order, named and in its look") {
    const auto options = run_options();
    const auto registrations = launcher::applications(options);
    const auto settings = launcher::attract(options, registrations);
    CHECK(settings.idle_seconds == 60);
    CHECK(settings.scene_seconds == 20);
    REQUIRE(settings.scenes.size() == registrations.size());
    std::vector<std::unique_ptr<kinetra::Session>> scenes;
    for (std::size_t lab = 0; lab < registrations.size(); ++lab) {
        const auto &scene = settings.scenes[lab];
        CHECK(scene.caption.starts_with(registrations[lab].choice.name));
        CHECK(scene.caption.find("ANY KEY OR TAP") != std::string::npos);
        CHECK(scene.theme.has_value() == registrations[lab].theme.has_value());
        kinetra::Camera2D camera;
        camera.viewport = window;
        scenes.push_back(scene.create(camera));
        REQUIRE_MESSAGE(scenes.back(), scene.caption << " starts");
    }
    CHECK(dynamic_cast<demo::Session *>(scenes[0].get()));
    CHECK(dynamic_cast<launcher::PlayedDotio *>(scenes[1].get()));
    CHECK(scenes[2]->title().find("i4sim") != std::string::npos);
    CHECK(dynamic_cast<evo::Session *>(scenes[3].get()));
}

TEST_CASE("attract mode plays every lab in turn from the untouched menu, and saves nothing") {
    const auto options = run_options();
    const auto before = options.store->entries();
    const auto registrations = launcher::applications(options);
    auto settings = launcher::attract(options, registrations);
    std::vector<std::string> captions;
    for (const auto &scene : settings.scenes)
        captions.push_back(scene.caption);
    settings.scene_seconds = 3;
    kinetra::AttractMode attract(std::move(settings));
    kinetra::SyntheticInput device;
    constexpr double frame = 1.0 / 30;
    for (int waited = 0; waited < 59 * 30; ++waited)
        REQUIRE(attract.step(frame, device.next_frame(), window) == kinetra::AttractStep::waiting);
    std::vector<std::string> played;
    for (int step = 0; step < 14 * 30; ++step) {
        attract.step(frame, device.next_frame(), window);
        if (!attract.session())
            continue;
        const auto &caption = captions.at(attract.scene().value());
        if (played.empty() || played.back() != caption)
            played.push_back(caption);
        CHECK_FALSE(lab_of(*attract.session()).explaining());
    }
    REQUIRE(played.size() >= captions.size());
    played.resize(captions.size());
    CHECK(played == captions);
    REQUIRE(attract.session());
    CHECK(attract.step(frame, device.tap(kinetra::Key::space).next_frame(), window) ==
          kinetra::AttractStep::stopped);
    CHECK_FALSE(attract.session());
    CHECK(options.store->entries() == before);
    CHECK(options.settings->writes() == 0);
}

TEST_CASE("Dotio's attract scene plays itself for its whole time, death included") {
    const auto options = run_options();
    const auto settings = launcher::attract(options, launcher::applications(options));
    kinetra::Camera2D camera;
    camera.viewport = window;
    const auto scene = settings.scenes.at(static_cast<std::size_t>(Variant::dotio)).create(camera);
    auto *played = dynamic_cast<launcher::PlayedDotio *>(scene.get());
    REQUIRE(played);
    auto &world = played->game().application().simulation();
    CHECK(world.after_death() == dotio::AfterDeath::restart);
    const auto start = world.get_player().body.position;
    float farthest = 0;
    int kills = 0;
    kinetra::SyntheticInput ignored;
    ignored.press(kinetra::Key::m);
    for (int frame = 0; frame < 20 * 60; ++frame) {
        if (frame == 10 * 60)
            world.end_round(dotio::DeathCause::arrow, {-1, 0});
        scene->advance(frame == 0 ? 0 : 1.0 / 60, ignored.next_frame(), camera);
        farthest = std::max(farthest, kinetra::length(world.get_player().body.position - start));
        kills = std::max(kills, world.get_player().kills);
        REQUIRE(scene->request() == kinetra::SessionRequest::none);
        REQUIRE_FALSE(played->game().end_screen());
    }
    CHECK(farthest > world.get_player().body.radius);
    CHECK(kills > 0);
    CHECK_FALSE_MESSAGE(played->game().application().large_map, "a scene plays without the person's keys");
    CHECK_THROWS_AS(launcher::PlayedDotio{nullptr}, std::invalid_argument);
}

TEST_CASE("a scene whose card is missing is passed over") {
    const auto options = run_options();
    auto registrations = launcher::applications(options);
    auto &blueprints = registrations.at(static_cast<std::size_t>(Variant::i4sim)).choice;
    blueprints.configurations.resize(1);
    const auto settings = launcher::attract(options, registrations);
    kinetra::Camera2D camera;
    CHECK_FALSE(settings.scenes.at(static_cast<std::size_t>(Variant::i4sim)).create(camera));
}

TEST_CASE("only the launcher has attract scenes: the bindings of a lab started alone hold none") {
    CHECK(launcher::launcher_bindings(run_options()).attract.scenes.empty());
}
