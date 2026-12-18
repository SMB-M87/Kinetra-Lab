// Tests for the Evo presentation, read back from a real OpenGL context: the meadow's parts
// in their colors, and a click that selects a creature and opens its brain. The checks share
// one Runtime, because only one may exist at a time. CTest labels the suite `graphics`.
#include "evo/application.h"
#include "evo/configuration.h"
#include "evo/graduates.h"
#include "evo/open_world.h"
#include "evo/presentation/presentation.h"
#include "evo/presentation/recording.h"
#include "evo/presentation/session.h"
#include "test_worlds.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/hud_text.h>
#include <kinetra/runtime/overlay_style.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/runtime/sound.h>
#include <kinetra/runtime/ui/draw.h>
#include <kinetra/view/synthetic_input.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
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
    application.time().set_paused(true);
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
        CHECK(application.camera_locked());
        CHECK(lit_pixels(runtime, panel_low, panel_high) > before + 2000);
        const auto brain = evo::brain_panel(runtime.camera.viewport);
        input.move_to(brain.camera_button.center()).click();
        frame();
        CHECK_FALSE(application.camera_locked());
        REQUIRE(application.selected() != nullptr);
        CHECK(application.selected()->id == target->id);
        CHECK(session->status().find("paused") != std::string::npos);
        CHECK(session->title() == "Evo");
    }
}

TEST_CASE("the brain panel marks a mind's slow unit with its time constant") {
    kinetra::Runtime runtime("Evo minds", 1280, 800);
    runtime.reader().read_back(true);
    // A mind whose first unit holds what it felt for about seventeen decisions; the second is fast.
    auto genes = evo::Brain{}.as(evo::BrainKind::mind).genome();
    genes[evo::mind::times] = 0.5f;
    auto settings = evo::testing::bare(1, 0);
    settings.brain_kind = evo::BrainKind::mind;
    const std::vector<evo::Founder> founders{{evo::Brain(evo::BrainKind::mind, genes), 0}};
    auto session = evo::create_session(4, founders, settings);
    auto &application = session->application();
    application.statistics = false;
    application.time().set_paused(true);
    kinetra::SyntheticInput input;
    const auto frame = [&] {
        REQUIRE(runtime.poll(false));
        session->advance(0, input.next_frame(), runtime.camera);
        session->render(runtime);
    };
    frame();
    input.move_to(runtime.camera.world_to_screen(application.world().creatures().front().position)).click();
    frame();
    REQUIRE(application.selected() != nullptr);
    const auto marked = [&](std::size_t unit) {
        const auto center = evo::brain_unit(runtime.camera.viewport, unit);
        const auto &frame_pixels = runtime.reader().frame();
        const float scale = static_cast<float>(frame_pixels.width) / runtime.camera.viewport.x;
        int count = 0;
        for (int y = static_cast<int>((center.y - 9) * scale); y < static_cast<int>((center.y + 9) * scale);
             ++y)
            for (int x = static_cast<int>((center.x - 9) * scale);
                 x < static_cast<int>((center.x + 9) * scale); ++x)
                count += is_color(frame_pixels.pixel(x, y), evo::slow_unit_color);
        return count;
    };
    CHECK(marked(0) > 10);
    CHECK(marked(1) == 0);
}

TEST_CASE("the brain panel draws a line to the object a mind attends to most, and lists its slots") {
    kinetra::Runtime runtime("Evo attention", 1280, 800);
    runtime.reader().read_back(true);
    // A converted mind alone in a meadow full of food: the nearest food is its one object and
    // has all its attention, so the line is seven pixels wide.
    auto settings = evo::testing::bare(1, 0);
    settings.brain_kind = evo::BrainKind::mind;
    settings.food_at_start = 300;
    const std::vector<evo::Founder> founders{{evo::Brain{}, 0}};
    auto session = evo::create_session(4, founders, settings);
    auto &application = session->application();
    application.statistics = false;
    application.time().set_paused(true);
    kinetra::SyntheticInput input;
    const auto frame = [&] {
        REQUIRE(runtime.poll(false));
        session->advance(0, input.next_frame(), runtime.camera);
        session->render(runtime);
    };
    frame();
    const auto &creature = application.world().creatures().front();
    input.move_to(runtime.camera.world_to_screen(creature.position)).click();
    frame();
    REQUIRE(application.selected() != nullptr);
    evo::Objects objects;
    application.world().senses_of(creature, nullptr, &objects);
    REQUIRE(objects[0][evo::objects::food] == 1);
    REQUIRE_FALSE(evo::filled(objects[1]));
    const auto food = application.world().attractor_of(creature);
    REQUIRE(food);
    const auto &pixels = runtime.reader().frame();
    const float scale = static_cast<float>(pixels.width) / runtime.camera.viewport.x;
    const auto count_in = [&](kinetra::Vec2 center, float half) {
        int count = 0;
        for (int y = static_cast<int>((center.y - half) * scale);
             y < static_cast<int>((center.y + half) * scale); ++y)
            for (int x = static_cast<int>((center.x - half) * scale);
                 x < static_cast<int>((center.x + half) * scale); ++x)
                count += is_color(pixels.pixel(x, y), evo::attention_color);
        return count;
    };
    // Halfway along the line, a square of eight pixels lies mostly on it.
    const auto middle = runtime.camera.world_to_screen((creature.position + *food) * 0.5f);
    CHECK(count_in(middle, 4) > 20);
    // The list's first row, the food, is in the attention color; nothing else is.
    const auto box = evo::attention_panel(runtime.camera.viewport);
    CHECK(count_in({box.min.x + 190, box.min.y + 27}, 4) > 20);
    CHECK(count_in({box.min.x + 190, box.min.y + 27 + 13}, 4) == 0);
}

TEST_CASE("the brain panel flashes a mind's surprise with reward on: green when better than expected") {
    kinetra::Runtime runtime("Evo reward", 1280, 800);
    runtime.reader().read_back(true);
    // A converted mind alone in a meadow full of food, rewarded for what it eats: at its first
    // decision after a meal it did better than its critic, still near zero, expected.
    auto settings = evo::testing::bare(1, 0);
    settings.brain_kind = evo::BrainKind::mind;
    settings.reward_rate = 0.05f;
    settings.food_at_start = 300;
    settings.breed_energy = settings.energy_limit = 1e9f;
    evo::World world(settings, 4, std::vector<evo::Founder>{{evo::testing::chaser(), 0}});
    for (int tick = 0; tick < 6000 && world.creatures().front().mind.surprise < 0.5f; ++tick)
        world.tick();
    const float surprise = world.creatures().front().mind.surprise;
    REQUIRE(surprise >= 0.5f);
    std::stringstream file;
    world.store(file);
    auto session = evo::create_session(evo::World::restored(file, settings));
    auto &application = session->application();
    application.statistics = false;
    application.time().set_paused(true);
    kinetra::SyntheticInput input;
    const auto frame = [&] {
        REQUIRE(runtime.poll(false));
        session->advance(0, input.next_frame(), runtime.camera);
        session->render(runtime);
    };
    frame();
    const auto &creature = application.world().creatures().front();
    REQUIRE(creature.mind.surprise == surprise);
    input.move_to(runtime.camera.world_to_screen(creature.position)).click();
    frame();
    REQUIRE(application.selected() != nullptr);
    // The panel's left edge, below its header, is the flash's frame, as bright as the surprise.
    const auto panel = evo::brain_panel(runtime.camera.viewport).bounds;
    const auto &pixels = runtime.reader().frame();
    const float scale = static_cast<float>(pixels.width) / runtime.camera.viewport.x;
    const float share = std::min(1.f, surprise);
    int better = 0, worse = 0;
    for (int y = static_cast<int>((panel.min.y + 100) * scale);
         y < static_cast<int>((panel.min.y + 300) * scale); ++y)
        for (int x = static_cast<int>(panel.min.x * scale); x < static_cast<int>((panel.min.x + 3) * scale);
             ++x) {
            better += is_color(pixels.pixel(x, y), evo::surprise_better_color, share);
            worse += is_color(pixels.pixel(x, y), evo::surprise_worse_color, share);
        }
    CHECK(better > 300);
    CHECK(worse == 0);
}

TEST_CASE("under calm mode a camp's fire burns steady and the surprise frame holds its full color") {
    // With flashes, the flame takes two sizes in turn, a tenth of a second (six ticks) each.
    CHECK(evo::flame_flicker(0, true) == 1.f);
    CHECK(evo::flame_flicker(6, true) < 1.f);
    CHECK(evo::flame_flicker(12, true) == 1.f);
    for (std::uint64_t ticks = 0; ticks < 24; ++ticks)
        CHECK(evo::flame_flicker(ticks, false) == 1.f);
    // With flashes, the frame is as bright as the error up to one; calm, it is the sign's color.
    const auto same = [](kinetra::Color a, kinetra::Color b) {
        return a.r == b.r && a.g == b.g && a.b == b.b;
    };
    const auto dim = evo::surprise_color(0.25f, true);
    CHECK(dim.g == doctest::Approx(evo::surprise_better_color.g * 0.25f));
    CHECK(same(evo::surprise_color(0.25f, false), evo::surprise_better_color));
    CHECK(same(evo::surprise_color(-0.1f, false), evo::surprise_worse_color));
    CHECK(same(evo::surprise_color(-3.f, true), evo::surprise_worse_color));
}

TEST_CASE("at speed a creature leaves a trail from where the frame found it (#627)") {
    kinetra::Runtime runtime("Evo trails", 1280, 800);
    runtime.reader().read_back(true);
    auto session = evo::create_session(3, wanderers(1));
    auto &application = session->application();
    application.statistics = false;
    kinetra::SyntheticInput input;
    REQUIRE(runtime.poll(false));
    session->advance(0, input.next_frame(), runtime.camera);
    // A frame at sixty times real time: a simulated second.
    application.ups = 60 * evo::Application::real_time_ups;
    REQUIRE(runtime.poll(false));
    session->advance(1.0 / 60, input.next_frame(), runtime.camera);
    session->render(runtime);
    const auto &world = application.world();
    const evo::Creature *farthest = nullptr;
    float length = 0;
    for (const auto &creature : world.creatures())
        if (const auto start = application.trail_start(creature.id);
            start && kinetra::distance(*start, creature.position) > length) {
            length = kinetra::distance(*start, creature.position);
            farthest = &creature;
        }
    REQUIRE(farthest);
    REQUIRE(length > 2);
    // Along the trail, in the tribe's color dimmed; another creature or food may lie on a point.
    const auto start = *application.trail_start(farthest->id);
    int trailed = 0;
    for (const float along : {0.3f, 0.4f, 0.5f, 0.6f, 0.7f})
        trailed += is_color(pixel_at(runtime, start + (farthest->position - start) * along),
                            evo::tribe_color(farthest->tribe), 0.45f);
    CHECK(trailed >= 3);
}

TEST_CASE("selecting a caller shows its listener and where it moves") {
    kinetra::Runtime runtime("Evo calls", 1280, 800);
    runtime.reader().read_back(true);
    auto rules = evo::testing::bare(3, 0);
    rules.sense.hearing_radii = 100;
    evo::Genome loud{}, forward{};
    loud.back() = 4;
    forward[(evo::senses::count + 1) * evo::hidden_count + evo::hidden_count] = 4;
    const std::array founders{evo::Founder{evo::Brain(loud), 0}, evo::Founder{evo::Brain(forward), 1},
                              evo::Founder{evo::Brain{}, 2, evo::Role::grazer, evo::Handicap::deaf}};
    evo::World world(rules, 4, founders);
    evo::testing::run(world, 12);
    auto session = evo::create_session(std::move(world));
    auto &application = session->application();
    application.time().set_paused(true);
    application.statistics = false;
    const auto creatures = application.world().creatures();
    REQUIRE(creatures.size() == 3);
    const auto &caller = creatures[0], &listener = creatures[1], &deaf = creatures[2];
    REQUIRE(listener.heard_from == caller.id);
    REQUIRE_FALSE(deaf.heard_from.has_value());
    REQUIRE(listener.velocity != Vec2{});

    kinetra::SyntheticInput input;
    const auto frame = [&] {
        REQUIRE(runtime.poll(false));
        session->advance(0, input.next_frame(), runtime.camera);
        runtime.camera.position = {};
        runtime.camera.pixels_per_unit = 20;
        session->render(runtime);
    };
    const auto link = (caller.position + listener.position) * 0.5f;
    const auto ignored = (caller.position + deaf.position) * 0.5f;
    const auto motion =
        listener.position + kinetra::normalized(listener.velocity) * (2.5f * rules.creature_radius);
    constexpr kinetra::Color signal{0.80f, 0.95f, 1.00f};
    frame();
    CHECK_FALSE(is_color(pixel_at(runtime, link), signal, 0.6f));
    CHECK_FALSE(is_color(pixel_at(runtime, motion), signal));

    input.move_to(runtime.camera.world_to_screen(caller.position)).click();
    frame();
    REQUIRE(application.selected() != nullptr);
    CHECK(application.selected()->id == caller.id);
    CHECK(is_color(pixel_at(runtime, link), signal, 0.6f));
    CHECK(is_color(pixel_at(runtime, motion), signal));
    CHECK_FALSE(is_color(pixel_at(runtime, ignored), signal, 0.6f));
}

TEST_CASE("the brain panel names a followed creature and Escape cancels the draft") {
    kinetra::Runtime runtime("Evo names", 1280, 800);
    runtime.reader().read_back(true);
    const std::vector<evo::Founder> founders{{evo::Brain{}, 0}};
    auto session = evo::create_session(4, founders, evo::testing::bare(1, 0));
    auto &application = session->application();
    application.statistics = false;
    kinetra::SyntheticInput input;
    const auto frame = [&](double elapsed = 0) {
        REQUIRE(runtime.poll(false));
        session->advance(elapsed, input.next_frame(), runtime.camera);
        session->render(runtime);
    };
    frame();
    const auto target = application.world().creatures().front().position;
    input.move_to(runtime.camera.world_to_screen(target)).click();
    frame();
    REQUIRE(application.selected() != nullptr);
    REQUIRE(application.camera_locked());
    const auto tag = runtime.camera.world_to_screen(target);
    const auto low = tag + Vec2{7, -23}, high = tag + Vec2{68, -11};
    const int before = lit_pixels(runtime, low, high);
    const auto name_button = evo::brain_panel(runtime.camera.viewport).name_button.center();

    input.move_to(name_button).click();
    frame();
    CHECK_FALSE(session->close_on_escape());
    CHECK(application.time().paused());
    input.tap(kinetra::Key::w).type("Nova-8X");
    frame(0.5);
    input.tap(kinetra::Key::backspace);
    frame();
    CHECK(application.world().ticks() == 0);
    CHECK(runtime.camera.position == target);
    input.tap(kinetra::Key::enter);
    frame();
    CHECK_FALSE(application.time().paused());
    CHECK(application.selected_name() == "Nova-8");
    CHECK(lit_pixels(runtime, low, high) > before);

    input.move_to(name_button).click();
    frame();
    input.type(" later").tap(kinetra::Key::escape);
    frame();
    CHECK(session->close_on_escape());
    CHECK_FALSE(application.time().paused());
    CHECK(application.selected_name() == "Nova-8");
}

TEST_CASE("one line names whose line it is from its first frame: the title and the chronicle (#1050)") {
    evo::Application application(1, evo::graduate_founders(evo::stored_schools()), evo::one_line_settings());
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    // Before the line is taken up the title is the world's label; from the first frame, the line's.
    CHECK(evo::habitat_title_text(application) == "ONE LINE");
    application.advance(0, {}, camera);
    CHECK(evo::habitat_title_text(application) == "YARA'S LINE");
    // A line of the chronicle, such as the night's "died out in the night", is told of the line.
    CHECK(evo::feed_origin(application, 0) + " died out in the night" == "Yara's line died out in the night");
    // Other worlds keep their label and their tribes' names.
    evo::Application meadow(1, evo::graduate_founders(evo::stored_schools()), evo::WorldSettings{});
    meadow.advance(0, {}, camera);
    CHECK(evo::habitat_title_text(meadow) == "MEADOW");
    CHECK(evo::feed_origin(meadow, 0) == evo::tribe_origin(meadow.world(), 0));
}

TEST_CASE("while one line is followed, the hidden brain panel's area belongs to the world") {
    kinetra::Runtime runtime("Evo line", 1280, 800);
    const auto open = [&] {
        return evo::create_session(1, evo::graduate_founders(evo::stored_schools()),
                                   evo::one_line_settings());
    };
    kinetra::SyntheticInput input;
    const auto frame = [&](evo::Session &session) {
        REQUIRE(runtime.poll(false));
        session.advance(0, input.next_frame(), runtime.camera);
        session.render(runtime);
    };
    const auto panel = evo::brain_panel(runtime.camera.viewport);

    SUBCASE("the name button's place opens no name draft: the click hands the camera over") {
        auto session = open();
        auto &application = session->application();
        frame(*session);
        REQUIRE(application.following_line());
        REQUIRE(application.chosen() == nullptr);
        input.move_to(panel.name_button.center()).click();
        frame(*session);
        CHECK(session->close_on_escape());
        CHECK_FALSE(application.time().paused());
        CHECK_FALSE(application.following_line());
        CHECK(application.selected() == nullptr);
    }
    SUBCASE("the camera button's place selects on the world instead of toggling the lock") {
        auto session = open();
        auto &application = session->application();
        frame(*session);
        REQUIRE(application.camera_locked());
        input.move_to(panel.camera_button.center()).click();
        frame(*session);
        CHECK_FALSE(application.following_line());
        CHECK(application.selected() == nullptr);
        CHECK_FALSE(application.camera_locked());
    }
    SUBCASE("once a click chose the founder, its panel takes the pointer again") {
        auto session = open();
        auto &application = session->application();
        frame(*session);
        const auto ada = application.selected()->position;
        input.move_to(runtime.camera.world_to_screen(ada)).click();
        frame(*session);
        REQUIRE(application.chosen() != nullptr);
        input.move_to(panel.name_button.center()).click();
        frame(*session);
        CHECK_FALSE(session->close_on_escape());
        CHECK(application.time().paused());
    }
}

TEST_CASE("a session of a restored world draws that world where it stands") {
    kinetra::Runtime runtime("Evo presentation", 1280, 800);
    runtime.reader().read_back(true);
    evo::World world(evo::WorldSettings{}, 3, wanderers(1));
    for (int tick = 0; tick < 240; ++tick)
        world.tick();
    std::stringstream file;
    world.store(file);
    auto session = evo::create_session(evo::World::restored(file, {}));
    auto &application = session->application();
    application.time().set_paused(true);
    application.statistics = false;
    kinetra::SyntheticInput input;
    REQUIRE(runtime.poll(false));
    session->advance(0, input.next_frame(), runtime.camera);
    session->render(runtime);
    CHECK(application.world().ticks() == 240);
    REQUIRE(application.world().creatures().size() == world.creatures().size());
    // A creature is drawn where the stored world left it, in its tribe's color.
    const auto &creature = application.world().creatures()[0];
    CHECK(creature.position == world.creatures()[0].position);
    const auto body =
        pixel_at(runtime, creature.position -
                              creature.facing * (application.world().settings().creature_radius * 0.6f));
    CHECK(body[0] + body[1] + body[2] > 60);
}

TEST_CASE("the open world paints new ground and its optional terrain debug layer") {
    kinetra::Runtime runtime("Evo open world", 1000, 800);
    runtime.reader().read_back(true);
    auto settings = evo::testing::bare(0, 0);
    settings.habitat = evo::Habitat::open;
    auto session = evo::create_session(3, {}, settings);
    auto &application = session->application();
    application.time().set_paused(true);
    application.statistics = false;
    kinetra::SyntheticInput input;
    const auto frame = [&](double elapsed) {
        REQUIRE(runtime.poll(false));
        session->advance(elapsed, input.next_frame(), runtime.camera);
        session->render(runtime);
    };
    frame(0);
    input.press(kinetra::Key::d);
    for (int step = 0; step < 16; ++step)
        session->advance(0.1, input.next_frame(), runtime.camera);
    input.release(kinetra::Key::d);
    frame(0);
    const auto center = runtime.camera.position;
    CHECK(center.x > application.world().bounds().max.x);
    CHECK(pixel_at(runtime, center)[1] > 24);
    const Vec2 low{20, 20}, high{980, 780};
    const int plain = lit_pixels(runtime, low, high);
    application.debug = true;
    application.layers.terrain = true;
    frame(0);
    CHECK(lit_pixels(runtime, low, high) > plain + 300);
}

TEST_CASE("the rift draws its gate, then fits and paints the new biome") {
    kinetra::Runtime runtime("Evo rift", 1000, 800);
    runtime.reader().read_back(true);
    evo::WorldSettings settings;
    settings.habitat = evo::Habitat::rift;
    settings.half_extents = {12, 10};
    settings.rocks = settings.food_at_start = settings.rescue_below = 0;
    settings.founders = 96;
    settings.mutate_founders = false;
    settings.food_per_second = settings.rest_cost = settings.speed_cost = 0;
    evo::Genome genome{};
    genome[(evo::senses::count + 1) * evo::hidden_count + evo::hidden_count] = 4;
    auto session = evo::create_session(7, {{evo::Brain(genome), 0}}, settings);
    auto &application = session->application();
    application.statistics = false;
    kinetra::SyntheticInput input;
    REQUIRE(runtime.poll(false));
    session->advance(0, input.next_frame(), runtime.camera);
    session->render(runtime);

    REQUIRE(application.world().rift_gate());
    const auto old_zoom = runtime.camera.pixels_per_unit;
    CHECK(is_color(pixel_at(runtime, application.world().rift_gate()->center()), {.78f, .54f, .99f}, .4f));
    for (int step = 0; step < 20 && application.world().rift_gate(); ++step)
        application.advance(1, {}, runtime.camera);
    REQUIRE(application.world().beyond_rift());
    CHECK(runtime.camera.pixels_per_unit < old_zoom);
    CHECK(runtime.camera.position.x == application.world().bounds().center().x);
    session->render(runtime);
    const auto sample = application.world().beyond_rift()->max - Vec2{2, 2};
    CHECK(is_color(pixel_at(runtime, sample), {.19f, .10f, .25f}));
}

TEST_CASE("tool mode draws loose stones and marks both work sites") {
    kinetra::Runtime runtime("Evo tools", 1280, 800);
    runtime.reader().read_back(true);
    evo::WorldSettings settings;
    settings.habitat = evo::Habitat::rift;
    settings.tools = true;
    settings.founders = settings.food_at_start = settings.rescue_below = settings.rocks = 0;
    auto session = evo::create_session(7, {}, settings);
    auto &application = session->application();
    application.time().set_paused(true);
    application.statistics = false;
    kinetra::SyntheticInput input;
    REQUIRE(runtime.poll(false));
    session->advance(0, input.next_frame(), runtime.camera);
    session->render(runtime);

    const auto &world = application.world();
    REQUIRE(!world.stones().empty());
    CHECK(is_color(pixel_at(runtime, world.stones().front()), {.94f, .71f, .36f}));
    const auto sites = world.work_sites();
    REQUIRE(sites);
    for (const auto site : *sites) {
        const auto center = runtime.camera.world_to_screen(site);
        const auto reach = settings.creature_radius * runtime.camera.pixels_per_unit * 1.4f;
        const Vec2 extent{reach, reach};
        CHECK(lit_pixels(runtime, center - extent, center + extent) > 20);
    }
}

TEST_CASE("the maze draws an interior wall and leaves its passage open") {
    kinetra::Runtime runtime("Evo maze", 1280, 800);
    runtime.reader().read_back(true);
    evo::WorldSettings settings;
    settings.habitat = evo::Habitat::maze;
    settings.founders = settings.food_at_start = settings.rescue_below = 0;
    auto session = evo::create_session(3, {}, settings);
    auto &application = session->application();
    application.time().set_paused(true);
    application.statistics = false;
    kinetra::SyntheticInput input;
    REQUIRE(runtime.poll(false));
    session->advance(0, input.next_frame(), runtime.camera);
    session->render(runtime);
    const auto walls = application.world().walls();
    REQUIRE(!walls.empty());
    const auto first = walls.front();
    const Vec2 passage{first.center().x, (first.max.y + settings.half_extents.y) / 2};
    CHECK(is_color(pixel_at(runtime, first.center()), {0.30f, 0.31f, 0.34f}));
    CHECK(is_color(pixel_at(runtime, passage), {0.07f, 0.11f, 0.08f}));
}

TEST_CASE("a patch shows as richer ground under its food") {
    kinetra::Runtime runtime("Evo patches", 1280, 800);
    runtime.reader().read_back(true);
    evo::WorldSettings settings;
    settings.founders = settings.food_at_start = settings.rescue_below = settings.rocks = 0;
    settings.food_patches = 2;
    auto session = evo::create_session(3, {}, settings);
    auto &application = session->application();
    application.time().set_paused(true);
    application.statistics = false;
    kinetra::SyntheticInput input;
    REQUIRE(runtime.poll(false));
    session->advance(0, input.next_frame(), runtime.camera);
    session->render(runtime);
    const auto patches = application.world().patches();
    REQUIRE(patches.size() == 2);
    for (const auto &patch : patches) {
        CHECK(is_color(pixel_at(runtime, patch.center), {0.11f, 0.20f, 0.11f}));
        // Toward the middle of the meadow: still the patch just inside its edge, and the
        // floor again just outside it, unless the other patch lies there.
        const auto inward = kinetra::normalized(-patch.center) * settings.patch_radius;
        REQUIRE(inward != Vec2{});
        CHECK(is_color(pixel_at(runtime, patch.center + inward * 0.9f), {0.11f, 0.20f, 0.11f}));
        const auto outside = patch.center + inward * 1.1f;
        const bool in_other = std::ranges::any_of(patches, [&](const evo::Patch &other) {
            return kinetra::distance(outside, other.center) <= settings.patch_radius;
        });
        if (!in_other)
            CHECK(is_color(pixel_at(runtime, outside), {0.07f, 0.11f, 0.08f}));
    }
}

TEST_CASE("under flow the plants show as a green layer that the night darkens (#653)") {
    kinetra::Runtime runtime("Evo plants", 1280, 800);
    runtime.reader().read_back(true);
    evo::WorldSettings settings;
    settings.ecology = evo::Ecology::flow;
    settings.founders = settings.food_at_start = settings.rescue_below = settings.rocks = 0;
    settings.flow.fruit_rate = 0;
    // A day of four seconds: noon at the first second, midnight at the third.
    settings.flow.day_seconds = 4;
    const auto drawn = [&](int ticks) {
        evo::World world(settings, 3, {});
        for (int tick = 0; tick < ticks; ++tick)
            world.tick();
        auto session = evo::create_session(std::move(world));
        session->application().time().set_paused(true);
        session->application().statistics = false;
        kinetra::SyntheticInput input;
        REQUIRE(runtime.poll(false));
        session->advance(0, input.next_frame(), runtime.camera);
        session->render(runtime);
        // A cell's center, where nothing lies on it.
        return pixel_at(runtime, {1, 1});
    };
    const auto noon = drawn(60), midnight = drawn(180);
    // Plants at 14 of 20 units: green above the bare floor's {0.07, 0.11, 0.08}.
    CHECK(noon[1] > 0.2f * 255);
    CHECK(noon[1] > noon[0] + 20);
    CHECK(noon[1] > noon[2] + 20);
    // At midnight the same ground at under half its brightness at noon, still green.
    CHECK(midnight[1] < 0.5f * noon[1]);
    CHECK(midnight[1] > midnight[0]);
    CHECK(midnight[1] > 0);
}

TEST_CASE("under flow the open world draws its plants, and a working kiln's smoke pales them (#653)") {
    kinetra::Runtime runtime("Evo open plants", 1280, 800);
    runtime.reader().read_back(true);
    // One grazer that knows the ladder up to smelting, sees every loose piece and never tires
    // or dies: its camp builds a kiln, which smokes while it has stone and wood.
    auto settings = evo::testing::bare(1, 0);
    settings.habitat = evo::Habitat::open;
    settings.ecology = evo::Ecology::flow;
    settings.settling = true;
    settings.rest_cost = settings.speed_cost = 0;
    settings.lifespan = 1000;
    settings.sense.radii = 64;
    settings.material_per_second = 4;
    settings.fire_wood_seconds = 1e6f;
    settings.crafts = 5;
    settings.population_limit = 1;
    settings.metal_limit = 1000;
    const auto bit = [](evo::Craft craft) { return static_cast<std::uint8_t>(craft); };
    const auto know_how = static_cast<std::uint8_t>(bit(evo::Craft::fire) | bit(evo::Craft::building) |
                                                    bit(evo::Craft::farming) | bit(evo::Craft::wheel) |
                                                    bit(evo::Craft::smelting));
    const std::vector<evo::Founder> founders{
        {evo::testing::chaser(), 0, evo::Role::grazer, evo::Handicap::none, know_how}};
    evo::World world(settings, 1, founders);
    for (int tick = 0; tick < 60 * 900 && world.tally().smelted < 3; ++tick)
        world.tick();
    REQUIRE(world.tally().smelted >= 3);
    // Five minutes of smoke, then on to noon, when the layer shows at its brightest.
    for (int tick = 0; tick < 60 * 300 || world.plants()->star().light < 0.95f; ++tick)
        world.tick();
    REQUIRE(world.camps()[0].kiln);
    const auto center = world.camps()[0].kiln->center;
    // A cell of ground in the smoke and one beyond it, with nothing lying, walking or built on
    // them, and outside the camp's trodden ground and its fire's light, which cover the plants.
    const auto free = [&](Vec2 at) {
        const auto near = [&](Vec2 point, float reach) { return kinetra::distance(point, at) < reach; };
        const bool loose =
            std::ranges::any_of(world.food(), [&](Vec2 piece) { return near(piece, 0.5f); }) ||
            std::ranges::any_of(world.materials(),
                                [&](const evo::Loose &piece) { return near(piece.position, 0.5f); }) ||
            std::ranges::any_of(world.creatures(),
                                [&](const evo::Creature &creature) { return near(creature.position, 1); });
        const bool built = std::ranges::any_of(world.camps(), [&](const evo::Camp &other) {
            bool covered = (other.fire && near(other.center, settings.fire_glow + 0.3f)) ||
                           near(other.center, settings.camp_radius + 0.3f) ||
                           (other.field && near(other.field->center, settings.field_radius + 0.5f)) ||
                           (other.kiln && near(other.kiln->center, 1.5f));
            for (std::size_t hut = 0; hut < other.hut_count; ++hut)
                covered |= near(other.huts[hut], settings.hut_shelter + 0.3f);
            return covered;
        });
        return !loose && !built;
    };
    std::optional<Vec2> smoked, clear;
    for (const auto &block : world.plants()->blocks())
        for (std::size_t index = 0; index < block.plants.size(); ++index) {
            const auto cell = block.plants.cell(index);
            const auto at = block.plants.center(cell);
            const float away = kinetra::distance(at, center);
            if (!block.awake || block.ground.at(cell) == 0 || !free(at))
                continue;
            if (!smoked && away < settings.smoke_reach - 1)
                smoked = at;
            if (!clear && away > settings.smoke_reach + 4 && away < settings.smoke_reach + 8)
                clear = at;
        }
    REQUIRE(smoked);
    REQUIRE(clear);
    auto session = evo::create_session(std::move(world));
    session->application().time().set_paused(true);
    session->application().statistics = false;
    kinetra::SyntheticInput input;
    REQUIRE(runtime.poll(false));
    session->advance(0, input.next_frame(), runtime.camera);
    runtime.camera.position = center;
    runtime.camera.pixels_per_unit = 20;
    session->render(runtime);
    const auto pale = pixel_at(runtime, *smoked), green = pixel_at(runtime, *clear);
    // Beyond the smoke, plants: green over red and blue. In it, thinner plants on a poorer
    // soil: less green and more of the pale soil's red.
    CHECK(green[1] > green[0] + 10);
    CHECK(pale[1] + 10 < green[1]);
    CHECK(pale[0] > green[0] + 5);
}

TEST_CASE("a camp shows its trodden ground, its hearth and its fire, and the fire's light around it") {
    kinetra::Runtime runtime("Evo settling", 1280, 800);
    runtime.reader().read_back(true);
    // Three grazers that know fire, see every loose piece and never tire; the fire, once
    // lit, takes no more wood, so the pile fills and they drift off to the walls.
    auto settings = evo::testing::bare(3, 0);
    settings.settling = true;
    settings.rest_cost = settings.speed_cost = 0;
    settings.lifespan = 1000;
    settings.sense.radii = 64;
    settings.material_per_second = 4;
    settings.fire_wood_seconds = 1e6f;
    const auto fire = static_cast<std::uint8_t>(evo::Craft::fire);
    auto session = evo::create_session(
        5, {{evo::testing::chaser(), 2, evo::Role::grazer, evo::Handicap::none, fire}}, settings);
    auto &application = session->application();
    application.statistics = false;
    kinetra::SyntheticInput input;
    REQUIRE(runtime.poll(false));
    session->advance(0, input.next_frame(), runtime.camera);
    const auto &world = application.world();
    const auto clear = [&] {
        return !world.camps().empty() && world.camps()[0].fire &&
               std::ranges::none_of(world.creatures(), [&](const evo::Creature &creature) {
                   return world.lit(creature.position);
               });
    };
    for (int step = 0; step < 300 && !clear(); ++step)
        application.advance(1, {}, runtime.camera);
    REQUIRE(clear());
    session->render(runtime);

    const auto &camp = world.camps()[0];
    const float unit = settings.creature_radius;
    CHECK(is_color(pixel_at(runtime, camp.center), {1.00f, 0.90f, 0.45f}));
    CHECK(is_color(pixel_at(runtime, camp.center + Vec2{1.1f * unit, 0}), {0.72f, 0.74f, 0.78f}));
    // Around the camp: trodden ground inside it, warmer ground in the light of its fire, and
    // the meadow's floor beyond. A loose piece or the pile may cover some of the points.
    constexpr std::array<Vec2, 8> around{{{1, 0},
                                          {.707f, .707f},
                                          {0, 1},
                                          {-.707f, .707f},
                                          {-1, 0},
                                          {-.707f, -.707f},
                                          {0, -1},
                                          {.707f, -.707f}}};
    int trodden = 0, warm = 0, beyond = 0, floor = 0;
    for (const auto direction : around) {
        trodden += is_color(pixel_at(runtime, camp.center + direction * (settings.camp_radius * 0.7f)),
                            {0.13f, 0.12f, 0.09f});
        warm += is_color(pixel_at(runtime, camp.center + direction * (settings.fire_glow * 0.8f)),
                         {0.20f, 0.13f, 0.06f});
        const auto outside = camp.center + direction * (settings.fire_glow * 1.15f);
        if (std::abs(outside.x) >= settings.half_extents.x || std::abs(outside.y) >= settings.half_extents.y)
            continue;
        ++beyond;
        floor += is_color(pixel_at(runtime, outside), {0.07f, 0.11f, 0.08f});
    }
    CHECK(trodden >= 5);
    CHECK(warm >= 5);
    REQUIRE(beyond >= 2);
    CHECK(2 * floor >= beyond);
}

TEST_CASE("a village shows its huts, its field and its waiting carts") {
    kinetra::Runtime runtime("Evo village", 1280, 800);
    runtime.reader().read_back(true);
    // Three grazers that know every craft build all a camp has room for, and then die of
    // age in the same tick, half a second before the camp would be left: nobody stands in
    // the picture.
    auto settings = evo::testing::bare(3, 0);
    settings.settling = true;
    settings.rest_cost = settings.speed_cost = 0;
    settings.lifespan = 100.5f;
    settings.population_limit = 3;
    settings.sense.radii = 64;
    settings.material_per_second = 4;
    settings.fire_wood_seconds = 1e6f;
    // The ladder up to the wheel: a kiln's smoke would lie over the ground that is looked at.
    settings.crafts = 4;
    std::uint8_t all = 0;
    for (const auto craft : evo::ladder)
        all |= static_cast<std::uint8_t>(craft);
    auto session = evo::create_session(
        5, {{evo::testing::chaser(), 2, evo::Role::grazer, evo::Handicap::none, all}}, settings);
    auto &application = session->application();
    application.statistics = false;
    kinetra::SyntheticInput input;
    REQUIRE(runtime.poll(false));
    session->advance(0, input.next_frame(), runtime.camera);
    const auto &world = application.world();
    for (int step = 0; step < 60 * 101 && !world.creatures().empty(); ++step)
        application.advance(1, {}, runtime.camera);
    REQUIRE(world.creatures().empty());
    REQUIRE(world.camps().size() == 1);
    const auto &camp = world.camps()[0];
    REQUIRE(camp.hut_count == evo::hut_limit);
    REQUIRE(camp.field);
    REQUIRE(camp.carts > 0);
    session->render(runtime);

    const float unit = settings.creature_radius;
    const kinetra::Color wall{0.56f, 0.38f, 0.20f}, roof{0.36f, 0.22f, 0.11f}, soil{0.21f, 0.15f, 0.08f},
        wood{0.66f, 0.44f, 0.24f}, wheel{0.20f, 0.15f, 0.10f}, trodden{0.13f, 0.12f, 0.09f};
    for (const auto hut : camp.huts) {
        // The roof over the upper part of the wall, and trodden ground in the hut's shelter.
        CHECK(is_color(pixel_at(runtime, hut + Vec2{0, 0.7f * unit}), roof));
        CHECK(is_color(pixel_at(runtime, hut + Vec2{0, -0.8f * unit}), wall));
        CHECK(is_color(pixel_at(runtime, hut + Vec2{0, -0.9f * settings.hut_shelter}), trodden));
    }
    // Tilled soil; a piece of food or a sprout may cover some of the points.
    constexpr std::array<Vec2, 8> around{{{1, 0},
                                          {.707f, .707f},
                                          {0, 1},
                                          {-.707f, .707f},
                                          {-1, 0},
                                          {-.707f, -.707f},
                                          {0, -1},
                                          {.707f, -.707f}}};
    int tilled = 0;
    for (const auto direction : around)
        tilled += is_color(pixel_at(runtime, camp.field->center + direction * (settings.field_radius * 0.5f)),
                           soil);
    CHECK(tilled >= 5);
    // The first waiting cart: its bed between its two wheels.
    const auto cart = camp.center + Vec2{settings.camp_radius * 0.6f, settings.camp_radius * 0.55f};
    CHECK(is_color(pixel_at(runtime, cart), wood));
    CHECK(is_color(pixel_at(runtime, cart + Vec2{0, 0.5f * unit}), wheel));
    CHECK(is_color(pixel_at(runtime, cart - Vec2{0, 0.5f * unit}), wheel));
}

TEST_CASE("a camp with industry shows its kiln, smoke, engine and mine") {
    kinetra::Runtime runtime("Evo industry", 1280, 800);
    runtime.reader().read_back(true);
    // Three grazers that know every craft build a kiln and an engine. Their fire burns its
    // wood, so deliveries, and with them the work, go on. The picture is taken while the kiln
    // works and no grazer stands on the engine; a grazer may stand in the kiln.
    auto settings = evo::testing::bare(3, 0);
    settings.settling = true;
    settings.rest_cost = settings.speed_cost = 0;
    settings.lifespan = 1000;
    settings.population_limit = 3;
    settings.sense.radii = 64;
    settings.material_per_second = 4;
    std::uint8_t all = 0;
    for (const auto craft : evo::ladder)
        all |= static_cast<std::uint8_t>(craft);
    auto session = evo::create_session(
        5, {{evo::testing::chaser(), 2, evo::Role::grazer, evo::Handicap::none, all}}, settings);
    auto &application = session->application();
    application.statistics = false;
    kinetra::SyntheticInput input;
    REQUIRE(runtime.poll(false));
    session->advance(0, input.next_frame(), runtime.camera);
    const auto &world = application.world();
    const auto engine_of = [&](const evo::Camp &camp) {
        return camp.field->center + Vec2{0, 0.75f * settings.field_radius};
    };
    const auto industrial = [&] {
        if (world.camps().size() != 1 || !world.camps()[0].kiln || !world.camps()[0].engine ||
            !world.camps()[0].kiln->working)
            return false;
        const auto engine = engine_of(world.camps()[0]);
        return std::ranges::none_of(world.creatures(), [&](const evo::Creature &creature) {
            return kinetra::distance(creature.position, engine) < 3 * settings.creature_radius;
        });
    };
    for (int step = 0; step < 60 * 600 && !industrial(); ++step)
        application.advance(1, {}, runtime.camera);
    REQUIRE(industrial());
    const auto &camp = world.camps()[0];
    REQUIRE(camp.field);
    session->render(runtime);

    const float unit = settings.creature_radius;
    const kinetra::Color brick{0.62f, 0.26f, 0.17f}, flame{1.00f, 0.55f, 0.10f}, haze{0.11f, 0.11f, 0.12f},
        metal{0.66f, 0.72f, 0.80f}, wheel{0.20f, 0.15f, 0.10f};
    const auto kiln = camp.kiln->center;
    CHECK(is_color(pixel_at(runtime, kiln + Vec2{0, 0.6f * unit}), brick));
    CHECK(is_color(pixel_at(runtime, kiln + Vec2{0.7f * unit, 0}), brick));
    CHECK(is_color(pixel_at(runtime, kiln + Vec2{0, -0.5f * unit}), flame));
    // Its smoke lies as gray ground around it, outside the light of the fire; a loose piece
    // may cover some of the points.
    constexpr std::array<Vec2, 8> around{{{1, 0},
                                          {.707f, .707f},
                                          {0, 1},
                                          {-.707f, .707f},
                                          {-1, 0},
                                          {-.707f, -.707f},
                                          {0, -1},
                                          {.707f, -.707f}}};
    int looked = 0, hazy = 0;
    for (const auto direction : around) {
        const auto point = kiln + direction * (settings.smoke_reach * 0.9f);
        if (kinetra::distance(point, camp.center) <= settings.fire_glow + unit ||
            !world.bounds().expanded({-unit, -unit}).overlaps({point, point}))
            continue;
        ++looked;
        hazy += is_color(pixel_at(runtime, point), haze);
        CHECK(world.smoky(point));
    }
    REQUIRE(looked >= 2);
    CHECK(hazy >= looked - 1);
    // The engine: its metal body, and its flywheel at the lower left.
    const auto engine = engine_of(camp);
    CHECK(is_color(pixel_at(runtime, engine + Vec2{0.5f, 0.3f} * unit), metal));
    CHECK(is_color(pixel_at(runtime, engine + Vec2{-0.4f, -0.55f} * unit), wheel));

    for (int step = 0; step < 500 && !camp.mine; ++step)
        application.advance(1, {}, runtime.camera);
    REQUIRE(camp.mine);
    session->render(runtime);
    const auto entrance = camp.mine->center;
    CHECK(is_color(pixel_at(runtime, entrance + Vec2{0, .85f} * unit), {.66f, .44f, .24f}));
    CHECK(is_color(pixel_at(runtime, entrance), {.02f, .03f, .04f}));
}

TEST_CASE("a hunter shows as a ring in the census's hunter color around a dark core (#846)") {
    kinetra::Runtime runtime("Evo hunter", 1280, 800);
    runtime.reader().read_back(true);
    evo::WorldSettings settings;
    settings.founders = settings.food_at_start = settings.rescue_below = settings.hunter_rescue_below = 0;
    settings.rocks = 0;
    settings.hunters = 1;
    auto founders = wanderers(1);
    founders.front().role = evo::Role::hunter;
    auto session = evo::create_session(3, founders, settings);
    auto &application = session->application();
    application.time().set_paused(true);
    application.statistics = false;
    kinetra::SyntheticInput input;
    REQUIRE(runtime.poll(false));
    session->advance(0, input.next_frame(), runtime.camera);
    session->render(runtime);
    const auto &hunter = application.world().creatures().front();
    REQUIRE(hunter.role == evo::Role::hunter);
    const float radius = settings.creature_radius;
    const auto side = kinetra::perpendicular(hunter.facing);
    // A founder holds half the energy that breeds: the census's hunter color at 0.7, not its
    // tribe's (#846).
    const auto danger = runtime.theme().colors.danger;
    const auto rim = evo::rim_color(runtime.theme(), hunter);
    CHECK((rim.r == danger.r && rim.g == danger.g && rim.b == danger.b));
    CHECK(is_color(pixel_at(runtime, hunter.position + side * (radius * 1.2f)), danger, 0.7f));
    CHECK_FALSE(
        is_color(pixel_at(runtime, hunter.position + side * (radius * 1.2f)), evo::tribe_color(1), 0.7f));
    CHECK(is_color(pixel_at(runtime, hunter.position - hunter.facing * (radius * 0.6f)),
                   {0.06f, 0.02f, 0.03f}));
}

TEST_CASE("a recording films the session into a GIF of the window's picture, shrunk") {
    kinetra::Runtime runtime("Evo recording", 640, 400);
    auto session = evo::create_session(3, wanderers(2));
    evo::Recording recording;
    recording.seconds = 2;
    recording.speed = 4;
    recording.frames_per_second = 10;
    recording.shrink = 2;
    recording.brain = true;
    std::ostringstream out;
    // Two simulated seconds at four per second of film, ten frames a second: five frames
    // after the opening one.
    CHECK(evo::record(runtime, *session, recording, out) == 6);
    const auto file = out.str();
    REQUIRE(file.size() > 1000);
    CHECK(file.substr(0, 6) == "GIF89a");
    CHECK(file.back() == ';');
    const auto word = [&](std::size_t at) {
        return static_cast<unsigned char>(file[at]) | static_cast<unsigned char>(file[at + 1]) << 8;
    };
    // Half the drawable, which is at least the window's logical size.
    CHECK(word(6) >= 320);
    CHECK(word(8) >= 200);
    auto &application = session->application();
    CHECK(application.world().ticks() == 120);
    CHECK(application.ups == 240);
    CHECK(session->runs_every_due_tick());
    // A film with a brain keeps a creature selected.
    CHECK(application.selected() != nullptr);
    recording.speed = 0;
    CHECK_THROWS_AS(evo::record(runtime, *session, recording, out), std::invalid_argument);
}

TEST_CASE("a right click in the window scatters food under the pointer, and the run says it was touched") {
    kinetra::Runtime runtime("Evo hand", 1280, 800);
    auto session = evo::create_session(1, wanderers(1), {});
    auto &application = session->application();
    application.time().set_paused(true);
    kinetra::SyntheticInput input;
    REQUIRE(runtime.poll(false));
    session->advance(0, input.next_frame(), runtime.camera);
    session->render(runtime);
    const auto before = application.world().food().size();
    // The middle of the window lies over the meadow: food falls there, though the run is paused.
    const kinetra::Vec2 middle = runtime.camera.viewport / 2;
    const auto aimed = runtime.camera.screen_to_world(middle);
    input.move_to(middle).click(kinetra::MouseButton::right);
    session->advance(0, input.next_frame(), runtime.camera);
    session->render(runtime);
    CHECK(application.world().ticks() == 0);
    REQUIRE(application.world().food().size() > before);
    CHECK(kinetra::distance(application.world().food().back(), aimed) <=
          application.world().settings().hand_radius);
    CHECK(session->status().find(" scattered ") != std::string::npos);
}

TEST_CASE("under the bitmap text fallback the hand's feedback ends at its right edge (#756)") {
    kinetra::Runtime runtime("Evo text fallback", 1280, 800);
    runtime.reader().read_back(true);
    runtime.renderer().force_text_fallback(true);
    REQUIRE_FALSE(runtime.renderer().text_available());
    auto session = evo::create_session(evo::stored_open_world());
    auto &application = session->application();
    application.time().set_paused(true);
    const auto &world = application.world();
    const auto cold =
        std::ranges::find_if(world.camps(), [](const evo::Camp &camp) { return camp.hearth && !camp.fire; });
    REQUIRE(cold != world.camps().end());
    kinetra::SyntheticInput input;
    REQUIRE(runtime.poll(false));
    session->advance(0, input.next_frame(), runtime.camera);
    runtime.camera.position = cold->center;
    session->advance(0, input.tap(kinetra::Key::two).next_frame(), runtime.camera);
    input.move_to(runtime.camera.world_to_screen(cold->center)).click(kinetra::MouseButton::right);
    session->advance(0, input.next_frame(), runtime.camera);
    REQUIRE(application.fire_feedback() == "FIRE LIT");
    session->render(runtime);
    // The feedback is right-aligned 12 pixels before the window's edge, in the flame's core.
    const auto &frame = runtime.reader().frame();
    const float scale = static_cast<float>(frame.width) / runtime.camera.viewport.x;
    int rightmost = -1;
    for (int y = static_cast<int>(12 * scale); y < static_cast<int>(19 * scale); ++y)
        for (int x = frame.width / 2; x < frame.width; ++x)
            if (is_color(frame.pixel(x, y), {1.00f, 0.90f, 0.45f}))
                rightmost = std::max(rightmost, x);
    const float edge = (runtime.camera.viewport.x - 12) * scale;
    CHECK_MESSAGE((static_cast<float>(rightmost) >= edge - 3 * scale && static_cast<float>(rightmost) < edge),
                  "the fire feedback does not end at its edge: ", rightmost);
}

TEST_CASE("the hand's toolbar picks FIRE and FOOD in the window, by key and by click (#628)") {
    kinetra::Runtime runtime("Evo hand", 1280, 800);
    auto session = evo::create_session(evo::stored_open_world());
    auto &application = session->application();
    application.time().set_paused(true);
    application.statistics = true;
    const auto &world = application.world();
    const auto cold =
        std::ranges::find_if(world.camps(), [](const evo::Camp &camp) { return camp.hearth && !camp.fire; });
    REQUIRE(cold != world.camps().end());
    const auto tick = world.ticks();
    const auto scattered = world.tally().scattered;
    kinetra::SyntheticInput input;
    REQUIRE(runtime.poll(false));
    session->advance(0, input.next_frame(), runtime.camera);
    runtime.camera.position = cold->center;
    const auto use_hand = [&] {
        input.move_to(runtime.camera.world_to_screen(cold->center)).click(kinetra::MouseButton::right);
        session->advance(0, input.next_frame(), runtime.camera);
        session->render(runtime);
    };

    session->advance(0, input.tap(kinetra::Key::two).next_frame(), runtime.camera);
    REQUIRE(application.hand_tool == evo::HandTool::fire);
    input.move_to(runtime.camera.world_to_screen(cold->center));
    session->advance(0, input.next_frame(), runtime.camera);
    session->render(runtime);
    use_hand();
    CHECK(cold->fire);
    CHECK(world.tally().hand_fires == 1);
    CHECK(world.tally().scattered == scattered);
    CHECK(application.fire_feedback() == "FIRE LIT");
    CHECK(session->status().find("fires by hand 1") != std::string::npos);
    use_hand();
    CHECK(world.tally().hand_fires == 1);
    CHECK(application.fire_feedback() == "FIND A COLD HEARTH");

    // A click on FOOD's button picks it and selects no creature under the toolbar.
    const auto food_button = evo::HandToolbar::button(0);
    input.move_to((food_button.min + food_button.max) / 2).click();
    session->advance(0, input.next_frame(), runtime.camera);
    CHECK(application.hand_tool == evo::HandTool::food);
    CHECK_FALSE(application.selected());
    use_hand();
    CHECK(world.tally().hand_fires == 1);
    CHECK(world.tally().scattered > scattered);
    CHECK(world.ticks() == tick);
    CHECK(application.touched() ==
          "TOUCHED BY HAND: FOOD " + std::to_string(world.tally().scattered) + "  FIRE 1");
}

TEST_CASE("the hand's toolbar is drawn on the settings row right of ? and DEBUG, none covering "
          "another (#628)") {
    kinetra::Runtime runtime("Evo toolbar", 1280, 800);
    runtime.reader().read_back(true);
    auto session = evo::create_session(evo::stored_open_world());
    auto &application = session->application();
    application.time().set_paused(true);
    application.debug = true;
    kinetra::SyntheticInput input;
    REQUIRE(runtime.poll(false));
    input.move_to({640, 500});
    session->advance(0, input.next_frame(), runtime.camera);
    session->advance(0, input.tap(kinetra::Key::two).next_frame(), runtime.camera);
    REQUIRE(application.hand_tool == evo::HandTool::fire);
    session->render(runtime);
    const auto &frame = runtime.reader().frame();
    const float scale = static_cast<float>(frame.width) / runtime.camera.viewport.x;
    const auto screen_pixel = [&](Vec2 point) {
        return frame.pixel(static_cast<int>(std::lround(point.x * scale)),
                           static_cast<int>(std::lround(point.y * scale)));
    };
    // Inside each button, left of its text and below its outline.
    const auto inside = [](float left) { return Vec2{left + 3 + 2, 12}; };
    // Kinetra draws SETTINGS and DEBUG in its button color up to where DEBUG ends. SETTINGS
    // carries a gear left of its label (SMB-M87/Kinetra#346), so its probe sits above both,
    // below the outline.
    CHECK(is_color(screen_pixel(Vec2{3 + 2, 3 + 2}), kinetra::overlay::button_color));
    CHECK(is_color(screen_pixel(Vec2{kinetra::SettingsOverlay::debug_button_right - 3 - 2, 12}),
                   kinetra::overlay::button_color));
    // The selected FIRE is filled orange and FOOD has the button color; drawn after the hand's
    // row, a settings button that reached into it would cover these pixels.
    const auto fire = screen_pixel(inside(evo::HandToolbar::button(1).min.x));
    CHECK(fire[0] > 200);
    CHECK(fire[2] < 60);
    const auto food = screen_pixel(inside(evo::HandToolbar::button(0).min.x));
    CHECK(is_color(food, kinetra::overlay::button_color));
    // Between the HAND label and FOOD the insets stay dark: a label drawn as a button, or a
    // FOOD that started left of its cell, would fill them.
    for (const float x : {evo::HandToolbar::button(0).min.x - 1, evo::HandToolbar::button(0).min.x + 1})
        CHECK_FALSE(is_color(screen_pixel(Vec2{x, 12}), kinetra::overlay::button_color));
    // With narrow cells an unselected FIRE shows its orange swatch beside its digit.
    if (!evo::HandToolbar::named_cells) {
        session->advance(0, input.tap(kinetra::Key::one).next_frame(), runtime.camera);
        session->render(runtime);
        const auto cell = evo::HandToolbar::button(1);
        bool orange = false;
        for (float x = cell.min.x + 3; x < cell.max.x - 3; x += 1) {
            const auto pixel = screen_pixel(Vec2{x, 12});
            orange = orange || (pixel[0] > 200 && pixel[2] < 60);
        }
        CHECK(orange);
    }
    // The selected STONE is filled grey, as loose stone is drawn; the row ends after its cell,
    // dark before the habitat's title.
    session->advance(0, input.tap(kinetra::Key::three).next_frame(), runtime.camera);
    REQUIRE(application.hand_tool == evo::HandTool::stone);
    session->render(runtime);
    const auto stone = screen_pixel(inside(evo::HandToolbar::button(2).min.x));
    CHECK(stone[0] > 150);
    CHECK(stone[2] > 150);
    CHECK(std::abs(static_cast<int>(stone[0]) - static_cast<int>(stone[2])) < 30);
    CHECK_FALSE(is_color(screen_pixel(Vec2{evo::HandToolbar::bounds().max.x + 2, 12}),
                         kinetra::overlay::button_color));
}

TEST_CASE("a creature is drawn in its hue with its pattern, its tribe as a rim (#650)") {
    kinetra::Runtime runtime("Evo bodies", 1280, 800);
    runtime.reader().read_back(true);
    const evo::Body striped{.hue = 0.5f, .pattern = 1}, turned{.hue = 0.25f};
    const std::array founders{
        evo::Founder{.brain = evo::Brain{}, .tribe = 1, .body = striped},
        evo::Founder{.brain = evo::Brain{}, .tribe = 2, .role = evo::Role::hunter, .body = turned}};
    auto session = evo::create_session(evo::World(evo::testing::bare(1, 1), 4, founders));
    auto &application = session->application();
    application.time().set_paused(true);
    application.statistics = false;
    kinetra::SyntheticInput input;
    REQUIRE(runtime.poll(false));
    session->advance(0, input.next_frame(), runtime.camera);
    runtime.camera.position = {};
    runtime.camera.pixels_per_unit = 40;
    session->render(runtime);
    const auto creatures = application.world().creatures();
    REQUIRE(creatures.size() == 2);
    const auto &grazer = creatures[0], &hunter = creatures[1];
    const float radius = application.world().settings().creature_radius;
    // A newborn holds half the energy that breeds: its colors at 0.7.
    const auto grazer_color = evo::creature_color(1, striped);
    CHECK(grazer_color.r != doctest::Approx(evo::tribe_color(1).r));
    CHECK(
        is_color(pixel_at(runtime, grazer.position - grazer.facing * (0.65f * radius)), grazer_color, 0.7f));
    CHECK(is_color(pixel_at(runtime, grazer.position - grazer.facing * (0.92f * radius)), evo::tribe_color(1),
                   0.7f));
    // Its pattern is a dark mark in the middle.
    CHECK(is_color(pixel_at(runtime, grazer.position), grazer_color, 0.7f * 0.35f));
    // A hunter's ring is its own color inside the census's hunter color (#846).
    CHECK(is_color(pixel_at(runtime, hunter.position - hunter.facing * (1.0f * radius)),
                   evo::creature_color(2, turned), 0.7f));
    CHECK(is_color(pixel_at(runtime, hunter.position - hunter.facing * (1.3f * radius)),
                   runtime.theme().colors.danger, 0.7f));
}

TEST_CASE("a hue turns a tribe's color around the wheel and keeps it at zero (#650)") {
    const auto red = evo::tribe_color(0);
    CHECK(evo::creature_color(0, {}).r == red.r);
    CHECK(evo::creature_color(0, {}).g == red.g);
    CHECK(evo::creature_color(0, {}).b == red.b);
    // Half a turn is the opposite hue: the largest and smallest channel trade places.
    const auto opposite = evo::creature_color(0, {.hue = 0.5f});
    CHECK(opposite.r == doctest::Approx(std::min({red.r, red.g, red.b})));
    CHECK(opposite.b == doctest::Approx(std::max({red.r, red.g, red.b})));
    // A full turn in three thirds comes back.
    const auto third = evo::creature_color(0, {.hue = 1.f / 3});
    CHECK(third.g == doctest::Approx(red.r));
    CHECK(third.b == doctest::Approx(red.g));
}

TEST_CASE("a body is drawn at its size and shape: large, small and elongated (#650)") {
    kinetra::Runtime runtime("Evo sizes", 1280, 800);
    runtime.reader().read_back(true);
    const evo::Body large{.size = 2}, small{.size = 0.5f}, elongated{.elongation = 3};
    const std::array founders{evo::Founder{.brain = evo::Brain{}, .tribe = 1, .body = large},
                              evo::Founder{.brain = evo::Brain{}, .tribe = 1, .body = small},
                              evo::Founder{.brain = evo::Brain{}, .tribe = 1, .body = elongated}};
    // The first seed that places the three well apart.
    const auto apart = [](const evo::World &world) {
        const auto creatures = world.creatures();
        for (std::size_t first = 0; first < creatures.size(); ++first)
            for (std::size_t second = first + 1; second < creatures.size(); ++second)
                if (kinetra::distance(creatures[first].position, creatures[second].position) <= 4)
                    return false;
        return true;
    };
    std::uint32_t seed = 1;
    while (!apart(evo::World(evo::testing::bare(3, 0), seed, founders)))
        ++seed;
    auto session = evo::create_session(evo::World(evo::testing::bare(3, 0), seed, founders));
    auto &application = session->application();
    application.time().set_paused(true);
    application.statistics = false;
    kinetra::SyntheticInput input;
    REQUIRE(runtime.poll(false));
    session->advance(0, input.next_frame(), runtime.camera);
    runtime.camera.position = {};
    runtime.camera.pixels_per_unit = 40;
    session->render(runtime);
    const auto creatures = application.world().creatures();
    REQUIRE(creatures.size() == 3);
    const float radius = application.world().settings().creature_radius;
    // Each founder holds half the energy that breeds for its mass: its color at 0.7.
    const auto color = evo::creature_color(1, {});
    const auto filled = [&](const evo::Creature &creature, Vec2 offset) {
        return is_color(pixel_at(runtime, creature.position + offset * radius), color, 0.7f);
    };
    const auto &big = creatures[0], &little = creatures[1], &long_one = creatures[2];
    const auto side = [](const evo::Creature &creature) { return kinetra::perpendicular(creature.facing); };
    // A body of size 2 is filled at one and a half plain radii from its center.
    CHECK(filled(big, side(big) * 1.5f));
    CHECK(filled(big, -big.facing * 1.5f));
    // A body of size 0.5 is filled at its center and not at 0.7 plain radii, where a plain one is.
    CHECK(filled(little, {}));
    CHECK_FALSE(filled(little, side(little) * 0.7f));
    // An elongated body reaches one and a half radii behind its center, but not 0.7 to its side.
    CHECK(filled(long_one, -long_one.facing * 1.5f));
    CHECK_FALSE(filled(long_one, side(long_one) * 0.7f));
    CHECK(filled(long_one, side(long_one) * 0.3f));
}

TEST_CASE("legs swing by the gait, and a long body bends by it (#652)") {
    const evo::Pose pose{{1, 2}, {0, 1}};
    const auto side = kinetra::perpendicular(pose.facing);
    // At phase zero a round body's legs stand in their middle place, and a long body is straight.
    const auto rest = evo::limbs(pose, 0, 1, 0), swung = evo::limbs(pose, 0, 1, 1.2f);
    REQUIRE(rest.count == 4);
    REQUIRE(swung.count == 4);
    // Diagonal legs swing the same way, the legs of one side against each other.
    const auto along = [&](std::size_t leg) {
        return kinetra::dot(swung.at[leg] - rest.at[leg], pose.facing);
    };
    CHECK(along(0) > 0.2f);
    CHECK(along(3) == doctest::Approx(along(0)));
    CHECK(along(1) == doctest::Approx(-along(0)));
    CHECK(along(2) == doctest::Approx(-along(0)));
    const auto straight = evo::body_spine(pose, 2, 1, 0), bent = evo::body_spine(pose, 2, 1, 1.2f);
    CHECK(kinetra::distance(straight.front(), pose.position + pose.facing * 2) < 1e-5f);
    CHECK(kinetra::distance(straight.back(), pose.position - pose.facing * 2) < 1e-5f);
    CHECK(kinetra::distance(bent.front(), straight.front()) < 1e-5f);
    CHECK(kinetra::dot(bent.back() - straight.back(), side) > 0.3f);
    CHECK(evo::limbs(pose, 2, 1, 0).count == 2);

    // In a frame: the legs of a walker are drawn where its gait swung them.
    kinetra::Runtime runtime("Evo gait", 1280, 800);
    runtime.reader().read_back(true);
    auto session = evo::create_session(evo::World(evo::testing::bare(1, 0), 3, wanderers(1)));
    auto &application = session->application();
    application.statistics = false;
    kinetra::SyntheticInput input;
    const evo::Creature *walker = nullptr;
    float phase = 0;
    for (int frame = 0; frame < 600; ++frame) {
        REQUIRE(runtime.poll(false));
        session->advance(1.0 / 60, input.next_frame(), runtime.camera);
        walker = &application.world().creatures().front();
        phase = *application.gait_phase(walker->id);
        if (std::abs(kinetra::sin(phase)) > 0.7f)
            break;
    }
    REQUIRE(std::abs(kinetra::sin(phase)) > 0.7f);
    application.time().set_paused(true);
    REQUIRE(runtime.poll(false));
    session->advance(0, input.next_frame(), runtime.camera);
    runtime.camera.position = walker->position;
    runtime.camera.pixels_per_unit = 80;
    session->render(runtime);
    const auto &settings = application.world().settings();
    const float radius = settings.creature_radius;
    const evo::Pose at{walker->position, walker->facing};
    const float share = std::clamp(walker->energy / settings.breed_energy, 0.f, 1.f);
    // The legs are the rim's color at 0.55 of the body's brightness.
    const auto leg = evo::tribe_color(1);
    const float brightness = (0.4f + 0.6f * share) * 0.55f;
    const auto outside = [&](Vec2 limb) {
        return limb + kinetra::normalized(limb - at.position) * (0.15f * radius);
    };
    const auto now = evo::limbs(at, 0, radius, phase), mirrored = evo::limbs(at, 0, radius, -phase);
    for (std::size_t limb = 0; limb < now.count; ++limb) {
        CHECK(is_color(pixel_at(runtime, outside(now.at[limb])), leg, brightness));
        CHECK_FALSE(is_color(pixel_at(runtime, outside(mirrored.at[limb])), leg, brightness));
    }
}

TEST_CASE("a body leans into its turn over its limbs, and a long one's tail swings out of it (#652)") {
    const evo::Pose pose{{1, 2}, {0, 1}};
    const auto left = kinetra::perpendicular(pose.facing);
    auto leaning = pose;
    leaning.lean = 0.5f;
    // A round body moves toward the inside of its turn, its legs stay where they are.
    const auto round = evo::body_spine(leaning, 0, 1, 0);
    CHECK(kinetra::dot(round.front() - pose.position, left) == doctest::Approx(0.15f));
    CHECK(kinetra::dot(round.front() - pose.position, pose.facing) == doctest::Approx(0).epsilon(1e-6));
    const auto legs = evo::limbs(pose, 0, 1, 0.4f), leaning_legs = evo::limbs(leaning, 0, 1, 0.4f);
    for (std::size_t leg = 0; leg < legs.count; ++leg)
        CHECK(legs.at[leg] == leaning_legs.at[leg]);
    // Leaning the other way, the other way; straight, not at all.
    leaning.lean = -0.5f;
    CHECK(kinetra::dot(evo::body_spine(leaning, 0, 1, 0).front() - pose.position, left) ==
          doctest::Approx(-0.15f));
    CHECK(evo::body_spine(pose, 0, 1, 0).front() == pose.position);
    // A long body's whole spine moves with its lean.
    leaning.lean = 1;
    const auto straight = evo::body_spine(pose, 2, 1, 0), shifted = evo::body_spine(leaning, 2, 1, 0);
    for (std::size_t bead = 0; bead < straight.size(); ++bead)
        CHECK(kinetra::dot(shifted[bead] - straight[bead], left) == doctest::Approx(0.3f));

    // Its tail swings to the outside of its turn, more for a faster turn; its head stays.
    auto swinging = pose;
    swinging.swing = 0.5f;
    const auto half = evo::body_spine(swinging, 2, 1, 0);
    swinging.swing = 1;
    const auto full = evo::body_spine(swinging, 2, 1, 0);
    CHECK(kinetra::distance(half.front(), straight.front()) < 1e-5f);
    CHECK(kinetra::dot(half.back() - straight.back(), left) == doctest::Approx(-0.4f));
    CHECK(kinetra::dot(full.back() - straight.back(), left) == doctest::Approx(-0.8f));
    swinging.swing = -1;
    CHECK(kinetra::dot(evo::body_spine(swinging, 2, 1, 0).back() - straight.back(), left) ==
          doctest::Approx(0.8f));
    // On top of the gait's sway.
    const auto swayed = evo::body_spine(pose, 2, 1, 1.2f), both = evo::body_spine(swinging, 2, 1, 1.2f);
    CHECK(kinetra::dot(both.back() - swayed.back(), left) == doctest::Approx(0.8f));
}

TEST_CASE("a frame draws a turning body leaning and a long one with its tail swung out (#652)") {
    kinetra::Runtime runtime("Evo lean", 1280, 800);
    runtime.reader().read_back(true);
    auto settings = evo::testing::bare(2, 0);
    settings.movement = evo::Movement::body;
    settings.half_extents = {60, 60};
    settings.decision_ticks = 1;
    settings.breed_energy = settings.energy_limit = 1e9f;
    // A round body turning left at full thrust, and a long one turning left slowly, which
    // turns at its fastest; each in a hue of its own, so its fill is not its tribe's rim.
    const evo::Body round{.hue = 0.5f}, long_body{.elongation = 3, .hue = 0.5f};
    const std::vector<evo::Founder> founders{
        {.brain = evo::testing::steady(1, 1), .tribe = 0, .body = round},
        {.brain = evo::testing::steady(0.3f, 1), .tribe = 1, .body = long_body}};
    auto session = evo::create_session(evo::World(settings, 3, founders));
    auto &application = session->application();
    application.statistics = false;
    kinetra::SyntheticInput input;
    for (int frame = 0; frame < 90; ++frame) {
        REQUIRE(runtime.poll(false));
        session->advance(1.0 / 60, input.next_frame(), runtime.camera);
    }
    application.time().set_paused(true);
    REQUIRE(runtime.poll(false));
    session->advance(0, input.next_frame(), runtime.camera);
    const auto &creatures = application.world().creatures();
    REQUIRE(creatures.size() == 2);
    const float brightness = 0.4f;
    const auto look_at = [&](const evo::Creature &creature) {
        REQUIRE(runtime.poll(false));
        session->advance(0, input.next_frame(), runtime.camera);
        runtime.camera.position = creature.position;
        runtime.camera.pixels_per_unit = 120;
        session->render(runtime);
    };

    // The round body: its middle beside its limbs, to the inside of its turn.
    const auto &turner = creatures[0];
    const auto pose = application.drawn(turner);
    REQUIRE(pose.lean > 0.5f);
    look_at(turner);
    const float radius = settings.creature_radius;
    const auto left = kinetra::perpendicular(pose.facing);
    const auto middle = evo::body_spine(pose, 0, radius, 0).front();
    CHECK(kinetra::dot(middle - pose.position, left) > 0.1f * radius);
    const auto rim = evo::tribe_color(0);
    CHECK(is_color(pixel_at(runtime, middle + left * (0.9f * radius)), rim, brightness));
    CHECK(is_color(pixel_at(runtime, middle - left * (0.9f * radius)), rim, brightness));
    // Where its rim would be on the outside if it stood upright, it is not.
    CHECK_FALSE(is_color(pixel_at(runtime, pose.position - left * (0.95f * radius)), rim, brightness));

    // The long body: its tail where its swing bent it, not where the opposite swing would.
    const auto &swimmer = creatures[1];
    const auto bent = application.drawn(swimmer);
    REQUIRE(bent.swing > 0.5f);
    look_at(swimmer);
    const auto scale = evo::scale_of(long_body);
    const float width = settings.creature_radius * scale.width;
    const float core = settings.creature_radius * scale.length - width;
    const float phase = application.gait_phase(swimmer.id).value_or(0);
    auto opposite = bent;
    opposite.swing = -bent.swing;
    const auto tail = evo::body_spine(bent, core, width, phase).back(),
               other = evo::body_spine(opposite, core, width, phase).back();
    const auto fill = evo::creature_color(1, long_body);
    CHECK(is_color(pixel_at(runtime, tail), fill, brightness));
    CHECK_FALSE(is_color(pixel_at(runtime, other), fill, brightness));
}

TEST_CASE("under flow the statistics show the flows panel of the last whole minute (#653)") {
    kinetra::Runtime runtime("Evo flows", 1280, 800);
    runtime.reader().read_back(true);
    // The panel keeps above what lies below it (the census panel), and hides in a window too
    // low for it.
    CHECK_FALSE(evo::flows_panel(100));
    const float below = kinetra::hud::line_top(runtime.camera.viewport, 2) - 200;
    const auto placed = evo::flows_panel(below);
    REQUIRE(placed);
    CHECK(placed->bounds.max.y <= below);
    CHECK(placed->bounds.min.y >= evo::flows_panel_clear_top);
    // Where render() draws the panel of `application`: above its census panel.
    const auto drawn = [&](const evo::Application &application) {
        const auto viewport = runtime.camera.viewport;
        const auto census = evo::census_layout(
            evo::census_panel(application), kinetra::ui::overlay_theme(runtime),
            kinetra::DebugMenu::scale(viewport),
            kinetra::hud::line_top(viewport, evo::statistics_lines(application.world())) - 6);
        const auto panel = evo::flows_panel(census.bounds.top());
        REQUIRE(panel);
        CHECK(panel->bounds.max.y <= census.bounds.top());
        return *panel;
    };
    const auto band_rows = [&](const evo::FlowsPanel &panel, std::size_t box, kinetra::Color color) {
        // The rows between box and the next with a pixel of `color`: the band, whose units are
        // written on it.
        const auto &frame = runtime.reader().frame();
        const float scale = static_cast<float>(frame.width) / runtime.camera.viewport.x;
        int rows = 0;
        for (float y = panel.boxes[box].min.y; y < panel.boxes[box].max.y; y += 1 / scale) {
            bool found = false;
            for (float x = panel.boxes[box].max.x + 1; x < panel.boxes[box + 1].min.x - 1 && !found;
                 x += 1 / scale)
                found =
                    is_color(frame.pixel(static_cast<int>(x * scale), static_cast<int>(y * scale)), color);
            rows += found;
        }
        return rows;
    };
    for (const auto ecology : {evo::Ecology::pieces, evo::Ecology::flow}) {
        CAPTURE(evo::ecology_name(ecology));
        evo::WorldSettings settings;
        settings.ecology = ecology;
        settings.hunters = 4;
        std::mt19937 random(2);
        const std::vector<evo::Founder> founders{{evo::Brain::random(random, 0.6f), 0},
                                                 {evo::Brain::random(random, 0.6f), 1, evo::Role::hunter}};
        REQUIRE(evo::statistics_lines(evo::World(settings, 2, founders)) == 2);
        auto session = evo::create_session(2, founders, settings);
        auto &application = session->application();
        application.ups = 600;
        kinetra::SyntheticInput input;
        const auto frame = [&](double elapsed) {
            REQUIRE(runtime.poll(false));
            session->advance(elapsed, input.next_frame(), runtime.camera);
            session->render(runtime);
        };
        frame(0);
        CHECK_FALSE(application.minute_flows());
        // Before its first whole minute the panel is its title only.
        CHECK(band_rows(drawn(application), 0, evo::light_flow_color) == 0);
        while (application.world().seconds() < 61)
            frame(0.1);
        if (ecology == evo::Ecology::pieces) {
            CHECK_FALSE(application.minute_flows());
            CHECK(band_rows(drawn(application), 0, evo::light_flow_color) == 0);
            continue;
        }
        const auto &minute = application.minute_flows();
        REQUIRE(minute);
        CHECK(minute->minute == 1);
        CHECK(minute->flows.light > 0);
        // Each band as tall as its energy says, on the scale of the minute's largest.
        const auto panel = drawn(application);
        const auto light = band_rows(panel, 0, evo::light_flow_color),
                   eaten = band_rows(panel, 1, evo::plants_flow_color);
        CHECK(light >= static_cast<int>(evo::flows_band_most) - 2);
        CHECK(eaten > 0);
        CHECK(eaten < light);
        CHECK(std::abs(static_cast<float>(eaten) -
                       evo::flows_band(minute->flows.intake[0], minute->flows.light)) <= 2);
        // The litter's and the heat's bars, below the levels.
        CHECK(lit_pixels(runtime, panel.litter.min, panel.litter.max) > 0);
        CHECK(lit_pixels(runtime, panel.heat.min, panel.heat.max) > 0);
        // A restart starts the minutes again.
        application.restart();
        frame(0);
        CHECK_FALSE(application.minute_flows());
    }
    CHECK(evo::flows_band(0, 10) == 0);
    CHECK(evo::flows_band(10, 10) == evo::flows_band_most);
    CHECK(evo::flows_band(1e-9, 10) == evo::flows_band_least);
    CHECK(evo::flows_band(2.5, 10) == doctest::Approx(evo::flows_band_most / 2));
}

TEST_CASE(
    "the census panel shows each living tribe by its school, the hunters, the food and the rates (#629)") {
    evo::WorldSettings settings;
    settings.hunters = 2;
    std::mt19937 random(5);
    const auto fire = static_cast<std::uint8_t>(evo::Craft::fire);
    const std::vector<evo::Founder> founders{
        {evo::Brain::random(random, 0.6f), 0, evo::Role::grazer, evo::Handicap::none, fire},
        {evo::Brain::random(random, 0.6f), 2, evo::Role::grazer},
        {evo::Brain::random(random, 0.6f), 1, evo::Role::hunter}};
    evo::Application application(3, founders, settings);
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    for (int frame = 0; frame < 30 * 60; ++frame)
        application.advance(1.0 / 60, {}, camera);

    const auto &world = application.world();
    const auto count = evo::census(world);
    const auto panel = evo::census_panel(application);
    // A row per living tribe, in the order of their numbers, named by the lab whose school its
    // founders went to; the hunters apart.
    std::size_t grazers = 0;
    for (std::size_t row = 0; row < panel.tribes.size(); ++row) {
        const auto &tribe = panel.tribes[row];
        CHECK(tribe.grazers > 0);
        CHECK(tribe.grazers == count.tribes[tribe.tribe]);
        CHECK(tribe.name == evo::tribe_origin(world, tribe.tribe));
        if (row > 0)
            CHECK(panel.tribes[row - 1].tribe < tribe.tribe);
        grazers += tribe.grazers;
    }
    REQUIRE_FALSE(panel.tribes.empty());
    CHECK(grazers + panel.hunters == count.population);
    CHECK(panel.population == count.population);
    CHECK(panel.hunters == count.hunters);
    CHECK(panel.food == count.food);
    CHECK(panel.crafts == 0);
    if (panel.tribes.front().tribe == 0) {
        CHECK(panel.tribes.front().name == "Demo");
        CHECK((panel.tribes.front().know_how & fire) != 0);
    }
    CHECK(evo::tribe_origin(world, 1) == "Dotio");
    CHECK(evo::tribe_origin(world, 2) == "i4sim");
    CHECK(evo::tribe_origin(world, 9) == "Tribe 9");

    // The rates of the history's last minute, as the tally counts them.
    const auto &history = application.history();
    REQUIRE(history.size() > 2);
    const auto span = std::min<std::size_t>(history.size() - 1, 60);
    const auto &first = history[history.size() - 1 - span];
    CHECK(history.back().births == world.tally().births);
    CHECK(history.back().deaths == world.tally().starved + world.tally().aged + world.tally().caught);
    CHECK(panel.births_per_minute ==
          doctest::Approx(static_cast<double>(history.back().births - first.births) * 60.0 /
                          static_cast<double>(span)));
    CHECK(panel.deaths_per_minute ==
          doctest::Approx(static_cast<double>(history.back().deaths - first.deaths) * 60.0 /
                          static_cast<double>(span)));
    const auto rates = evo::census_rates_text(panel);
    CHECK(rates[0] == "Food " + std::to_string(count.food) + " pieces");
    CHECK(rates[1].starts_with("Births "));
    CHECK(rates[1].ends_with(" per minute"));
    CHECK(rates[2].starts_with("Deaths "));

    // In the open world the tribes are the habitats' schools, and their rows show the ladder.
    evo::Application open(evo::stored_open_world());
    CHECK(evo::tribe_origin(open.world(), 0) == "Meadow");
    CHECK(evo::tribe_origin(open.world(), 1) == "Maze");
    CHECK(evo::tribe_origin(open.world(), 2) == "Rift");
    CHECK(evo::tribe_origin(open.world(), 3) == "Open");
    const auto settled = evo::census_panel(open);
    CHECK(settled.crafts == evo::craft_count);
    REQUIRE_FALSE(settled.tribes.empty());

    // The layout: inside its bounds, its bottom where asked, its rows apart, the icons right of
    // the bars, and clear of the hand's toolbar and the brain panel.
    const auto &theme = kinetra::ui::default_theme();
    const float scale = kinetra::DebugMenu::scale(camera.viewport);
    const auto layout = evo::census_layout(settled, theme, scale, 700);
    const auto inside = [&](const kinetra::ui::Rect &rect) {
        return rect.left() >= layout.bounds.left() && rect.right() <= layout.bounds.right() &&
               rect.top() >= layout.bounds.top() && rect.bottom() <= layout.bounds.bottom();
    };
    CHECK(layout.bounds.bottom() == doctest::Approx(700));
    REQUIRE(layout.bars.size() == settled.tribes.size());
    for (std::size_t row = 0; row < layout.bars.size(); ++row) {
        CHECK(inside(layout.swatches[row]));
        CHECK(inside(layout.bars[row]));
        REQUIRE(layout.crafts[row].size() == evo::craft_count);
        CHECK(layout.crafts[row].front().left() > layout.bars[row].right());
        CHECK(inside(layout.crafts[row].back()));
        if (row > 0)
            CHECK(layout.bars[row].top() >= layout.bars[row - 1].bottom());
    }
    for (const auto &rate : layout.rates)
        CHECK(inside(rate));
    CHECK(layout.rates.front().top() >= layout.bars.back().bottom());
    const auto placed =
        evo::census_layout(settled, theme, scale,
                           kinetra::hud::line_top(camera.viewport, evo::statistics_lines(open.world())) - 6);
    CHECK(placed.bounds.top() > evo::HandToolbar::bounds().max.y);
    CHECK(placed.bounds.right() < evo::brain_panel(camera.viewport).bounds.min.x);
}

TEST_CASE("the census panel draws a swatch in each tribe's color of the theme (#629)") {
    kinetra::Runtime runtime("Evo census", 1280, 800);
    runtime.reader().read_back(true);
    auto session = evo::create_session(evo::stored_open_world());
    auto &application = session->application();
    application.time().set_paused(true);
    application.statistics = true;
    kinetra::SyntheticInput input;
    REQUIRE(runtime.poll(false));
    session->advance(0, input.next_frame(), runtime.camera);
    session->render(runtime);

    const auto viewport = runtime.camera.viewport;
    const auto &theme = kinetra::ui::overlay_theme(runtime);
    const auto panel = evo::census_panel(application);
    const auto layout =
        evo::census_layout(panel, theme, kinetra::DebugMenu::scale(viewport),
                           kinetra::hud::line_top(viewport, evo::statistics_lines(application.world())) - 6);
    const auto &frame = runtime.reader().frame();
    const float scale = static_cast<float>(frame.width) / viewport.x;
    const auto pixel = [&](Vec2 at) {
        return frame.pixel(static_cast<int>(at.x * scale), static_cast<int>(at.y * scale));
    };
    REQUIRE_FALSE(panel.tribes.empty());
    for (std::size_t row = 0; row < panel.tribes.size(); ++row) {
        INFO(panel.tribes[row].name);
        const auto tribe = panel.tribes[row].tribe;
        CHECK(is_color(pixel(layout.swatches[row].center()),
                       theme.colors.categories[tribe % theme.colors.categories.size()]));
    }
    // The panel's body, in the theme's surface, where the old lines of text were.
    CHECK(lit_pixels(runtime, layout.bounds.corner, layout.bounds.corner + layout.bounds.size) > 0);
}

TEST_CASE("an overlay draws over the ground, and a press on its legend row hides it (#629)") {
    kinetra::Runtime runtime("Evo overlays", 1280, 800);
    runtime.reader().read_back(true);
    auto session = evo::create_session(3, wanderers(1));
    auto &application = session->application();
    application.time().set_paused(true);
    application.statistics = false;
    kinetra::SyntheticInput input;
    const auto frame = [&] {
        REQUIRE(runtime.poll(false));
        session->advance(0, input.next_frame(), runtime.camera);
        session->render(runtime);
    };
    frame();
    const auto &world = application.world();
    CHECK(evo::overlay_legend_rows(application, runtime.theme(), evo::camera_view(runtime.camera)).empty());
    // Food dropped near a corner, and the middle of the square that holds the most of it, as the
    // window draws it without overlays.
    application.advance(0, {.hand = world.bounds().max - Vec2{4, 4}}, runtime.camera);
    frame();
    const auto food = evo::food_grid(world, world.bounds(), evo::overlay_cell);
    const auto most = std::ranges::max_element(food.values()) - food.values().begin();
    const auto spot = food.center(food.cell(static_cast<std::size_t>(most)));
    const auto ground = pixel_at(runtime, spot);

    // FOOD on: the square takes the food's color, and the legend shows its row.
    application.debug = true;
    application.overlays.food = true;
    frame();
    CHECK(pixel_at(runtime, spot) != ground);
    const auto rows =
        evo::overlay_legend_rows(application, runtime.theme(), evo::camera_view(runtime.camera));
    REQUIRE(rows.size() == 1);
    CHECK(rows[0].label == "Food");
    CHECK(rows[0].swatch.g == runtime.theme().colors.categories[2].g);
    CHECK(rows[0].on);
    CHECK(rows[0].nothing.empty());
    const auto legend = evo::overlay_legend_rect(application, runtime.theme(), runtime.camera.viewport, rows);
    CHECK(legend.size.y > 0);
    CHECK(legend.corner.y >= evo::flows_panel_clear_top);

    // A press on the row hides the food's color; another shows it again.
    const kinetra::ui::LegendState open{};
    kinetra::ui::FrameState state;
    const kinetra::Input none{};
    const kinetra::ui::Frame layout(none, runtime.theme(), kinetra::DebugMenu::scale(runtime.camera.viewport),
                                    state);
    const auto row = kinetra::ui::legend_row(layout, legend, open, 0);
    REQUIRE(row.size.y > 0);
    input.move_to(row.center()).click();
    frame();
    CHECK(application.legend_hidden.contains("Food"));
    CHECK(application.selected() == nullptr);
    CHECK(pixel_at(runtime, spot) == ground);
    input.move_to(row.center()).click();
    frame();
    CHECK(application.legend_hidden.empty());
    CHECK(pixel_at(runtime, spot) != ground);

    // A right click on the row changes nothing and drops no food under the legend.
    const auto scattered = world.tally().scattered;
    input.move_to(row.center()).click(kinetra::MouseButton::right);
    frame();
    CHECK(world.tally().scattered == scattered);
    CHECK(application.legend_hidden.empty());

    // With a creature drawn under the row, a press on the row selects none; without the legend
    // the same press selects it.
    const auto &creature = world.creatures().front();
    runtime.camera.position = runtime.camera.position + application.drawn(creature).position -
                              runtime.camera.screen_to_world(row.center());
    input.move_to(row.center()).click();
    frame();
    CHECK(application.legend_hidden.contains("Food"));
    CHECK(application.selected() == nullptr);
    application.debug = false;
    input.move_to(row.center()).click();
    frame();
    REQUIRE(application.selected() != nullptr);
    CHECK(application.selected()->id == creature.id);
    application.clear_selection();
    application.debug = true;
    application.legend_hidden.clear();

    // A press on the title folds the legend.
    input.move_to({legend.corner.x + legend.size.x / 2, legend.corner.y + 2}).click();
    frame();
    CHECK_FALSE(application.legend_open);
}

TEST_CASE("the overlays' legend is wide enough for every row's note (#629)") {
    kinetra::Runtime runtime("Evo legend", 1280, 800);
    runtime.reader().read_back(true);
    auto session = evo::create_session(3, wanderers(1));
    auto &application = session->application();
    application.time().set_paused(true);
    application.statistics = false;
    kinetra::SyntheticInput input;
    REQUIRE(runtime.poll(false));
    session->advance(0, input.next_frame(), runtime.camera);
    // Every overlay on in a meadow without camps, food or calls yet: most rows have a note.
    application.debug = true;
    application.overlays = {true, true, true, true, true, true};
    session->render(runtime);
    const auto &theme = runtime.theme();
    const auto rows = evo::overlay_legend_rows(application, theme, evo::camera_view(runtime.camera));
    REQUIRE(rows.size() >= 6);
    CHECK(std::ranges::count_if(rows,
                                [](const kinetra::ui::LegendRow &row) { return !row.nothing.empty(); }) >= 3);
    const auto legend = evo::overlay_legend_rect(application, theme, runtime.camera.viewport, rows);
    CHECK(legend.size.x > 200 * kinetra::DebugMenu::scale(runtime.camera.viewport));
    // The notes are drawn in the theme's warning color: some inside the legend, none to its right.
    const auto warning = [&](int x, int y) {
        const auto &frame = runtime.reader().frame();
        const float scale = static_cast<float>(frame.width) / runtime.camera.viewport.x;
        const auto pixel = frame.pixel(static_cast<int>(static_cast<float>(x) * scale),
                                       static_cast<int>(static_cast<float>(y) * scale));
        return is_color(pixel, theme.colors.warning);
    };
    int inside = 0, outside = 0;
    const auto top = static_cast<int>(legend.corner.y),
               bottom = static_cast<int>(legend.corner.y + legend.size.y);
    const auto right = static_cast<int>(legend.corner.x + legend.size.x);
    for (int y = top; y < bottom; ++y) {
        for (int x = static_cast<int>(legend.corner.x); x < right; ++x)
            inside += warning(x, y);
        for (int x = right + 1; x < right + 300; ++x)
            outside += warning(x, y);
    }
    CHECK(inside > 0);
    CHECK(outside == 0);
}

TEST_CASE("the chronicle tells a night with a fire, one without, and a line that died in it (#1048)") {
    const std::vector<evo::Event> chronicle{{2400, evo::EventKind::night_lit, 0},
                                            {2400, evo::EventKind::night_dark, 1},
                                            {2700, evo::EventKind::died_in_night, 1}};
    const auto feed = evo::chronicle_feed(chronicle, 270, 0.1f, kinetra::ui::Motion{});
    REQUIRE(feed.size() == 3);
    CHECK(feed[0].words == "died out in the night: no fire kept the hunters off");
    CHECK(feed[0].card == "evo.chronicle.died_in_night");
    CHECK(feed[1].words == "had no fire as night fell: hunters come");
    CHECK(feed[1].card == "evo.chronicle.night_dark");
    CHECK(feed[2].words == "kept a fire as night fell");
    CHECK(feed[2].card == "evo.chronicle.night_lit");
}

TEST_CASE("the night's clock counts down to dawn by night and to nightfall by day (#1048)") {
    CHECK(evo::night_clock_text({.night = true, .count = 1, .seconds_left = 43}) == "NIGHT 1  DAWN IN 0:43");
    CHECK(evo::night_clock_text({.night = false, .count = 2, .seconds_left = 200}) == "DAY 2  NIGHT IN 3:20");
    CHECK(evo::night_clock_text({.night = false, .count = 1, .seconds_left = 240}) == "DAY 1  NIGHT IN 4:00");
}

TEST_CASE("the chronicle feed shows the last five events, newest first, with their times (#629)") {
    const std::vector<evo::Event> chronicle{{10, evo::EventKind::camp_founded, 0},
                                            {20, evo::EventKind::fire_lit, 0},
                                            {30, evo::EventKind::craft_found, 1, evo::Craft::farming},
                                            {40, evo::EventKind::built, 1, evo::Craft::smelting},
                                            {50, evo::EventKind::fire_out, 2},
                                            {60, evo::EventKind::camp_left, 2}};
    const auto feed = evo::chronicle_feed(chronicle, 6, 0.1f, kinetra::ui::Motion{});
    REQUIRE(feed.size() == evo::feed_length);
    CHECK(feed[0].words == "left a camp");
    CHECK(feed[0].card == "evo.chronicle.camp_left");
    CHECK(feed[0].seconds == doctest::Approx(6));
    CHECK(feed[1].words == "lost a fire");
    CHECK(feed[2].words == "built a kiln");
    CHECK(feed[2].tribe == 1);
    CHECK(feed[3].words == "found farming");
    CHECK(feed[3].discovery);
    CHECK(feed[3].card == "evo.chronicle.craft_found");
    CHECK(feed[4].words == "lit a fire");
    CHECK(feed[4].seconds == doctest::Approx(2));
    CHECK(std::ranges::count_if(feed, &evo::FeedEntry::discovery) == 1);
    CHECK(evo::feed_time(feed[4].seconds) == "2 s");
    // A short chronicle shows all of it.
    CHECK(evo::chronicle_feed(std::span(chronicle).first(2), 6, 0.1f, kinetra::ui::Motion{}).size() == 2);
    CHECK(evo::chronicle_feed({}, 6, 0.1f, kinetra::ui::Motion{}).empty());
}

TEST_CASE("a feed entry fades with age, and not at all under calm motion (#629)") {
    const kinetra::ui::Motion moving{};
    CHECK(evo::feed_alpha(0, moving) == 1);
    CHECK(evo::feed_alpha(evo::feed_hold_seconds, moving) == 1);
    const float half = evo::feed_hold_seconds + evo::feed_fade_seconds / 2;
    CHECK(evo::feed_alpha(half, moving) == doctest::Approx(1 - (1 - evo::feed_faintest) / 2));
    CHECK(evo::feed_alpha(evo::feed_hold_seconds + evo::feed_fade_seconds, moving) ==
          doctest::Approx(evo::feed_faintest));
    CHECK(evo::feed_alpha(1000, moving) == doctest::Approx(evo::feed_faintest));
    for (const float age : {0.f, half, 1000.f})
        CHECK(evo::feed_alpha(age, kinetra::ui::calm_motion) == 1);
    // In the feed: the old entry faded, the new one whole; under calm motion both whole.
    const std::vector<evo::Event> chronicle{{0, evo::EventKind::camp_founded, 0},
                                            {9000, evo::EventKind::fire_lit, 0}};
    const auto feed = evo::chronicle_feed(chronicle, 900, 0.1f, moving);
    CHECK(feed[0].alpha == 1);
    CHECK(feed[1].alpha == doctest::Approx(evo::feed_faintest));
    for (const auto &entry : evo::chronicle_feed(chronicle, 900, 0.1f, kinetra::ui::calm_motion))
        CHECK(entry.alpha == 1);
}

TEST_CASE("the chronicle feed sits right above the population graph, clear of the brain (#629)") {
    const auto &theme = kinetra::ui::default_theme();
    const Vec2 viewport{1280, 800};
    const float scale = kinetra::DebugMenu::scale(viewport);
    const auto layout = evo::feed_layout(5, theme, scale, viewport, false);
    REQUIRE(layout);
    CHECK(layout->rows.size() == 5);
    CHECK(layout->bounds.right() <= viewport.x);
    CHECK(layout->bounds.bottom() < viewport.y - 48);
    CHECK(layout->bounds.top() > evo::flows_panel_clear_top);
    for (std::size_t row = 0; row < layout->rows.size(); ++row) {
        CHECK(layout->bounds.contains(layout->rows[row].center()));
        if (row > 0)
            CHECK(layout->rows[row].top() > layout->rows[row - 1].top());
    }
    // With a creature chosen it gives way where the brain and attention panels reach down to it.
    const auto beside = evo::feed_layout(5, theme, scale, viewport, true);
    CHECK_FALSE(beside);
    // On a taller window it shows again, below them.
    const Vec2 tall{1280, 1400};
    const auto below = evo::feed_layout(5, theme, kinetra::DebugMenu::scale(tall), tall, true);
    REQUIRE(below);
    CHECK(below->bounds.top() >= evo::attention_panel(tall).max.y);
    CHECK_FALSE(evo::feed_layout(5, theme, scale, {1280, 200}, false));
}

TEST_CASE("Evo draws its touch controls only while touch is the device, with the statistics between them") {
    kinetra::Runtime runtime("Evo touch drawing", 844, 390);
    runtime.reader().read_back(true);
    auto session = evo::create_session(3, wanderers(1));
    session->application().time().set_paused(true);
    kinetra::SyntheticInput input;
    input.move_to({422, 195});
    auto layout = evo::touch_controls();
    layout.read(kinetra::SyntheticInput{}.next_frame(), evo::bindings(), {}, runtime.camera.viewport);
    const auto pause = layout.states()[1];
    const auto frame_at = [&](const kinetra::Input &frame_input) {
        REQUIRE(runtime.poll(false));
        session->advance(0, frame_input, runtime.camera);
        session->render(runtime);
        const auto pixel =
            runtime.reader().frame().pixel(int(pause.center.x + pause.radius - 2), int(pause.center.y));
        return std::array{pixel[0], pixel[1], pixel[2]};
    };
    const auto without = frame_at(input.next_frame());
    frame_at(input.touch_tap(1, {422, 100}).next_frame());
    const auto with = frame_at(input.next_frame());
    CHECK_MESSAGE(with != without, "the || button must show while touch is the device");

    // The statistics' lines sit between the stick and the buttons, inside the window.
    auto shown = evo::touch_controls();
    kinetra::Actions<evo::PlayAction> touched;
    touched.device = kinetra::Device::touch;
    touched.read = true;
    shown.read(kinetra::SyntheticInput{}.next_frame(), evo::bindings(), touched, runtime.camera.viewport);
    REQUIRE(shown.shown());
    const auto place = evo::statistics_place(session->application(), runtime.camera.viewport, &shown);
    const auto stick = shown.states()[0];
    CHECK(place.left >= stick.center.x + stick.radius);
    CHECK(place.scale > 0);
    CHECK(place.scale <= kinetra::hud::text_scale);
    const auto keys = evo::statistics_place(session->application(), runtime.camera.viewport, &layout);
    CHECK(keys.left == kinetra::hud::margin);
    CHECK(keys.line_top(runtime.camera.viewport, 2) == kinetra::hud::line_top(runtime.camera.viewport, 2));

    // A mouse move hides them, and pans nothing under the button.
    frame_at(input.move_to({430, 195}).next_frame());
    CHECK_MESSAGE(frame_at(input.next_frame()) == without, "the mouse must hide the controls");
}

TEST_CASE("a drought started with 4 and a right click draws its countdown, its draining button and its "
          "band along the window's edges (#694)") {
    kinetra::Runtime runtime("Evo drought", 1280, 800);
    runtime.reader().read_back(true);
    auto session = evo::create_session(evo::stored_open_world());
    auto &application = session->application();
    application.time().set_paused(true);
    kinetra::SyntheticInput input;
    REQUIRE(runtime.poll(false));
    input.move_to({640, 500});
    session->advance(0, input.next_frame(), runtime.camera);
    const auto drought = kinetra::Color{0.86f, 0.74f, 0.42f};
    // The drought's color in a row of the frame, from x0 to x1 in window pixels.
    const auto drawn_in = [&](float y, float x0, float x1) {
        const auto &frame = runtime.reader().frame();
        const float scale = static_cast<float>(frame.width) / runtime.camera.viewport.x;
        for (float x = x0; x < x1; x += 1.f / scale)
            if (is_color(frame.pixel(static_cast<int>(x * scale), static_cast<int>(y * scale)), drought))
                return true;
        return false;
    };
    const float right = runtime.camera.viewport.x;
    session->render(runtime);
    CHECK_FALSE(drawn_in(300, 0, 4));
    CHECK_FALSE(drawn_in(15, right - 100, right));

    session->advance(0, input.tap(kinetra::Key::four).next_frame(), runtime.camera);
    REQUIRE(application.hand_tool == evo::HandTool::drought);
    input.click(kinetra::MouseButton::right);
    session->advance(0, input.next_frame(), runtime.camera);
    REQUIRE(application.world().drought_ticks() > 0);
    // Whatever tool is picked: the countdown at the top right, 12 pixels before the edge, and
    // the unselected button drains at its foot.
    session->advance(0, input.tap(kinetra::Key::one).next_frame(), runtime.camera);
    REQUIRE(application.hand_tool == evo::HandTool::food);
    session->render(runtime);
    CHECK(drawn_in(15, right - 100, right - 12));
    const auto button = evo::HandToolbar::button(3);
    CHECK(drawn_in(button.max.y - evo::HandToolbar::inset - 2, button.min.x + 4, button.max.x - 4));
    if (evo::drought_look == evo::DroughtLook::frame) {
        CHECK(drawn_in(300, 0, 4));
        CHECK(drawn_in(300, right - 4, right));
    }
}

TEST_CASE("HUNTERS picked with 5 fills its button in the hunters' red, and a right click releases the pack "
          "(#694)") {
    kinetra::Runtime runtime("Evo hunters", 1280, 800);
    runtime.reader().read_back(true);
    std::mt19937 random(5);
    const evo::Founder hunter{evo::Brain::random(random, 0.6f), 1, evo::Role::hunter};
    auto session = evo::create_session(3, wanderers(0), {}, nullptr, hunter);
    auto &application = session->application();
    application.time().set_paused(true);
    kinetra::SyntheticInput input;
    REQUIRE(runtime.poll(false));
    const kinetra::Vec2 pointer{640, 420};
    input.move_to(pointer);
    session->advance(0, input.next_frame(), runtime.camera);
    const auto red = runtime.theme().colors.danger;
    // The hunters' red in a row of the frame, from x0 to x1 in window pixels.
    const auto drawn_in = [&](float y, float x0, float x1) {
        const auto &frame = runtime.reader().frame();
        const float scale = static_cast<float>(frame.width) / runtime.camera.viewport.x;
        for (float x = x0; x < x1; x += 1.f / scale)
            if (is_color(frame.pixel(static_cast<int>(x * scale), static_cast<int>(y * scale)), red))
                return true;
        return false;
    };
    const auto button = evo::HandToolbar::button(4);
    const float middle = (button.min.y + button.max.y) / 2;
    session->render(runtime);
    CHECK_FALSE(drawn_in(middle, button.min.x + 4, button.min.x + 8));

    session->advance(0, input.tap(kinetra::Key::five).next_frame(), runtime.camera);
    REQUIRE(application.hand_tool == evo::HandTool::hunters);
    session->render(runtime);
    // The button's fill. The preview's ring follows the window's own pointer (runtime.input()),
    // which a test does not move, so Application::hand_preview's tests hold the ring.
    CHECK(drawn_in(middle, button.min.x + 4, button.min.x + 8));

    const auto before = application.world().creatures().size();
    input.click(kinetra::MouseButton::right);
    session->advance(0, input.next_frame(), runtime.camera);
    CHECK(application.world().creatures().size() == before + 3);
    CHECK(application.world().tally().hand_hunters == 3);
}

TEST_CASE("Evo clicks for a press its settings toolbar takes, not for one on the world") {
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    const kinetra::Vec2 settings{kinetra::SettingsOverlay::settings_button_right / 2,
                                 kinetra::SettingsOverlay::toolbar_height / 2};
    // UI sounds are on by default since the user chose the felt set (SoundSettings::ui,
    // SMB-M87/Kinetra-Lab#946); a run that switches them off hears no UI click.
    auto quiet_memory = std::make_shared<kinetra_lab::GuideMemory>();
    quiet_memory->sound->ui = false;
    auto quiet = evo::create_session(3, wanderers(1), {}, quiet_memory);
    kinetra::SyntheticInput quiet_input;
    quiet->advance(0, quiet_input.next_frame(), camera);
    quiet->advance(0, quiet_input.move_to(settings).click().next_frame(), camera);
    CHECK_MESSAGE(quiet->sounds().empty(), "UI sounds off play no UI click");

    auto memory = std::make_shared<kinetra_lab::GuideMemory>();
    REQUIRE_MESSAGE(memory->sound->ui, "UI sounds are on by default");
    auto session = evo::create_session(3, wanderers(1), {}, memory);
    kinetra::SyntheticInput input;
    session->advance(0, input.next_frame(), camera);
    session->advance(0, input.move_to({900, 500}).click().next_frame(), camera);
    CHECK_MESSAGE(session->sounds().empty(), "a click on the world plays nothing");
    session->advance(0, input.move_to(settings).click().next_frame(), camera);
    REQUIRE(session->sounds().size() == 1);
    CHECK(session->sounds()[0].effect.count == kinetra::sounds::ui::click().count);
    CHECK(session->sounds()[0].effect.tones[0].start_hz == kinetra::sounds::ui::click().tones[0].start_hz);
}
