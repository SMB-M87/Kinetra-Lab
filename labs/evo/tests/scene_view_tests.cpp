#include "../src/presentation/world_drawing.h"
#include "deaths_told.h"
#include "evo/application.h"
#include "evo/configuration.h"
#include "evo/genes.h"
#include "evo/graduates.h"
#include "evo/ground.h"
#include "evo/migrations.h"
#include "evo/open_world.h"
#include "evo/picking.h"
#include "evo/presentation/births_deaths.h"
#include "evo/presentation/brain_in_place.h"
#include "evo/presentation/ground_look.h"
#include "evo/presentation/lab_view.h"
#include "evo/presentation/presentation.h"
#include "evo/presentation/session.h"
#include "evo/presentation/theme.h"
#include "evo/regions.h"
#include "kinetra_lab/guide.h"
#include "kinetra_lab/storage.h"
#include "kinetra_lab/testing/scene_views.h"
#include "test_worlds.h"

#include <kinetra/runtime/debug_menu.h>
#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/frame_reader.h>
#include <kinetra/runtime/renderer.h>
#include <kinetra/simulation/math.h>
#include <kinetra/simulation/math3.h>
#include <kinetra/view/scene_camera.h>
#include <kinetra/view/solid_picker.h>
#include <kinetra/view/synthetic_input.h>
#include <kinetra/view/view_mode.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <map>
#include <memory>
#include <numbers>
#include <optional>
#include <random>
#include <set>
#include <span>
#include <string>
#include <utility>
#include <vector>

using kinetra::Camera2D;
using kinetra::Color;
using kinetra::Key;
using kinetra::Runtime;
using kinetra::SceneCamera;
using kinetra::SceneView;
using kinetra::SyntheticInput;
using kinetra::Vec2;
using kinetra_lab::testing::scene_views;
using kinetra_lab::testing::tilted_views;

namespace {
constexpr Vec2 desktop{1280, 800}, phone{390, 844};
constexpr double frame_seconds = 1.0 / 60;
using Picture = std::vector<std::uint8_t>;

const Color rock{0.30f, 0.31f, 0.34f}, eye_white{0.96f, 0.97f, 0.92f}, flame{1.00f, 0.55f, 0.10f},
    white{1, 1, 1};

struct Played {
    std::shared_ptr<kinetra_lab::GuideMemory> memory =
        kinetra_lab::guide_memory(std::make_shared<kinetra_lab::MemoryStore>(), "evo");
    std::unique_ptr<evo::Session> session;
    SyntheticInput input;
    Camera2D camera;

    explicit Played(evo::World world, SceneView view = {}, Vec2 viewport = desktop) {
        memory->view = view;
        session = evo::create_session(std::move(world), memory, evo::stored_open_world_hunter());
        session->run_every_due_tick();
        camera.viewport = viewport;
        run(1, 0);
    }
    evo::Application &application() const { return session->application(); }
    const evo::World &world() const { return application().world(); }
    void run(int frames, double elapsed = frame_seconds) {
        for (int i = 0; i < frames; ++i)
            session->advance(elapsed, input.next_frame(), camera);
    }
    void pause() {
        application().time().set_paused(true);
        run(1, 0);
    }
    void look_at(Vec2 place, float zoom) {
        application().clear_selection();
        camera.position = place;
        camera.pixels_per_unit = zoom;
        run(1, 0);
    }
    Picture picture(Runtime &runtime) const {
        runtime.camera = camera;
        session->render(runtime);
        return runtime.reader().frame().rgba;
    }
    std::string state() const { return evo::testing::stored(world()); }
    std::size_t tiles() const {
        const auto *terrain = world().open_terrain();
        return terrain ? terrain->size() : 0;
    }
};

struct Window {
    Runtime runtime;
    explicit Window(Vec2 size = desktop) : runtime("Evo in every view", int(size.x), int(size.y)) {
        runtime.reader().read_back(true);
        runtime.renderer().smooth_edges(false);
        REQUIRE(runtime.poll(false));
    }
    bool shows(Vec2 pixel, Color color, int slack = 3) const {
        const auto drawn = runtime.reader().frame().pixel(int(pixel.x), int(pixel.y));
        const std::array wanted{color.r, color.g, color.b};
        for (std::size_t part = 0; part < wanted.size(); ++part)
            if (std::abs(int(drawn[part]) - int(std::lround(wanted[part] * 255))) > slack)
                return false;
        return true;
    }
    bool shows_near(Vec2 pixel, Color color, int reach = 1) const {
        for (int y = -reach; y <= reach; ++y)
            for (int x = -reach; x <= reach; ++x)
                if (shows(pixel + Vec2{float(x), float(y)}, color))
                    return true;
        return false;
    }
};

bool clear_of_panels(Vec2 pixel, Vec2 window = desktop) {
    const bool on_levels = pixel.x > window.x - 115 && std::abs(pixel.y - window.y / 2) < 65;
    return !on_levels && pixel.x > 350 && pixel.y > 60 && pixel.x < window.x - 10 && pixel.y < window.y - 100;
}

int changed_in_the_world(const Picture &one, const Picture &other) {
    int changed = 0;
    for (int y = 100; y < 600; ++y)
        for (int x = 420; x < 860; ++x) {
            const auto at = 4 * (std::size_t(y) * std::size_t(desktop.x) + std::size_t(x));
            changed += one[at] != other[at] || one[at + 1] != other[at + 1] || one[at + 2] != other[at + 2];
        }
    return changed;
}

evo::World region(evo::Region start, int seconds) {
    const auto settings = evo::regions_settings(start);
    evo::World world(settings, 42, evo::graduate_founders(evo::stored_schools()));
    evo::testing::run(world, seconds * evo::ticks_per_second(settings));
    return world;
}

evo::World habitat(evo::Habitat kind, bool flow = false) {
    evo::WorldSettings settings;
    settings.habitat = kind;
    if (flow)
        settings.ecology = evo::Ecology::flow;
    return {settings, 7, evo::graduate_founders(evo::stored_schools())};
}

evo::World bodies() {
    auto settings = evo::testing::bare(18, 4);
    settings.half_extents = {16, 11};
    settings.rest_cost = settings.speed_cost = 0;
    settings.lifespan = 1000;
    settings.sense.hearing_radii = 100;
    settings.settling = true;
    evo::Genome loud{};
    loud.back() = 4;
    std::vector<evo::Founder> founders;
    for (int i = 0; i < 22; ++i) {
        evo::Founder one{i % 3 ? evo::testing::chaser() : evo::Brain(loud), std::uint8_t(i % 6),
                         i % 5 == 4 ? evo::Role::hunter : evo::Role::grazer};
        one.body = {0.5f + 0.0625f * float(i), 1 + 0.09f * float(i % 22), float(i % 7) / 7, float(i % 4) / 3};
        one.know_how = std::uint8_t(i * 5 % 128);
        founders.push_back(one);
    }
    evo::World world(settings, 4, founders);
    evo::testing::run(world, 60);
    return world;
}

struct Named {
    std::string name;
    std::function<evo::World()> make;
};
const std::vector<Named> &all_worlds() {
    static const std::vector<Named> worlds{
        {"one line", [] { return region(evo::Region::meadow, 20); }},
        {"maze", [] { return region(evo::Region::maze, 0); }},
        {"rift", [] { return region(evo::Region::rift, 0); }},
        {"river", [] { return region(evo::Region::river, 0); }},
        {"industry", [] { return evo::testing::industry(); }},
        {"roads and a store",
         [] {
             std::vector<evo::RoadSquare> squares;
             for (int column = -9; column <= 9; ++column)
                 squares.push_back({column, 4, column < 0 ? 1.f : 6.f});
             return evo::testing::with_wear(evo::testing::with_stock(evo::testing::storehouse(), 24, 12),
                                            squares);
         }},
        {"bodies", [] { return bodies(); }},
        {"bounded maze", [] { return habitat(evo::Habitat::maze); }},
        {"bounded river", [] { return habitat(evo::Habitat::river); }},
        {"rift with tools",
         [] {
             evo::WorldSettings settings;
             settings.habitat = evo::Habitat::rift;
             settings.tools = true;
             return evo::World{settings, 7, evo::graduate_founders(evo::stored_schools())};
         }},
        {"open with plants", [] { return habitat(evo::Habitat::open, true); }}};
    return worlds;
}

std::vector<Named> all_worlds_with_and_without_ground() {
    auto worlds = all_worlds();
    worlds.push_back({"births and deaths", [] { return evo::testing::with_every_death(); }});
    for (const auto &[name, make] : std::vector(worlds))
        if (name != "open with plants")
            worlds.push_back(
                {name + " with ground", [make] { return evo::testing::with_richness(make(), {}, 1); }});
    return worlds;
}

const evo::Creature &middle_creature(const evo::World &world) {
    REQUIRE_FALSE(world.creatures().empty());
    return world.creatures()[world.creatures().size() / 2];
}
}

TEST_CASE("a visit to the other views changes neither Evo's 2D pictures nor its run" *
          doctest::test_suite("long")) {
    Window window;
    for (const auto &[name, make] : all_worlds()) {
        CAPTURE(name);
        Played stays(make()), visits(make());
        for (int round = 0; round < 3; ++round) {
            for (const auto &[view_name, view] : tilted_views) {
                visits.memory->view = view;
                visits.run(4);
                static_cast<void>(visits.picture(window.runtime));
                stays.run(4);
            }
            visits.memory->view = {};
            const bool equal = visits.picture(window.runtime) == stays.picture(window.runtime);
            CHECK(equal);
        }
        CHECK(visits.state() == stays.state());
    }
}

TEST_CASE("one seed and one input give one run of Evo in every view" * doctest::test_suite("long")) {
    Window window;
    const std::vector<Named> worlds{all_worlds()[0],
                                    all_worlds()[4],
                                    {"open", [] { return habitat(evo::Habitat::open); }},
                                    all_worlds()[9]};
    for (const auto &[name, make] : worlds) {
        CAPTURE(name);
        struct End {
            std::uint64_t fingerprint;
            std::string state;
            std::size_t tiles;
            Camera2D camera;
        };
        const auto play = [&](const std::function<std::optional<SceneView>(int)> &view_at) {
            Played played(make());
            const std::size_t at_start = played.tiles();
            played.application().clear_selection();
            played.input.scroll(-12);
            played.run(1);
            for (int frame = 0; frame < 240; ++frame) {
                if (const auto view = view_at(frame))
                    played.memory->view = *view;
                else if (frame % 13 == 5)
                    played.input.tap(Key::tab);
                const std::array keys{Key::d, Key::w, Key::a};
                const Key held = keys[std::size_t(frame / 80)];
                played.input.press(held);
                if (frame % 60 == 30)
                    played.input.scroll(frame < 120 ? -3 : 2);
                played.run(1);
                played.input.release(held);
                if (frame % 40 == 0)
                    static_cast<void>(played.picture(window.runtime));
            }
            if (played.world().open_terrain())
                CHECK(played.tiles() > at_start);
            if (!view_at(0))
                CHECK(played.memory->chosen_view->mode != kinetra::ViewMode::flat);
            return End{played.world().fingerprint(), played.state(), played.tiles(), played.camera};
        };
        const auto flat = play([](int) { return SceneView{}; });
        const auto same = [&](const End &other) {
            CHECK(other.fingerprint == flat.fingerprint);
            const bool stored_equal = other.state == flat.state;
            CHECK(stored_equal);
            CHECK(other.tiles == flat.tiles);
            CHECK(other.camera.position == flat.camera.position);
            CHECK(other.camera.pixels_per_unit == flat.camera.pixels_per_unit);
        };
        for (const auto &tilted : tilted_views) {
            CAPTURE(tilted.name);
            same(play([&tilted](int) { return tilted.view; }));
        }
        same(play([](int frame) { return scene_views[std::size_t(frame / 7) % scene_views.size()].view; }));
        same(play([](int) { return std::nullopt; }));
    }
}

TEST_CASE("every world of Evo draws with every layer in every view, and a layer 2D shows is seen in each" *
          doctest::test_suite("long")) {
    Window window;
    std::set<std::string> compared;
    for (const auto &[name, make] : all_worlds_with_and_without_ground()) {
        CAPTURE(name);
        std::map<std::string, int> in_2d;
        for (const auto &[view_name, view] : scene_views) {
            CAPTURE(view_name);
            Played played(make(), view);
            played.run(240);
            played.pause();
            auto &application = played.application();
            const auto layers = evo::see_row_layers(application);
            const bool on_ground = application.world().settings().ground.mode == evo::GroundMode::on;
            CHECK(layers.size() == evo::see_layers.size() + (on_ground ? 1 : 0));
            played.look_at(middle_creature(played.world()).position, 12);
            Picture bare;
            const auto look = [&](const std::string &layer) {
                CAPTURE(layer);
                const int seen = changed_in_the_world(played.picture(window.runtime), bare);
                if (view.mode == kinetra::ViewMode::flat) {
                    in_2d[layer] = seen;
                } else if (in_2d[layer] >= 200) {
                    compared.insert(layer);
                    CHECK(8 * seen > in_2d[layer]);
                }
            };
            application.set_view(evo::View::lab);
            for (const auto layer : layers)
                if (application.sees(layer))
                    application.toggle(layer);
            played.run(1, 0);
            bare = played.picture(window.runtime);
            for (const auto layer : layers) {
                application.toggle(layer);
                look(std::string(evo::see_label(layer)));
                application.toggle(layer);
            }
            if (on_ground)
                CHECK(in_2d.at("GROUND") >= 200);
            application.set_view(evo::View::play);
            application.debug = true;
            application.layers = {false, false, false, false};
            played.run(1, 0);
            bare = played.picture(window.runtime);
            const std::array debug_layers{&evo::DebugLayers::velocity, &evo::DebugLayers::senses,
                                          &evo::DebugLayers::goals, &evo::DebugLayers::terrain};
            for (std::size_t i = 0; i < debug_layers.size(); ++i) {
                application.layers.*debug_layers[i] = true;
                look("debug layer " + std::to_string(i));
                application.layers.*debug_layers[i] = false;
            }
            const std::array overlays{&evo::OverlayChoice::territory, &evo::OverlayChoice::food,
                                      &evo::OverlayChoice::light,     &evo::OverlayChoice::smoke,
                                      &evo::OverlayChoice::hearing,   &evo::OverlayChoice::energy};
            for (std::size_t i = 0; i < overlays.size(); ++i) {
                application.overlays.*overlays[i] = true;
                look("overlay " + std::to_string(i));
                application.overlays.*overlays[i] = false;
            }
            application.layers = {true, true, true, true};
            application.overlays = {true, true, true, true, true, true};
            for (const auto layer : layers)
                if (!application.sees(layer))
                    application.toggle(layer);
            const auto &creatures = played.world().creatures();
            for (std::size_t i = 0; i < std::min<std::size_t>(creatures.size(), 6); ++i) {
                application.follow(creatures[i].id);
                played.run(1, 0);
                static_cast<void>(played.picture(window.runtime));
            }
            if (view.mode == kinetra::ViewMode::flat)
                for (const auto &passed : kinetra_lab::testing::views_on_the_way(12)) {
                    played.memory->view = passed;
                    static_cast<void>(played.picture(window.runtime));
                }
        }
    }
    CHECK(compared.size() == 16);
    CHECK(compared.contains("GROUND"));
}

TEST_CASE("Evo draws every solid of the list that a click will read, in its own color and at its top") {
    Window window;
    const auto brown = Color{0.66f, 0.44f, 0.24f}, grey = Color{0.72f, 0.74f, 0.78f};
    const std::map<evo::PartKind, Color> part_colors{{evo::PartKind::pile_wood, brown},
                                                     {evo::PartKind::pile_stone, grey},
                                                     {evo::PartKind::hearth, grey},
                                                     {evo::PartKind::flame, flame},
                                                     {evo::PartKind::hut, {0.56f, 0.38f, 0.20f}},
                                                     {evo::PartKind::roof, {0.36f, 0.22f, 0.11f}},
                                                     {evo::PartKind::kiln, {0.62f, 0.26f, 0.17f}},
                                                     {evo::PartKind::kiln_mouth, flame},
                                                     {evo::PartKind::smoke, {0.52f, 0.52f, 0.56f}},
                                                     {evo::PartKind::mine, rock},
                                                     {evo::PartKind::shaft, {0.02f, 0.03f, 0.04f}},
                                                     {evo::PartKind::beam, brown},
                                                     {evo::PartKind::engine, {0.66f, 0.72f, 0.80f}},
                                                     {evo::PartKind::cart_bed, brown},
                                                     {evo::PartKind::cart_wheel, {0.20f, 0.15f, 0.10f}}};
    const float untouched_gate = 0.4f;
    const std::map<evo::GroundKind, Color> ground_colors{
        {evo::GroundKind::rock, rock},
        {evo::GroundKind::wall, rock},
        {evo::GroundKind::gate, {0.78f * untouched_gate, 0.54f * untouched_gate, 0.99f * untouched_gate}},
        {evo::GroundKind::food, {0.45f, 0.85f, 0.30f}},
        {evo::GroundKind::tool_stone, {0.94f, 0.71f, 0.36f}},
        {evo::GroundKind::wood, brown},
        {evo::GroundKind::stone, grey}};
    std::map<evo::GroundKind, int> ground_seen;
    for (const auto &[name, make] : all_worlds())
        for (const auto &[view_name, view] : tilted_views) {
            if (name == "open with plants" || name == "bodies")
                continue;
            CAPTURE(name);
            CAPTURE(view_name);
            Played played(make(), view);
            played.pause();
            const auto &world = played.world();
            CHECK(world.rift_damage() == 0);
            std::vector<Vec2> places{world.camps().empty() ? middle_creature(world).position
                                                           : world.camps()[0].center};
            if (const auto gate = world.rift_gate())
                places.push_back(gate->center());
            int looked = 0;
            for (const Vec2 place : places) {
                played.look_at(place, name == "industry" ? 50 : 14);
                static_cast<void>(played.picture(window.runtime));
                const SceneCamera eye{played.camera, view};
                const auto floor = evo::visible_floor(eye, evo::tallest_solid(world.settings()));
                evo::TerrainLook look;
                const auto solids = evo::ground_solids(world, look, floor);
                const auto parts = evo::camp_parts(world, evo::CampLook::standing);
                kinetra::SolidPicker picker;
                for (const auto &solid : solids)
                    evo::stand(picker, solid);
                for (const auto &part : parts)
                    evo::stand(picker, part);
                for (const auto &creature : world.creatures())
                    evo::stand(picker, evo::creature_shape(played.application(), creature));
                const auto check = [&](std::size_t index, Vec2 center, float top, Color color) {
                    const auto pixel = eye.screen(kinetra::at_height(center, top));
                    if (!pixel || !clear_of_panels(*pixel) || !clear_of_panels(*pixel + Vec2{4, 4}))
                        return 0;
                    if (picker.nearest(eye, *pixel) != index)
                        return 0;
                    CAPTURE(index);
                    CHECK(window.shows_near(*pixel, color));
                    return 1;
                };
                for (std::size_t i = 0; i < solids.size(); ++i) {
                    const auto &solid = solids[i];
                    const int seen = check(i, solid.center, solid.rise.top(), ground_colors.at(solid.kind));
                    ground_seen[solid.kind] += seen;
                    looked += seen;
                }
                for (std::size_t i = 0; i < parts.size(); ++i)
                    if (const auto color = part_colors.find(parts[i].kind); color != part_colors.end())
                        looked +=
                            check(solids.size() + i, parts[i].center, parts[i].rise.top(), color->second);
            }
            CHECK(looked > 20);
        }
    for (const auto &[kind, color] : ground_colors) {
        CAPTURE(int(kind));
        CHECK(ground_seen[kind] > 0);
    }
}

TEST_CASE("each layer of a creature shows in 2.5D and 3D, up to its spark and its eye") {
    Window window;
    for (const auto &[view_name, view] : tilted_views) {
        CAPTURE(view_name);
        Played played(bodies(), view);
        played.pause();
        int eyes = 0, sparks = 0, dark = 0;
        for (const auto &creature : played.world().creatures()) {
            played.look_at(creature.position, 44);
            const auto shape = evo::creature_shape(played.application(), creature);
            const SceneCamera eye{played.camera, view};
            kinetra::SolidPicker picker;
            for (const auto &other : played.world().creatures())
                if (other.id != creature.id)
                    evo::stand(picker, evo::creature_shape(played.application(), other));
            static_cast<void>(played.picture(window.runtime));
            const auto seen = [&](Vec2 at, float height) -> std::optional<Vec2> {
                const auto pixel = eye.screen(kinetra::at_height(at, height));
                if (!pixel || !clear_of_panels(*pixel) || picker.nearest(eye, *pixel))
                    return std::nullopt;
                return pixel;
            };
            CAPTURE(creature.id);
            if (const auto pixel = seen(shape.eye(), shape.rise.eye.top())) {
                ++eyes;
                CHECK(window.shows_near(*pixel, eye_white));
            }
            const Vec2 spark =
                shape.back.at + shape.back.behind * (shape.radius * evo::footprint_in_radii::spark_behind);
            if ((creature.know_how & static_cast<std::uint8_t>(evo::Craft::fire)) != 0)
                if (const auto pixel = seen(spark, shape.rise.spark.top())) {
                    ++sparks;
                    CHECK(window.shows_near(*pixel, flame));
                }
            if (shape.hunter && creature.body.pattern == 0)
                if (const auto pixel = seen(shape.spine[2], shape.rise.hollow.top())) {
                    ++dark;
                    CHECK(window.shows_near(*pixel, {0.06f, 0.02f, 0.03f}));
                }
        }
        CHECK(eyes > 10);
        CHECK(sparks > 3);
        CHECK(dark > 0);
    }
}

TEST_CASE("a rock on ground nobody saw is there from the first picture, in every view" *
          doctest::test_suite("long")) {
    for (const Vec2 size : {desktop, phone}) {
        Window window(size);
        for (const auto &[view_name, view] : scene_views) {
            CAPTURE(view_name);
            CAPTURE(size.x);
            Played fresh(habitat(evo::Habitat::open), view, size),
                known(habitat(evo::Habitat::open), view, size);
            fresh.pause();
            known.pause();
            for (int step = -8; step <= 8; ++step)
                for (int row = -4; row <= 10; ++row)
                    known.look_at({float(step) * 30, float(row) * 30}, 8);
            for (int step = 0; step < 6; ++step) {
                const Vec2 place{float(step) * 7, float(step) * 3};
                fresh.look_at(place, 10);
                known.look_at(place, 10);
                CHECK(fresh.tiles() < known.tiles());
                const bool equal = fresh.picture(window.runtime) == known.picture(window.runtime);
                CHECK(equal);
            }
        }
    }
}

TEST_CASE("worn soil is paler than untouched soil in every view, blended between its cells, and drawing it "
          "changes nothing in the world (#632)") {
    Window window;
    auto settings = evo::testing::bare(1, 0);
    settings.half_extents = {40, 32};
    const std::vector<evo::Founder> founders{{evo::testing::steady(0, 0), 0}};
    const evo::World plain(settings, 3, founders);
    const int side = plain.creatures()[0].position.x < 0 ? 1 : -3;
    const Vec2 worn{8 * float(side) + 8, 0}, untouched{-worn.x, 0};
    const std::vector<std::array<int, 2>> cells{{side, -1}, {side, 0}, {side + 1, -1}, {side + 1, 0}};
    for (const auto &[view_name, view] : scene_views) {
        CAPTURE(view_name);
        const auto brightness = [&](const Played &played, Vec2 at) {
            const auto pixel = kinetra_lab::testing::pixel_at(played.camera, view, at);
            REQUIRE(clear_of_panels(pixel));
            const auto drawn = window.runtime.reader().frame().pixel(int(pixel.x), int(pixel.y));
            return int(drawn[0]) + int(drawn[1]) + int(drawn[2]);
        };
        const auto shown = [&](evo::World world) {
            auto played = std::make_unique<Played>(std::move(world), view);
            played->pause();
            played->look_at({}, 10);
            return played;
        };
        const auto fresh = shown(evo::testing::with_richness(plain, {}, 1));
        const auto before = fresh->picture(window.runtime);
        const int green = brightness(*fresh, worn);
        CHECK(brightness(*fresh, untouched) == green);

        int last = green;
        for (const float richness : {0.7f, 0.4f, 0.f}) {
            CAPTURE(richness);
            const auto used = shown(evo::testing::with_richness(plain, cells, richness));
            const auto state = used->state();
            const auto fingerprint = used->world().fingerprint();
            static_cast<void>(used->picture(window.runtime));
            CHECK(brightness(*used, worn) > last + 20);
            CHECK(brightness(*used, untouched) == green);
            last = brightness(*used, worn);
            CHECK(used->state() == state);
            CHECK(used->world().fingerprint() == fingerprint);
        }
        const auto used = shown(evo::testing::with_richness(plain, cells, 0));
        static_cast<void>(used->picture(window.runtime));
        const int edge = brightness(*used, worn + Vec2{0, 8});
        CHECK(edge > green + 20);
        CHECK(edge < last - 20);

        for (const auto mode : {evo::GroundMode::off, evo::GroundMode::watch}) {
            CAPTURE(evo::ground_mode_name(mode));
            const auto other =
                shown(mode == evo::GroundMode::off ? evo::World(settings, 3, founders)
                                                   : evo::testing::with_richness(plain, cells, 0, mode));
            const bool same = other->picture(window.runtime) == before;
            CHECK(same);
        }
    }
}

TEST_CASE(
    "a camp's own ground, the glow of its fire and its kiln's smoke lie over worn soil, and the pale soil "
    "shows around them (#632)") {
    Window window;
    const auto village = evo::testing::industry();
    REQUIRE_FALSE(village.camps().empty());
    REQUIRE_FALSE(village.night());
    REQUIRE_FALSE(village.plants());
    const auto &camp = village.camps()[0];
    const auto &rules = village.settings();
    REQUIRE(camp.fire);
    REQUIRE(camp.kiln);
    REQUIRE(camp.kiln->working);
    std::vector<std::array<int, 2>> cells;
    for (int column = -5; column <= 4; ++column)
        for (int row = -5; row <= 4; ++row)
            cells.push_back({column, row});
    struct Ground {
        std::string name;
        Color color;
        std::vector<Vec2> points;
        int least;
    };
    std::vector<Ground> grounds{{"camp", {0.13f, 0.12f, 0.09f}, {}, 5},
                                {"glow", {0.20f, 0.13f, 0.06f}, {}, 5},
                                {"smoke", {0.11f, 0.11f, 0.12f}, {}, 5},
                                {"bare floor", {0.07f, 0.11f, 0.08f}, {}, 5}};
    for (int turn = 0; turn < 16; ++turn) {
        const float angle = float(turn) * 6.2831853f / 16;
        const Vec2 direction{std::cos(angle), std::sin(angle)};
        grounds[0].points.push_back(camp.center + direction * (rules.camp_radius * 0.7f));
        grounds[1].points.push_back(camp.center + direction * (rules.fire_glow * 0.8f));
        const auto in_smoke = camp.kiln->center + direction * (rules.smoke_reach * 0.85f);
        if (kinetra::distance(in_smoke, camp.center) > rules.fire_glow + 0.5f)
            grounds[2].points.push_back(in_smoke);
        const auto outside = camp.kiln->center + direction * (rules.smoke_reach + 2);
        if (kinetra::distance(outside, camp.center) > rules.fire_glow + 0.5f)
            grounds[3].points.push_back(outside);
    }
    for (const auto &[view_name, view] : scene_views) {
        CAPTURE(view_name);
        Played fresh(evo::testing::with_richness(village, {}, 1), view),
            worn(evo::testing::with_richness(village, cells, 0), view);
        for (auto *played : {&fresh, &worn}) {
            played->pause();
            played->look_at(camp.center, 14);
        }
        for (const auto &[name, color, points, least] : grounds) {
            CAPTURE(name);
            const auto shown = [&](const Played &played, Vec2 at) {
                const auto pixel = kinetra_lab::testing::pixel_at(played.camera, view, at);
                return clear_of_panels(pixel) && window.shows(pixel, color);
            };
            static_cast<void>(fresh.picture(window.runtime));
            std::vector<Vec2> seen;
            for (const auto point : points)
                if (shown(fresh, point))
                    seen.push_back(point);
            CHECK(int(seen.size()) >= least);
            static_cast<void>(worn.picture(window.runtime));
            const auto kept = std::ranges::count_if(seen, [&](Vec2 point) { return shown(worn, point); });
            CHECK(kept == (name == "bare floor" ? 0 : std::ptrdiff_t(seen.size())));
        }
    }
}

TEST_CASE(
    "in LAB the layer GROUND draws a percentage in each cell, in the color of its richness, in every view, "
    "and with the layer off the picture is the one before (#632)") {
    Window window;
    window.runtime.renderer().force_text_fallback(true);
    auto settings = evo::testing::bare(1, 0);
    settings.half_extents = {40, 32};
    const std::vector<evo::Founder> founders{{evo::testing::steady(0, 0), 0}};
    const evo::World plain(settings, 3, founders);
    const int side = plain.creatures()[0].position.x < 0 ? 1 : -2;
    const Vec2 center{8 * float(side) + 4, 4};
    for (const auto &[view_name, view] : scene_views) {
        CAPTURE(view_name);
        for (const auto &[richness, color] : {std::pair{0.4f, evo::ground_look::worn_number},
                                              std::pair{1.f, evo::ground_look::ordinary_number},
                                              std::pair{1.4f, evo::ground_look::rich_number}}) {
            CAPTURE(richness);
            Played played(evo::testing::with_richness(plain,
                                                      richness == 1 ? std::vector<std::array<int, 2>>{}
                                                                    : std::vector{std::array{side, 0}},
                                                      richness),
                          view);
            played.pause();
            played.application().set_view(evo::View::lab);
            played.look_at({}, 12);
            const auto state = played.state();
            const auto pixel = kinetra_lab::testing::pixel_at(played.camera, view, center);
            REQUIRE(clear_of_panels(pixel));
            const auto numbered = [&, wanted = color] {
                int found = 0;
                for (int y = -6; y <= 6; ++y)
                    for (int x = -14; x <= 14; ++x)
                        found += window.shows(pixel + Vec2{float(x), float(y)}, wanted);
                return found;
            };
            const auto before = played.picture(window.runtime);
            CHECK(numbered() == 0);
            played.application().toggle(evo::SeeLayer::ground);
            static_cast<void>(played.picture(window.runtime));
            CHECK(numbered() > 15);
            played.application().toggle(evo::SeeLayer::ground);
            const bool same = played.picture(window.runtime) == before;
            CHECK(same);
            CHECK(played.state() == state);
        }
    }
}

TEST_CASE(
    "a road, a trace and bare ground look different in every view, on a desktop and a phone, and on pale "
    "soil too, and a road is wider with use (#580)") {
    auto settings = evo::testing::bare(1, 0);
    settings.half_extents = {40, 32};
    settings.settling = true;
    settings.material_per_second = 0;
    const evo::World plain(settings, 3, std::vector<evo::Founder>{{evo::testing::steady(0, 0), 0}});
    const int side = plain.creatures()[0].position.y < 0 ? 1 : -1;
    std::map<int, float> wear{{2 * side, 20.f}, {5 * side, 2.5f}, {8 * side, 1.f}};
    std::vector<evo::RoadSquare> squares;
    std::vector<std::array<int, 2>> cells;
    for (int column = -8; column <= 8; ++column)
        for (const auto &[row, worn] : wear)
            squares.push_back({column, row, worn});
    for (int column = -5; column < 5; ++column)
        for (int row = -4; row < 4; ++row)
            cells.push_back({column, row});
    const auto roads = evo::testing::with_wear(plain, squares);
    for (const Vec2 size : {desktop, phone}) {
        Window window(size);
        for (const auto &[name, view] : scene_views)
            for (const float richness : {1.f, 0.5f, 0.f}) {
                CAPTURE(size.x);
                CAPTURE(name);
                CAPTURE(richness);
                Played played(evo::testing::with_richness(roads, cells, richness), view, size);
                played.pause();
                const auto state = played.state();
                const auto middle_of = [](int row) { return 2 * float(row) + 1; };
                const auto look_at = [&](int row) {
                    played.look_at({0, middle_of(row)}, 40);
                    static_cast<void>(played.picture(window.runtime));
                };
                const auto changed_across = [&](int row, float x) {
                    const float middle = middle_of(row);
                    const auto color = [&](float y) {
                        const auto pixel = kinetra_lab::testing::pixel_at(played.camera, view, {x, y});
                        return window.runtime.reader().frame().pixel(int(pixel.x), int(pixel.y));
                    };
                    const auto ground = color(middle + 1.6f);
                    int apart = 0;
                    for (float y = middle - 1.2f; y <= middle + 1.2f; y += 0.025f) {
                        const auto here = color(y);
                        int difference = 0;
                        for (std::size_t part = 0; part < 3; ++part)
                            difference += std::abs(int(here[part]) - int(ground[part]));
                        apart += difference > 24;
                    }
                    return apart;
                };
                look_at(2 * side);
                const int busy = changed_across(2 * side, 0.3f);
                look_at(5 * side);
                const int new_road = changed_across(5 * side, 0.3f);
                CHECK(new_road >= 12);
                CHECK(busy > new_road + 10);
                look_at(8 * side);
                int dotted = 0, open = 0;
                for (float x = -2; x < 2; x += 0.1f) {
                    const int here = changed_across(8 * side, x);
                    dotted += here > 3;
                    open += here == 0;
                }
                CHECK(dotted >= 10);
                CHECK(open >= 4);
                CHECK(played.state() == state);
            }
    }
}

TEST_CASE("a store's bar shows how full it is in every view (#580)") {
    const auto bare = evo::testing::storehouse();
    const auto rules = bare.settings().stores;
    for (const Vec2 size : {desktop, phone}) {
        Window window(size);
        for (const auto &[name, view] : scene_views) {
            CAPTURE(size.x);
            CAPTURE(name);
            const auto pixels = [&](int wood, int stone) {
                Played played(evo::testing::with_stock(bare, wood, stone), view, size);
                played.pause();
                played.look_at(*bare.camps()[0].store, 60);
                static_cast<void>(played.picture(window.runtime));
                const auto &frame = window.runtime.reader().frame();
                int full = 0;
                for (int y = int(size.y) / 2 - 90; y < int(size.y) / 2 + 90; ++y)
                    for (int x = int(size.x) / 2 - 70; x < int(size.x) / 2 + 70; ++x) {
                        const auto drawn = frame.pixel(x, y);
                        full += drawn[0] > 180 && drawn[1] > 125 && drawn[1] < 185 && drawn[2] < 100;
                    }
                return full;
            };
            const int empty = pixels(0, 0), half = pixels(rules.wood / 2, rules.stone / 2),
                      whole = pixels(rules.wood, rules.stone);
            CHECK(half > empty + 100);
            CHECK(whole > half + 100);
        }
    }
}

TEST_CASE("in LAB the layer GROUND draws thin lines on the edges of the cells, in every view (#632)") {
    Window window;
    window.runtime.renderer().smooth_edges(true);
    auto settings = evo::testing::bare(1, 0);
    settings.half_extents = {40, 32};
    const evo::World plain(settings, 3, std::vector<evo::Founder>{{evo::testing::steady(0, 0), 0}});
    const float side = plain.creatures()[0].position.x < 0 ? 1.f : -1.f;
    const std::array on_edges{Vec2{8 * side, 2},  Vec2{8 * side, -10}, Vec2{16 * side, 6},
                              Vec2{10 * side, 0}, Vec2{14 * side, 8},  Vec2{6 * side, -8}};
    const std::array inside{Vec2{10 * side, 2}, Vec2{14 * side, 6}, Vec2{6 * side, -10}};
    const Color bare{0.07f, 0.11f, 0.08f};
    const auto &line = evo::ground_look::cell_line;
    const Color lined{kinetra::lerp(bare.r, line.r, line.a), kinetra::lerp(bare.g, line.g, line.a),
                      kinetra::lerp(bare.b, line.b, line.a)};
    for (const auto &[view_name, view] : scene_views) {
        CAPTURE(view_name);
        Played played(evo::testing::with_richness(plain, {}, 1), view);
        played.pause();
        played.application().set_view(evo::View::lab);
        played.look_at({}, 14);
        const auto green = [&](Vec2 at) {
            const auto pixel = kinetra_lab::testing::pixel_at(played.camera, view, at);
            REQUIRE(clear_of_panels(pixel));
            int most = 0;
            for (int y = -1; y <= 1; ++y)
                for (int x = -1; x <= 1; ++x)
                    most = std::max(most, int(window.runtime.reader().frame().pixel(int(pixel.x) + x,
                                                                                    int(pixel.y) + y)[1]));
            return most;
        };
        const int floor = int(std::lround(bare.g * 255)), line_green = int(std::lround(lined.g * 255));
        for (const bool on : {false, true}) {
            CAPTURE(on);
            if (on)
                played.application().toggle(evo::SeeLayer::ground);
            static_cast<void>(played.picture(window.runtime));
            for (const auto at : on_edges) {
                CAPTURE(at.x);
                CAPTURE(at.y);
                const int seen = green(at);
                CHECK((seen >= floor + (line_green - floor) / 5) == on);
                CHECK(seen <= line_green + 1);
                if (on && view.mode == kinetra::ViewMode::flat)
                    CHECK(seen >= line_green - 1);
            }
            for (const auto at : inside) {
                CHECK(std::abs(green(at) - floor) <= 1);
            }
        }
    }
}

TEST_CASE("the SEE row draws GROUND's legend: a swatch in the color of the soil and its words beside it for "
          "each mark, on a desktop and on a phone (#632)") {
    namespace look = evo::ground_look;
    for (const Vec2 size : {desktop, phone}) {
        CAPTURE(size.x);
        Window window(size);
        window.runtime.renderer().force_text_fallback(true);
        const evo::World plain(evo::testing::bare(1, 0), 3,
                               std::vector<evo::Founder>{{evo::testing::steady(0, 0), 0}});
        Played played(evo::testing::with_richness(plain, {}, 1), {}, size);
        played.pause();
        played.application().set_view(evo::View::lab);
        played.run(1, 0);
        played.application().toggle(evo::SeeLayer::ground);
        const auto row = evo::see_row(played.application(), size, nullptr, evo::theme());
        REQUIRE(row);
        REQUIRE(row->ground);
        REQUIRE(row->ground->marks.size() == look::marks.size());
        const Color bare{0.07f, 0.11f, 0.08f};
        for (const bool on : {true, false}) {
            CAPTURE(on);
            if (!on)
                played.application().toggle(evo::SeeLayer::ground);
            static_cast<void>(played.picture(window.runtime));
            for (std::size_t index = 0; index < look::marks.size(); ++index) {
                const auto &mark = look::marks[index];
                CAPTURE(mark.name);
                const float pale = look::pallor(mark.richness);
                const Color soil{kinetra::lerp(bare.r, look::pale.r, pale),
                                 kinetra::lerp(bare.g, look::pale.g, pale),
                                 kinetra::lerp(bare.b, look::pale.b, pale)};
                const auto at = row->ground->bounds.corner + row->ground->marks[index];
                int swatch = 0, words = 0;
                for (int y = 0; y < 9; ++y) {
                    for (int x = 0; x < 9; ++x)
                        swatch += window.shows(at + Vec2{float(x), float(y)}, soil);
                    for (int x = 12; x < 60; ++x)
                        words +=
                            window.shows(at + Vec2{float(x), float(y)}, look::number_color(mark.richness));
                }
                if (on || pale > 0)
                    CHECK((swatch >= 36) == on);
                CHECK((words >= 30) == on);
            }
        }
    }
}

TEST_CASE("in the large world the maze's soil is pale before anyone wore it, the meadow's and the rift's are "
          "not, and the river's water lies over worn soil (#632)") {
    Window window;
    const evo::World off(evo::regions_settings(), 42, evo::graduate_founders(evo::stored_schools()));
    const auto on = evo::testing::with_richness(off, {}, 1);
    const bool same_food = std::ranges::equal(on.food(), off.food());
    REQUIRE(same_food);
    const Vec2 maze{-60, 110}, rift{-128, 0};
    const auto river = evo::region_water({{0, -40}, {200, 40}});
    REQUIRE_FALSE(river.empty());
    const Vec2 water = river[river.size() / 2].center();
    std::vector<std::array<int, 2>> wet;
    const int column = int(std::floor(water.x / 8)), line = int(std::floor(water.y / 8));
    for (int x = -3; x <= 3; ++x)
        for (int y = -3; y <= 3; ++y)
            wet.push_back({column + x, line + y});
    const auto worn = evo::testing::with_richness(on, wet, 0);
    for (const auto &[view_name, view] : scene_views) {
        CAPTURE(view_name);
        const auto changed = [&](const evo::World &one, const evo::World &other, Vec2 place) {
            const auto picture = [&](const evo::World &world) {
                Played played(world, view);
                played.pause();
                played.look_at(place, 14);
                return played.picture(window.runtime);
            };
            return changed_in_the_world(picture(one), picture(other));
        };
        CHECK(changed(on, off, maze) > 100000);
        CHECK(changed(on, off, rift) == 0);
        CHECK(changed(on, off, {0, 0}) == 0);

        const auto color = [&](const evo::World &world) {
            Played played(world, view);
            played.pause();
            played.look_at(water, 14);
            const auto drawn = played.picture(window.runtime);
            const auto pixel = kinetra_lab::testing::pixel_at(played.camera, view, water);
            const auto at = 4 * (std::size_t(pixel.y) * std::size_t(desktop.x) + std::size_t(pixel.x));
            return std::array{drawn[at], drawn[at + 1], drawn[at + 2]};
        };
        CHECK(color(worn) == color(on));
        CHECK(changed(worn, on, water) > 5000);
    }
}

TEST_CASE(
    "zoomed out, GROUND joins its cells and still writes a number in each square, in every view (#632)") {
    Window window;
    window.runtime.renderer().force_text_fallback(true);
    auto settings = evo::testing::bare(1, 0);
    settings.half_extents = {128, 96};
    const std::vector<evo::Founder> founders{{evo::testing::steady(0, 0), 0}};
    const evo::World plain(settings, 3, founders);
    std::vector<std::array<int, 2>> cells;
    for (int column = 4; column < 8; ++column)
        for (int row = 0; row < 4; ++row)
            cells.push_back({column, row});
    for (const auto &[view_name, view] : scene_views) {
        CAPTURE(view_name);
        Played played(evo::testing::with_richness(plain, cells, 0.5f), view);
        played.pause();
        played.application().set_view(evo::View::lab);
        played.look_at({}, 2);
        REQUIRE(played.camera.pixels_per_unit == 2);
        const auto numbered = [&](Vec2 at, Color wanted) {
            const auto pixel = kinetra_lab::testing::pixel_at(played.camera, view, at);
            REQUIRE(clear_of_panels(pixel));
            int found = 0;
            for (int y = -6; y <= 6; ++y)
                for (int x = -14; x <= 14; ++x)
                    found += window.shows(pixel + Vec2{float(x), float(y)}, wanted);
            return found;
        };
        played.application().toggle(evo::SeeLayer::ground);
        static_cast<void>(played.picture(window.runtime));
        CHECK(numbered({48, 16}, evo::ground_look::worn_number) > 15);
        CHECK(numbered({-48, 16}, evo::ground_look::ordinary_number) > 15);
        CHECK(numbered({-48, 16}, evo::ground_look::worn_number) == 0);
    }
}

TEST_CASE("nothing in Evo is missing for one frame while the view changes, nor in calm mode" *
          doctest::test_suite("long")) {
    Window window;
    for (const bool calm : {false, true})
        for (const auto &name_and_make : {all_worlds()[0], all_worlds()[4], all_worlds()[9]}) {
            CAPTURE(calm);
            CAPTURE(name_and_make.name);
            Played played(name_and_make.make());
            played.memory->accessibility->calm = calm;
            played.pause();
            played.look_at(middle_creature(played.world()).position, 14);
            int changed = 0;
            auto last = played.picture(window.runtime);
            for (const auto mode : {kinetra::ViewMode::perspective, kinetra::ViewMode::angled,
                                    kinetra::ViewMode::flat, kinetra::ViewMode::perspective}) {
                played.memory->chosen_view->mode = mode;
                for (int frame = 0; frame < 200; ++frame) {
                    played.run(1);
                    const auto now = played.picture(window.runtime);
                    const auto view = played.memory->view;
                    Played fresh(name_and_make.make(), view);
                    if (frame % 9 == 0 || calm) {
                        fresh.memory->accessibility->calm = calm;
                        fresh.memory->chosen_view->mode = view.mode;
                        fresh.memory->view_switch = kinetra::ViewSwitch{view.mode};
                        fresh.memory->view = view;
                        fresh.pause();
                        fresh.look_at(played.camera.position, 14);
                        fresh.memory->view = view;
                        const bool equal = fresh.picture(window.runtime) == now;
                        CHECK(equal);
                    }
                    changed += now != last;
                    last = now;
                    if (played.memory->view_switch.settled())
                        break;
                }
                CHECK(played.memory->view_switch.settled());
                CHECK(played.memory->view.mode == mode);
            }
            CHECK(changed >= (calm ? 4 : 20));
        }
}

TEST_CASE("the ring around a chosen creature lies at its top and shows over a wall before it") {
    Window window;
    for (const auto &[view_name, view] : scene_views) {
        CAPTURE(view_name);
        auto settings = evo::testing::bare(1, 0);
        settings.habitat = evo::Habitat::maze;
        settings.founders = 24;
        evo::World world(settings, 7, std::vector<evo::Founder>{{evo::Brain{}, 0}});
        Played played(std::move(world), view);
        played.pause();
        auto &application = played.application();
        int behind = 0;
        for (const auto &creature : played.world().creatures()) {
            application.follow(creature.id);
            played.camera.position = creature.position;
            played.camera.pixels_per_unit = 60;
            played.run(1, 0);
            REQUIRE(application.inspected());
            static_cast<void>(played.picture(window.runtime));
            const SceneCamera eye{played.camera, view};
            const float top = evo::creature_rise(creature, settings).top();
            evo::TerrainLook look;
            kinetra::SolidPicker picker;
            for (const auto &solid : evo::ground_solids(played.world(), look, evo::visible_floor(eye, top)))
                evo::stand(picker, solid);
            const float radius = 1.5f * settings.creature_radius * creature.body.size;
            for (int corner = 0; corner < 32; ++corner) {
                const Vec2 at =
                    creature.position + kinetra::rotated(Vec2{radius, 0}, float(corner) * 0.19634954f);
                const Vec2 pixel = eye.screen(kinetra::at_height(at, top)).value();
                CHECK(window.shows_near(pixel, white));
                behind += picker.nearest(eye, pixel).has_value();
            }
        }
        if (view.mode != kinetra::ViewMode::flat)
            CHECK(behind > 0);
    }
}

TEST_CASE("a creature's name stands above its drawn top in every view") {
    for (const Vec2 size : {desktop, phone}) {
        Window window(size);
        float gap_in_2d = 0;
        for (const auto &[view_name, view] : scene_views) {
            CAPTURE(view_name);
            Played played(region(evo::Region::meadow, 0), view, size);
            played.pause();
            auto &application = played.application();
            REQUIRE(application.selected());
            const auto &creature = *application.selected();
            played.camera.pixels_per_unit = evo::rays_gone_zoom;
            played.run(1, 0);
            const auto name = std::string(application.name_of(creature.id));
            REQUIRE_FALSE(name.empty());
            const auto with = played.picture(window.runtime);
            application.rename_selected("I");
            const auto without = played.picture(window.runtime);
            const SceneCamera eye{played.camera, view};
            const auto top =
                kinetra::at_height(application.drawn(creature).position,
                                   evo::creature_rise(creature, played.world().settings()).top());
            const Vec2 above = eye.screen(top).value();
            std::optional<kinetra::Aabb> area;
            for (std::size_t i = 0; i < with.size(); i += 4) {
                if (std::equal(with.begin() + std::ptrdiff_t(i), with.begin() + std::ptrdiff_t(i) + 3,
                               without.begin() + std::ptrdiff_t(i)))
                    continue;
                const std::size_t width = std::size_t(size.x), column = i / 4 % width, row = i / 4 / width;
                const Vec2 pixel{float(column), float(row)};
                if (kinetra::distance(pixel, above) > 150)
                    continue;
                area = area ? area->merged({pixel, pixel}) : kinetra::Aabb{pixel, pixel};
            }
            REQUIRE(area);
            CHECK(std::abs(area->center().x - above.x) < 6);
            CHECK(area->max.y < above.y);
            const float gap = above.y - area->max.y;
            if (view.mode == kinetra::ViewMode::flat)
                gap_in_2d = gap;
            CHECK(std::abs(gap - gap_in_2d) < 8);
        }
    }
}

TEST_CASE("food that lies on a stockpile covers it or lies under it, and never speckles through") {
    auto world = evo::testing::industry();
    const auto pile = evo::pile_box(world.camps()[0], world.settings());
    REQUIRE(pile);
    for (int handful = 0; handful < 30; ++handful)
        world.scatter_food(pile->center());
    const std::map<evo::PartKind, Color> pile_colors{{evo::PartKind::pile_wood, {0.66f, 0.44f, 0.24f}},
                                                     {evo::PartKind::pile_stone, {0.72f, 0.74f, 0.78f}},
                                                     {evo::PartKind::pile_metal, {0.66f, 0.72f, 0.80f}}};
    const Color green{0.45f, 0.85f, 0.30f};
    Window window;
    for (const auto &[view_name, view] : tilted_views) {
        CAPTURE(view_name);
        Played played(world, view);
        played.pause();
        const float food_radius = played.world().settings().food_radius;
        const auto parts = evo::camp_parts(played.world(), evo::CampLook::standing);
        int covered = 0, speckled = 0;
        for (const auto &part : parts) {
            const auto color = pile_colors.find(part.kind);
            if (color == pile_colors.end())
                continue;
            const auto near = [&](Vec2 point) {
                return std::ranges::any_of(played.world().food(), [&](Vec2 piece) {
                    return kinetra::distance(piece, point) < food_radius - 0.02f;
                });
            };
            played.look_at(part.center, 300);
            static_cast<void>(played.picture(window.runtime));
            const SceneCamera eye{played.camera, view};
            int food = 0, stock = 0;
            for (int column = -8; column <= 8; ++column)
                for (int row = -8; row <= 8; ++row) {
                    const Vec2 at = part.center + Vec2{part.half_extents.x * float(column) / 10,
                                                       part.half_extents.y * float(row) / 10};
                    if (!near(at))
                        continue;
                    const Vec2 pixel = eye.screen(kinetra::at_height(at, part.rise.top())).value();
                    food += window.shows(pixel, green);
                    stock += window.shows(pixel, color->second);
                }
            covered += food + stock > 0;
            speckled += food > 0 && stock > 0;
        }
        CHECK(covered > 3);
        CHECK(speckled == 0);
    }
}

TEST_CASE("the attention line runs from the top of the chosen creature to the floor where its food lies") {
    auto settings = evo::testing::bare(1, 0);
    settings.half_extents = {9, 9};
    settings.food_at_start = 1;
    settings.brain_kind = evo::BrainKind::mind;
    std::mt19937 random(7);
    const std::vector<evo::Founder> founders{{evo::Brain::random(random, 0.6f, evo::BrainKind::mind), 0}};
    std::optional<evo::World> world;
    for (std::uint32_t seed = 0; seed < 60 && !world; ++seed) {
        evo::World tried(settings, seed, founders);
        evo::testing::run(tried, 1);
        if (tried.food().size() != 1)
            continue;
        const auto &creature = tried.creatures()[0];
        const float apart = kinetra::distance(creature.position, tried.food()[0]);
        if (evo::filled(creature.seen[0]) && apart > 2 && apart < 4)
            world = std::move(tried);
    }
    REQUIRE(world);
    Window window;
    for (const auto &[view_name, view] : scene_views) {
        CAPTURE(view_name);
        Played played(*world, view);
        played.pause();
        auto &application = played.application();
        application.debug = true;
        application.layers = {false, false, false, false};
        const auto &creature = played.world().creatures()[0];
        const Vec2 food = played.world().food()[0];
        application.follow(creature.id);
        played.camera.position = kinetra::lerp(creature.position, food, 0.5f);
        played.camera.pixels_per_unit = 70;
        played.run(1, 0);
        REQUIRE(application.inspected());
        static_cast<void>(played.picture(window.runtime));
        const SceneCamera eye{played.camera, view};
        const float top = evo::creature_rise(creature, played.world().settings()).top();
        const Vec2 from = eye.screen(kinetra::at_height(creature.position, top)).value();
        const Vec2 edge = food + kinetra::normalized(creature.position - food) * settings.food_radius;
        const Vec2 to = eye.screen(kinetra::at_height(edge, 0)).value();
        for (const float share : {0.05f, 0.3f, 0.5f, 0.7f, 0.95f}) {
            CAPTURE(share);
            CHECK(window.shows(kinetra::lerp(from, to, share), white));
        }
    }
}

TEST_CASE("the first child's ring lies at its top in every view, with its words above") {
    Played played(evo::World{evo::one_line_settings(), 1, evo::graduate_founders(evo::stored_schools())});
    auto &application = played.application();
    for (int frame = 0; frame < 60 * 240 && !application.first_child(); ++frame)
        played.run(1);
    REQUIRE(application.first_child());
    played.run(6);
    played.pause();
    const auto birth = *application.first_child();
    const auto &world = played.world();
    const auto child = std::ranges::find(world.creatures(), birth.id, &evo::Creature::id);
    REQUIRE(child != world.creatures().end());
    const float top = evo::creature_rise(*child, world.settings()).top();
    const float age = float(double(world.ticks() - birth.tick) * world.settings().tick_seconds / 2.5);
    REQUIRE(age < 0.5f);
    const float radius = world.settings().creature_radius * (1.5f + 4 * age);
    Window window;
    for (const auto &[view_name, view] : scene_views) {
        CAPTURE(view_name);
        played.memory->view = view;
        played.look_at(birth.at, 200);
        static_cast<void>(played.picture(window.runtime));
        const auto accent = window.runtime.theme().colors.accent;
        const Color faded{accent.r * (1 - age), accent.g * (1 - age), accent.b * (1 - age)};
        const SceneCamera eye{played.camera, view};
        constexpr int corners = 32;
        const auto teal = [&](Vec2 pixel) {
            const auto drawn = window.runtime.reader().frame().pixel(int(pixel.x), int(pixel.y));
            return int(drawn[1]) - int(drawn[0]) > 40;
        };
        int ringed = 0, letters = 0;
        for (int corner = 0; corner < corners; ++corner) {
            const Vec2 at = birth.at + kinetra::rotated(Vec2{radius, 0}, float(corner) * 0.19634954f);
            ringed += window.shows_near(eye.screen(kinetra::at_height(at, top)).value(), faded);
        }
        CHECK(ringed > corners * 3 / 4);
        const Vec2 above = eye.screen(kinetra::at_height(birth.at, top)).value();
        for (int y = 38; y <= 68; ++y)
            for (int x = -40; x <= 40; ++x)
                letters += teal(above + Vec2{float(x), -float(y)});
        CHECK(letters > 60);
    }
}

TEST_CASE("what stands below the window's edge is drawn as far as it reaches into the window") {
    Window window;
    const auto world = evo::testing::industry();
    const Color grey{0.52f, 0.52f, 0.56f}, thatch{0.36f, 0.22f, 0.11f};
    for (const auto &[view_name, view] : tilted_views) {
        CAPTURE(view_name);
        Played played(world, view);
        played.pause();
        const auto parts = evo::camp_parts(played.world(), evo::CampLook::standing);
        kinetra::SolidPicker picker;
        for (const auto &part : parts)
            evo::stand(picker, part);
        int looked = 0;
        for (std::size_t index = 0; index < parts.size(); ++index) {
            const auto &part = parts[index];
            const bool smoke = part.kind == evo::PartKind::smoke;
            if (!smoke && part.kind != evo::PartKind::roof)
                continue;
            played.look_at(part.center, 60);
            constexpr float step = 0.05f;
            const auto place = [&](float height) {
                return SceneCamera{played.camera, view}
                    .screen(kinetra::at_height(part.center, height))
                    .value();
            };
            while (place(part.rise.top()).y < desktop.y - 14)
                played.camera.position.y += step;
            played.run(1, 0);
            const Vec2 pixel = place(part.rise.top());
            if (place(0).y < desktop.y || picker.nearest(SceneCamera{played.camera, view}, pixel) != index)
                continue;
            CAPTURE(int(part.kind));
            static_cast<void>(played.picture(window.runtime));
            CHECK(window.shows_near(pixel, smoke ? grey : thatch));
            ++looked;
        }
        CHECK(looked > 2);
    }
}

TEST_CASE("in 2D a rock or a piece of food that ends at the window's edge still softens the edge's pixels") {
    auto settings = evo::testing::bare(1, 0);
    settings.rocks = 1;
    evo::World world(settings, 3, std::vector<evo::Founder>{{evo::testing::chaser(), 0}});
    world.scatter_food({});
    REQUIRE(world.rocks().size() == 1);
    REQUIRE_FALSE(world.food().empty());
    const auto boulder = world.rocks()[0];
    const Vec2 food = *std::ranges::max_element(world.food(), {}, &Vec2::x);
    Window window;
    Played played(std::move(world));
    played.pause();
    const auto softened = [&](Vec2 center, float radius) {
        constexpr float radius_in_pixels = 1.5f;
        const float zoom = radius_in_pixels / radius;
        const auto green_beside = [&](float gap_in_pixels) {
            const Vec2 pixel{0, desktop.y / 2 + 0.5f};
            played.camera.position = {};
            played.camera.pixels_per_unit = zoom;
            const Vec2 edge = played.camera.screen_to_world(pixel);
            played.camera.position = center + Vec2{radius + gap_in_pixels / zoom, 0} - edge;
            static_cast<void>(played.picture(window.runtime));
            return int(window.runtime.reader().frame().pixel(int(pixel.x), int(pixel.y))[1]);
        };
        return green_beside(0.01f) - green_beside(1);
    };
    CHECK(softened(food, settings.food_radius) > 0);
    CHECK(softened(boulder.position, boulder.radius) > 0);
}

TEST_CASE("TAB goes through Evo's three views in PLAY and in LAB, and a held TAB goes one on") {
    for (const auto start : {evo::View::play, evo::View::lab}) {
        Played played(region(evo::Region::meadow, 0));
        played.application().set_view(start);
        played.run(1);
        for (const auto mode :
             {kinetra::ViewMode::angled, kinetra::ViewMode::perspective, kinetra::ViewMode::flat}) {
            played.input.press(Key::tab);
            played.run(40);
            CHECK(played.memory->chosen_view->mode == mode);
            played.input.release(Key::tab);
            played.run(60);
            CHECK(played.memory->chosen_view->mode == mode);
            CHECK(played.memory->view_switch.settled());
            CHECK(played.memory->view.mode == mode);
        }
        CHECK(played.memory->view == SceneView{});
    }
}

TEST_CASE("the map's frame has its four sides in every view, also where the floor in view passes the map" *
          doctest::test_suite("long")) {
    struct Place {
        std::string name;
        evo::World world;
        bool widest;
    };
    const auto places = [] {
        std::vector<Place> made;
        made.push_back({"new open world", habitat(evo::Habitat::open), false});
        for (const auto start : {evo::Region::maze, evo::Region::rift, evo::Region::river})
            made.push_back({std::string(evo::region_name(start)), region(start, 0), true});
        return made;
    };
    const auto theme = evo::theme();
    int checked = 0;
    for (const Vec2 size : {desktop, phone, Vec2{844, 390}, Vec2{1920, 1080}}) {
        Window window(size);
        for (auto &place : places()) {
            Played played(std::move(place.world), {}, size);
            played.pause();
            if (place.widest) {
                for (int turn = 0; turn < 60; ++turn) {
                    played.input.move_to(size / 2);
                    played.input.scroll(-1);
                    played.run(1, 0);
                }
            }
            for (const auto &[view_name, view] : scene_views) {
                CAPTURE(place.name);
                CAPTURE(size.x);
                CAPTURE(view_name);
                played.memory->view = view;
                static_cast<void>(played.picture(window.runtime));
                const auto layout = evo::map_layout(played.application(), theme, size);
                REQUIRE(layout.has_value());
                if (layout->folded)
                    continue;
                const kinetra::Input none{};
                kinetra::ui::FrameState state;
                const kinetra::ui::Frame frame(none, theme, evo::map_scale(theme, size), state);
                const auto content =
                    evo::map_content(played.application(), theme, evo::camera_view(played.camera));
                const auto fit = kinetra::ui::minimap_fit(frame, layout->map, content.world);
                const auto seen = evo::visible_floor(SceneCamera{played.camera, view});
                const auto wanted = fit.to_screen(seen), whole = fit.to_screen(content.world);
                const float left = std::max(wanted.left(), whole.left()),
                            right = std::min(wanted.right(), whole.right()),
                            top = std::max(wanted.top(), whole.top()),
                            bottom = std::min(wanted.bottom(), whole.bottom());
                ++checked;
                const auto drawn = [&](Vec2 from, Vec2 to) {
                    int on = 0;
                    for (int step = 1; step < 20; ++step)
                        on += window.shows_near(from + (to - from) * (float(step) / 20), theme.colors.accent);
                    return on;
                };
                CHECK(drawn({left, top}, {right, top}) >= 5);
                CHECK(drawn({left, bottom}, {right, bottom}) >= 5);
                CHECK(drawn({left, top}, {left, bottom}) >= 5);
                CHECK(drawn({right, top}, {right, bottom}) >= 5);
            }
        }
    }
    CHECK(checked >= 24);
}

namespace {
std::vector<evo::Carcass> one_open_body_of_each_cause(Played &played) {
    std::map<evo::Cause, evo::Carcass> open;
    for (int frame = 0; frame < 800; ++frame) {
        open.clear();
        for (const auto &body : played.application().bodies())
            if (std::ranges::none_of(played.world().creatures(), [&](const evo::Creature &creature) {
                    return kinetra::distance(creature.position, body.position) < 2;
                }))
                open.emplace(body.cause, body);
        if (open.size() == 3)
            break;
        played.run(1);
    }
    REQUIRE(open.size() == 3);
    played.pause();
    std::vector<evo::Carcass> bodies;
    for (const auto &[cause, body] : open)
        bodies.push_back(body);
    return bodies;
}

std::vector<evo::FallenBody> bodies_seen(const Played &played, SceneView view) {
    const SceneCamera eye{played.camera, view};
    return evo::fallen_bodies(played.application(), eye,
                              evo::visible_floor(eye, evo::tallest_solid(played.world().settings())));
}

int most_apart(const Picture &one, const Picture &other) {
    int most = 0;
    for (std::size_t part = 0; part < one.size(); ++part)
        most = std::max(most, std::abs(int(one[part]) - int(other[part])));
    return most;
}
}

TEST_CASE(
    "each cause of death has its own mark on its body, in the statistics' color of that cause, in every "
    "view (#637)") {
    Window window;
    for (const auto &[view_name, view] : scene_views) {
        CAPTURE(view_name);
        Played played(evo::testing::with_every_death(), view);
        for (const auto &body : one_open_body_of_each_cause(played)) {
            played.look_at(body.position, 90);
            static_cast<void>(played.picture(window.runtime));
            const auto seen = bodies_seen(played, view);
            const auto fallen = std::ranges::find_if(
                seen, [&](const evo::FallenBody &one) { return one.carcass.id == body.id; });
            REQUIRE(fallen != seen.end());
            REQUIRE(fallen->mark.has_value());
            CHECK(fallen->strength == 1);
            const auto color = evo::testing::told(body.cause).color;
            const auto drawn = [&](Vec2 share) {
                return window.shows(
                    kinetra_lab::testing::pixel_at(played.camera, view, fallen->mark->at(share)), color);
            };
            CAPTURE(int(body.cause));
            CHECK(drawn({0, 0}) == (body.cause != evo::Cause::starved));
            CHECK(drawn({0.6f, 1}) == (body.cause == evo::Cause::aged));
            CHECK(drawn({evo::births_deaths_look::circle_radius, 0}) == (body.cause == evo::Cause::starved));
            CHECK(drawn({0.7f, 0}) == (body.cause == evo::Cause::caught));
        }
    }
}

TEST_CASE("a picture-only body is drawn as a real one, fresh and fading, in every view (#637)") {
    Window window;
    for (const auto &[view_name, view] : scene_views) {
        CAPTURE(view_name);
        auto settings = evo::testing::calm(6, 6);
        const auto shown = [&, seen = view](bool carcasses) {
            settings.carcasses.on = carcasses;
            const evo::World idle(settings, 3, std::vector<evo::Founder>{{evo::testing::steady(0, 0), 0}});
            return Played(
                evo::testing::with_last_days(idle, {{0, evo::Cause::starved}, {1, evo::Cause::aged}}), seen);
        };
        Played pictured = shown(false), real = shown(true);
        for (const int seconds : {1, 30, 25}) {
            for (auto *played : {&pictured, &real}) {
                played->run(seconds * 60);
                played->look_at(played->application().bodies()[0].position, 40);
            }
            REQUIRE(pictured.application().bodies().size() == 2);
            REQUIRE(real.world().carcasses() != nullptr);
            CHECK(most_apart(pictured.picture(window.runtime), real.picture(window.runtime)) <= 3);
        }
    }
}

namespace {
void a_body_lies_under_what_stands_on_it(SceneView view) {
    Window window;
    for (int way = 0; way < 4; ++way) {
        CAPTURE(way);
        Vec2 fallen;
        const auto after_the_death = [&](bool carcasses) {
            auto settings = evo::testing::calm(2, 2);
            settings.carcasses.on = carcasses;
            const evo::World idle(settings, 3, std::vector<evo::Founder>{{evo::testing::steady(0, 0), 0}});
            fallen = idle.creatures()[0].position;
            auto world = evo::testing::with_last_days(idle, {{0, evo::Cause::aged}});
            world.tick();
            const Vec2 aside{1.2f * settings.creature_radius, 0};
            return evo::testing::with_creature_at(world, 0,
                                                  fallen + kinetra::rotated(aside, float(way) * 1.5708f));
        };
        Played lived(after_the_death(true), view), bare(after_the_death(false), view);
        for (auto *played : {&lived, &bare})
            played->pause();
        REQUIRE(lived.application().bodies().size() == 1);
        REQUIRE(bare.application().bodies().empty());
        for (auto *played : {&lived, &bare})
            played->look_at(fallen, 80);
        const auto with = lived.picture(window.runtime), without = bare.picture(window.runtime);
        const auto &creature = lived.world().creatures()[0];
        const auto body = bodies_seen(lived, view)[0];
        const SceneCamera eye{lived.camera, view};
        kinetra::SolidPicker picker;
        evo::stand(picker, evo::creature_shape(lived.application(), creature));
        int over = 0, standing = 0, wrong = 0, far = 0, changed = 0;
        for (int y = 100; y < 600; ++y)
            for (int x = 420; x < 860; ++x) {
                const Vec2 pixel{float(x) + 0.5f, float(y) + 0.5f};
                const auto at = 4 * (std::size_t(y) * std::size_t(desktop.x) + std::size_t(x));
                const bool same =
                    std::equal(with.begin() + std::ptrdiff_t(at), with.begin() + std::ptrdiff_t(at) + 3,
                               without.begin() + std::ptrdiff_t(at));
                changed += !same;
                const auto floor = eye.ground(pixel);
                if (!same && kinetra::distance(floor, body.carcass.position) > 4 * body.radius)
                    ++far;
                bool inside = true;
                for (const Vec2 step : {Vec2{-3, 0}, Vec2{3, 0}, Vec2{0, -3}, Vec2{0, 3}})
                    inside = inside && picker.nearest(eye, pixel + step).has_value();
                if (!inside)
                    continue;
                over += kinetra::distance(floor, body.carcass.position) < body.half_width;
                wrong += !same;
                ++standing;
            }
        CHECK(changed > 500);
        CHECK(over > 50);
        CHECK(100 * wrong < standing);
        CHECK(far == 0);
    }
}
static_assert(scene_views.size() == 3);
}

TEST_CASE("a body, its legs and its mark change no pixel of a creature or a camp's part that lies over it, "
          "and nothing outside its own place, in 2D (#637)") {
    a_body_lies_under_what_stands_on_it(scene_views[0].view);
}

TEST_CASE("a body, its legs and its mark change no pixel of a creature or a camp's part that lies over it, "
          "and nothing outside its own place, in 2.5D (#637)") {
    a_body_lies_under_what_stands_on_it(scene_views[1].view);
}

TEST_CASE("a body, its legs and its mark change no pixel of a creature or a camp's part that lies over it, "
          "and nothing outside its own place, in 3D (#637)") {
    a_body_lies_under_what_stands_on_it(scene_views[2].view);
}

TEST_CASE(
    "a new child stands in a ring at the end of a line from its parent, in every view, and the ring goes "
    "after its seconds (#637)") {
    Window window;
    for (const auto &[view_name, view] : scene_views) {
        CAPTURE(view_name);
        Played played(evo::testing::with_a_birth(), view);
        for (int frame = 0; frame < 5 && played.world().creatures().size() < 2; ++frame)
            played.run(1);
        REQUIRE(played.world().creatures().size() == 2);
        const auto ringed = [&] {
            const auto drawn = [&](std::size_t index) {
                return played.application().drawn(played.world().creatures()[index]).position;
            };
            const Vec2 child = drawn(1), parent = drawn(0);
            played.look_at(child, 90);
            static_cast<void>(played.picture(window.runtime));
            const auto pale = [&](Vec2 pixel) {
                const auto shown = window.runtime.reader().frame().pixel(int(pixel.x), int(pixel.y));
                return int(shown[0]) > 110 && int(shown[1]) > 100 && int(shown[2]) < int(shown[0]);
            };
            int found = 0;
            for (int corner = 0; corner < 32; ++corner) {
                const Vec2 at = child + kinetra::rotated(Vec2{evo::births_deaths_look::ring_radius, 0},
                                                         float(corner) * 0.19634954f);
                if (kinetra::distance(at, parent) < 1.2f)
                    continue;
                const auto pixel = kinetra_lab::testing::pixel_at(played.camera, view, at);
                found += pale(pixel) || pale(pixel + Vec2{1, 0}) || pale(pixel + Vec2{0, 1});
            }
            return found;
        };
        played.run(20);
        CHECK(ringed() > 12);
        played.run(int(evo::births_deaths_look::ring_seconds * 60) + 5);
        CHECK(ringed() < 3);
    }
}

TEST_CASE("grass colors only the cells richer than ordinary, in every view, and drawing it changes no world "
          "(#637)") {
    Window window;
    auto settings = evo::testing::bare(1, 0);
    settings.half_extents = {40, 32};
    const evo::World plain(settings, 3, std::vector<evo::Founder>{{evo::testing::steady(0, 0), 0}});
    const int side = plain.creatures()[0].position.x < 0 ? 1 : -2;
    for (const auto &[view_name, view] : scene_views) {
        CAPTURE(view_name);
        Played ordinary(evo::testing::with_richness(plain, {}, 1), view),
            rich(evo::testing::with_richness(plain, {{side, 0}}, 1.5f), view);
        for (auto *played : {&ordinary, &rich}) {
            played->pause();
            played->look_at({8 * float(side) + 4, 4}, 30);
        }
        const auto state = rich.state();
        const auto without = ordinary.picture(window.runtime), with = rich.picture(window.runtime);
        CHECK(rich.state() == state);
        const SceneCamera eye{rich.camera, view};
        const float reach = evo::births_deaths_look::blade_length;
        int green = 0, astray = 0;
        for (int y = 60; y < 700; ++y)
            for (int x = 0; x < int(desktop.x); ++x) {
                const auto at = 4 * (std::size_t(y) * std::size_t(desktop.x) + std::size_t(x));
                if (with[at] == without[at] && with[at + 1] == without[at + 1] &&
                    with[at + 2] == without[at + 2])
                    continue;
                ++green;
                const auto floor = eye.ground({float(x), float(y)});
                astray += floor.x < 8 * float(side) - reach || floor.x > 8 * float(side) + 8 + reach ||
                          floor.y < -reach || floor.y > 8 + reach;
            }
        CHECK(green > 200);
        CHECK(astray == 0);
    }
}

TEST_CASE("a body that others have eaten empty still shows its rim and its mark, in every view, until its "
          "minute is over (#637)") {
    Window window;
    for (const auto &[view_name, view] : scene_views) {
        CAPTURE(view_name);
        auto settings = evo::testing::calm(2, 2);
        settings.carcasses.on = true;
        const evo::World idle(settings, 3, std::vector<evo::Founder>{{evo::testing::steady(0, 0), 0}});
        const auto fallen = idle.creatures()[0].position;
        auto world =
            evo::testing::with_last_days(evo::testing::with_energy(idle, 0, 0.1f), {{0, evo::Cause::aged}});
        world.tick();
        REQUIRE(world.creatures().size() == 1);
        world = evo::testing::with_energy(world, 0, 0.1f);
        world = evo::testing::with_creature_at(world, 0, fallen + Vec2{0.6f, 0});
        for (int second = 0; second < 5; ++second)
            evo::testing::run(world, 60);
        REQUIRE(world.carcasses()->lying().size() == 1);
        REQUIRE(world.carcasses()->lying()[0].left == 0);
        Played played(evo::testing::with_creature_at(world, 0, fallen + Vec2{9, 7}), view);
        const auto changed = [&] {
            played.look_at(fallen, 90);
            const auto body = bodies_seen(played, view);
            const auto with = played.picture(window.runtime);
            const auto pixels = [&](Vec2 at) {
                const auto pixel = kinetra_lab::testing::pixel_at(played.camera, view, at);
                return 4 * (std::size_t(pixel.y) * std::size_t(desktop.x) + std::size_t(pixel.x));
            };
            const auto rim_at = [&](const evo::FallenBody &one) {
                return pixels(one.carcass.position -
                              one.side * (one.half_width - 0.5f * evo::births_deaths_look::rim * one.radius));
            };
            return std::tuple{body, with, body.empty() ? std::size_t{} : pixels(body[0].mark->center),
                              body.empty() ? std::size_t{} : rim_at(body[0])};
        };
        const auto [bodies, with, mark, rim] = changed();
        REQUIRE(bodies.size() == 1);
        CHECK(bodies[0].eaten_empty);
        CHECK(bodies[0].strength == evo::births_deaths_look::faintest);
        played.run(56 * 60);
        REQUIRE(played.application().bodies().empty());
        const auto [none, without, nowhere, nothing] = changed();
        REQUIRE(none.empty());
        for (const auto at : {mark, rim}) {
            int apart = 0;
            for (std::size_t part = at; part < at + 3; ++part)
                apart = std::max(apart, std::abs(int(with[part]) - int(without[part])));
            CHECK(apart > 12);
        }
    }
}

namespace {
evo::World with_a_child_aside(float age) {
    auto settings = evo::testing::calm(1, 2);
    settings.lifespan = 90;
    auto world = evo::testing::with_a_birth(settings);
    world.tick();
    REQUIRE(world.creatures().size() == 2);
    world = evo::testing::with_creature_at(evo::testing::with_creature_at(world, 0, {-4, -1}), 1, {4, 1});
    return evo::testing::with_age(world, 1, age);
}
constexpr float ringless = 4, grown = 18;
}

TEST_CASE(
    "the line from a child to its parent is drawn in the tribe's color all the way between them, in every "
    "view, until the child is grown (#637)") {
    Window window;
    for (const auto &[view_name, view] : scene_views) {
        CAPTURE(view_name);
        Played young(with_a_child_aside(ringless), view), old(with_a_child_aside(grown), view);
        for (auto *played : {&young, &old}) {
            played->pause();
            played->look_at({}, 60);
        }
        const auto with = young.picture(window.runtime), without = old.picture(window.runtime);
        const auto &creatures = young.world().creatures();
        const auto parent = young.application().drawn(creatures[0]).position,
                   child = young.application().drawn(creatures[1]).position;
        const auto tribe = evo::tribe_color(creatures[1].tribe);
        const auto drawn = [&](Vec2 pixel) {
            const auto at = 4 * (std::size_t(pixel.y) * std::size_t(desktop.x) + std::size_t(pixel.x));
            const std::array wanted{tribe.r, tribe.g, tribe.b};
            bool line = true, floor = true;
            for (std::size_t part = 0; part < wanted.size(); ++part) {
                const float under = float(without[at + part]),
                            over = under + (wanted[part] * 255 - under) *
                                               evo::births_deaths_look::parent_line_opacity;
                line = line && std::abs(float(with[at + part]) - over) <= 3;
                floor = floor && with[at + part] == without[at + part];
            }
            return std::pair{line, floor};
        };
        int on_the_line = 0, beside = 0;
        constexpr int points = 40;
        for (int point = 0; point < points; ++point) {
            const Vec2 at = kinetra::lerp(parent, child, 0.2f + 0.6f * float(point) / float(points - 1));
            const auto pixel = kinetra_lab::testing::pixel_at(young.camera, view, at);
            bool seen = false;
            for (int y = -1; y <= 1; ++y)
                for (int x = -1; x <= 1; ++x)
                    seen = seen || drawn(pixel + Vec2{float(x), float(y)}).first;
            on_the_line += seen;
            beside += drawn(pixel + Vec2{0, 6}).second && drawn(pixel - Vec2{0, 6}).second;
        }
        CHECK(on_the_line == points);
        CHECK(beside == points);
    }
}

TEST_CASE("a young child covers as few pixels as its size says, beside the same child grown, in every view "
          "(#637)") {
    Window window;
    for (const auto &[view_name, view] : scene_views) {
        CAPTURE(view_name);
        const auto covered = [&, seen = view](float age) {
            Played played(with_a_child_aside(age), seen);
            Played gone(evo::testing::with_creature_at(with_a_child_aside(age), 1, {-9, 7}), seen);
            for (auto *one : {&played, &gone}) {
                one->pause();
                one->look_at({6, 1.5f}, evo::rays_gone_zoom);
            }
            const auto child = played.application().drawn(played.world().creatures()[1]).position,
                       parent = played.application().drawn(played.world().creatures()[0]).position;
            const auto away = kinetra::normalized(child - parent);
            const auto with = played.picture(window.runtime), without = gone.picture(window.runtime);
            const SceneCamera eye{played.camera, seen};
            int pixels = 0;
            for (int y = 100; y < 700; ++y)
                for (int x = 420; x < 1000; ++x) {
                    const auto at = 4 * (std::size_t(y) * std::size_t(desktop.x) + std::size_t(x));
                    if (std::equal(with.begin() + std::ptrdiff_t(at), with.begin() + std::ptrdiff_t(at) + 3,
                                   without.begin() + std::ptrdiff_t(at)))
                        continue;
                    const auto floor = eye.ground({float(x), float(y)});
                    pixels += kinetra::dot(floor - child, away) > 0.05f;
                }
            return pixels;
        };
        const int small = covered(ringless), full = covered(grown);
        CAPTURE(small);
        CAPTURE(full);
        CHECK(full > 1000);
        CHECK(small > full / 5);
        CHECK(small < full / 2);
    }
}

TEST_CASE("the census draws each cause's number in the color of that cause, in its own place (#637)") {
    Window window;
    Played played(evo::testing::with_every_death());
    played.run(600);
    played.pause();
    played.application().statistics = played.application().debug = true;
    played.run(1, 0);
    static_cast<void>(played.picture(window.runtime));
    const auto sheet = evo::statistics_sheet(played.application(), desktop, nullptr, evo::theme());
    REQUIRE(sheet.has_value());
    REQUIRE(sheet->census.has_value());
    const auto colored = [&](const kinetra::ui::Rect &place, Color color) {
        int found = 0;
        for (float y = place.top(); y < place.bottom(); ++y)
            for (float x = place.left(); x < place.right(); ++x)
                found += window.shows({x, y}, color);
        return found;
    };
    const float mark = 6 * kinetra::DebugMenu::scale(desktop);
    for (std::size_t place = 0; place < evo::testing::deaths_told.size(); ++place)
        for (std::size_t cause = 0; cause < evo::testing::deaths_told.size(); ++cause) {
            CAPTURE(place);
            CAPTURE(cause);
            const auto whole = sheet->census->ends[place];
            const kinetra::ui::Rect number{whole.corner + Vec2{mark, 0}, whole.size - Vec2{mark, 0}};
            const auto color = evo::testing::deaths_told[cause].color;
            CHECK((colored(whole, color) > 5) == (place == cause));
            CHECK((colored(number, color) > 5) == (place == cause));
        }
}

namespace {
void a_lines_name_lies_over_a_body(SceneView view) {
    Window window;
    window.runtime.renderer().force_text_fallback(true);
    const auto bright = window.runtime.theme().colors.bright;
    Vec2 fallen;
    const auto after_the_death = [&](bool carcasses) {
        auto settings = evo::testing::calm(1, 20);
        settings.carcasses.on = carcasses;
        evo::World world(settings, 3, std::vector<evo::Founder>{{evo::testing::steady(0, 0), 0}});
        fallen = world.creatures()[0].position;
        world.admit_line({evo::testing::steady(0, 0), 0}, "YARA");
        world = evo::testing::with_last_days(world, {{0, evo::Cause::aged}});
        world.tick();
        REQUIRE(world.creatures()[0].id == world.arrivals()[0]->first);
        for (std::size_t other = 1; other < world.creatures().size(); ++other)
            world = evo::testing::with_creature_at(world, other, {-11, -9 + 2 * float(other)});
        return world;
    };
    const auto with_body = after_the_death(true), without_body = after_the_death(false);
    const auto seen = [&](Vec2 place, bool body) {
        Played played(evo::testing::with_creature_at(body ? with_body : without_body, 0, place), view);
        played.pause();
        played.look_at(fallen, 60);
        return played;
    };
    const auto name_of = [](const Played &played) {
        for (const auto &entry : played.session->explained().entries())
            if (entry.card == "evo.newcomer.name")
                return entry.rect;
        FAIL("no name");
        return kinetra::ui::Rect{};
    };
    Vec2 place = fallen;
    for (int step = 0; step < 3; ++step) {
        const auto played = seen(place, true);
        const SceneCamera eye{played.camera, view};
        place = eye.ground(kinetra_lab::testing::pixel_at(played.camera, view, place) +
                           kinetra_lab::testing::pixel_at(played.camera, view, fallen) -
                           name_of(played).center());
    }
    const auto over = seen(place, true), bare = seen(place, false);
    REQUIRE(over.application().bodies().size() == 1);
    REQUIRE(bare.application().bodies().empty());
    const auto box = name_of(over);
    REQUIRE(box.corner == name_of(bare).corner);
    const auto lettered = [&](const Played &played) {
        static_cast<void>(played.picture(window.runtime));
        std::set<std::pair<int, int>> pixels;
        for (int y = int(box.top()); y < int(box.bottom()); ++y)
            for (int x = int(box.left()); x < int(box.right()); ++x)
                if (window.shows({float(x) + 0.5f, float(y) + 0.5f}, bright))
                    pixels.emplace(x, y);
        return pixels;
    };
    const auto letters = lettered(bare);
    CHECK(letters.size() > 30);
    CHECK(lettered(over) == letters);
    const auto with = over.picture(window.runtime), without = bare.picture(window.runtime);
    int behind = 0;
    for (int y = int(box.top()); y < int(box.bottom()); ++y)
        for (int x = int(box.left()); x < int(box.right()); ++x) {
            const auto at = 4 * (std::size_t(y) * std::size_t(desktop.x) + std::size_t(x));
            behind += with[at] != without[at] || with[at + 1] != without[at + 1];
        }
    CHECK_MESSAGE(behind > 40, "the body lies behind the name");
}
}

TEST_CASE("the name of a line stays whole over a body that lies behind it, in 2D (#615, #637)") {
    a_lines_name_lies_over_a_body(scene_views[0].view);
}

TEST_CASE("the name of a line stays whole over a body that lies behind it, in 2.5D (#615, #637)") {
    a_lines_name_lies_over_a_body(scene_views[1].view);
}

TEST_CASE("the name of a line stays whole over a body that lies behind it, in 3D (#615, #637)") {
    a_lines_name_lies_over_a_body(scene_views[2].view);
}

namespace {
struct Lines {
    Picture without, with;
    int pixels() const { return changed_in_the_world(with, without); }
};

Lines lines_of_bonds(Window &window, const evo::World &world, SceneView view) {
    Played played(world, view);
    played.pause();
    auto &application = played.application();
    application.set_view(evo::View::lab);
    for (const auto layer : evo::see_layers)
        if (application.sees(layer))
            application.toggle(layer);
    played.look_at({1, 1}, 60);
    Lines lines{.without = played.picture(window.runtime), .with = {}};
    application.toggle(evo::SeeLayer::bonds);
    lines.with = played.picture(window.runtime);
    application.toggle(evo::SeeLayer::bonds);
    CHECK(played.picture(window.runtime) == lines.without);
    return lines;
}
}

TEST_CASE("BONDS draws its lines in every view, a bond wider than any acquaintance (#638)") {
    Window window;
    const auto strangers = evo::testing::family_and_friends(true, 2),
               friends = evo::testing::family_and_friends(true, 12);
    for (const auto &[view_name, view] : scene_views) {
        CAPTURE(view_name);
        const int thin = lines_of_bonds(window, strangers, view).pixels(),
                  thick = lines_of_bonds(window, friends, view).pixels();
        CHECK(thin > 100);
        CHECK(thick > 2.5 * thin);
    }
}

TEST_CASE("in every view BONDS joins a parent and its child in gold, and draws nothing in a world without "
          "bonds (#638)") {
    Window window;
    auto settings = evo::testing::calm(1, 2);
    settings.bodies = false;
    settings.mutation_chance = 0;
    settings.bonds.on = true;
    auto family = evo::testing::with_a_birth(settings);
    evo::testing::run(family, 1);
    REQUIRE(family.creatures().size() == 2);
    family = evo::testing::with_creature_at(family, 0, {0, 0});
    family = evo::testing::with_creature_at(family, 1, {2, 2});
    family = evo::testing::with_age(family, 1, 60);
    const auto without = evo::testing::family_and_friends(false, 2);
    for (const auto &[view_name, view] : scene_views) {
        CAPTURE(view_name);
        const auto lines = lines_of_bonds(window, family, view);
        int gold = 0;
        for (std::size_t at = 0; at < lines.with.size(); at += 4) {
            const auto more = [&](std::size_t part) {
                return int(lines.with[at + part]) - int(lines.without[at + part]);
            };
            gold += more(0) > more(1) && more(1) > 2 * more(2) && more(1) > 40;
        }
        CHECK(gold > 80);
        CHECK(2 * gold > lines.pixels());
        CHECK(lines_of_bonds(window, without, view).pixels() == 0);
    }
}

TEST_CASE("in every view a followed creature has a gold line to each parent, and a young child's own line "
          "lies only where there is no gold one (#638)") {
    Window window;
    auto family = evo::testing::couple_with_a_child();
    REQUIRE(family.creatures().size() == 3);
    for (const auto &[creature, place] : {std::pair{0u, Vec2{-3, 0}}, {1u, {3, 0}}, {2u, {0, 2.5f}}})
        family = evo::testing::with_creature_at(family, creature, place);
    for (const auto &[view_name, view] : scene_views) {
        CAPTURE(view_name);
        Played young(evo::testing::with_age(family, 2, ringless), view),
            old(evo::testing::with_age(family, 2, grown), view);
        for (auto *played : {&young, &old}) {
            played->pause();
            played->application().set_view(evo::View::lab);
        }
        for (const std::uint32_t followed : {2u, 3u}) {
            CAPTURE(followed);
            std::array<Picture, 2> pictures;
            for (std::size_t one = 0; auto *played : {&young, &old}) {
                played->look_at({}, 60);
                played->application().follow(followed);
                played->run(1, 0);
                pictures.at(one++) = played->picture(window.runtime);
            }
            REQUIRE(young.camera.position == old.camera.position);
            for (const std::uint32_t parent : {1u, 2u}) {
                CAPTURE(parent);
                const auto place = [&](std::uint32_t id) {
                    return young.application().drawn(young.world().creatures()[id - 1]).position;
                };
                const bool own = followed == 3 || followed == parent;
                int gold = 0, changed = 0;
                constexpr int points = 20;
                for (int point = 0; point < points; ++point) {
                    const Vec2 at = kinetra::lerp(place(parent), place(3),
                                                  0.3f + 0.4f * float(point) / float(points - 1));
                    const auto pixel = kinetra_lab::testing::pixel_at(young.camera, view, at);
                    bool seen_gold = false, differs = false;
                    for (int y = -1; y <= 1; ++y)
                        for (int x = -1; x <= 1; ++x) {
                            const auto spot = 4 * (std::size_t(pixel.y + float(y)) * std::size_t(desktop.x) +
                                                   std::size_t(pixel.x + float(x)));
                            const auto part = [&](std::size_t color) {
                                return int(pictures[1][spot + color]);
                            };
                            seen_gold =
                                seen_gold || (part(0) > 150 && part(1) > 110 && 2 * part(2) < part(0));
                            for (std::size_t color = 0; color < 3; ++color)
                                differs = differs || pictures[0][spot + color] != pictures[1][spot + color];
                        }
                    gold += seen_gold;
                    changed += differs;
                }
                CHECK(gold == (own ? points : 0));
                CHECK(changed == (own ? 0 : points));
            }
        }
    }
}

TEST_CASE("the energy ring is full where the creature splits: of one that could choose a mate and is alone, "
          "later than of one that needs none (#638)") {
    Window window;
    for (const bool two : {true, false})
        for (const float energy : {4.1f, 4.85f}) {
            CAPTURE(two);
            CAPTURE(energy);
            auto settings = evo::testing::choosing(1, 2);
            settings.settling = true;
            settings.rescue_below = 0;
            settings.bonds.two_parents = two;
            evo::World world(settings, 1, std::vector<evo::Founder>{{evo::testing::steady(0, 0), 0}});
            world = evo::testing::with_energy(world, 0, energy);
            Played played(world);
            played.pause();
            REQUIRE(played.application().one_line());
            const auto &founder = played.world().creatures()[0];
            REQUIRE(founder.energy == doctest::Approx(energy));
            played.look_at(founder.position, 60);
            played.application().follow(founder.id);
            played.run(1, 0);
            played.picture(window.runtime);
            const auto center = played.application().drawn(founder).position;
            const float radius = settings.creature_radius * evo::line_ring_radii;
            const auto filled = [&](float share) {
                const float turned = 2 * std::numbers::pi_v<float> * share;
                const auto pixel =
                    played.camera.world_to_screen(center + kinetra::rotated(Vec2{0, -radius}, turned));
                return window.shows_near(pixel, window.runtime.theme().colors.accent);
            };
            CHECK(filled(0.5f));
            CHECK(filled(0.8f));
            CHECK(filled(0.9f) == (!two || energy > 4.8f));
            CHECK(filled(0.95f) == (!two || energy > 4.8f));
        }
}

TEST_CASE("the lines of BONDS fade with the creatures and are gone at WORLD, in every view (#638)") {
    Window window;
    const auto friends = evo::testing::family_and_friends(true, 12, true);
    for (const auto &[view_name, view] : scene_views) {
        CAPTURE(view_name);
        Played played(friends, view);
        played.pause();
        auto &application = played.application();
        application.set_view(evo::View::lab);
        const auto strongest = [&](float zoom) {
            played.look_at({1, 1}, zoom);
            const auto without = played.picture(window.runtime);
            application.toggle(evo::SeeLayer::bonds);
            const auto with = played.picture(window.runtime);
            application.toggle(evo::SeeLayer::bonds);
            int most = 0;
            for (std::size_t y = 100; y < 600; ++y)
                for (std::size_t x = 420; x < 860; ++x)
                    for (std::size_t part = 0; part < 3; ++part) {
                        const auto at = 4 * (y * std::size_t(desktop.x) + x) + part;
                        most = std::max(most, std::abs(int(with[at]) - int(without[at])));
                    }
            return most;
        };
        const int whole = strongest(evo::creatures_whole_zoom),
                  faint = strongest(evo::creatures_gone_zoom * 1.2f);
        CHECK(whole > 60);
        CHECK(faint > 0);
        CHECK(2 * faint < whole);
        CHECK(strongest(evo::creatures_gone_zoom) == 0);
    }
}

TEST_CASE(
    "from afar the tribes' land lies in their colors over the open world, and is gone at a camp, in every "
    "view (#630)") {
    Window window;
    for (const auto &[view_name, view] : scene_views) {
        CAPTURE(view_name);
        Played played(evo::stored_open_world(), view);
        played.pause();
        evo::Commands commands;
        commands.level = evo::ZoomLevel::world;
        played.application().calm = true;
        played.application().advance(0, commands, played.camera);
        played.run(2, 0);
        const auto far = played.picture(window.runtime);
        const auto lands = played.application().tribe_lands();
        const SceneCamera eye{played.camera, view};
        std::map<std::uint8_t, std::array<double, 4>> seen;
        int looked = 0, tinted = 0;
        for (const auto &land : lands.tribes)
            for (const auto &area : land.whole) {
                const auto pixel = eye.screen(kinetra::at_height(area.center(), 0));
                if (!pixel || !clear_of_panels(*pixel))
                    continue;
                ++looked;
                const auto at = 4 * (std::size_t(pixel->y) * std::size_t(desktop.x) + std::size_t(pixel->x));
                const int most = std::max({far[at], far[at + 1], far[at + 2]}),
                          least = std::min({far[at], far[at + 1], far[at + 2]});
                if (most - least > 25) {
                    ++tinted;
                    auto &sum = seen[land.tribe];
                    for (std::size_t part = 0; part < 3; ++part)
                        sum[part] += far[at + part];
                    ++sum[3];
                }
            }
        CHECK(looked > 100);
        CHECK(tinted > looked * 9 / 10);
        CHECK(seen.size() >= 3);
        const auto hue = [](std::array<double, 3> color) {
            const double mean = (color[0] + color[1] + color[2]) / 3;
            for (auto &part : color)
                part -= mean;
            const double length = std::hypot(color[0], color[1], color[2]);
            for (auto &part : color)
                part /= length;
            return color;
        };
        for (const auto &[tribe, sum] : seen) {
            CAPTURE(int{tribe});
            const auto shown = hue({sum[0] / sum[3], sum[1] / sum[3], sum[2] / sum[3]});
            const auto alike = [&](std::uint8_t other) {
                const auto &categories = evo::theme().colors.categories;
                const auto color = categories[other % categories.size()];
                const auto own = hue({color.r, color.g, color.b});
                return own[0] * shown[0] + own[1] * shown[1] + own[2] * shown[2];
            };
            for (const auto &[other, ignored] : seen)
                if (other != tribe)
                    CHECK(alike(tribe) > alike(other));
        }

        const auto carded = [&] {
            return std::ranges::any_of(played.session->explained().entries(), [](const auto &entry) {
                return entry.card == "evo.zoom.territory" || entry.card == "evo.zoom.camp_light";
            });
        };
        CHECK(carded());
        played.look_at(played.world().camps()[0].center, evo::territory_gone_zoom);
        CHECK_FALSE(carded());
    }
}

TEST_CASE(
    "a migration lies over the land as an arrow in its tribe's color, wider at its head, and is gone at "
    "REGION, in every view (#630)") {
    Window window;
    Played played(evo::stored_open_world());
    auto &application = played.application();
    application.time().set_paused(false);
    const auto whole = [&] {
        std::vector<evo::Migration> migrations;
        for (const auto &migration : application.migrations().shown())
            if (evo::Migrations::strength(migration, played.world().seconds()) == 1)
                migrations.push_back(migration);
        return migrations;
    };
    for (int step = 0; step < 300 && whole().empty(); ++step)
        application.advance(0.25, {}, played.camera);
    played.pause();
    application.calm = true;
    const auto migrations = whole();
    REQUIRE_FALSE(migrations.empty());
    const auto &migration = migrations.front();
    const auto &categories = evo::theme().colors.categories;
    const auto tribe = categories[migration.tribe % categories.size()];
    const Color pale{kinetra::lerp(tribe.r, 1.f, 0.45f), kinetra::lerp(tribe.g, 1.f, 0.45f),
                     kinetra::lerp(tribe.b, 1.f, 0.45f)};
    const auto aside = kinetra::perpendicular(kinetra::normalized(migration.to - migration.from));
    const float length = kinetra::distance(migration.from, migration.to);
    evo::Commands commands;
    commands.level = evo::ZoomLevel::world;
    application.advance(0, commands, played.camera);
    played.run(2, 0);
    const auto from_afar = played.camera;
    REQUIRE(evo::zoom_level_at(from_afar.pixels_per_unit) == evo::ZoomLevel::world);
    for (const auto &[view_name, view] : scene_views) {
        CAPTURE(view_name);
        played.memory->view = view;
        played.look_at(from_afar.position, from_afar.pixels_per_unit);
        const auto pale_across = [&](float before_tip) {
            const SceneCamera eye{played.camera, view};
            const float unit = 1 / played.camera.pixels_per_unit;
            const auto on = kinetra::lerp(migration.to, migration.from, before_tip * unit / length);
            int shown = 0;
            for (int step = -80; step <= 80; ++step) {
                const auto place = on + aside * (static_cast<float>(step) * 0.25f * unit);
                const auto pixel = eye.screen(kinetra::at_height(place, 0));
                REQUIRE(pixel);
                shown += window.shows(*pixel, pale, 6);
            }
            return shown;
        };
        const float pixels = length * played.camera.pixels_per_unit;
        played.picture(window.runtime);
        const int line = pale_across(0.6f * pixels), head = pale_across(std::min(0.1f * pixels, 9.f));
        CAPTURE(pixels);
        CHECK(line > 0);
        CHECK(head > line);
        played.look_at((migration.from + migration.to) / 2, evo::territory_gone_zoom);
        played.picture(window.runtime);
        CHECK(pale_across(0.5f * length * played.camera.pixels_per_unit) == 0);
    }
}

TEST_CASE("what a creature carries fades with it and does not switch off, in every view (#630)") {
    Window window;
    auto settings = evo::testing::bare(1, 0);
    settings.habitat = evo::Habitat::open;
    settings.half_extents = {32, 32};
    settings.creature_radius = 2;
    const auto world = [&](std::uint8_t know_how) {
        evo::Founder founder{evo::testing::steady(0, 0), 0};
        founder.know_how = know_how;
        const std::vector<evo::Founder> founders{founder};
        return evo::testing::with_creature_at(evo::World{settings, 3, founders}, 0, {0, 0});
    };
    const auto fire = static_cast<std::uint8_t>(evo::Craft::fire);
    for (const auto &[view_name, view] : scene_views) {
        CAPTURE(view_name);
        const auto changed = [&](float zoom) {
            std::array<Picture, 2> pictures;
            for (const bool knows : {false, true}) {
                Played played(world(knows ? fire : std::uint8_t{0}), view);
                played.pause();
                played.look_at({0, 0}, zoom);
                pictures[knows ? 1 : 0] = played.picture(window.runtime);
            }
            return changed_in_the_world(pictures[0], pictures[1]);
        };
        CHECK(changed(evo::creatures_whole_zoom) > 0);
        CHECK(changed(0.8f * evo::creatures_whole_zoom) > 0);
        CHECK(changed(evo::creatures_gone_zoom) == 0);
    }
}

TEST_CASE(
    "up close a line in the goal's color leaves the followed creature, and none shows before it is close "
    "(#630)") {
    Window window;
    for (const auto &[view_name, view] : scene_views) {
        CAPTURE(view_name);
        Played played(evo::stored_open_world(), view);
        played.pause();
        const auto &world = played.world();
        const auto &creatures = world.creatures();
        const auto found = std::ranges::find_if(creatures, [&](const evo::Creature &creature) {
            const auto goal = world.goal_of(creature);
            return goal && kinetra::distance(*goal, creature.position) > 6;
        });
        REQUIRE(found != creatures.end());
        const auto &creature = *found;
        const auto place = played.application().drawn(creature).position;
        const auto toward = kinetra::normalized(*world.goal_of(creature) - place);
        const auto on_line = place + toward * (4 * world.settings().creature_radius);
        const auto shown = [&](float zoom) {
            played.camera.position = place;
            played.camera.pixels_per_unit = zoom;
            played.run(1, 0);
            static_cast<void>(played.picture(window.runtime));
            const auto pixel = SceneCamera{played.camera, view}.screen(kinetra::at_height(on_line, 0));
            REQUIRE(pixel);
            return window.shows_near(*pixel, evo::attractor_color, 2);
        };
        played.application().follow(creature.id);
        CHECK(shown(evo::rays_whole_zoom));
        CHECK_FALSE(shown(evo::rays_gone_zoom));
    }
}

TEST_CASE(
    "at REGION each creature is a dot in the color of its tribe's land, and a hunter a red one, in every "
    "view (#630)") {
    Window window;
    for (const auto &[view_name, view] : scene_views) {
        CAPTURE(view_name);
        Played played(evo::stored_open_world(), view);
        played.pause();
        auto &application = played.application();
        evo::Commands commands;
        commands.level = evo::ZoomLevel::region;
        application.calm = true;
        application.advance(0, commands, played.camera);
        played.run(2, 0);
        REQUIRE(evo::zoom_level_at(played.camera.pixels_per_unit) == evo::ZoomLevel::region);
        static_cast<void>(played.picture(window.runtime));
        const SceneCamera eye{played.camera, view};
        const auto &colors = evo::theme().colors;
        std::map<std::uint8_t, int> tribes;
        int looked = 0, right = 0;
        const auto &creatures = played.world().creatures();
        for (const auto &creature : creatures) {
            const auto pixel = eye.screen(evo::dot_place(application, creature));
            const bool covered = std::ranges::any_of(creatures, [&](const evo::Creature &other) {
                const auto beside = eye.screen(evo::dot_place(application, other));
                return other.id != creature.id && beside && pixel &&
                       kinetra::distance(*beside, *pixel) < 2 * evo::dot_pixels;
            });
            if (!pixel || covered || !clear_of_panels(*pixel))
                continue;
            ++looked;
            ++tribes[creature.tribe];
            right +=
                window.shows_near(*pixel, creature.role == evo::Role::hunter
                                              ? colors.danger
                                              : colors.categories[creature.tribe % colors.categories.size()]);
        }
        CHECK(looked >= 10);
        CHECK(right == looked);
        CHECK(tribes.size() >= 2);
    }
}

TEST_CASE("at REGION the debug overlay ENERGY marks each creature on its dot, in every view (#630)") {
    Window window;
    for (const auto &[view_name, view] : scene_views) {
        CAPTURE(view_name);
        Played played(evo::stored_open_world(), view);
        played.pause();
        auto &application = played.application();
        evo::Commands commands;
        commands.level = evo::ZoomLevel::region;
        application.calm = true;
        application.debug = true;
        application.overlays.energy = true;
        application.advance(0, commands, played.camera);
        played.run(2, 0);
        REQUIRE(evo::zoom_level_at(played.camera.pixels_per_unit) == evo::ZoomLevel::region);
        static_cast<void>(played.picture(window.runtime));
        const SceneCamera eye{played.camera, view};
        const auto marks = evo::overlay_colors(evo::theme());
        const auto &creatures = played.world().creatures();
        int looked = 0, right = 0;
        for (const auto &creature : creatures) {
            const auto place = evo::dot_place(application, creature);
            const auto pixel = eye.screen(place);
            const bool far = eye.pixels_per_unit(place) < 0.7f * evo::region_zoom;
            const bool covered = std::ranges::any_of(creatures, [&](const evo::Creature &other) {
                const auto beside = eye.screen(evo::dot_place(application, other));
                return other.id != creature.id && beside && pixel &&
                       kinetra::distance(*beside, *pixel) < 2 * evo::dot_pixels;
            });
            if (!pixel || far || covered || !clear_of_panels(*pixel))
                continue;
            const float share = evo::energy_share(creature, played.world().settings());
            ++looked;
            right += window.shows_near(*pixel, {std::lerp(marks.low.r, marks.full.r, share),
                                                std::lerp(marks.low.g, marks.full.g, share),
                                                std::lerp(marks.low.b, marks.full.b, share)});
        }
        CHECK(looked >= 10);
        CHECK(right == looked);
    }
}

namespace {
evo::World open_industry() {
    auto settings = evo::testing::bare(3, 0);
    settings.habitat = evo::Habitat::open;
    settings.half_extents = {20, 16};
    settings.settling = true;
    settings.rest_cost = settings.speed_cost = 0;
    settings.lifespan = 1000;
    settings.population_limit = 3;
    settings.sense.radii = 64;
    settings.material_per_second = 4;
    settings.fire_wood_seconds = 1e6f;
    std::uint8_t all = 0;
    for (const auto craft : evo::ladder)
        all |= static_cast<std::uint8_t>(craft);
    evo::World world{
        settings, 5,
        std::vector<evo::Founder>{{evo::testing::chaser(), 2, evo::Role::grazer, evo::Handicap::none, all}}};
    const auto complete = [&] {
        return std::ranges::any_of(
            world.camps(), [](const evo::Camp &camp) { return camp.fire && camp.field && camp.mine; });
    };
    for (int tick = 0; tick < 60 * 600 && !complete(); ++tick)
        world.tick();
    return world;
}
}

TEST_CASE(
    "at REGION a fire, a field and a mine can be told apart by their signs, each with its card, in every "
    "view (#630)") {
    Window window;
    const auto world = open_industry();
    const auto camp = std::ranges::find_if(
        world.camps(), [](const evo::Camp &one) { return one.fire && one.field && one.mine; });
    REQUIRE(camp != world.camps().end());
    for (const auto &[view_name, view] : scene_views) {
        CAPTURE(view_name);
        Played played(world, view);
        played.pause();
        const std::array places{std::pair{camp->center, std::string_view{"evo.camp.fire"}},
                                std::pair{camp->field->center, std::string_view{"evo.camp.field"}},
                                std::pair{camp->mine->center, std::string_view{"evo.camp.mine"}}};
        played.look_at(camp->center, evo::region_zoom);
        static_cast<void>(played.picture(window.runtime));
        const auto colors_around = [&](Vec2 place) {
            const auto pixel = SceneCamera{played.camera, view}.screen(kinetra::at_height(place, 0));
            REQUIRE(pixel);
            return std::array{window.shows_near(*pixel, evo::flame_core, 3),
                              window.shows_near(*pixel, {0.55f, 0.78f, 0.30f}, 3),
                              window.shows_near(*pixel, evo::cobble_color, 5)};
        };
        CHECK(colors_around(places[0].first)[0]);
        CHECK(colors_around(places[1].first)[1]);
        CHECK(colors_around(places[2].first)[2]);
        const auto shows = [&](std::string_view card, Vec2 at) {
            const auto &registry = played.session->explained();
            return std::ranges::any_of(registry.entries(), [&](const auto &entry) {
                const auto core = registry.core(entry);
                return entry.card == card && core.size() == 1 && kinetra::distance(core.front(), at) < 0.01f;
            });
        };
        for (const auto &[place, card] : places) {
            CAPTURE(card);
            CHECK(shows(card, place));
        }
        played.look_at(camp->center, 30);
        CHECK_FALSE(shows("evo.camp.mine", camp->mine->center));
    }
}

TEST_CASE("at CREATURE each neuron on the body has the color of its value, and the next decisions change it, "
          "in every view (#630)") {
    Window window;
    for (const auto &[view_name, view] : scene_views) {
        CAPTURE(view_name);
        Played played(evo::stored_open_world(), view);
        auto &application = played.application();
        application.follow(played.world().creatures()[3].id);
        evo::Commands commands;
        commands.level = evo::ZoomLevel::creature;
        application.calm = true;
        application.advance(0, commands, played.camera);
        std::vector<evo::BrainInPlace> moments;
        for (int moment = 0; moment < 2; ++moment) {
            CAPTURE(moment);
            application.time().set_paused(false);
            played.run(60);
            played.pause();
            const auto before = played.state();
            static_cast<void>(played.picture(window.runtime));
            CHECK(played.state() == before);
            const auto shown = evo::brain_in_place(application, SceneCamera{played.camera, view});
            REQUIRE(shown);
            const auto lit = [&](const auto &places, const auto &values) {
                for (std::size_t neuron = 0; neuron < places.size(); ++neuron) {
                    CAPTURE(neuron);
                    CHECK(window.shows_near(places[neuron], evo::signed_color(values[neuron])));
                }
            };
            lit(shown->graph.inputs, shown->brain.inputs);
            lit(shown->graph.hidden, shown->brain.hidden);
            lit(shown->graph.outputs, shown->brain.outputs);
            moments.push_back(*shown);
        }
        CHECK(moments[0].brain.hidden != moments[1].brain.hidden);
        CHECK(kinetra::distance(moments[0].graph.hidden[0], moments[1].graph.hidden[0]) < 2);
    }
}

TEST_CASE("the bars of a creature's plate are as long as its shares of energy and life, and energy turns red "
          "under a quarter (#630)") {
    auto settings = evo::testing::bare(1, 0);
    settings.lifespan = 100;
    const evo::World fresh(settings, 1, std::vector<evo::Founder>{{evo::testing::steady(0, 0), 0}});
    const auto &founder = fresh.creatures().front();
    const float most = evo::most_energy(founder, settings),
                lifetime = settings.lifespan * evo::lifetime_of(founder.body);
    const Color full{0.41f, 0.87f, 0.72f}, low{1, 0.38f, 0.33f}, age{0.93f, 0.80f, 0.45f};
    Window window;
    struct Bars {
        int full{}, low{}, age{};
    };
    const auto bars = [&](float energy, float lived) {
        Played played(
            evo::testing::with_age(evo::testing::with_energy(fresh, 0, energy * most), 0, lived * lifetime));
        played.pause();
        const auto &creature = played.world().creatures().front();
        played.look_at(played.application().drawn(creature).position, evo::rays_whole_zoom);
        static_cast<void>(played.picture(window.runtime));
        const SceneCamera eye{played.camera};
        const auto plate =
            evo::creature_plate(played.application(), eye, evo::brain_place(played.application(), eye));
        REQUIRE(plate);
        Bars seen;
        for (float y = plate->box.min.y; y < plate->box.max.y; ++y)
            for (float x = plate->box.min.x; x < plate->box.max.x; ++x) {
                seen.full += window.shows({x, y}, full);
                seen.low += window.shows({x, y}, low);
                seen.age += window.shows({x, y}, age);
            }
        return seen;
    };
    const auto whole = bars(1, 0.99f), half = bars(0.5f, 0.5f), hungry = bars(0.2f, 0);
    REQUIRE(whole.full > 100);
    REQUIRE(whole.age > 100);
    CHECK(whole.low == 0);
    CHECK(half.low == 0);
    CHECK(float(half.full) / float(whole.full) == doctest::Approx(0.5f).epsilon(0.05));
    CHECK(float(half.age) / float(whole.age) == doctest::Approx(0.5f).epsilon(0.05));
    CHECK(hungry.full == 0);
    CHECK(hungry.age == 0);
    CHECK(float(hungry.low) / float(whole.full) == doctest::Approx(0.2f).epsilon(0.1));
}

TEST_CASE("the call a creature hears is a dashed line toward its caller, brighter as the call is louder, and "
          "none while nobody calls (#630)") {
    auto settings = evo::testing::bare(2, 0);
    settings.half_extents = {16, 10};
    settings.sense.hearing_radii = 40;
    Window window;
    struct Line {
        float brightest{};
        int dashes{};
        float loud{};
    };
    const auto along = [&](float away, bool calls) {
        std::array<Picture, 2> pictures;
        Line line;
        for (const bool deaf : {true, false}) {
            const evo::Founder listener{evo::testing::steady(0, 0), 0, evo::Role::grazer,
                                        deaf ? evo::Handicap::deaf : evo::Handicap::none};
            const evo::Founder caller = calls ? evo::testing::calling(4) : listener;
            evo::World world(settings, 1, std::vector{listener, caller});
            world = evo::testing::with_creature_at(world, 0, {0, 0});
            world = evo::testing::with_creature_at(world, 1, {away, 0});
            evo::testing::run(world, 20);
            const auto heard = evo::creature_details(world, world.creatures().front()).heard;
            REQUIRE(heard.has_value() == (calls && !deaf));
            Played played(world);
            played.pause();
            played.look_at(played.application().drawn(played.world().creatures().front()).position,
                           evo::rays_whole_zoom);
            pictures[deaf] = played.picture(window.runtime);
            if (heard)
                line.loud = heard->loud;
        }
        bool lit = false;
        const int width = int(desktop.x), row = int(desktop.y) / 2;
        for (int x = width / 2 + 90; x < width / 2 + 170; ++x) {
            float brighter = 0;
            for (std::size_t part = 0; part < 3; ++part) {
                const auto at = std::size_t(row * width + x) * 4 + part;
                brighter += float(pictures[false][at]) - float(pictures[true][at]);
            }
            const bool now = brighter > 60;
            line.dashes += now && !lit;
            lit = now;
            line.brightest = std::max(line.brightest, brighter);
        }
        return line;
    };
    const auto near = along(3, true), far = along(12, true), silent = along(3, false);
    REQUIRE(near.loud > far.loud);
    CHECK(near.dashes >= 4);
    CHECK(far.dashes >= 4);
    CHECK(near.brightest > far.brightest + 30);
    CHECK(silent.dashes == 0);
    CHECK(silent.brightest == 0);
}
