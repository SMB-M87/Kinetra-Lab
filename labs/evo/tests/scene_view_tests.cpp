#include "evo/application.h"
#include "evo/configuration.h"
#include "evo/graduates.h"
#include "evo/open_world.h"
#include "evo/picking.h"
#include "evo/presentation/lab_view.h"
#include "evo/presentation/presentation.h"
#include "evo/presentation/session.h"
#include "evo/regions.h"
#include "kinetra_lab/guide.h"
#include "kinetra_lab/storage.h"
#include "kinetra_lab/testing/scene_views.h"
#include "test_worlds.h"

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
#include <optional>
#include <set>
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
    return pixel.x > 350 && pixel.y > 60 && pixel.x < window.x - 10 && pixel.y < window.y - 100;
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
    for (const auto &[name, make] : all_worlds()) {
        CAPTURE(name);
        std::map<std::string, int> in_2d;
        for (const auto &[view_name, view] : scene_views) {
            CAPTURE(view_name);
            Played played(make(), view);
            played.run(240);
            played.pause();
            auto &application = played.application();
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
            for (const auto layer : evo::see_layers)
                if (application.sees(layer))
                    application.toggle(layer);
            played.run(1, 0);
            bare = played.picture(window.runtime);
            for (const auto layer : evo::see_layers) {
                application.toggle(layer);
                look(std::string(evo::see_label(layer)));
                application.toggle(layer);
            }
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
            for (const auto layer : evo::see_layers)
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
    CHECK(compared.size() == 15);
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
    for (const auto &[name, make] : all_worlds())
        for (const auto &[view_name, view] : tilted_views) {
            if (name == "open with plants" || name == "bodies")
                continue;
            CAPTURE(name);
            CAPTURE(view_name);
            Played played(make(), view);
            played.pause();
            const auto &world = played.world();
            const Vec2 middle =
                world.camps().empty() ? middle_creature(world).position : world.camps()[0].center;
            played.look_at(middle, name == "industry" ? 50 : 14);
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
            int looked = 0;
            for (std::size_t i = 0; i < solids.size(); ++i) {
                const auto &solid = solids[i];
                const Color color = solid.kind == evo::GroundKind::rock   ? rock
                                    : solid.kind == evo::GroundKind::wall ? rock
                                    : solid.kind == evo::GroundKind::food ? Color{0.45f, 0.85f, 0.30f}
                                    : solid.kind == evo::GroundKind::wood ? brown
                                                                          : grey;
                if (solid.kind != evo::GroundKind::gate && solid.kind != evo::GroundKind::tool_stone)
                    looked += check(i, solid.center, solid.rise.top(), color);
            }
            for (std::size_t i = 0; i < parts.size(); ++i)
                if (const auto color = part_colors.find(parts[i].kind); color != part_colors.end())
                    looked += check(solids.size() + i, parts[i].center, parts[i].rise.top(), color->second);
            CHECK(looked > 20);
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
            played.camera.pixels_per_unit = 100;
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
