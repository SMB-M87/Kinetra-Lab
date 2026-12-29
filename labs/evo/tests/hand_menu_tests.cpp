#include "evo/hand_menu.h"
#include "evo/open_world.h"
#include "evo/zoom_levels.h"
#include "test_worlds.h"

#include <kinetra/simulation/random.h>
#include <kinetra/view/camera.h>
#include <kinetra/view/scene_camera.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <random>
#include <utility>
#include <vector>

using evo::HandTarget;
using evo::HandTool;
using kinetra::Vec2;
using kinetra::ui::Rect;

namespace {
bool overlap(const Rect &one, const Rect &other) {
    return one.left() < other.right() && other.left() < one.right() && one.top() < other.bottom() &&
           other.top() < one.bottom();
}

bool inside(const Rect &box, const Rect &area) {
    return box.left() >= area.left() && box.top() >= area.top() && box.right() <= area.right() &&
           box.bottom() <= area.bottom();
}

struct Screen {
    Vec2 viewport;
    evo::HandMenuSize size;
    float clear{};
    evo::HandMenuRoom room;
};

std::vector<Screen> screens() {
    const evo::HandMenuSize by_mouse{1.5f, 36, 276, 4}, by_thumb{1.3f, 44, 239.2f, 4},
        on_its_side{0.93f, 44, 171, 4};
    const auto room = [](Vec2 viewport, float top, std::vector<Rect> taken) {
        return evo::HandMenuRoom{{{6, top}, {viewport.x - 12, viewport.y - top - 6}}, std::move(taken)};
    };
    const Vec2 desktop{1280, 800}, phone{390, 844}, side{844, 390};
    return {{desktop, by_mouse, 75, room(desktop, 30, {})},
            {desktop, by_mouse, 75,
             room(desktop, 30,
                  {{{8, 40}, {200, 160}},
                   {{930, 72}, {340, 640}},
                   {{4, 752}, {420, 44}},
                   {{8, 330}, {240, 230}}})},
            {phone, by_thumb, 78, room(phone, 96, {})},
            {phone, by_thumb, 78,
             room(phone, 96, {{{8, 100}, {130, 24}}, {{0, 600}, {390, 244}}, {{23, 526}, {51, 51}}})},
            {side, on_its_side, 78, room(side, 60, {{{23, 316}, {51, 51}}, {{8, 66}, {200, 140}}})}};
}
}

TEST_CASE(
    "the hand's menu stands beside every place of the window, whole, over no panel and not over the place "
    "itself, on a desktop and on a phone (#694)") {
    for (const auto &screen : screens()) {
        CAPTURE(screen.viewport.x);
        CAPTURE(screen.room.taken.size());
        const Vec2 size{screen.size.width, screen.size.height()};
        for (float x = 1; x < screen.viewport.x; x += screen.viewport.x / 16)
            for (float y = 1; y < screen.viewport.y; y += screen.viewport.y / 16) {
                CAPTURE(x);
                CAPTURE(y);
                const Rect box{evo::hand_menu_corner(size, {x, y}, screen.clear, screen.room), size};
                CHECK(inside(box, screen.room.area));
                CHECK(std::ranges::none_of(screen.room.taken,
                                           [&](const Rect &panel) { return overlap(box, panel); }));
                CHECK_FALSE(box.contains({x, y}));
            }
    }
}

TEST_CASE(
    "whatever panels are open, the menu covers none of them while a place 6 pixels clear of them all is "
    "left in the window (#694)") {
    constexpr float margin = 6, step = 8;
    std::mt19937 random(694);
    const auto between = [&](float low, float high) { return kinetra::uniform_between(random, low, high); };
    const evo::HandMenuSize size{1, 24, 184, 3};
    const Vec2 whole{size.width, size.height()};
    const Rect area{{6, 30}, {788, 564}};
    int crowded = 0;
    for (int round = 0; round < 300; ++round) {
        CAPTURE(round);
        evo::HandMenuRoom room{area, {}}, wide{area, {}};
        const int panels = 1 + kinetra::uniform_index(random, 12);
        for (int panel = 0; panel < panels; ++panel) {
            const Rect taken{{between(0, 700), between(0, 500)}, {between(40, 400), between(40, 300)}};
            room.taken.push_back(taken);
            wide.taken.push_back(
                {taken.corner - Vec2{margin, margin}, taken.size + Vec2{margin, margin} * 2});
        }
        bool left_free = false;
        for (float x = area.left(); x + whole.x <= area.right() && !left_free; x += step)
            for (float y = area.top(); y + whole.y <= area.bottom() && !left_free; y += step)
                left_free = wide.free({{x, y}, whole});
        const Vec2 anchor{between(6, 794), between(30, 594)};
        const Rect box{evo::hand_menu_corner(whole, anchor, 40, room), whole};
        CHECK(inside(box, area));
        if (left_free)
            CHECK(std::ranges::none_of(room.taken, [&](const Rect &panel) { return overlap(box, panel); }));
        else
            ++crowded;
    }
    CHECK(crowded > 0);
    CHECK(crowded < 300);
}

TEST_CASE("where no free place is left the menu covers as few panels, and as little of them, as the places 6 "
          "pixels "
          "from a panel let it, without lying over its own place (#694)") {
    constexpr float step = 8, gap = 6;
    std::mt19937 random(1840);
    const auto between = [&](float low, float high) { return kinetra::uniform_between(random, low, high); };
    const auto covered = [](const Rect &box, const evo::HandMenuRoom &room, float around) {
        std::pair<int, float> covers;
        for (const auto &taken : room.taken) {
            const auto panel = kinetra::ui::inset(taken, -around);
            const float wide = std::min(box.right(), panel.right()) - std::max(box.left(), panel.left());
            const float high = std::min(box.bottom(), panel.bottom()) - std::max(box.top(), panel.top());
            if (wide > 0 && high > 0) {
                ++covers.first;
                covers.second += wide * high;
            }
        }
        return covers;
    };
    const Vec2 whole{200, 140};
    const Rect area{{6, 30}, {628, 444}};
    int crowded = 0;
    for (int round = 0; round < 700; ++round) {
        CAPTURE(round);
        evo::HandMenuRoom room{area, {}};
        const int panels = 3 + kinetra::uniform_index(random, 6);
        for (int panel = 0; panel < panels; ++panel)
            room.taken.push_back({{between(0, 540), between(0, 380)}, {between(60, 400), between(60, 300)}});
        const Vec2 anchor{between(6, 634), between(30, 474)};
        const Rect box{evo::hand_menu_corner(whole, anchor, 40, room), whole};
        const auto covers = covered(box, room, 0);
        if (covers.first == 0)
            continue;
        ++crowded;
        auto least = covers;
        for (float x = area.left(); x + whole.x <= area.right(); x += step)
            for (float y = area.top(); y + whole.y <= area.bottom(); y += step)
                if (const Rect other{{x, y}, whole}; !other.contains(anchor))
                    least = std::min(least, covered(other, room, gap));
        CHECK_FALSE(box.contains(anchor));
        CHECK(covers.first == least.first);
        CHECK(covers.second <= least.second + 1);
    }
    CHECK(crowded > 50);
}

TEST_CASE(
    "without a free place the menu stands right beside its place where that covers least of a panel (#694)") {
    const Vec2 whole{200, 140};
    const evo::HandMenuRoom room{{{6, 30}, {628, 140}}, {{{6, 30}, {494, 140}}}};
    const Vec2 anchor{600, 100};
    const Rect box{evo::hand_menu_corner(whole, anchor, 40, room), whole};
    CHECK_FALSE(box.contains(anchor));
    CHECK(box.corner == Vec2{399, 30});
}

TEST_CASE("the menu opens to the right of its place, and to the left where the window ends (#694)") {
    const evo::HandMenuSize size{1.5f, 36, 276, 3};
    const Vec2 whole{size.width, size.height()};
    const evo::HandMenuRoom room{{{6, 30}, {1268, 764}}, {}};
    const auto right = evo::hand_menu_corner(whole, {600, 400}, 75, room);
    CHECK(right == Vec2{675, 400 - whole.y / 2});
    const auto left = evo::hand_menu_corner(whole, {1200, 400}, 75, room);
    CHECK(left == Vec2{1200 - 75 - whole.x, 400 - whole.y / 2});
}

TEST_CASE("a menu's lines lie in it under one another, large enough for a thumb, between its title and its "
          "sentence (#694)") {
    for (const auto &screen : screens()) {
        CAPTURE(screen.viewport.x);
        for (std::size_t lines = 1; lines <= evo::hand_tools.size(); ++lines) {
            auto size = screen.size;
            size.lines = lines;
            const auto layout = evo::hand_menu_layout({40, 60}, size);
            REQUIRE(layout.lines.size() == lines);
            CHECK(layout.bounds == Rect{{40, 60}, {size.width, size.height()}});
            float above = layout.title.bottom();
            for (const auto &line : layout.lines) {
                CHECK(line.top() >= above);
                CHECK(line.size.y == size.line);
                CHECK(inside(line, layout.bounds));
                above = line.bottom();
            }
            CHECK(layout.sentence.top() >= above);
            CHECK(inside(layout.title, layout.bounds));
            CHECK(inside(layout.sentence, layout.bounds));
        }
    }
}

TEST_CASE("the menu stands still while its place moves, and steps aside only for a panel that opens over it "
          "(#694)") {
    evo::Application application(evo::stored_open_world());
    evo::HandMenu menu(application, {HandTarget::ground, {1, 2}});
    CHECK_FALSE(menu.layout());
    const evo::HandMenuSize size{1.5f, 36, 276, 1};
    evo::HandMenuRoom room{{{6, 30}, {1268, 764}}, {}};
    menu.place(size, {600, 400}, 75, room);
    REQUIRE(menu.layout());
    const auto stands = menu.layout()->bounds;
    for (const Vec2 anchor : {Vec2{620, 390}, Vec2{900, 700}, Vec2{40, 40}}) {
        menu.place(size, anchor, 75, room);
        CHECK(menu.layout()->bounds == stands);
    }
    room.taken.push_back({{0, 700}, {1280, 100}});
    menu.place(size, {620, 390}, 75, room);
    CHECK(menu.layout()->bounds == stands);
    room.taken.push_back({{800, 72}, {440, 640}});
    menu.place(size, {620, 390}, 75, room);
    CHECK_FALSE(menu.layout()->bounds == stands);
    CHECK(room.free(menu.layout()->bounds));
}

TEST_CASE("in a room too small for it the menu keeps its corner instead of jumping after its place (#694)") {
    evo::Application application(evo::stored_open_world());
    evo::HandMenu menu(application, {HandTarget::ground, {1, 2}});
    const evo::HandMenuSize size{1, 44, 184, 3};
    const evo::HandMenuRoom room{{{6, 30}, {200, 150}}, {{{0, 100}, {212, 80}}}};
    menu.place(size, {100, 90}, 40, room);
    REQUIRE(menu.layout());
    const auto stands = menu.layout()->bounds;
    menu.place(size, {30, 140}, 40, room);
    CHECK(menu.layout()->bounds == stands);
}

TEST_CASE(
    "a click hits a creature's body first, then a name, then the camp, then who is near, then the ground "
    "(#694)") {
    auto settings = evo::testing::bare(2, 0);
    settings.settling = true;
    settings.material_per_second = 4;
    settings.crafts = 1;
    settings.fire_wood = 1000;
    settings.sense.radii = 64;
    settings.rest_cost = settings.speed_cost = 0;
    settings.lifespan = 1000;
    evo::Application application(2, {{evo::testing::chaser(), 2}}, settings);
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    const auto &world = application.world();
    const auto near_camp = [&]() -> const evo::Creature * {
        if (world.camps().empty())
            return nullptr;
        const auto found = std::ranges::find_if(world.creatures(), [&](const evo::Creature &creature) {
            const float away = kinetra::distance(creature.position, world.camps().front().center);
            return away > 0.4f && away < 1;
        });
        return found == world.creatures().end() ? nullptr : &*found;
    };
    while (!near_camp() && world.seconds() < 120)
        application.advance(1.0 / 60, {}, camera);
    REQUIRE(near_camp());
    application.time().set_paused(true);
    camera.position = world.camps().front().center;
    camera.pixels_per_unit = 40;
    const kinetra::SceneCamera eye{camera, {}};
    evo::TerrainLook look;
    const auto &camp = world.camps().front();
    const auto &creature = *near_camp();
    const auto at = [&](Vec2 place, std::optional<std::uint32_t> named = std::nullopt) {
        return evo::thing_at(application, look, eye, camera.world_to_screen(place), named);
    };
    const evo::HandThing its_body{HandTarget::creature, {}, creature.id},
        its_camp{HandTarget::camp, camp.center};
    const auto drawn = application.drawn(creature).position;
    CHECK(at(drawn) == its_body);
    CHECK(at(drawn, 77) == its_body);
    const auto away = kinetra::normalized(drawn - camp.center);
    const auto beside = drawn + away * (2.2f * settings.creature_radius);
    REQUIRE(application.creature_near(beside));
    REQUIRE(world.camp_for_hand(beside));
    CHECK(at(beside) == its_camp);
    CHECK(at(beside, creature.id) == its_body);
    CHECK(at(camp.center + Vec2{0, 1.5f}).target != HandTarget::ground);
    const Vec2 far = camp.center + Vec2{0, 12};
    const auto ground = at(far);
    CHECK(ground.target == HandTarget::ground);
    CHECK(kinetra::distance(ground.place, far) < 0.01f);

    CHECK(evo::place_of(application, its_body) == drawn);
    CHECK(evo::place_of(application, its_camp) == camp.center);
    CHECK_FALSE(evo::place_of(application, {HandTarget::creature, {}, 100'000}));
    CHECK_FALSE(evo::place_of(application, {HandTarget::camp, far}));
    CHECK(at(camp.center + Vec2{0, 1.5f}) == at(camp.center + Vec2{1.5f, 0}));
}

TEST_CASE(
    "a click on the tail of the longest body hits it, though its center is farther away than a creature "
    "counts as near (#694)") {
    const evo::Founder longest{.brain = evo::testing::steady(0, 0),
                               .body = {evo::size_range[1], evo::elongation_range[1]}};
    const evo::Application application(3, {longest}, evo::testing::bare(1, 0));
    const auto &creature = application.world().creatures().front();
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    camera.position = creature.position;
    camera.pixels_per_unit = 100;
    const auto shape = evo::creature_shape(application, creature);
    const Vec2 tail = shape.spine.back() - shape.pose.facing * (0.9f * shape.radius);
    REQUIRE_FALSE(application.creature_near(tail));
    evo::TerrainLook look;
    const auto thing =
        evo::thing_at(application, look, kinetra::SceneCamera{camera, {}}, camera.world_to_screen(tail));
    CHECK(thing.target == HandTarget::creature);
    CHECK(thing.creature == creature.id);
}

TEST_CASE("from afar a click hits the light of a camp as wide as it is drawn, and no creature that is not "
          "drawn (#694, #630)") {
    evo::Application application(evo::stored_open_world());
    const auto &world = application.world();
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    evo::TerrainLook look;
    const auto at = [&](Vec2 pixel) {
        return evo::thing_at(application, look, kinetra::SceneCamera{camera, {}}, pixel);
    };
    const auto lone = std::ranges::find_if(world.creatures(), [&](const evo::Creature &creature) {
        return std::ranges::all_of(world.camps(), [&](const evo::Camp &camp) {
            return kinetra::distance(camp.center, creature.position) > 20;
        });
    });
    REQUIRE(lone != world.creatures().end());
    const auto body = application.drawn(*lone).position;
    camera.position = body;
    camera.pixels_per_unit = 2 * evo::creatures_whole_zoom;
    CHECK(at(camera.viewport / 2).creature == lone->id);
    camera.pixels_per_unit = 0.8f * evo::creatures_gone_zoom;
    CHECK(at(camera.viewport / 2).target == HandTarget::ground);
    REQUIRE_FALSE(world.camps().empty());
    for (const auto &camp : world.camps()) {
        CAPTURE(camp.fire);
        camera.position = camp.center;
        const float edge = evo::camp_light_reach(camp.fire);
        const auto thing = at(camera.viewport / 2 + Vec2{0, edge - 0.5f});
        CHECK(thing.target == HandTarget::camp);
        CHECK(kinetra::distance(thing.place, camera.screen_to_world(camera.viewport / 2 + Vec2{0, edge})) <=
              camera.world_length(edge) + 0.01f);
    }
    camera.position = body;
    CHECK(at(camera.viewport / 2 + Vec2{evo::fire_light_pixels, 0}).target == HandTarget::ground);
}

TEST_CASE("from afar a click between the lights of two camps hits the nearest one (#694, #630)") {
    evo::Application application(evo::stored_open_world());
    const auto camps = application.world().camps();
    REQUIRE(camps.size() > 1);
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    camera.pixels_per_unit = 0.2f;
    evo::TerrainLook look;
    const float beside = application.world().settings().camp_radius + 0.5f;
    int shared = 0;
    for (const auto &camp : camps) {
        const Vec2 floor = camp.center + Vec2{beside, 0};
        camera.position = floor;
        const auto thing =
            evo::thing_at(application, look, kinetra::SceneCamera{camera, {}}, camera.viewport / 2);
        REQUIRE(thing.target == HandTarget::camp);
        CHECK(thing.place == camp.center);
        shared += static_cast<int>(std::ranges::count_if(camps, [&](const evo::Camp &other) {
            return kinetra::distance(other.center, floor) <=
                   camera.world_length(evo::camp_light_reach(other.fire));
        }));
    }
    CHECK(shared > static_cast<int>(camps.size()));
}

TEST_CASE(
    "a closed world draws no lights, so a click beside a camp hits the ground from any distance (#694)") {
    auto world = evo::testing::craftsmen();
    for (int tick = 0; tick < 60 * 600 && world.camps().empty(); ++tick)
        world.tick();
    const evo::Application application(std::move(world));
    REQUIRE_FALSE(application.world().open_terrain());
    REQUIRE_FALSE(application.world().camps().empty());
    const Vec2 center = application.world().camps().front().center;
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    camera.pixels_per_unit = 0.2f;
    camera.position = center + Vec2{2 * application.world().settings().camp_radius, 0};
    evo::TerrainLook look;
    const auto at = [&](Vec2 pixel) {
        return evo::thing_at(application, look, kinetra::SceneCamera{camera, {}}, pixel).target;
    };
    CHECK(at(camera.world_to_screen(center)) != HandTarget::ground);
    CHECK(at(camera.world_to_screen(center + Vec2{0, 3 * application.world().settings().camp_radius})) ==
          HandTarget::ground);
}

TEST_CASE("the menu of what was clicked lights a tool it has, also after a switch from LAB to PLAY (#694)") {
    evo::Application application(evo::stored_open_world());
    REQUIRE_FALSE(application.world().camps().empty());
    application.set_view(evo::View::lab);
    evo::HandMenu menu(application, {HandTarget::camp, application.world().camps().front().center});
    CHECK(menu.lit() == HandTool::food);
    CHECK(menu.tools().size() == 4);
    menu.light(HandTool::fire);
    menu.offer(true);
    CHECK(menu.lit() == HandTool::fire);
    menu.offer(false);
    CHECK(menu.tools().size() == 3);
    CHECK(menu.lit() == HandTool::food);
}

TEST_CASE("a line's sentence says what its tool will do, or why it cannot (#694)") {
    evo::Application application(evo::stored_open_world());
    application.set_view(evo::View::lab);
    const auto &camps = application.world().camps();
    const auto burning = std::ranges::find_if(camps, &evo::Camp::fire);
    const auto cold =
        std::ranges::find_if(camps, [](const evo::Camp &camp) { return camp.hearth && !camp.fire; });
    REQUIRE(cold != camps.end());
    const auto lights = evo::hand_sentence(application, HandTool::fire, cold->center);
    CHECK(lights.ready);
    CHECK(lights.text == "Lights this camp's cold hearth.");
    if (burning != camps.end())
        CHECK(evo::hand_sentence(application, HandTool::fire, burning->center).text ==
              "The fire burns already.");
    const auto hunters = evo::hand_sentence(application, HandTool::hunters, cold->center);
    CHECK_FALSE(hunters.ready);
    CHECK(hunters.text == "This world has no hunter to release.");
    application.touch(HandTool::drought, {});
    const auto drought = evo::hand_sentence(application, HandTool::drought, {});
    CHECK_FALSE(drought.ready);
    CHECK(drought.text == "A drought runs: 60 s to go.");
}

namespace {
void check_promise(evo::Application &application, HandTool tool, Vec2 place) {
    CAPTURE(application.lab());
    CAPTURE(evo::hand_tool_label(tool));
    CAPTURE(place.x);
    CAPTURE(place.y);
    const auto &world = application.world();
    const auto creature = tool == HandTool::move ? std::optional(world.creatures().front().id) : std::nullopt;
    const auto sentence = evo::hand_sentence(application, tool, place, creature);
    CHECK_FALSE(sentence.text.empty());
    const auto touched = application.touched();
    const auto food = world.food().size(), creatures = world.creatures().size();
    const int charges = application.charges().left(tool);
    application.touch(tool, place, creature);
    CHECK((application.touched() != touched) == sentence.ready);
    CHECK((world.food().size() > food) == (sentence.ready && tool == HandTool::food));
    CHECK((world.creatures().size() > creatures) == (sentence.ready && tool == HandTool::hunters));
    CHECK(application.charges().left(tool) == charges - (sentence.ready && evo::play_tool(tool) ? 1 : 0));
}
}

TEST_CASE(
    "a sentence that promises something comes true and one that refuses changes nothing, for every tool, "
    "outside the world, on its ground and at every camp, in PLAY and in LAB (#694)") {
    const evo::Founder hunter{evo::testing::chaser(), 1, evo::Role::hunter};
    evo::Application walled(1, {{evo::testing::chaser(), 0}}, evo::testing::bare(2, 0));
    evo::Application open(evo::stored_open_world());
    for (auto *application : {&walled, &open}) {
        application->give_hunter_founder(hunter);
        const auto &world = application->world();
        const auto bounds = world.bounds();
        std::vector<Vec2> places{bounds.max + Vec2{1e5f, 0}, bounds.min - Vec2{0, 50}, bounds.max,
                                 bounds.center()};
        for (const auto &camp : world.camps())
            places.push_back(camp.center);
        for (const auto view : {evo::View::play, evo::View::lab}) {
            application->set_view(view);
            for (const auto tool : evo::hand_tools)
                for (int round = 0; round < 2; ++round)
                    for (const auto place : places)
                        check_promise(*application, tool, place);
        }
    }
    CHECK(walled.touched().size() == 4);
    CHECK(open.touched().size() == evo::hand_tools.size());
}
