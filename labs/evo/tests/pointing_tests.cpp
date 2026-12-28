#include "evo/application.h"
#include "evo/configuration.h"
#include "evo/graduates.h"
#include "evo/open_world.h"
#include "evo/picking.h"
#include "evo/presentation/lab_view.h"
#include "evo/presentation/presentation.h"
#include "evo/presentation/session.h"
#include "evo/presentation/theme.h"
#include "evo/regions.h"
#include "hand_session.h"
#include "kinetra_lab/guide.h"
#include "kinetra_lab/testing/explain_session.h"
#include "kinetra_lab/testing/scene_views.h"
#include "test_worlds.h"

#include <kinetra/runtime/ui/explain_mode.h>
#include <kinetra/simulation/math.h>
#include <kinetra/simulation/math3.h>
#include <kinetra/view/scene_camera.h>
#include <kinetra/view/solid_picker.h>
#include <kinetra/view/synthetic_input.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using kinetra::Camera2D;
using kinetra::Key;
using kinetra::SceneCamera;
using kinetra::SceneView;
using kinetra::SyntheticInput;
using kinetra::Vec2;
using kinetra_lab::testing::in_window;
using kinetra_lab::testing::scene_views;
using kinetra_lab::testing::tilted_views;

namespace {
constexpr Vec2 desktop{1280, 800}, phone{390, 844}, phone_on_its_side{844, 390};
constexpr double frame_seconds = 1.0 / 60;

struct Desk {
    std::shared_ptr<kinetra_lab::GuideMemory> memory = std::make_shared<kinetra_lab::GuideMemory>();
    std::unique_ptr<evo::Session> session;
    SyntheticInput input;
    Camera2D camera;
    std::vector<std::string> hand;

    explicit Desk(evo::World world, SceneView view, Vec2 viewport = desktop) {
        memory->view = view;
        session = evo::create_session(std::move(world), memory, evo::stored_open_world_hunter());
        session->run_every_due_tick();
        camera.viewport = viewport;
        application().time().set_paused(true);
        application().executed = [this](std::string_view line) { hand.emplace_back(line); };
        run(1);
    }
    Desk(const Desk &) = delete;
    Desk &operator=(const Desk &) = delete;

    evo::Application &application() const { return session->application(); }
    const evo::World &world() const { return application().world(); }
    SceneCamera eye() const { return SceneCamera{camera, memory->view}; }
    void run(int frames, double elapsed = frame_seconds) {
        for (int i = 0; i < frames; ++i)
            session->advance(elapsed, input.next_frame(), camera);
    }
    void look_at(Vec2 place, float zoom) {
        application().clear_selection();
        camera.position = place;
        camera.pixels_per_unit = zoom;
        run(1);
    }
    std::optional<std::uint32_t> chosen() const {
        const auto *creature = application().selected();
        return creature ? std::optional{creature->id} : std::nullopt;
    }
    std::optional<std::uint32_t> back_to(const Camera2D &before) {
        const auto found = chosen();
        application().clear_selection();
        evo::testing::close_hand(*session, input, camera);
        camera = before;
        run(1);
        return found;
    }
    void feed() { evo::testing::press_line(*session, input, camera, "evo.hand.food"); }
    std::optional<std::uint32_t> click(Vec2 pixel) {
        const Camera2D before = camera;
        input.move_to(pixel).click();
        run(1);
        return back_to(before);
    }
    std::optional<std::uint32_t> tap(Vec2 pixel) {
        const Camera2D before = camera;
        input.touch_down(9, pixel);
        run(2);
        input.touch_up(9);
        run(2);
        return back_to(before);
    }
    bool open(Vec2 pixel, float around = 0) const {
        if (!in_window(camera, pixel))
            return false;
        return std::ranges::none_of(session->explained().entries(), [&](const auto &entry) {
            return !entry.world && kinetra::ui::inset(entry.rect, -around).contains(pixel);
        });
    }
    std::string_view card_at(Vec2 pixel) const {
        const auto *entry = kinetra::ui::explained_at(session->explained(), pixel, eye());
        return entry ? std::string_view{entry->card} : std::string_view{};
    }
};

evo::World meadow(int grazers = 6, int hunters = 2) {
    auto settings = evo::testing::bare(grazers, hunters);
    settings.lifespan = 1000;
    const auto brain = evo::testing::chaser();
    evo::World world(settings, 3, std::vector<evo::Founder>{{brain, 0}, {brain, 0, evo::Role::hunter}});
    return world;
}

evo::World region(evo::Region start) {
    const auto settings = evo::regions_settings(start);
    return {settings, 42, evo::graduate_founders(evo::stored_schools())};
}

evo::World crowded_maze() {
    evo::WorldSettings settings;
    settings.habitat = evo::Habitat::maze;
    evo::World world(settings, 7, evo::graduate_founders(evo::stored_schools()));
    evo::testing::run(world, 300);
    return world;
}

evo::World rift_with_tools() {
    evo::WorldSettings settings;
    settings.habitat = evo::Habitat::rift;
    settings.tools = true;
    evo::World world(settings, 7, evo::graduate_founders(evo::stored_schools()));
    evo::testing::run(world, 120);
    return world;
}

const evo::World &industry() {
    static const evo::World world = evo::testing::industry();
    return world;
}

evo::World laden_industry() {
    const auto &world = industry();
    std::istringstream text(evo::testing::stored(world));
    std::string edited, line;
    while (std::getline(text, line)) {
        std::istringstream in(line);
        std::vector<std::string> words;
        for (std::string word; in >> word;)
            words.push_back(word);
        if (words.size() > 20 && words[0] == "c") {
            words[10] = "2";
            words[11] = "1";
            words[12] = "1";
            line.clear();
            for (const auto &word : words)
                line += (line.empty() ? "" : " ") + word;
        }
        edited += line + "\n";
    }
    std::istringstream in(edited);
    return evo::World::restored(in, world.settings());
}

struct Drawn {
    std::vector<std::string> cards;
    std::vector<std::optional<std::uint32_t>> creatures;
    kinetra::SolidPicker picker;

    void note(const std::string &card, std::optional<std::uint32_t> creature = std::nullopt) {
        cards.resize(picker.size(), card);
        creatures.resize(picker.size(), creature);
    }
};

const std::map<evo::GroundKind, std::string> ground_cards{
    {evo::GroundKind::rock, "evo.object.rock"},        {evo::GroundKind::wall, "evo.object.wall"},
    {evo::GroundKind::gate, "evo.object.rift_gate"},   {evo::GroundKind::food, "evo.object.food"},
    {evo::GroundKind::tool_stone, "evo.object.stone"}, {evo::GroundKind::wood, "evo.object.wood"},
    {evo::GroundKind::stone, "evo.object.cobble"}};
const std::map<evo::PartKind, std::string> part_cards{{evo::PartKind::pile_wood, "evo.camp.pile"},
                                                      {evo::PartKind::pile_stone, "evo.camp.pile"},
                                                      {evo::PartKind::pile_metal, "evo.camp.pile"},
                                                      {evo::PartKind::hearth, "evo.camp.hearth"},
                                                      {evo::PartKind::flame, "evo.camp.fire"},
                                                      {evo::PartKind::flame_core, "evo.camp.fire"},
                                                      {evo::PartKind::hut, "evo.camp.hut"},
                                                      {evo::PartKind::roof, "evo.camp.hut"},
                                                      {evo::PartKind::kiln, "evo.camp.kiln"},
                                                      {evo::PartKind::kiln_mouth, "evo.camp.kiln"},
                                                      {evo::PartKind::smoke, "evo.camp.smoke"},
                                                      {evo::PartKind::mine, "evo.camp.mine"},
                                                      {evo::PartKind::shaft, "evo.camp.mine"},
                                                      {evo::PartKind::beam, "evo.camp.mine"},
                                                      {evo::PartKind::post, "evo.camp.mine"},
                                                      {evo::PartKind::engine, "evo.camp.engine"},
                                                      {evo::PartKind::engine_wheel, "evo.camp.engine"},
                                                      {evo::PartKind::engine_hub, "evo.camp.engine"},
                                                      {evo::PartKind::store, "evo.camp.store"},
                                                      {evo::PartKind::store_roof, "evo.camp.store"},
                                                      {evo::PartKind::store_door, "evo.camp.store"},
                                                      {evo::PartKind::store_empty, "evo.camp.store"},
                                                      {evo::PartKind::store_full, "evo.camp.store"},
                                                      {evo::PartKind::cart_bed, "evo.camp.cart"},
                                                      {evo::PartKind::cart_wheel, "evo.camp.cart"},
                                                      {evo::PartKind::spark, "evo.object.spark"},
                                                      {evo::PartKind::held_wedge, "evo.object.carried"},
                                                      {evo::PartKind::held_stone, "evo.object.carried"},
                                                      {evo::PartKind::load_wood, "evo.object.load"},
                                                      {evo::PartKind::load_stone, "evo.object.load"}};

Drawn drawn_in(const Desk &desk) {
    Drawn drawn;
    const auto &world = desk.world();
    evo::TerrainLook look;
    const auto floor = evo::visible_floor(desk.eye(), evo::tallest_solid(world.settings()));
    for (const auto &solid : evo::ground_solids(world, look, floor)) {
        evo::stand(drawn.picker, solid);
        drawn.note(ground_cards.at(solid.kind));
    }
    for (const auto &part : evo::camp_parts(world, evo::CampLook::standing)) {
        evo::stand(drawn.picker, part);
        drawn.note(part.of_engine ? "evo.camp.engine" : part_cards.at(part.kind));
    }
    for (const auto &creature : world.creatures()) {
        const auto shape = evo::creature_shape(desk.application(), creature);
        evo::stand(drawn.picker, shape);
        drawn.note(shape.hunter ? "evo.object.hunter" : "evo.object.grazer", creature.id);
        for (const auto &part : evo::belongings(creature, shape, evo::CampLook::standing)) {
            evo::stand(drawn.picker, part);
            drawn.note(part_cards.at(part.kind), creature.id);
        }
    }
    return drawn;
}

Vec2 landed(const std::string &command) {
    std::istringstream in(command);
    std::string word, tool;
    Vec2 at;
    in >> word >> tool >> at.x >> at.y;
    REQUIRE(in);
    return at;
}
}

TEST_CASE("a click or a tap on a creature's drawn top chooses it, and so does one beside it on the floor") {
    for (const auto &[name, view] : scene_views)
        for (const Vec2 window : {desktop, phone, phone_on_its_side}) {
            CAPTURE(name);
            CAPTURE(window.x);
            Desk desk(meadow(), view, window);
            const bool finger = window != desktop;
            const auto press = [&](Vec2 pixel) { return finger ? desk.tap(pixel) : desk.click(pixel); };
            const auto creatures = desk.world().creatures();
            int asked = 0;
            for (const float zoom : {desk.camera.pixels_per_unit, 40.f}) {
                CAPTURE(zoom);
                for (const auto &creature : creatures) {
                    desk.look_at(zoom == 40 ? creature.position : Vec2{}, zoom);
                    const auto shape = evo::creature_shape(desk.application(), creature);
                    const auto alone = std::ranges::none_of(creatures, [&](const evo::Creature &other) {
                        return other.id != creature.id &&
                               kinetra::distance(other.position, creature.position) < 4;
                    });
                    const auto top =
                        desk.eye().screen(kinetra::at_height(shape.eye(), shape.rise.eye.top() - 1e-3f));
                    const float beside = shape.outer() + shape.core + .1f;
                    const auto floor =
                        desk.eye().screen(kinetra::at_height(shape.pose.position + Vec2{beside, 0}, 0));
                    REQUIRE(top);
                    REQUIRE(floor);
                    if (!alone || !desk.open(*top, 20) || !desk.open(*floor, 20))
                        continue;
                    ++asked;
                    CHECK(press(*top) == creature.id);
                    if (beside < 1.5f)
                        CHECK(press(*floor) == creature.id);
                }
            }
            CHECK(asked >= 4);
        }
}

TEST_CASE("a click on what stands before a creature does not choose the creature behind it" *
          doctest::test_suite("long")) {
    for (const auto &[name, view] : tilted_views) {
        CAPTURE(name);
        int rocks = 0, walls = 0, camp_things = 0;
        for (int place = 0; place < 2; ++place) {
            Desk desk(place == 0 ? crowded_maze() : laden_industry(), view);
            const auto &world = desk.world();
            desk.look_at(place == 0 ? Vec2{} : world.camps()[0].center, place == 0 ? 20 : 40);
            const auto drawn = drawn_in(desk);
            for (float y = 80; y < desktop.y - 100; y += 13)
                for (float x = 10; x < desktop.x; x += 13) {
                    const Vec2 pixel{x, y};
                    if (!desk.open(pixel))
                        continue;
                    evo::TerrainLook look;
                    const auto nearest = drawn.picker.nearest(desk.eye(), pixel);
                    if (!nearest)
                        continue;
                    const auto &card = drawn.cards[*nearest];
                    const bool rock = card == "evo.object.rock", wall = card == "evo.object.wall";
                    const bool building = card == "evo.camp.hut" || card == "evo.camp.kiln" ||
                                          card == "evo.camp.mine" || card == "evo.camp.engine";
                    const auto found = evo::creature_at(desk.application(), look, desk.eye(), pixel);
                    if (drawn.creatures[*nearest])
                        CHECK(found == drawn.creatures[*nearest]);
                    else if (rock || wall || building)
                        CHECK_FALSE(found);
                    if (!rock && !wall && !building)
                        continue;
                    if (desk.application().creature_near(desk.eye().ground(pixel))) {
                        rocks += rock;
                        walls += wall;
                        camp_things += building;
                    }
                }
        }
        CHECK(rocks + walls > 0);
        CHECK(camp_things > 0);
    }
}

TEST_CASE("everything that stands gives its card and its owner where it is drawn, in every tilted view" *
          doctest::test_suite("long")) {
    std::map<std::string, int> found;
    for (const auto &[name, view] : tilted_views) {
        CAPTURE(name);
        const std::vector<evo::World (*)()> worlds{
            [] { return laden_industry(); }, [] { return rift_with_tools(); },
            [] { return region(evo::Region::maze); }, [] { return region(evo::Region::rift); },
            [] { return meadow(); }};
        for (std::size_t place = 0; place < worlds.size(); ++place)
            for (const Vec2 window : {desktop, phone}) {
                CAPTURE(place);
                CAPTURE(window.x);
                Desk desk(worlds[place](), view, window);
                const auto &world = desk.world();
                const Vec2 middle = !world.camps().empty() ? world.camps()[0].center
                                    : place == 1           ? world.stones().front()
                                    : place == 3           ? evo::region_rift_gate().center()
                                                           : world.creatures().back().position;
                desk.look_at(middle, place == 0 ? 50 : 24);
                const auto drawn = drawn_in(desk);
                for (float y = 40; y < window.y; y += 7)
                    for (float x = 2; x < window.x; x += 7) {
                        const Vec2 pixel{x, y};
                        const auto nearest = drawn.picker.nearest(desk.eye(), pixel);
                        if (!nearest || !desk.open(pixel))
                            continue;
                        const auto card = desk.card_at(pixel);
                        if (card.starts_with("evo.object.selection") || card == "evo.object.call" ||
                            card == "evo.line.ring" || card == "evo.object.listener")
                            continue;
                        ++found[drawn.cards[*nearest]];
                        if (card != drawn.cards[*nearest]) {
                            CAPTURE(x);
                            CAPTURE(y);
                            CHECK(card == drawn.cards[*nearest]);
                        }
                    }
            }
    }
    for (const std::string card :
         {"evo.object.rock", "evo.object.wall", "evo.object.rift_gate", "evo.object.stone", "evo.object.food",
          "evo.object.grazer", "evo.object.hunter", "evo.object.load", "evo.object.spark", "evo.camp.cart",
          "evo.camp.hut", "evo.camp.kiln", "evo.camp.smoke", "evo.camp.mine", "evo.camp.engine",
          "evo.camp.fire", "evo.camp.pile", "evo.camp.hearth"}) {
        CAPTURE(card);
        CHECK(found[card] > 0);
    }
}

TEST_CASE("what a creature holds is drawn, clicked and explained at one place") {
    evo::Application application(meadow(1, 0));
    Camera2D camera;
    camera.viewport = desktop;
    application.advance(0, {}, camera);
    auto creature = application.world().creatures().front();
    const auto shape = evo::creature_shape(application, creature);
    using evo::Materials;
    const std::array held{std::pair{Materials::one_stone, std::size_t{1}},
                          std::pair{Materials::two_stones, std::size_t{2}},
                          std::pair{Materials::wedge, std::size_t{1}}};
    for (const auto &[materials, count] : held) {
        creature.crafting.materials = materials;
        const auto parts = evo::belongings(creature, shape, evo::CampLook::standing);
        const auto above = evo::belongings(creature, shape, evo::CampLook::from_above);
        REQUIRE(parts.size() == count);
        REQUIRE(above.size() == count);
        for (std::size_t index = 0; index < count; ++index) {
            CHECK(parts[index].rise.base > shape.rise.eye.top());
            CHECK(above[index].center.y > parts[index].center.y);
        }
    }
    creature.crafting.materials = Materials::empty;
    creature.carried = {2, 1};
    creature.cart = true;
    creature.know_how = static_cast<std::uint8_t>(evo::Craft::fire);
    std::map<evo::PartKind, int> kinds;
    for (const auto &part : evo::belongings(creature, shape, evo::CampLook::standing))
        ++kinds[part.kind];
    CHECK(kinds[evo::PartKind::spark] == 1);
    CHECK(kinds[evo::PartKind::cart_bed] == 1);
    CHECK(kinds[evo::PartKind::cart_wheel] == 2);
    CHECK(kinds[evo::PartKind::load_wood] == 2);
    CHECK(kinds[evo::PartKind::load_stone] == 1);
}

TEST_CASE(
    "the hand's menu opens on the floor under the pointer and its FOOD lands there: click, right click, "
    "tap and long press") {
    for (const auto &[name, view] : scene_views) {
        CAPTURE(name);
        const auto near = [&](const std::string &command, const Desk &desk, Vec2 pixel) {
            const Vec2 at = landed(command), wanted = desk.eye().ground(pixel);
            CHECK(at.x == doctest::Approx(wanted.x).epsilon(1e-3));
            CHECK(at.y == doctest::Approx(wanted.y).epsilon(1e-3));
        };
        SUBCASE("click and right click") {
            int left = 0;
            for (const Vec2 pixel : {Vec2{500, 150}, Vec2{640, 400}, Vec2{900, 600}}) {
                Desk desk(region(evo::Region::meadow), view);
                const bool right = ++left % 2 == 0;
                desk.input.move_to(pixel).click(right ? kinetra::MouseButton::right
                                                      : kinetra::MouseButton::left);
                desk.run(1);
                CHECK(desk.hand.empty());
                desk.feed();
                REQUIRE(desk.hand.size() == 1);
                near(desk.hand.front(), desk, pixel);
            }
        }
        SUBCASE("long press") {
            for (const Vec2 window : {phone, phone_on_its_side}) {
                Desk desk(region(evo::Region::meadow), view, window);
                desk.application().clear_selection();
                const Vec2 pixel = window / 2 - Vec2{40, 60};
                desk.input.touch_down(3, pixel);
                desk.run(40);
                CHECK(desk.hand.empty());
                desk.input.touch_up(3);
                desk.run(2);
                desk.feed();
                REQUIRE(desk.hand.size() == 1);
                near(desk.hand.front(), desk, pixel);
                CHECK_FALSE(desk.chosen());
            }
        }
        SUBCASE("tap") {
            Desk desk(region(evo::Region::meadow), view, phone);
            desk.application().clear_selection();
            const Vec2 pixel{150, 250};
            desk.input.touch_tap(5, pixel);
            desk.run(2);
            CHECK(desk.hand.empty());
            desk.feed();
            REQUIRE(desk.hand.size() == 1);
            near(desk.hand.front(), desk, pixel);
        }
    }
}

TEST_CASE("the floor that a drag grabbed stays under the pointer in every view, by mouse and by finger") {
    for (const auto &[name, view] : scene_views)
        for (const Vec2 window : {desktop, phone, phone_on_its_side})
            for (const float zoom : {9.f, 40.f}) {
                CAPTURE(name);
                CAPTURE(window.x);
                CAPTURE(zoom);
                Desk desk(region(evo::Region::meadow), view, window);
                desk.look_at(desk.camera.position, zoom);
                const Vec2 start = window * .45f;
                const std::array path{Vec2{30, 25}, Vec2{60, -40}, Vec2{-50, -70}, Vec2{-70, 90}};
                const bool finger = window != desktop;
                const auto to = [&](Vec2 pixel) {
                    if (finger)
                        desk.input.touch_move(2, pixel);
                    else
                        desk.input.move_to(pixel);
                    desk.run(1);
                };
                if (finger)
                    desk.input.touch_down(2, start);
                else
                    desk.input.move_to(start).press_button(kinetra::MouseButton::left);
                desk.run(1);
                to(start + Vec2{40, 0});
                const Vec2 grabbed = desk.eye().ground(start + Vec2{40, 0});
                const float reach = 1 / zoom;
                for (const Vec2 step : path) {
                    to(start + step);
                    CHECK(kinetra::distance(desk.eye().ground(start + step), grabbed) < reach);
                }
                CHECK_FALSE(desk.chosen());
            }
}

TEST_CASE("a drag past the top of the window goes no further than its edge, and back it lands where it was") {
    Desk desk(region(evo::Region::meadow), kinetra::perspective_view);
    desk.look_at(desk.camera.position, 12);
    desk.input.move_to({640, 300}).press_button(kinetra::MouseButton::left);
    desk.run(1);
    desk.input.move_to({640, 200});
    desk.run(1);
    const Vec2 before = desk.camera.position;
    desk.input.move_to({640, 0});
    desk.run(1);
    const Vec2 edge = desk.camera.position;
    CHECK(kinetra::distance(edge, before) > 1);
    for (const float beyond : {-50.f, -400.f, -5000.f}) {
        desk.input.move_to({640, beyond});
        desk.run(1);
        CHECK(kinetra::distance(edge, desk.camera.position) < 1e-3f);
    }
    desk.input.move_to({640, 200});
    desk.run(1);
    CHECK(kinetra::distance(desk.camera.position, before) < 0.01f);
}

TEST_CASE("a click outside the window means the floor there, and finds no solid") {
    for (const auto &[name, view] : scene_views) {
        CAPTURE(name);
        Desk desk(region(evo::Region::maze), view);
        evo::TerrainLook look;
        for (const Vec2 pixel : {Vec2{-5, 300}, Vec2{1290, 300}, Vec2{600, -900}, Vec2{600, 820}}) {
            const auto floor = desk.eye().ground(pixel);
            CHECK(std::isfinite(floor.x));
            CHECK(std::isfinite(floor.y));
            CHECK(evo::creature_at(desk.application(), look, desk.eye(), pixel) ==
                  desk.application().creature_near(floor));
        }
    }
}

TEST_CASE("the ring around a chosen creature explains itself on its line, and the creature inside it") {
    for (const auto &[name, view] : scene_views) {
        CAPTURE(name);
        Desk desk(meadow(1, 0), view);
        const auto creature = desk.world().creatures().front();
        desk.look_at(creature.position, 60);
        desk.application().follow(creature.id);
        desk.run(1);
        const auto shape = evo::creature_shape(desk.application(), creature);
        const float ring = 1.5f * desk.world().settings().creature_radius * creature.body.size;
        const auto pixel_at = [&](Vec2 aside) {
            return desk.eye()
                .screen(kinetra::at_height(shape.pose.position + aside, shape.rise.top()))
                .value();
        };
        if (view.mode == kinetra::ViewMode::flat) {
            CHECK(desk.card_at(pixel_at({0, ring - .02f})) == "evo.object.selection");
        } else
            for (int turn = 0; turn < 8; ++turn)
                CHECK(desk.card_at(pixel_at(kinetra::rotated(
                          Vec2{ring, 0}, kinetra::radians(45.f * float(turn))))) == "evo.object.selection");
        CHECK(desk.card_at(pixel_at(shape.eye() - shape.pose.position)) == "evo.object.grazer");
    }
}

TEST_CASE("the legend answers for the floor that is seen, by click and by card") {
    for (const auto &[name, view] : scene_views) {
        CAPTURE(name);
        Desk desk(industry(), view);
        auto &application = desk.application();
        application.debug = true;
        application.overlays.smoke = application.overlays.food = true;
        const Vec2 camp = desk.world().camps()[0].center;
        for (const Vec2 away : {Vec2{}, Vec2{0, -14}, Vec2{0, 40}}) {
            desk.look_at(camp + away, 24);
            const auto rows =
                evo::overlay_legend_rows(application, evo::theme(), evo::visible_floor(desk.eye()));
            REQUIRE(rows.size() == 2);
            const auto legend = evo::overlay_legend_rect(application, evo::theme(), desktop, rows);
            const auto card = kinetra_lab::testing::rect_of(*desk.session, "evo.overlay.legend");
            REQUIRE(card);
            CHECK(*card == legend);
            const auto row = kinetra_lab::testing::rect_of(*desk.session, "evo.overlay.smoke");
            REQUIRE(row);
            const bool was_hidden = application.legend_hidden.contains("Kiln smoke");
            desk.input.move_to(row->center()).click();
            desk.run(1);
            CHECK(application.legend_hidden.contains("Kiln smoke") != was_hidden);
            CHECK_FALSE(desk.chosen());
        }
    }
}

namespace {
struct Switched : Desk {
    using Desk::Desk;

    kinetra::ViewMode mode() const { return memory->chosen_view->mode; }
    void tab(int frames_after = 1) {
        input.tap(Key::tab);
        run(frames_after);
    }
    void settle() {
        for (int frame = 0; frame < 120 && !memory->view_switch.settled(); ++frame)
            run(1);
        REQUIRE(memory->view_switch.settled());
        CHECK(memory->view.mode == mode());
    }
    bool sees(std::string_view card) const {
        return kinetra_lab::testing::rect_of(*session, card).has_value();
    }
    void press(std::string_view card) {
        CAPTURE(card);
        const auto rect = kinetra_lab::testing::rect_of(*session, card);
        REQUIRE(rect);
        input.move_to(rect->center()).click();
        run(2);
    }
};

void check_that_tab_turns(Switched &desk) {
    using kinetra::ViewMode;
    const auto before = desk.world().fingerprint();
    const auto camera = desk.camera;
    REQUIRE(desk.mode() == ViewMode::flat);
    for (const auto mode : {ViewMode::angled, ViewMode::perspective, ViewMode::flat}) {
        desk.tab();
        CHECK(desk.mode() == mode);
        desk.settle();
    }
    CHECK(desk.world().fingerprint() == before);
    CHECK(desk.camera.position == camera.position);
    CHECK(desk.camera.pixels_per_unit == camera.pixels_per_unit);
}
}

TEST_CASE("TAB changes the view with every panel and screen of Evo open, and closes none of them") {
    SUBCASE("PLAY, with the map and the statistics") {
        Switched desk(region(evo::Region::meadow), {});
        desk.application().statistics = true;
        desk.run(1);
        check_that_tab_turns(desk);
        CHECK(desk.application().statistics);
    }
    SUBCASE("a chosen creature's panel") {
        Switched desk(meadow(), {});
        desk.application().follow(desk.world().creatures().front().id);
        desk.run(2);
        const auto chosen = desk.chosen();
        check_that_tab_turns(desk);
        CHECK(desk.chosen() == chosen);
    }
    SUBCASE("LAB with WORLD RULES open and shut") {
        for (const bool open : {true, false}) {
            CAPTURE(open);
            Switched desk(region(evo::Region::meadow), {});
            desk.application().set_view(evo::View::lab);
            desk.run(2);
            if (desk.sees("evo.lab.rule_panel") != open)
                desk.press("evo.lab.rules");
            REQUIRE(desk.sees("evo.lab.rule_panel") == open);
            desk.hand.clear();
            check_that_tab_turns(desk);
            CHECK(desk.sees("evo.lab.rule_panel") == open);
            desk.input.tap(Key::e);
            desk.run(1);
            CHECK(desk.hand.empty());
        }
    }
    SUBCASE("the debug menu") {
        Switched desk(region(evo::Region::meadow), {});
        desk.input.tap(Key::shift).tap(Key::control);
        desk.run(2);
        REQUIRE(desk.application().debug);
        check_that_tab_turns(desk);
        CHECK(desk.application().debug);
    }
    SUBCASE("the settings panel") {
        Switched desk(region(evo::Region::meadow), {});
        desk.input.tap(Key::control);
        desk.run(2);
        REQUIRE(desk.sees("evo.settings.view"));
        check_that_tab_turns(desk);
        CHECK(desk.sees("evo.settings.view"));
    }
}

TEST_CASE("while a creature gets its name TAB changes nothing, and after it TAB works again") {
    Switched desk(meadow(), {});
    auto &application = desk.application();
    application.set_view(evo::View::lab);
    application.follow(desk.world().creatures().front().id);
    desk.run(2);
    application.lab_tab = evo::LabTab::goal;
    desk.run(2);
    desk.press("evo.lab.rename");
    REQUIRE(desk.sees("evo.brain.naming"));
    desk.input.type("Ada");
    desk.run(1);
    desk.tab();
    CHECK(desk.mode() == kinetra::ViewMode::flat);
    CHECK(desk.sees("evo.brain.naming"));
    desk.input.tap(Key::enter);
    desk.run(2);
    CHECK(application.selected_name().ends_with("Ada"));
    desk.tab();
    CHECK(desk.mode() == kinetra::ViewMode::angled);
}

TEST_CASE("TAB twice within one switch ends in the last view, and calm mode goes there at once") {
    for (const bool calm : {false, true})
        for (const int between : {1, 4, 11}) {
            CAPTURE(calm);
            CAPTURE(between);
            Switched desk(region(evo::Region::meadow), {});
            desk.memory->accessibility->calm = calm;
            desk.tab(between);
            CHECK(desk.memory->view_switch.settled() == calm);
            desk.tab(1);
            CHECK(desk.mode() == kinetra::ViewMode::perspective);
            CHECK(desk.memory->settled_view().mode == kinetra::ViewMode::perspective);
            desk.settle();
            CHECK(desk.memory->view == kinetra::perspective_view);
        }
}

TEST_CASE("TAB while the meadow is dragged keeps the drag, and the next move follows the floor again") {
    for (const bool finger : {false, true}) {
        CAPTURE(finger);
        Switched desk(region(evo::Region::meadow), {}, finger ? phone : desktop);
        desk.application().clear_selection();
        const Vec2 start = desk.camera.viewport / 2;
        const auto to = [&](Vec2 pixel) {
            if (finger)
                desk.input.touch_move(2, pixel);
            else
                desk.input.move_to(pixel);
            desk.run(1);
        };
        if (finger)
            desk.input.touch_down(2, start);
        else
            desk.input.move_to(start).press_button(kinetra::MouseButton::left);
        desk.run(1);
        to(start + Vec2{30, 0});
        for (int turn = 0; turn < 3; ++turn) {
            const Vec2 still = desk.camera.position;
            desk.tab();
            desk.settle();
            CHECK_MESSAGE(desk.camera.position == still, "a pointer at rest moves no camera");
            const Vec2 grabbed = desk.eye().ground(start + Vec2{30, 0});
            to(start + Vec2{60, 50});
            CHECK(kinetra::distance(desk.eye().ground(start + Vec2{60, 50}), grabbed) < .1f);
            to(start + Vec2{30, 0});
        }
        CHECK_FALSE(desk.chosen());
        CHECK(desk.hand.empty());
    }
}

TEST_CASE("TAB during a long press lets it open the menu once, on the floor that is under the finger then") {
    Switched desk(region(evo::Region::meadow), {}, phone);
    desk.application().clear_selection();
    const Vec2 pixel{150, 300};
    desk.input.touch_down(3, pixel);
    desk.run(12);
    desk.tab();
    CHECK(desk.mode() == kinetra::ViewMode::angled);
    Vec2 wanted;
    for (int frame = 0; frame < 60 && !evo::testing::hand_open(*desk.session); ++frame) {
        wanted = desk.eye().ground(pixel);
        desk.run(1);
    }
    REQUIRE(evo::testing::hand_open(*desk.session));
    desk.run(60);
    CHECK(desk.hand.empty());
    desk.input.touch_up(3);
    desk.run(2);
    desk.feed();
    REQUIRE(desk.hand.size() == 1);
    CHECK(kinetra::distance(landed(desk.hand.front()), wanted) < .01f);
}

TEST_CASE("switching with TAB leaves Evo's run as it was, tick for tick") {
    Switched stays(meadow(), {}), turns(meadow(), {});
    for (auto *desk : {&stays, &turns})
        desk->application().time().set_paused(false);
    for (int frame = 0; frame < 600; ++frame) {
        if (frame % 17 == 0)
            turns.input.tap(Key::tab);
        stays.run(1);
        turns.run(1);
        REQUIRE(turns.world().ticks() == stays.world().ticks());
        REQUIRE(turns.world().fingerprint() == stays.world().fingerprint());
        REQUIRE(turns.camera.position == stays.camera.position);
        REQUIRE(turns.camera.pixels_per_unit == stays.camera.pixels_per_unit);
    }
    CHECK(stays.world().ticks() > 0);
}

namespace {
bool stands_or_floats(std::string_view card) {
    constexpr std::array<std::string_view, 23> cards{
        "evo.object.rock",     "evo.object.wall",    "evo.object.rift_gate", "evo.object.food",
        "evo.object.stone",    "evo.object.wood",    "evo.object.cobble",    "evo.object.grazer",
        "evo.object.hunter",   "evo.object.spark",   "evo.object.carried",   "evo.object.load",
        "evo.camp.pile",       "evo.camp.hearth",    "evo.camp.fire",        "evo.camp.hut",
        "evo.camp.kiln",       "evo.camp.mine",      "evo.camp.engine",      "evo.camp.cart",
        "evo.object.listener", "evo.layer.velocity", "evo.object.call"};
    return std::ranges::find(cards, card) != cards.end();
}

evo::World camps_together() {
    evo::WorldSettings settings;
    settings.settling = true;
    return evo::stored_open_world(settings);
}
}

TEST_CASE("bare floor and what lies flat on it have the same card in 2.5D and 3D as in 2D" *
          doctest::test_suite("long")) {
    const std::vector<evo::World (*)()> worlds{
        [] { return laden_industry(); }, [] { return camps_together(); },
        [] { return region(evo::Region::river); }, [] { return region(evo::Region::maze); }};
    constexpr std::size_t river_aside = 2;
    std::set<std::string, std::less<>> found;
    for (const auto &[name, view] : tilted_views)
        for (std::size_t place = 0; place < worlds.size(); ++place)
            for (const bool layers : {false, true}) {
                CAPTURE(name);
                CAPTURE(place);
                CAPTURE(layers);
                Desk flat(worlds[place](), {}), tilted(worlds[place](), view);
                for (auto *desk : {&flat, &tilted}) {
                    auto &application = desk->application();
                    application.debug = layers;
                    application.layers.senses = layers;
                    application.layers.goals = false;
                    const auto &world = desk->world();
                    const Vec2 middle = !world.camps().empty() ? world.camps()[0].center
                                        : place == river_aside ? Vec2{evo::region_river().near_x - 36, 0}
                                                               : world.creatures().front().position;
                    desk->look_at(middle, desk == &flat ? 5.f : 20.f);
                }
                REQUIRE(flat.camera.position == tilted.camera.position);
                const auto solids = drawn_in(tilted);
                const auto window = evo::camera_view(tilted.camera);
                int asked = 0, beyond = 0;
                for (float y = 40; y < desktop.y; y += 16)
                    for (float x = 2; x < desktop.x; x += 16) {
                        const Vec2 pixel{x, y}, floor = tilted.eye().ground(pixel);
                        const Vec2 there = flat.camera.world_to_screen(floor);
                        if (!tilted.open(pixel) || !flat.open(there, 3) ||
                            solids.picker.nearest(tilted.eye(), pixel))
                            continue;
                        const std::string wanted(flat.card_at(there)), shown(tilted.card_at(pixel));
                        if (stands_or_floats(wanted) || stands_or_floats(shown))
                            continue;
                        ++asked;
                        beyond += !window.overlaps({floor, floor});
                        found.insert(wanted);
                        if (shown == wanted)
                            continue;
                        const bool on_an_edge = std::ranges::any_of(
                            std::array{Vec2{1, 0}, Vec2{-1, 0}, Vec2{0, 1}, Vec2{0, -1}},
                            [&](Vec2 aside) { return flat.card_at(there + aside) != wanted; });
                        if (!on_an_edge) {
                            CAPTURE(floor.x);
                            CAPTURE(floor.y);
                            CHECK(shown == wanted);
                        }
                    }
                CHECK(asked > 250);
                CHECK(beyond > 50);
            }
    for (const std::string_view card :
         {"evo.object.square", "evo.object.river", "evo.camp.ground", "evo.camp.glow", "evo.camp.shelter",
          "evo.camp.field", "evo.camp.smoke", "evo.layer.senses"}) {
        CAPTURE(card);
        CHECK(found.contains(card));
    }
}

TEST_CASE("a road, a trace and a store give their card in every view, on a desktop and a phone (#580)") {
    const auto plain = evo::testing::with_stock(evo::testing::storehouse(), 24, 12);
    const auto &camp = plain.camps()[0];
    const int column = kinetra::grid_cell(camp.center, 2).column,
              row = kinetra::grid_cell(camp.center, 2).row;
    const int up = row < 0 ? 1 : -1, road = row + 5 * up, trace = row + 9 * up;
    std::vector<evo::RoadSquare> squares;
    for (int at = column - 5; at <= column + 5; ++at)
        for (const int line : {std::min(road, trace), std::max(road, trace)})
            squares.push_back({at, line, line == road ? 6.f : 1.2f});
    const auto world = evo::testing::with_wear(plain, squares);
    for (const auto &[name, view] : scene_views)
        for (const Vec2 window : {desktop, phone}) {
            CAPTURE(name);
            CAPTURE(window.x);
            Desk desk(world, view, window);
            const auto card = [&](Vec2 at, float height = 0) {
                desk.look_at(at, 24);
                return desk.card_at(kinetra_lab::testing::pixel_at(desk.camera, view, at, height));
            };
            const auto seen = [&](int line, std::string_view wanted) {
                int found = 0;
                for (int at = column - 3; at <= column + 3; ++at)
                    found += card(kinetra::grid_cell_center({.row = line, .column = at}, 2)) == wanted;
                return found;
            };
            CHECK(seen(road, "evo.object.road") >= 4);
            CHECK(seen(trace, "evo.object.trace") >= 4);
            const float roof = view.mode == kinetra::ViewMode::flat ? 0 : 1.3f;
            CHECK(card(*world.camps()[0].store, roof) == "evo.camp.store");
        }
}

TEST_CASE("a way has the card of a road from the wear that makes it faster, and of a trace below it (#580)") {
    auto settings = evo::testing::bare(1, 0);
    settings.half_extents = {40, 32};
    settings.settling = true;
    settings.material_per_second = 0;
    const evo::World plain(settings, 3, std::vector<evo::Founder>{{evo::testing::steady(0, 0), 0}});
    const int row = plain.creatures()[0].position.y < 0 ? 5 : -5;
    const auto card_of_wear = [&](float wear, evo::RoadMode mode) {
        std::vector<evo::RoadSquare> squares;
        for (int column = -6; column <= 6; ++column)
            squares.push_back({column, row, wear});
        const auto world = evo::testing::with_wear(plain, squares, mode);
        const Vec2 middle{1, 2 * static_cast<float>(row) + 1};
        CHECK(world.roads()->carries(middle) == (mode == evo::RoadMode::on && wear >= 2));
        Desk desk(world, scene_views[0].view, desktop);
        desk.look_at(middle, 24);
        return std::string(
            desk.card_at(kinetra_lab::testing::pixel_at(desk.camera, scene_views[0].view, middle, 0)));
    };
    CHECK(card_of_wear(2, evo::RoadMode::on) == "evo.object.road");
    CHECK(card_of_wear(1.95f, evo::RoadMode::on) == "evo.object.trace");
    const auto bare_floor = card_of_wear(0.4f, evo::RoadMode::on);
    CHECK(bare_floor != "evo.object.trace");
    CHECK(card_of_wear(5, evo::RoadMode::watch) == bare_floor);
}

TEST_CASE("no card promises a road where the ground carries nobody, however uneven the wear (#580)") {
    auto settings = evo::testing::bare(1, 0);
    settings.half_extents = {40, 32};
    settings.settling = true;
    settings.material_per_second = 0;
    const evo::World plain(settings, 3, std::vector<evo::Founder>{{evo::testing::steady(0, 0), 0}});
    const int row = plain.creatures()[0].position.y < 0 ? 5 : -5;
    std::vector<evo::RoadSquare> squares;
    for (int column = -9; column <= 9; ++column)
        for (const int line : {row, row + 1})
            if (line == row || column > 3)
                squares.push_back({column, line, column % 3 == 0 ? 2.2f : column > 3 ? 1.9f : 1.f});
    const auto world = evo::testing::with_wear(plain, squares);
    const float middle = 2 * static_cast<float>(row) + 1;
    for (const auto &[name, view] : scene_views) {
        CAPTURE(name);
        Desk desk(world, view, desktop);
        int roads = 0, traces = 0, carried = 0;
        for (int column = -8; column <= 8; ++column) {
            desk.look_at({2 * static_cast<float>(column) + 1, middle}, 24);
            for (const float along : {0.3f, 0.7f, 1.f, 1.3f, 1.7f})
                for (float aside = -1; aside < 2.5f; aside += 0.15f) {
                    const Vec2 at{2 * static_cast<float>(column) + along, middle + aside};
                    const auto card = desk.card_at(kinetra_lab::testing::pixel_at(desk.camera, view, at, 0));
                    const bool carries = world.roads()->carries(at);
                    CAPTURE(at.x);
                    CAPTURE(at.y);
                    if (card == "evo.object.road")
                        CHECK(carries);
                    roads += card == "evo.object.road";
                    traces += card == "evo.object.trace";
                    carried += carries && card == "evo.object.trace";
                }
        }
        CHECK(roads > 20);
        CHECK(traces > 60);
        CHECK(carried < roads);
    }
}

TEST_CASE("the card of a camp's thing and of a creature tells its own live values in every view") {
    for (const auto &[name, view] : scene_views) {
        CAPTURE(name);
        Desk desk(camps_together(), view);
        const auto &application = desk.application();
        const auto &world = desk.world();
        REQUIRE(world.camps().size() > 1);
        const auto help = kinetra_lab::testing::rect_of(*desk.session, "evo.hud.help");
        REQUIRE(help);
        desk.input.move_to(help->center()).click();
        desk.run(2);
        REQUIRE(desk.session->explaining());
        const auto told = [&](Vec2 pixel) {
            desk.input.move_to(pixel);
            desk.run(40);
            REQUIRE(desk.session->shown_card());
            return desk.session->shown_card()->what;
        };
        std::set<std::string> camps, creatures;
        for (std::size_t index = 0; index < world.camps().size() && camps.size() < 3; ++index) {
            const auto &camp = world.camps()[index];
            const auto parts = evo::camp_parts(world, evo::CampLook::standing);
            const auto part = std::ranges::find(parts, index, &evo::CampPart::camp);
            REQUIRE(part != parts.end());
            desk.look_at(camp.center, 50);
            const auto top = desk.eye().screen(kinetra::at_height(part->center, part->rise.top() - 1e-3f));
            REQUIRE(top);
            if (!desk.open(*top, 4) || !desk.card_at(*top).starts_with("evo.camp."))
                continue;
            const auto wanted = evo::live_values(application, {0, true, static_cast<std::uint32_t>(index)});
            REQUIRE(wanted.starts_with("Camp of "));
            CHECK(told(*top).starts_with(wanted));
            camps.insert(wanted);
        }
        CHECK(camps.size() > 1);
        for (const auto &creature : world.creatures()) {
            if (creatures.size() == 3)
                break;
            const auto shape = evo::creature_shape(application, creature);
            desk.look_at(creature.position, 50);
            const auto top = desk.eye().screen(kinetra::at_height(shape.eye(), shape.rise.eye.top() - 1e-3f));
            REQUIRE(top);
            const auto card = desk.card_at(*top);
            if (!desk.open(*top, 4) || (card != "evo.object.grazer" && card != "evo.object.hunter") ||
                std::ranges::any_of(world.creatures(), [&](const evo::Creature &other) {
                    return other.id != creature.id &&
                           kinetra::distance(other.position, creature.position) < 3;
                }))
                continue;
            const auto wanted = evo::live_values(application, {0, false, creature.id});
            CHECK(told(*top).starts_with(wanted));
            creatures.insert(wanted);
        }
        CHECK(creatures.size() > 1);
    }
}

TEST_CASE("the wheel, a pinch, a press on the map and the next group move the camera alike in every view") {
    std::vector<std::vector<Camera2D>> stops;
    for (const auto &[name, view] : scene_views) {
        CAPTURE(name);
        auto &passed = stops.emplace_back();
        {
            Desk desk(region(evo::Region::meadow), view);
            const auto stop = [&] { passed.push_back(desk.camera); };
            desk.application().clear_selection();
            stop();
            desk.input.move_to({900, 250}).scroll(2);
            desk.run(1);
            stop();
            desk.input.scroll(-3);
            desk.run(1);
            stop();
            const auto map = evo::map_layout(desk.application(), evo::theme(), desktop);
            REQUIRE(map);
            REQUIRE_FALSE(map->folded);
            for (const Vec2 share : {Vec2{.2f, .3f}, Vec2{.8f, .6f}}) {
                desk.input
                    .move_to(map->map.corner + Vec2{map->map.size.x * share.x, map->map.size.y * share.y})
                    .click();
                desk.run(2);
                CHECK(desk.camera.position != passed.back().position);
                CHECK_FALSE(desk.chosen());
                stop();
            }
            desk.input.tap(Key::g);
            desk.run(2);
            stop();
        }
        {
            Desk desk(region(evo::Region::meadow), view, phone);
            desk.application().clear_selection();
            desk.input.touch_down(1, {150, 300}).touch_down(2, {250, 400});
            desk.run(1);
            desk.input.touch_move(1, {110, 260}).touch_move(2, {290, 440});
            desk.run(1);
            passed.push_back(desk.camera);
            desk.input.touch_up(1).touch_up(2);
            desk.run(2);
            passed.push_back(desk.camera);
            CHECK(desk.hand.empty());
            CHECK_FALSE(desk.chosen());
        }
    }
    for (std::size_t view = 1; view < stops.size(); ++view) {
        REQUIRE(stops[view].size() == stops[0].size());
        for (std::size_t stop = 0; stop < stops[0].size(); ++stop) {
            CAPTURE(view);
            CAPTURE(stop);
            CHECK(stops[view][stop].position == stops[0][stop].position);
            CHECK(stops[view][stop].pixels_per_unit == stops[0][stop].pixels_per_unit);
        }
    }
    CHECK(stops[0][1].pixels_per_unit > stops[0][0].pixels_per_unit);
    CHECK(stops[0][2].pixels_per_unit < stops[0][1].pixels_per_unit);
}

TEST_CASE(
    "a click on bare floor or on a rock or wall lets the chosen creature go, and a drag keeps it chosen") {
    for (const auto &[name, view] : scene_views) {
        CAPTURE(name);
        const bool flat = view.mode == kinetra::ViewMode::flat;
        for (const bool stone : {false, true}) {
            if (stone && flat)
                continue;
            CAPTURE(stone);
            Desk desk(stone ? crowded_maze() : meadow(), view);
            const auto &world = desk.world();
            const auto id = world.creatures().front().id;
            std::optional<Vec2> pixel;
            desk.look_at(stone ? Vec2{} : world.creatures().front().position, stone ? 20.f : 24.f);
            const auto camera = desk.camera;
            desk.application().follow(id);
            desk.run(1);
            desk.camera = camera;
            const auto drawn = drawn_in(desk);
            for (float y = 100; y < desktop.y - 160 && !pixel; y += 9)
                for (float x = 60; x < desktop.x - 60 && !pixel; x += 9) {
                    const auto nearest = drawn.picker.nearest(desk.eye(), {x, y});
                    const bool creature_beside =
                        desk.application().creature_near(desk.eye().ground({x, y})).has_value();
                    const bool wanted = stone ? nearest && creature_beside &&
                                                    (drawn.cards[*nearest] == "evo.object.rock" ||
                                                     drawn.cards[*nearest] == "evo.object.wall")
                                              : !nearest && !creature_beside;
                    if (wanted && desk.open({x, y}, 10))
                        pixel = Vec2{x, y};
                }
            REQUIRE(pixel);
            REQUIRE(desk.chosen() == id);
            desk.input.move_to(*pixel).click();
            desk.run(1);
            CHECK_FALSE(desk.chosen());
        }
        Desk desk(meadow(), view);
        const auto id = desk.world().creatures().front().id;
        desk.look_at(desk.world().creatures().front().position, 24);
        desk.application().follow(id);
        desk.run(1);
        const Vec2 start{640, 560}, end{700, 480};
        desk.input.move_to(start).press_button(kinetra::MouseButton::left);
        desk.run(1);
        const Vec2 grabbed = desk.eye().ground(start);
        desk.input.move_to(end);
        desk.run(1);
        desk.input.release_button(kinetra::MouseButton::left);
        desk.run(3);
        CHECK(desk.chosen() == id);
        CHECK(kinetra::distance(desk.eye().ground(end), grabbed) < .1f);
    }
}

TEST_CASE("halfway a switch a click still chooses the creature that is drawn under it, and feeds it where it "
          "stands") {
    Switched desk(meadow(), {});
    const auto creatures = desk.world().creatures();
    int asked = 0;
    for (const auto mode :
         {kinetra::ViewMode::angled, kinetra::ViewMode::perspective, kinetra::ViewMode::flat}) {
        desk.tab();
        REQUIRE(desk.mode() == mode);
        for (std::size_t turn = 0; !desk.memory->view_switch.settled(); ++turn) {
            const auto &creature = creatures[turn % creatures.size()];
            desk.look_at(creature.position + Vec2{0, -5}, 30);
            if (desk.memory->view_switch.settled())
                break;
            const auto shape = evo::creature_shape(desk.application(), creature);
            const auto top = desk.eye().screen(kinetra::at_height(shape.eye(), shape.rise.eye.top() - 1e-3f));
            REQUIRE(top);
            const auto drawn = drawn_in(desk);
            const auto nearest = drawn.picker.nearest(desk.eye(), *top);
            if (!desk.open(*top, 10) || !nearest || drawn.creatures[*nearest] != creature.id)
                continue;
            desk.hand.clear();
            desk.input.move_to(*top).click();
            desk.run(1);
            CHECK(desk.chosen() == creature.id);
            desk.application().clear_selection();
            ++asked;
            if (desk.application().charges().left(evo::HandTool::food) == 0)
                continue;
            const Camera2D camera = desk.camera;
            desk.feed();
            CHECK(camera.position == desk.camera.position);
            REQUIRE(desk.hand.size() == 1);
            CHECK(kinetra::distance(landed(desk.hand.front()), desk.application().drawn(creature).position) <
                  .01f);
        }
        desk.settle();
    }
    CHECK(asked > 6);
}

TEST_CASE("in LAB on a phone the statistics make room for a creature that is chosen by its drawn top") {
    for (const auto &[name, view] : scene_views) {
        CAPTURE(name);
        Desk desk(meadow(), view, phone);
        auto &application = desk.application();
        application.set_view(evo::View::lab);
        desk.input.touch_tap(8, {4, 420});
        desk.run(3);
        application.clear_selection();
        application.statistics = true;
        desk.run(2);
        REQUIRE(application.statistics);
        bool chosen = false;
        for (const auto &creature : desk.world().creatures()) {
            desk.look_at(creature.position + Vec2{0, -2}, 40);
            const auto shape = evo::creature_shape(application, creature);
            const auto top = desk.eye().screen(kinetra::at_height(shape.eye(), shape.rise.eye.top() - 1e-3f));
            REQUIRE(top);
            if (!desk.open(*top, 20))
                continue;
            desk.input.touch_down(1, *top);
            desk.run(2);
            desk.input.touch_up(1);
            desk.run(2);
            CHECK(desk.chosen() == creature.id);
            chosen = true;
            break;
        }
        REQUIRE(chosen);
        CHECK_FALSE(application.statistics);
    }
}

TEST_CASE("VIEW is still in the settings panel after MY DATA got new rows, and still sets the view") {
    auto memory = std::make_shared<kinetra_lab::GuideMemory>();
    std::string info = "MAY CLEAR";
    memory->data_rows = [&] { return std::vector<kinetra::ActionRow>{{"THIS BROWSER", [] {}, info}}; };
    auto session = evo::create_session(meadow(), memory, evo::stored_open_world_hunter());
    session->application().time().set_paused(true);
    Camera2D camera;
    camera.viewport = desktop;
    SyntheticInput input;
    const auto run = [&](int frames) {
        for (int frame = 0; frame < frames; ++frame)
            session->advance(frame_seconds, input.next_frame(), camera);
    };
    run(2);
    info = "KEEPS IT";
    input.tap(Key::control);
    run(2);
    REQUIRE(kinetra_lab::testing::rect_of(*session, "evo.settings.view"));
    input.tap(Key::down);
    run(1);
    input.tap(Key::right);
    run(1);
    CHECK(memory->chosen_view->mode == kinetra::ViewMode::angled);
    input.tap(Key::pad_right);
    run(1);
    CHECK(memory->chosen_view->mode == kinetra::ViewMode::perspective);
    input.tap(Key::tab);
    run(1);
    CHECK(memory->chosen_view->mode == kinetra::ViewMode::flat);
}
