#include "launcher/attract.h"

#include "demo/application.h"
#include "demo/presentation/session.h"
#include "dotio/application.h"
#include "dotio/presentation/settings_file.h"
#include "evo/application.h"
#include "evo/open_world.h"
#include "evo/presentation/session.h"
#include "kinetra_lab/guide.h"
#include "kinetra_lab/session.h"
#include "kinetra_lab/storage.h"

#include <kinetra/view/synthetic_input.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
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

std::vector<kinetra::ApplicationRegistration>
labs_that_play_alone(std::vector<kinetra::ApplicationRegistration> labs) {
    labs.erase(labs.begin() + static_cast<std::ptrdiff_t>(Variant::skatepark));
    labs.erase(labs.begin() + static_cast<std::ptrdiff_t>(Variant::reversi));
    return labs;
}
}

TEST_CASE("attract mode has a scene of each lab but Reversi and Skatepark, in the menu's order, named and in "
          "its look") {
    const auto options = run_options();
    const auto all = launcher::applications(options);
    REQUIRE(all.at(static_cast<std::size_t>(Variant::reversi)).choice.name == "REVERSI");
    REQUIRE(all.at(static_cast<std::size_t>(Variant::skatepark)).choice.name == "SKATEPARK");
    const auto settings = launcher::attract(options, all);
    const auto registrations = labs_that_play_alone(all);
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

TEST_CASE("attract mode plays every lab in turn from the untouched menu, and saves nothing" *
          doctest::test_suite("long")) {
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

TEST_CASE("Dotio's attract scene plays itself for its whole time, death included" *
          doctest::test_suite("long")) {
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

TEST_CASE("a whole round takes its real times: a minute of rest, then 20 seconds of each lab, twice" *
          doctest::test_suite("long")) {
    const auto options = run_options();
    kinetra::AttractMode attract(launcher::attract(options, launcher::applications(options)));
    const kinetra::Vec2 phone{390, 844};
    constexpr double frame = 0.125;
    constexpr int frames_of_rest = 60 * 8, frames_of_scene = 20 * 8;
    attract.step(0, {}, phone);
    for (int waited = 1; waited < frames_of_rest; ++waited)
        REQUIRE(attract.step(frame, {}, phone) == kinetra::AttractStep::waiting);
    REQUIRE(attract.step(frame, {}, phone) == kinetra::AttractStep::started);
    for (std::size_t turn = 0; turn < 8; ++turn) {
        CAPTURE(turn);
        REQUIRE(attract.scene() == turn % 4);
        for (int played = 1; played < frames_of_scene; ++played) {
            CAPTURE(played);
            REQUIRE(attract.step(frame, {}, phone) == kinetra::AttractStep::playing);
            REQUIRE_FALSE(lab_of(*attract.session()).explaining());
        }
        REQUIRE(attract.step(frame, {}, phone) == kinetra::AttractStep::changed);
    }
}

TEST_CASE("a key, a click and a tap each stop every lab's scene, and the next minute plays the next lab" *
          doctest::test_suite("long")) {
    const auto options = run_options();
    const auto registrations = launcher::applications(options);
    const std::size_t scenes = labs_that_play_alone(registrations).size();
    for (std::size_t lab = 0; lab < scenes; ++lab)
        for (const int way : {0, 1, 2}) {
            CAPTURE(lab);
            CAPTURE(way);
            auto settings = launcher::attract(options, registrations);
            settings.idle_seconds = 1;
            settings.scene_seconds = 1;
            kinetra::AttractMode attract(std::move(settings));
            kinetra::SyntheticInput device;
            attract.step(0, device.next_frame(), window);
            for (std::size_t turn = 0; turn <= lab; ++turn)
                attract.step(1, device.next_frame(), window);
            REQUIRE(attract.scene() == lab);
            const kinetra::Vec2 middle = window / 2;
            if (way == 0)
                device.tap(kinetra::Key::escape);
            else if (way == 1)
                device.click();
            else
                device.touch_tap(1, middle);
            CHECK(attract.step(0.1, device.next_frame(), window) == kinetra::AttractStep::stopped);
            CHECK_FALSE(attract.session());
            CHECK(attract.step(0.5, device.next_frame(), window) == kinetra::AttractStep::waiting);
            for (int waited = 0; waited < 3 && !attract.session(); ++waited)
                attract.step(0.5, device.next_frame(), window);
            CHECK(attract.scene() == (lab + 1) % scenes);
        }
}

TEST_CASE("the scenes are the same whatever the visitor chose, saved or opened") {
    auto options = run_options();
    REQUIRE(dotio::save_difficulty(*options.store, dotio::difficulty_index("legendary")));
    options.agents = 0;
    options.dotio_difficulty = dotio::difficulty_index("legendary");
    options.demo_scenario = static_cast<std::size_t>(demo::Scenario::maze);
    options.evo_habitat = launcher::EvoHabitat::river;
    options.scene_files = true;
    options.my_data = true;
    options.demo_file = demo::SceneFile{};
    options.demo_file->name = std::string(launcher::attract_demo_scene);
    const auto before = options.store->entries();
    const auto chosen = launcher::attract(options, launcher::applications(options));
    const auto plain_options = run_options();
    const auto plain = launcher::attract(plain_options, launcher::applications(plain_options));
    const auto start = [](const kinetra::AttractSettings &settings, Variant lab) {
        kinetra::Camera2D camera;
        camera.viewport = window;
        auto scene = settings.scenes.at(static_cast<std::size_t>(lab)).create(camera);
        REQUIRE(scene);
        scene->advance(0, {}, camera);
        return scene;
    };
    for (const auto lab : {Variant::demo, Variant::dotio, Variant::i4sim, Variant::evo}) {
        CAPTURE(static_cast<int>(lab));
        const auto scene = start(chosen, lab), usual = start(plain, lab);
        CHECK(scene->title() == usual->title());
        CHECK(lab_of(*scene).status() == lab_of(*usual).status());
    }
    const auto demo_state = [&](const kinetra::AttractSettings &settings) {
        const auto scene = start(settings, Variant::demo);
        const auto &world = dynamic_cast<demo::Session &>(*scene).application().simulation();
        CHECK(world.scenario() == demo::Scenario::circle);
        return world.fingerprint();
    };
    CHECK(demo_state(chosen) == demo_state(plain));
    CHECK(options.store->entries() == before);
}

TEST_CASE("Evo's scene is the stored world of four tribes, whatever card or age the options name") {
    auto options = run_options();
    options.evo_habitat = launcher::EvoHabitat::maze;
    options.evo_after = 30;
    const auto registrations = launcher::applications(options);
    const auto settings = launcher::attract(options, registrations);
    const auto stored = evo::stored_open_world();
    for (int round = 0; round < 2; ++round) {
        CAPTURE(round);
        kinetra::Camera2D camera;
        camera.viewport = window;
        camera.position = {900, 900};
        const auto scene = settings.scenes.at(static_cast<std::size_t>(Variant::evo)).create(camera);
        const auto &world = dynamic_cast<evo::Session &>(*scene).application().world();
        CHECK(world.settings().habitat == evo::Habitat::open);
        CHECK(world.ticks() == stored.ticks());
        CHECK(world.creatures().size() == stored.creatures().size());
        CHECK(camera.position == kinetra::Vec2{});
        std::array<bool, 256> tribes{};
        for (const auto &creature : world.creatures())
            if (creature.role == evo::Role::grazer)
                tribes.at(creature.tribe) = true;
        CHECK(std::ranges::count(tribes, true) == 4);
    }
    kinetra::Camera2D camera;
    const auto card = registrations.at(static_cast<std::size_t>(Variant::evo))
                          .create(camera, static_cast<std::size_t>(launcher::EvoHabitat::maze));
    const auto &aged = dynamic_cast<evo::Session &>(*card).application().world();
    CHECK_MESSAGE(aged.ticks() ==
                      std::uint64_t{30} * static_cast<std::uint64_t>(evo::ticks_per_second(aged.settings())),
                  "the scenes over the menu used up --after");
}

TEST_CASE("Dotio's second scene plays as its first did, from a new start" * doctest::test_suite("long")) {
    const auto options = run_options();
    const auto settings = launcher::attract(options, launcher::applications(options));
    const auto &create = settings.scenes.at(static_cast<std::size_t>(Variant::dotio)).create;
    const auto path = [&] {
        kinetra::Camera2D camera;
        camera.viewport = window;
        const auto scene = create(camera);
        auto &game = dynamic_cast<launcher::PlayedDotio &>(*scene).game();
        game.run_every_due_tick();
        std::vector<kinetra::Vec2> places;
        for (int frame = 0; frame < 5 * 30; ++frame) {
            scene->advance(frame == 0 ? 0 : 1.0 / 30, {}, camera);
            places.push_back(game.application().simulation().get_player().body.position);
        }
        return places;
    };
    const auto first = path();
    CHECK(first.front() != first.back());
    CHECK(path() == first);
}

TEST_CASE("Dotio's scene plays on at a frame a second and in the smallest window" *
          doctest::test_suite("long")) {
    const auto options = run_options();
    const auto settings = launcher::attract(options, launcher::applications(options));
    for (const auto size : {kinetra::Vec2{1, 1}, kinetra::Vec2{160, 120}, window}) {
        CAPTURE(size.x);
        kinetra::Camera2D camera;
        camera.viewport = size;
        const auto scene = settings.scenes.at(static_cast<std::size_t>(Variant::dotio)).create(camera);
        auto &game = dynamic_cast<launcher::PlayedDotio &>(*scene).game();
        const auto start = game.application().simulation().get_player().body.position;
        float farthest = 0;
        for (int second = 0; second <= 20; ++second) {
            scene->advance(second == 0 ? 0 : 1, {}, camera);
            farthest =
                std::max(farthest,
                         kinetra::length(game.application().simulation().get_player().body.position - start));
            REQUIRE(scene->request() == kinetra::SessionRequest::none);
            REQUIRE_FALSE(game.end_screen());
            REQUIRE_FALSE(game.explaining());
        }
        CHECK(farthest > game.application().simulation().get_player().body.radius);
    }
}

TEST_CASE("i4sim's registration shows its observer the player's session, and not the menu's preview") {
    auto options = run_options();
    int shown = 0;
    options.i4sim_observer = [&shown](const i4sim::Simulation *) { ++shown; };
    const auto labs = launcher::applications(options);
    const auto &i4sim = labs.at(static_cast<std::size_t>(Variant::i4sim));
    kinetra::Camera2D camera;
    camera.viewport = window;
    const auto preview = i4sim.preview(camera, 1);
    REQUIRE(preview);
    preview->advance(0.01, {}, camera);
    CHECK(shown == 0);
    const auto session = i4sim.create(camera, 1);
    REQUIRE(session);
    session->advance(0.01, {}, camera);
    CHECK(shown == 1);
}
