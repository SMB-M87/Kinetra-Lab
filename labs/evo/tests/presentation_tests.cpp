#include "evo/application.h"
#include "evo/configuration.h"
#include "evo/graduates.h"
#include "evo/open_world.h"
#include "evo/presentation/documentary_view.h"
#include "evo/presentation/ground_look.h"
#include "evo/presentation/hand_menu_view.h"
#include "evo/presentation/lab_view.h"
#include "evo/presentation/presentation.h"
#include "evo/presentation/recording.h"
#include "evo/presentation/rule_panel.h"
#include "evo/presentation/session.h"
#include "evo/presentation/theme.h"
#include "evo/regions.h"
#include "evo/scene_run.h"
#include "evo/zoom_levels.h"
#include "hand_session.h"
#include "kinetra_lab/guide.h"
#include "kinetra_lab/testing/scene_views.h"
#include "test_worlds.h"

#include <kinetra/film/gif.h>
#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/hud_text.h>
#include <kinetra/runtime/overlay_style.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/runtime/sound.h>
#include <kinetra/runtime/ui/draw.h>
#include <kinetra/runtime/ui/explain_mode.h>
#include <kinetra/simulation/math.h>
#include <kinetra/simulation/math3.h>
#include <kinetra/view/scene_camera.h>
#include <kinetra/view/synthetic_input.h>

#include <SDL2/SDL.h>
#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iterator>
#include <limits>
#include <numbers>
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

std::array<std::uint8_t, 4> pixel_at(const kinetra::Runtime &runtime, Vec2 at) {
    const auto &frame = runtime.reader().frame();
    const auto screen = runtime.camera.world_to_screen(at);
    const float scale = static_cast<float>(frame.width) / runtime.camera.viewport.x;
    return frame.pixel(static_cast<int>(std::lround(screen.x * scale)),
                       static_cast<int>(std::lround(screen.y * scale)));
}

bool is_color(const std::array<std::uint8_t, 4> &pixel, kinetra::Color color, float share = 1) {
    const auto near = [&](std::uint8_t value, float channel) {
        return std::abs(static_cast<float>(value) - channel * share * 255) <= 6;
    };
    return near(pixel[0], color.r) && near(pixel[1], color.g) && near(pixel[2], color.b);
}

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

bool has_color(const kinetra::Runtime &runtime, Vec2 low, Vec2 high, kinetra::Color color) {
    const auto &frame = runtime.reader().frame();
    const float scale = static_cast<float>(frame.width) / runtime.camera.viewport.x;
    for (int y = static_cast<int>(low.y * scale); y < static_cast<int>(high.y * scale); ++y)
        for (int x = static_cast<int>(low.x * scale); x < static_cast<int>(high.x * scale); ++x)
            if (is_color(frame.pixel(x, y), color))
                return true;
    return false;
}

struct Film {
    std::string file;
    std::size_t pictures{};
    kinetra::FramePixels last;
};

void warp_on_desktop(SDL_Window *window, Vec2 point) {
    REQUIRE(window != nullptr);
    int left = 0;
    int top = 0;
    SDL_GetWindowPosition(window, &left, &top);
    SDL_Rect desktop{};
    REQUIRE(SDL_GetDisplayBounds(SDL_GetWindowDisplayIndex(window), &desktop) == 0);
    const SDL_Point on_screen{left + static_cast<int>(point.x), top + static_cast<int>(point.y)};
    INFO("warp target on screen: ", on_screen.x, ",", on_screen.y, " desktop: ", desktop.w, "x", desktop.h);
    REQUIRE(SDL_PointInRect(&on_screen, &desktop));
    SDL_WarpMouseInWindow(window, static_cast<int>(point.x), static_cast<int>(point.y));
}

void point_on_desktop(kinetra::Runtime &runtime, SDL_Window *window, Vec2 point) {
    const auto arrived = [&] {
        const auto mouse = runtime.input().mouse;
        return static_cast<int>(mouse.x) == static_cast<int>(point.x) &&
               static_cast<int>(mouse.y) == static_cast<int>(point.y);
    };
    for (int attempt = 0; attempt < 100; ++attempt) {
        warp_on_desktop(window, point);
        REQUIRE(runtime.poll(false));
        if (arrived())
            return;
        SDL_Delay(10);
    }
    REQUIRE_MESSAGE(arrived(), "the desktop's pointer never reached the point the test moved it to");
}

Film film(std::uint32_t seed, const evo::Recording &recording,
          std::optional<Vec2> desktop_pointer = std::nullopt) {
    kinetra::Runtime runtime("Evo film", 640, 400);
    if (desktop_pointer)
        point_on_desktop(runtime, SDL_GL_GetCurrentWindow(), *desktop_pointer);
    auto session = evo::create_session(seed, wanderers(2));
    std::ostringstream out;
    Film result;
    result.pictures = evo::record(runtime, *session, recording, out);
    result.file = out.str();
    runtime.reader().read_back(true);
    REQUIRE(runtime.poll(false));
    session->render(runtime);
    result.last = runtime.reader().frame();
    return result;
}

struct Pictures {
    int width{}, height{};
    std::vector<int> delays;
    bool whole{true}, ended{};
};

Pictures pictures_of(const std::string &file) {
    std::size_t at = 0;
    const auto byte = [&] { return static_cast<int>(static_cast<unsigned char>(file.at(at++))); };
    const auto word = [&] {
        const int low = byte();
        return low | byte() << 8;
    };
    const auto skip_blocks = [&] {
        while (const int size = byte())
            at += static_cast<std::size_t>(size);
    };
    const auto skip_colors = [&](int flags) {
        if (flags & 0x80)
            at += std::size_t{3} << ((flags & 7) + 1);
    };
    Pictures result;
    at = 6;
    result.width = word();
    result.height = word();
    const int screen = byte();
    at += 2;
    skip_colors(screen);
    int delay = -1;
    for (int block = byte(); block != 0x3b; block = byte()) {
        if (block == 0x21) {
            if (byte() == 0xf9) {
                at += 2;
                delay = word();
                at += 1;
            }
            skip_blocks();
            continue;
        }
        REQUIRE(block == 0x2c);
        const int left = word(), top = word(), width = word(), height = word();
        result.whole = result.whole && left >= 0 && top >= 0 && left + width <= result.width &&
                       top + height <= result.height;
        skip_colors(byte());
        at += 1;
        skip_blocks();
        result.delays.push_back(std::exchange(delay, -1));
    }
    result.ended = at == file.size();
    return result;
}
}

TEST_CASE("a session draws the meadow, and a click on a creature opens its whole brain in debug mode") {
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
        const auto &creature = world.creatures()[0];
        CHECK(is_color(
            pixel_at(runtime, creature.position - creature.facing * (settings.creature_radius * 0.6f)),
            evo::tribe_color(1), 0.7f));
        CHECK(!is_color(
            pixel_at(runtime, creature.position - creature.facing * (settings.creature_radius * 0.6f)),
            evo::tribe_color(0), 0.7f));
        const auto rock = world.rocks()[0];
        const auto stone = pixel_at(runtime, rock.position);
        bool clear = true;
        for (const auto &other : world.creatures())
            clear &= kinetra::distance(other.position, rock.position) > 1;
        for (const auto piece : world.food())
            clear &= kinetra::distance(piece, rock.position) > 1;
        if (clear)
            CHECK(is_color(stone, {0.30f, 0.31f, 0.34f}));
        const auto outside = pixel_at(runtime, {settings.half_extents.x + 1.5f, 0});
        CHECK(outside[0] < 12);
        CHECK(outside[1] < 12);
    }

    SUBCASE("a click selects a creature and, in debug mode, shows its whole brain at the right edge") {
        application.debug = true;
        frame();
        const Vec2 panel_low{1280 - 250 - 12, 150}, panel_high{1280 - 12, 150 + 300};
        const int before = lit_pixels(runtime, panel_low, panel_high);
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
    auto genes = evo::Brain{}.as(evo::BrainKind::mind).genome();
    genes[evo::mind::times] = 0.5f;
    auto settings = evo::testing::bare(1, 0);
    settings.brain_kind = evo::BrainKind::mind;
    const std::vector<evo::Founder> founders{{evo::Brain(evo::BrainKind::mind, genes), 0}};
    auto session = evo::create_session(4, founders, settings);
    auto &application = session->application();
    application.statistics = false;
    application.time().set_paused(true);
    application.debug = true;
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
    auto settings = evo::testing::bare(1, 0);
    settings.brain_kind = evo::BrainKind::mind;
    settings.food_at_start = 300;
    const std::vector<evo::Founder> founders{{evo::Brain{}, 0}};
    auto session = evo::create_session(4, founders, settings);
    auto &application = session->application();
    application.statistics = false;
    application.time().set_paused(true);
    application.debug = true;
    application.layers.senses = application.layers.goals = false;
    kinetra::SyntheticInput input;
    const auto frame = [&] {
        REQUIRE(runtime.poll(false));
        session->advance(0, input.next_frame(), runtime.camera);
        session->render(runtime);
    };
    frame();
    const auto &creature = application.world().creatures().front();
    application.follow(creature.id);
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
    const auto middle = runtime.camera.world_to_screen((creature.position + *food) * 0.5f);
    CHECK(count_in(middle, 4) > 20);
    const auto box = evo::attention_panel(runtime.camera.viewport);
    CHECK(count_in({box.min.x + 190, box.min.y + 27}, 4) > 20);
    CHECK(count_in({box.min.x + 190, box.min.y + 27 + 13}, 4) == 0);
}

TEST_CASE(
    "the CALL square of the whole brain and of LAB shows the call the creature makes: full to a friend, "
    "none by a mute one, and of every other the brain's own (#638)") {
    kinetra::Runtime runtime("Evo call squares", 900, 600);
    runtime.reader().read_back(true);
    const auto draws = [&](bool calls_friends, evo::Handicap handicap, float bias, float value) {
        CAPTURE(calls_friends);
        CAPTURE(bias);
        CAPTURE(value);
        auto founder = evo::testing::calling(bias);
        founder.handicap = handicap;
        auto settings = evo::testing::choosing(2, 2);
        settings.bonds.acts.calls = calls_friends;
        evo::World world(settings, 1, std::vector{founder});
        world = evo::testing::with_creature_at(world, 0, {-4, 0});
        world = evo::testing::with_creature_at(world, 1, {4, 0});
        world = evo::testing::befriended(world, {{1, 2}});
        world.tick();
        auto session = evo::create_session(world);
        auto &application = session->application();
        application.statistics = false;
        application.time().set_paused(true);
        application.follow(1);
        kinetra::SyntheticInput input;
        for (const bool lab : {false, true}) {
            CAPTURE(lab);
            application.set_view(lab ? evo::View::lab : evo::View::play);
            application.debug = !lab;
            for (int frame = 0; frame < 2; ++frame) {
                REQUIRE(runtime.poll(false));
                session->advance(0, input.next_frame(), runtime.camera);
                session->render(runtime);
            }
            const auto card = kinetra_lab::testing::rect_of(*session, "evo.brain.call");
            REQUIRE(card);
            const Vec2 square{lab ? card->left() + 4 : card->center().x, card->top() + 4};
            CHECK(is_color(pixel_at(runtime, runtime.camera.screen_to_world(square)),
                           evo::signed_color(value)));
        }
    };
    constexpr float loud = 1e9f;
    draws(true, evo::Handicap::none, -loud, 1);
    draws(true, evo::Handicap::mute, loud, 0);
    draws(false, evo::Handicap::mute, -loud, 0);
    draws(false, evo::Handicap::none, -loud, -1);
    draws(false, evo::Handicap::none, loud, 1);
}

TEST_CASE("the brain panel flashes a mind's surprise with reward on: green when better than expected") {
    kinetra::Runtime runtime("Evo reward", 1280, 800);
    runtime.reader().read_back(true);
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
    application.debug = true;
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
    CHECK(evo::flame_flicker(0, true) == 1.f);
    CHECK(evo::flame_flicker(6, true) < 1.f);
    CHECK(evo::flame_flicker(12, true) == 1.f);
    for (std::uint64_t ticks = 0; ticks < 24; ++ticks)
        CHECK(evo::flame_flicker(ticks, false) == 1.f);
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
    const auto start = *application.trail_start(farthest->id);
    int trailed = 0;
    for (const float along : {0.3f, 0.4f, 0.5f, 0.6f, 0.7f})
        trailed += is_color(pixel_at(runtime, start + (farthest->position - start) * along),
                            evo::tribe_color(farthest->tribe), 0.45f);
    CHECK(trailed >= 3);
}

TEST_CASE("in LAB, selecting a caller shows its listener and where it moves") {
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
    application.set_view(evo::View::lab);
    application.layers.senses = application.layers.goals = false;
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
    application.debug = true;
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

TEST_CASE("a chronicle line of one line is told of the line by the seed's name (#1050)") {
    evo::Application application(1, evo::graduate_founders(evo::stored_schools()), evo::one_line_settings());
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    application.advance(0, {}, camera);
    CHECK(evo::feed_origin(application, 0) + " died out in the night" == "Yara's line died out in the night");
    evo::Application meadow(1, evo::graduate_founders(evo::stored_schools()), evo::WorldSettings{});
    meadow.advance(0, {}, camera);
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
        application.debug = true;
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
    const Vec2 grip = runtime.camera.viewport / 2;
    input.move_to(grip).press_button(kinetra::MouseButton::left);
    session->advance(0.1, input.next_frame(), runtime.camera);
    for (int step = 1; step <= 16; ++step)
        session->advance(0.1, input.move_to(grip - Vec2{40.f * static_cast<float>(step), 0}).next_frame(),
                         runtime.camera);
    input.release_button(kinetra::MouseButton::left);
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
        return pixel_at(runtime, {1, 1});
    };
    const auto noon = drawn(60), midnight = drawn(180);
    CHECK(noon[1] > 0.2f * 255);
    CHECK(noon[1] > noon[0] + 20);
    CHECK(noon[1] > noon[2] + 20);
    CHECK(midnight[1] < 0.5f * noon[1]);
    CHECK(midnight[1] > midnight[0]);
    CHECK(midnight[1] > 0);
}

TEST_CASE("under flow the open world draws its plants, and a working kiln's smoke pales them (#653)") {
    kinetra::Runtime runtime("Evo open plants", 1280, 800);
    runtime.reader().read_back(true);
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
    for (int tick = 0; tick < 60 * 300 || world.plants()->star().light < 0.95f; ++tick)
        world.tick();
    REQUIRE(world.camps()[0].kiln);
    const auto center = world.camps()[0].kiln->center;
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
    CHECK(green[1] > green[0] + 10);
    CHECK(pale[1] + 10 < green[1]);
    CHECK(pale[0] > green[0] + 5);
}

TEST_CASE("a camp shows its trodden ground, its hearth and its fire, and the fire's light around it") {
    kinetra::Runtime runtime("Evo settling", 1280, 800);
    runtime.reader().read_back(true);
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
    auto settings = evo::testing::bare(3, 0);
    settings.settling = true;
    settings.rest_cost = settings.speed_cost = 0;
    settings.lifespan = 100.5f;
    settings.population_limit = 3;
    settings.sense.radii = 64;
    settings.material_per_second = 4;
    settings.fire_wood_seconds = 1e6f;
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
        CHECK(is_color(pixel_at(runtime, hut + Vec2{0, 0.7f * unit}), roof));
        CHECK(is_color(pixel_at(runtime, hut + Vec2{0, -0.8f * unit}), wall));
        CHECK(is_color(pixel_at(runtime, hut + Vec2{0, -0.9f * settings.hut_shelter}), trodden));
    }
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
    const auto cart = camp.center + Vec2{settings.camp_radius * 0.6f, settings.camp_radius * 0.55f};
    CHECK(is_color(pixel_at(runtime, cart), wood));
    CHECK(is_color(pixel_at(runtime, cart + Vec2{0, 0.5f * unit}), wheel));
    CHECK(is_color(pixel_at(runtime, cart - Vec2{0, 0.5f * unit}), wheel));
}

TEST_CASE("a camp with industry shows its kiln, smoke, engine and mine") {
    kinetra::Runtime runtime("Evo industry", 1280, 800);
    runtime.reader().read_back(true);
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
    const auto danger = runtime.theme().colors.danger;
    const auto rim = evo::rim_color(runtime.theme(), hunter);
    CHECK((rim.r == danger.r && rim.g == danger.g && rim.b == danger.b));
    CHECK(is_color(pixel_at(runtime, hunter.position + side * (radius * 1.2f)), danger, 0.7f));
    CHECK_FALSE(
        is_color(pixel_at(runtime, hunter.position + side * (radius * 1.2f)), evo::tribe_color(1), 0.7f));
    CHECK(is_color(pixel_at(runtime, hunter.position - hunter.facing * (radius * 0.6f)),
                   {0.06f, 0.02f, 0.03f}));
}

TEST_CASE(
    "a recording films the session into a GIF of the window's picture, shrunk, and with --brain LAB's panel "
    "of a creature that stood above the window") {
    kinetra::Runtime runtime("Evo recording", 640, 400);
    auto session = evo::create_session(3, wanderers(2));
    evo::Recording recording;
    recording.seconds = 2;
    recording.speed = 4;
    recording.frames_per_second = 10;
    recording.shrink = 2;
    recording.brain = true;
    session->advance(0, {}, runtime.camera);
    runtime.camera.position.y -= 100;
    std::ostringstream out;
    CHECK(evo::record(runtime, *session, recording, out) == 6);
    const auto file = out.str();
    REQUIRE(file.size() > 1000);
    CHECK(file.substr(0, 6) == "GIF89a");
    CHECK(file.back() == ';');
    const auto word = [&](std::size_t at) {
        return static_cast<unsigned char>(file[at]) | static_cast<unsigned char>(file[at + 1]) << 8;
    };
    CHECK(word(6) >= 320);
    CHECK(word(8) >= 200);
    auto &application = session->application();
    CHECK(application.world().ticks() == 120);
    CHECK(application.ups == 240);
    CHECK(session->runs_every_due_tick());
    CHECK(application.lab());
    REQUIRE(application.panel_creature() != nullptr);
    CHECK_MESSAGE(evo::lab_panel(application, runtime.camera.viewport, nullptr, evo::theme()).has_value(),
                  "the recording's window has room for the panel");
    recording.speed = 0;
    CHECK_THROWS_AS(evo::record(runtime, *session, recording, out), std::invalid_argument);
}

TEST_CASE(
    "a recording holds the window's picture shrunk by whole blocks, also where the window does not divide") {
    for (const int shrink : {1, 3, 7, 8}) {
        CAPTURE(shrink);
        evo::Recording recording;
        recording.seconds = 0.5;
        recording.speed = 1;
        recording.frames_per_second = 1;
        recording.shrink = shrink;
        const auto filmed = film(3, recording);
        CHECK(filmed.pictures == 1);
        const auto &window = filmed.last;
        std::ostringstream expected;
        kinetra::GifWriter gif(expected, window.width / shrink, window.height / shrink, 100);
        gif.frame(kinetra::shrunk(window.rgba, window.width, window.height, shrink));
        gif.finish();
        CHECK_MESSAGE((filmed.file == expected.str()), "the file is the GIF of what the window showed");
    }
}

TEST_CASE("a recording has a picture for the start and for every frame, each shown for one frame's time") {
    struct Case {
        double seconds;
        int speed, frames_per_second;
        std::size_t pictures;
        int delay;
    };
    for (const auto &[seconds, speed, frames_per_second, pictures, delay] :
         {Case{2, 1, 1, 3, 100}, Case{2, 4, 10, 6, 10}, Case{1, 5, 20, 5, 5}, Case{0.5, 5, 100, 11, 1}}) {
        CAPTURE(frames_per_second);
        evo::Recording recording;
        recording.seconds = seconds;
        recording.speed = speed;
        recording.frames_per_second = frames_per_second;
        recording.shrink = 8;
        const auto filmed = film(3, recording);
        const auto found = pictures_of(filmed.file);
        CHECK(filmed.pictures == pictures);
        CHECK(found.delays == std::vector<int>(pictures, delay));
        CHECK(found.width == filmed.last.width / 8);
        CHECK(found.height == filmed.last.height / 8);
        CHECK(found.whole);
        CHECK_MESSAGE(found.ended, "the file ends once, after its last picture");
    }
}

TEST_CASE("a recording of the same world gives the same bytes, and a longer one goes on where it stopped") {
    evo::Recording recording;
    recording.seconds = 2;
    recording.speed = 4;
    recording.frames_per_second = 10;
    recording.shrink = 4;
    const auto first = film(3, recording), again = film(3, recording), other = film(4, recording);
    CHECK((first.file == again.file));
    CHECK((first.file != other.file));
    recording.seconds = 4;
    const auto longer = film(3, recording);
    CHECK(longer.pictures == 11);
    REQUIRE(longer.file.size() > first.file.size());
    CHECK((longer.file.substr(0, first.file.size() - 1) == first.file.substr(0, first.file.size() - 1)));
}

namespace {
evo::ListedScene first_scene() {
    evo::Application application(evo::testing::one_line());
    auto listed = evo::list_scenes(application, 2).scenes.at(0);
    REQUIRE(listed.scene.story.told_at == 109);
    listed.steps = 71;
    return listed;
}
}

TEST_CASE("the film of a scene has a picture for each frame until the scene ends, and is the same bytes "
          "twice (#647)") {
    const auto listed = first_scene();
    const auto film = [&] {
        kinetra::Runtime runtime("Evo scene", 640, 400);
        auto session = evo::create_session(evo::testing::one_line());
        std::ostringstream out;
        CHECK(evo::record_scene(runtime, *session, listed, {.frames_per_second = 5, .shrink = 4}, out) == 15);
        CHECK(session->application().world().ticks() == 180);
        return out.str();
    };
    const auto file = film();
    const auto found = pictures_of(file);
    CHECK(found.delays == std::vector<int>(15, 20));
    CHECK(found.whole);
    CHECK(found.ended);
    CHECK((film() == file));
}

TEST_CASE("the pictures of a scene carry its caption from the event on, and none before it (#647)") {
    const auto listed = first_scene();
    kinetra::Runtime runtime("Evo scene", 640, 400);
    auto session = evo::create_session(evo::testing::one_line());
    std::vector<bool> captions;
    evo::film_scene(runtime, *session, listed, 5, [&] {
        captions.push_back(std::ranges::any_of(session->explained().entries(), [](const auto &entry) {
            return entry.card == "evo.cinema.caption";
        }));
    });
    std::vector<bool> expected(15, true);
    std::fill_n(expected.begin(), 10, false);
    CHECK(captions == expected);
    CHECK_THROWS_AS(evo::film_scene(runtime, *session, listed, 7, [] {}), std::invalid_argument);
}

TEST_CASE("a film draws the land that nobody uncovered as if it were, and a window only what is uncovered "
          "(#647)") {
    kinetra::Runtime runtime("Evo land", 640, 400);
    runtime.reader().read_back(true);
    runtime.camera.pixels_per_unit = 4;
    runtime.camera.position = {-700, 900};
    const auto pictures = [&](bool uncovered) {
        auto world = evo::testing::one_line();
        if (uncovered)
            world.explore(evo::camera_view(runtime.camera));
        auto session = evo::create_session(std::move(world));
        session->render(runtime);
        auto window = runtime.reader().frame().rgba;
        session->show({}, runtime.camera);
        session->render(runtime);
        return std::pair{std::move(window), runtime.reader().frame().rgba};
    };
    const auto [window, film] = pictures(false);
    const auto [whole_window, whole_film] = pictures(true);
    CHECK((window != whole_window));
    CHECK((film == whole_film));
    CHECK((film == whole_window));
}

TEST_CASE("a recording holds nothing of the desktop's pointer, wherever it lies over the window (#1681)") {
    evo::Recording recording;
    recording.seconds = 0.5;
    recording.speed = 1;
    recording.frames_per_second = 10;
    recording.shrink = 2;
    const auto away = film(3, recording, Vec2{0, 0});
    for (const Vec2 over : {Vec2{320, 200}, Vec2{200, 260}}) {
        CAPTURE(over.x);
        CHECK((film(3, recording, over).file == away.file));
    }
}

TEST_CASE("a recording of an open brain holds nothing of the desktop's pointer beside its panel (#1681)") {
    evo::Recording recording;
    recording.seconds = 0.2;
    recording.speed = 1;
    recording.frames_per_second = 10;
    recording.shrink = 2;
    recording.brain = true;
    const auto away = film(3, recording, Vec2{0, 0});
    CHECK((film(3, recording, Vec2{120, 200}).file == away.file));
}

TEST_CASE("a recording that cannot be made is refused before a byte is written or the world moves") {
    kinetra::Runtime runtime("Evo refused recording", 640, 400);
    auto session = evo::create_session(3, wanderers(2));
    const auto refused = [&](auto change) {
        evo::Recording recording;
        change(recording);
        std::ostringstream out;
        CHECK_THROWS_AS(evo::record(runtime, *session, recording, out), std::invalid_argument);
        CHECK(out.str().empty());
        CHECK(session->application().world().ticks() == 0);
    };
    for (const double seconds :
         {0.0, -1.0, std::numeric_limits<double>::infinity(), std::numeric_limits<double>::quiet_NaN()}) {
        CAPTURE(seconds);
        refused([&](evo::Recording &recording) { recording.seconds = seconds; });
    }
    for (const int speed : {0, 1001}) {
        CAPTURE(speed);
        refused([&](evo::Recording &recording) { recording.speed = speed; });
    }
    for (const int frames_per_second : {0, 101}) {
        CAPTURE(frames_per_second);
        refused([&](evo::Recording &recording) { recording.frames_per_second = frames_per_second; });
    }
    for (const int shrink : {0, 9}) {
        CAPTURE(shrink);
        refused([&](evo::Recording &recording) { recording.shrink = shrink; });
    }
}

TEST_CASE(
    "a right click in the window opens the menu, whose FOOD scatters under the pointer, and the run says it "
    "was touched") {
    kinetra::Runtime runtime("Evo hand", 1280, 800);
    auto session = evo::create_session(1, wanderers(1), {});
    auto &application = session->application();
    application.time().set_paused(true);
    kinetra::SyntheticInput input;
    REQUIRE(runtime.poll(false));
    session->advance(0, input.next_frame(), runtime.camera);
    session->render(runtime);
    const auto before = application.world().food().size();
    const kinetra::Vec2 middle = runtime.camera.viewport / 2;
    const auto aimed = runtime.camera.screen_to_world(middle);
    input.move_to(middle).click(kinetra::MouseButton::right);
    session->advance(0, input.next_frame(), runtime.camera);
    CHECK(application.world().food().size() == before);
    evo::testing::press_line(*session, input, runtime.camera, "evo.hand.food");
    session->render(runtime);
    CHECK(application.world().ticks() == 0);
    REQUIRE(application.world().food().size() > before);
    CHECK(kinetra::distance(application.world().food().back(), aimed) <=
          application.world().settings().hand_radius);
    CHECK(session->status().find(" scattered ") != std::string::npos);
}

TEST_CASE("under the bitmap text fallback a drought's countdown ends at its right edge (#756)") {
    kinetra::Runtime runtime("Evo text fallback", 1280, 800);
    runtime.reader().read_back(true);
    runtime.renderer().force_text_fallback(true);
    REQUIRE_FALSE(runtime.renderer().text_available());
    auto session = evo::create_session(evo::stored_open_world());
    auto &application = session->application();
    application.set_view(evo::View::lab);
    application.time().set_paused(true);
    kinetra::SyntheticInput input;
    REQUIRE(runtime.poll(false));
    session->advance(0, input.next_frame(), runtime.camera);
    application.touch(evo::HandTool::drought, {});
    REQUIRE(application.world().drought_ticks() > 0);
    session->render(runtime);
    const auto &frame = runtime.reader().frame();
    const float scale = static_cast<float>(frame.width) / runtime.camera.viewport.x;
    int rightmost = -1;
    for (int y = static_cast<int>(12 * scale); y < static_cast<int>(19 * scale); ++y)
        for (int x = frame.width / 2; x < frame.width - static_cast<int>(6 * scale); ++x)
            if (is_color(frame.pixel(x, y), evo::drought_color))
                rightmost = std::max(rightmost, x);
    const float edge = (runtime.camera.viewport.x - 12) * scale;
    CHECK_MESSAGE((static_cast<float>(rightmost) >= edge - 3 * scale && static_cast<float>(rightmost) < edge),
                  "the countdown does not end at its edge: ", rightmost);
}

TEST_CASE(
    "the menu of a camp lights its hearth in the window, dims FIRE while the fire burns, and gives it food "
    "(#628, #694)") {
    kinetra::Runtime runtime("Evo hand", 1280, 800);
    runtime.reader().read_back(true);
    auto session = evo::create_session(evo::stored_open_world());
    auto &application = session->application();
    application.set_view(evo::View::lab);
    application.time().set_paused(true);
    application.map_folded = true;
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
    const auto use_hand = [&](std::string_view card) {
        evo::testing::use_hand(*session, input, runtime.camera, runtime.camera.world_to_screen(cold->center),
                               card);
        session->render(runtime);
    };
    const auto fire_filled = [&](kinetra::Color color) {
        const auto line = kinetra_lab::testing::rect_of(*session, "evo.hand.fire");
        REQUIRE(line.has_value());
        return has_color(runtime, line->corner + Vec2{5, 5}, line->corner + Vec2{7, 7}, color);
    };
    const auto &theme = kinetra::ui::overlay_theme(runtime);
    const auto flame = evo::hand_tool_color(theme, evo::HandTool::fire), dim = theme.colors.border;
    evo::testing::open_hand(*session, input, runtime.camera, runtime.camera.world_to_screen(cold->center));
    input.move_to(kinetra_lab::testing::rect_of(*session, "evo.hand.fire").value().center());
    session->advance(0, input.next_frame(), runtime.camera);
    session->render(runtime);
    CHECK(fire_filled(flame));
    CHECK_FALSE(fire_filled(dim));
    use_hand("evo.hand.fire");
    CHECK(cold->fire);
    CHECK(world.tally().hand_fires == 1);
    CHECK(world.tally().scattered == scattered);
    CHECK_FALSE(evo::testing::hand_open(*session));
    CHECK(session->status().find("fires by hand 1") != std::string::npos);
    use_hand("evo.hand.fire");
    CHECK(world.tally().hand_fires == 1);
    CHECK(evo::testing::hand_open(*session));
    CHECK_FALSE(fire_filled(flame));
    CHECK(fire_filled(dim));
    evo::testing::press_line(*session, input, runtime.camera, "evo.hand.food");
    CHECK_FALSE(application.selected());
    CHECK(world.tally().hand_fires == 1);
    CHECK(world.tally().scattered > scattered);
    CHECK(world.ticks() == tick);
    CHECK(application.touched() ==
          std::vector<std::pair<evo::HandTool, std::uint64_t>>{{evo::HandTool::food, world.tally().scattered},
                                                               {evo::HandTool::fire, 1}});
}

TEST_CASE(
    "the menu is drawn beside its camp: the lit line in its tool's colour, the others with their mark, and a "
    "dotted line to the camp (#628, #694)") {
    kinetra::Runtime runtime("Evo menu", 1280, 800);
    runtime.reader().read_back(true);
    auto session = evo::create_session(evo::stored_open_world());
    auto &application = session->application();
    application.time().set_paused(true);
    application.set_view(evo::View::lab);
    const auto &camps = application.world().camps();
    const auto cold =
        std::ranges::find_if(camps, [](const evo::Camp &camp) { return camp.hearth && !camp.fire; });
    REQUIRE(cold != camps.end());
    kinetra::SyntheticInput input;
    REQUIRE(runtime.poll(false));
    session->advance(0, input.next_frame(), runtime.camera);
    runtime.camera.position = cold->center;
    const Vec2 center = runtime.camera.viewport / 2;
    evo::testing::open_hand(*session, input, runtime.camera, center);
    const auto line = [&](std::string_view card) {
        const auto rect = kinetra_lab::testing::rect_of(*session, card);
        REQUIRE(rect.has_value());
        return *rect;
    };
    const auto light = [&](std::string_view card) {
        input.move_to(line(card).center());
        session->advance(0, input.next_frame(), runtime.camera);
        session->render(runtime);
    };
    const auto filled = [&](std::string_view card, kinetra::Color color) {
        const auto corner = line(card).corner;
        return has_color(runtime, corner + Vec2{5, 5}, corner + Vec2{7, 7}, color);
    };
    const auto marked = [&](std::string_view card, kinetra::Color color) {
        const auto rect = line(card);
        return has_color(runtime, rect.corner, {rect.corner.x + 24, rect.bottom()}, color);
    };
    const auto &theme = kinetra::ui::overlay_theme(runtime);
    const auto color = [&](evo::HandTool tool) { return evo::hand_tool_color(theme, tool); };
    light("evo.hand.fire");
    CHECK(filled("evo.hand.fire", color(evo::HandTool::fire)));
    CHECK_FALSE(filled("evo.hand.food", color(evo::HandTool::food)));
    CHECK(marked("evo.hand.food", color(evo::HandTool::food)));
    CHECK(marked("evo.hand.wood", color(evo::HandTool::wood)));
    light("evo.hand.stone");
    CHECK(filled("evo.hand.stone", color(evo::HandTool::stone)));
    CHECK(marked("evo.hand.fire", color(evo::HandTool::fire)));
    const auto menu = line("evo.hand.menu");
    REQUIRE(menu.left() > center.x);
    CHECK_MESSAGE(has_color(runtime, {center.x + 20, center.y - 3}, {menu.left() - 2, center.y + 3},
                            theme.colors.accent),
                  "a dotted line runs from the menu to its camp");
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
    const auto grazer_color = evo::creature_color(1, striped);
    CHECK(grazer_color.r != doctest::Approx(evo::tribe_color(1).r));
    CHECK(
        is_color(pixel_at(runtime, grazer.position - grazer.facing * (0.65f * radius)), grazer_color, 0.7f));
    CHECK(is_color(pixel_at(runtime, grazer.position - grazer.facing * (0.92f * radius)), evo::tribe_color(1),
                   0.7f));
    CHECK(is_color(pixel_at(runtime, grazer.position), grazer_color, 0.7f * 0.35f));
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
    const auto opposite = evo::creature_color(0, {.hue = 0.5f});
    CHECK(opposite.r == doctest::Approx(std::min({red.r, red.g, red.b})));
    CHECK(opposite.b == doctest::Approx(std::max({red.r, red.g, red.b})));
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
    const auto color = evo::creature_color(1, {});
    const auto filled = [&](const evo::Creature &creature, Vec2 offset) {
        return is_color(pixel_at(runtime, creature.position + offset * radius), color, 0.7f);
    };
    const auto &big = creatures[0], &little = creatures[1], &long_one = creatures[2];
    const auto side = [](const evo::Creature &creature) { return kinetra::perpendicular(creature.facing); };
    CHECK(filled(big, side(big) * 1.5f));
    CHECK(filled(big, -big.facing * 1.5f));
    CHECK(filled(little, {}));
    CHECK_FALSE(filled(little, side(little) * 0.7f));
    CHECK(filled(long_one, -long_one.facing * 1.5f));
    CHECK_FALSE(filled(long_one, side(long_one) * 0.7f));
    CHECK(filled(long_one, side(long_one) * 0.3f));
}

TEST_CASE("legs swing by the gait, and a long body bends by it (#652)") {
    const evo::Pose pose{{1, 2}, {0, 1}};
    const auto side = kinetra::perpendicular(pose.facing);
    const auto rest = evo::limbs(pose, 0, 1, 0), swung = evo::limbs(pose, 0, 1, 1.2f);
    REQUIRE(rest.count == 4);
    REQUIRE(swung.count == 4);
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
    const auto round = evo::body_spine(leaning, 0, 1, 0);
    CHECK(kinetra::dot(round.front() - pose.position, left) == doctest::Approx(0.15f));
    CHECK(kinetra::dot(round.front() - pose.position, pose.facing) == doctest::Approx(0).epsilon(1e-6));
    const auto legs = evo::limbs(pose, 0, 1, 0.4f), leaning_legs = evo::limbs(leaning, 0, 1, 0.4f);
    for (std::size_t leg = 0; leg < legs.count; ++leg)
        CHECK(legs.at[leg] == leaning_legs.at[leg]);
    leaning.lean = -0.5f;
    CHECK(kinetra::dot(evo::body_spine(leaning, 0, 1, 0).front() - pose.position, left) ==
          doctest::Approx(-0.15f));
    CHECK(evo::body_spine(pose, 0, 1, 0).front() == pose.position);
    leaning.lean = 1;
    const auto straight = evo::body_spine(pose, 2, 1, 0), shifted = evo::body_spine(leaning, 2, 1, 0);
    for (std::size_t bead = 0; bead < straight.size(); ++bead)
        CHECK(kinetra::dot(shifted[bead] - straight[bead], left) == doctest::Approx(0.3f));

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
    CHECK_FALSE(is_color(pixel_at(runtime, pose.position - left * (0.95f * radius)), rim, brightness));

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

TEST_CASE(
    "under flow the statistics show the flows panel of the last whole minute in debug mode (#653, #1071)") {
    kinetra::Runtime runtime("Evo flows", 1280, 800);
    runtime.reader().read_back(true);
    const auto placed = evo::flows_panel({12, 300});
    CHECK(placed.bounds.min == Vec2{12, 300 - evo::flows_panel_size.y});
    CHECK(placed.bounds.max == Vec2{12 + evo::flows_panel_size.x, 300});
    const auto drawn = [&](const evo::Application &application) {
        const auto sheet = evo::statistics_sheet(application, runtime.camera.viewport, nullptr,
                                                 kinetra::ui::overlay_theme(runtime));
        REQUIRE(sheet.has_value());
        REQUIRE(sheet->flows.has_value());
        REQUIRE(sheet->census.has_value());
        CHECK_FALSE(sheet->flows->bounds.overlaps(
            {sheet->census->bounds.corner, sheet->census->bounds.corner + sheet->census->bounds.size}));
        return *sheet->flows;
    };
    const auto band_rows = [&](const evo::FlowsPanel &panel, std::size_t box, kinetra::Color color) {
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
        auto session = evo::create_session(2, founders, settings);
        session->run_every_due_tick();
        auto &application = session->application();
        application.ups = 600;
        application.statistics = application.debug = true;
        kinetra::SyntheticInput input;
        const auto frame = [&](double elapsed) {
            REQUIRE(runtime.poll(false));
            session->advance(elapsed, input.next_frame(), runtime.camera);
            session->render(runtime);
        };
        frame(0);
        CHECK_FALSE(application.minute_flows());
        if (ecology == evo::Ecology::flow)
            CHECK(band_rows(drawn(application), 0, evo::light_flow_color) == 0);
        while (application.world().seconds() < 61)
            frame(0.1);
        if (ecology == evo::Ecology::pieces) {
            CHECK_FALSE(application.minute_flows());
            const auto sheet = evo::statistics_sheet(application, runtime.camera.viewport, nullptr,
                                                     kinetra::ui::overlay_theme(runtime));
            REQUIRE(sheet.has_value());
            CHECK(sheet->census.has_value());
            CHECK_FALSE_MESSAGE(sheet->flows.has_value(), "without plants nothing flows");
            continue;
        }
        const auto &minute = application.minute_flows();
        REQUIRE(minute);
        CHECK(minute->minute == 1);
        CHECK(minute->flows.light > 0);
        const auto panel = drawn(application);
        const auto light = band_rows(panel, 0, evo::light_flow_color),
                   eaten = band_rows(panel, 1, evo::plants_flow_color);
        CHECK(light >= static_cast<int>(evo::flows_band_most) - 2);
        CHECK(eaten > 0);
        CHECK(eaten < light);
        CHECK(std::abs(static_cast<float>(eaten) -
                       evo::flows_band(minute->flows.intake[0], minute->flows.light)) <= 2);
        CHECK(lit_pixels(runtime, panel.litter.min, panel.litter.max) > 0);
        CHECK(lit_pixels(runtime, panel.heat.min, panel.heat.max) > 0);
        application.restart();
        frame(0);
        CHECK_FALSE(application.minute_flows());
    }
    CHECK(evo::flows_band(0, 10) == 0);
    CHECK(evo::flows_band(10, 10) == evo::flows_band_most);
    CHECK(evo::flows_band(1e-9, 10) == evo::flows_band_least);
    CHECK(evo::flows_band(2.5, 10) == doctest::Approx(evo::flows_band_most / 2));
}

TEST_CASE("the census bars follow a changed count over frames, and snap to it in calm") {
    kinetra::Runtime runtime("Evo census motion", 1280, 800);
    std::mt19937 random(5);
    const std::vector<evo::Founder> founders{{evo::Brain::random(random, 0.6f), 0, evo::Role::grazer},
                                             {evo::Brain::random(random, 0.6f), 1, evo::Role::grazer}};
    evo::Application application(3, founders, evo::WorldSettings{});
    const auto moved = [&](const kinetra::ui::Theme &theme) {
        runtime.set_theme(theme);
        kinetra::ui::FrameState state;
        const auto draw = [&] {
            runtime.begin();
            evo::draw_census(runtime, application,
                             evo::census_layout(evo::census_panel(application), theme, 1, {12, 700}), state);
            runtime.end();
        };
        state.advance(1.0 / 60);
        draw();
        REQUIRE_FALSE(state.followed.empty());
        std::vector<float> targets;
        for (auto &followed : state.followed) {
            targets.push_back(followed.follower.target());
            followed.follower.snap(followed.follower.target() + 10);
        }
        state.advance(1.0 / 60);
        draw();
        REQUIRE(state.followed.size() == targets.size());
        std::vector<float> offsets;
        for (std::size_t value = 0; value < targets.size(); ++value) {
            CHECK(state.followed[value].follower.target() == targets[value]);
            offsets.push_back(state.followed[value].follower.value() - targets[value]);
        }
        return offsets;
    };
    for (const float offset : moved(evo::theme())) {
        CHECK(offset > 0);
        CHECK(offset < 10);
    }
    for (const float offset : moved(kinetra::ui::theme_for({.calm = true}, evo::theme())))
        CHECK(offset == 0);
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

    evo::Application open(evo::stored_open_world());
    CHECK(evo::tribe_origin(open.world(), 0) == "Meadow");
    CHECK(evo::tribe_origin(open.world(), 1) == "Maze");
    CHECK(evo::tribe_origin(open.world(), 2) == "Rift");
    CHECK(evo::tribe_origin(open.world(), 3) == "Open");
    const auto settled = evo::census_panel(open);
    CHECK(settled.crafts == evo::craft_count);
    REQUIRE_FALSE(settled.tribes.empty());

    const auto &theme = kinetra::ui::default_theme();
    const float scale = kinetra::DebugMenu::scale(camera.viewport);
    const auto layout = evo::census_layout(settled, theme, scale, {12, 700});
    const auto inside = [&](const kinetra::ui::Rect &rect) {
        return rect.left() >= layout.bounds.left() && rect.right() <= layout.bounds.right() &&
               rect.top() >= layout.bounds.top() && rect.bottom() <= layout.bounds.bottom();
    };
    CHECK(layout.bounds.left() == 12);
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
    open.statistics = open.debug = open.map_folded = true;
    const auto sheet = evo::statistics_sheet(open, camera.viewport, nullptr, theme);
    REQUIRE(sheet.has_value());
    REQUIRE(sheet->census.has_value());
    CHECK(sheet->census->bounds.top() > sheet->bounds.top());
    CHECK(sheet->census->bounds.right() < evo::brain_panel(camera.viewport).bounds.min.x);
}

TEST_CASE("the census panel draws a swatch in each tribe's color of the theme (#629)") {
    kinetra::Runtime runtime("Evo census", 1280, 800);
    runtime.reader().read_back(true);
    auto session = evo::create_session(evo::stored_open_world());
    auto &application = session->application();
    application.time().set_paused(true);
    application.statistics = application.debug = application.map_folded = true;
    kinetra::SyntheticInput input;
    REQUIRE(runtime.poll(false));
    session->advance(0, input.next_frame(), runtime.camera);
    session->render(runtime);

    const auto viewport = runtime.camera.viewport;
    const auto &theme = kinetra::ui::overlay_theme(runtime);
    const auto panel = evo::census_panel(application);
    const auto sheet = evo::statistics_sheet(application, viewport, nullptr, theme);
    REQUIRE(sheet.has_value());
    REQUIRE(sheet->census.has_value());
    const auto &layout = *sheet->census;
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
    CHECK(lit_pixels(runtime, layout.bounds.corner, layout.bounds.corner + layout.bounds.size) > 0);
}

TEST_CASE("in debug mode the window draws Evo's statistics strip: a lit dot and a filled UPS bar while the "
          "world runs, a "
          "dim dot and an empty bar while it is paused (#1237)") {
    kinetra::Runtime runtime("Evo statistics", 1280, 800);
    runtime.reader().read_back(true);
    auto session = evo::create_session(evo::stored_open_world());
    auto &application = session->application();
    application.statistics = application.debug = true;
    kinetra::SyntheticInput input;
    const auto viewport = runtime.camera.viewport;
    const auto &theme = kinetra::ui::overlay_theme(runtime);
    for (const bool paused : {false, true}) {
        CAPTURE(paused);
        application.time().set_paused(paused);
        for (int frame = 0; frame < 130; ++frame) {
            REQUIRE(runtime.poll(false));
            session->advance(1.0 / 60, input.next_frame(), runtime.camera);
        }
        session->render(runtime);
        const auto sheet = evo::statistics_sheet(application, viewport, nullptr, theme);
        REQUIRE(sheet.has_value());
        REQUIRE(sheet->strip.has_value());
        const auto &strip = *sheet->strip;
        const auto &row = strip.layout.rows.front();
        REQUIRE(row[0].dot.has_value());
        REQUIRE(row[1].meter.has_value());
        const auto &track = row[1].meter->track;
        const auto &frame = runtime.reader().frame();
        const float scale = static_cast<float>(frame.width) / viewport.x;
        const auto pixel = [&](Vec2 at) {
            return frame.pixel(static_cast<int>(at.x * scale), static_cast<int>(at.y * scale));
        };
        CHECK(is_color(pixel(row[0].dot->center()), paused ? theme.colors.dim : theme.colors.on));
        CHECK(is_color(pixel(track.center()), theme.colors.accent) == !paused);
        CHECK(lit_pixels(runtime, row[2].value.corner, row[2].value.corner + row[2].value.size) > 0);
    }
}

TEST_CASE("the window draws the lives as a bar of four colors, two rings from the top clockwise, lit icons "
          "for what stands and dim ones for what does not (#1071)") {
    for (const Vec2 viewport : {Vec2{1280, 720}, Vec2{390, 844}}) {
        CAPTURE(viewport.x);
        kinetra::Runtime runtime("Evo lives", static_cast<int>(viewport.x), static_cast<int>(viewport.y));
        runtime.reader().read_back(true);
        std::mt19937 random(7);
        evo::WorldSettings settings;
        settings.settling = true;
        const std::vector<evo::Founder> founders{{evo::Brain::random(random, 0.6f), 0},
                                                 {evo::Brain::random(random, 0.6f), 1}};
        evo::World lived(settings, 7, founders);
        while (lived.tally().starved == 0)
            lived.tick();
        auto session = evo::create_session(std::move(lived));
        auto &application = session->application();
        application.time().set_paused(true);
        application.statistics = true;
        kinetra::SyntheticInput input;
        input.move_to({viewport.x / 2, viewport.y / 3});
        REQUIRE(runtime.poll(false));
        session->advance(0, input.next_frame(), runtime.camera);
        session->render(runtime);
        const auto &theme = kinetra::ui::overlay_theme(runtime);
        const auto sheet = evo::statistics_sheet(application, viewport, nullptr, theme);
        REQUIRE(sheet.has_value());
        const auto &picture = sheet->picture;
        const auto pixel = [&](Vec2 at) {
            const auto &frame = runtime.reader().frame();
            const float scale = static_cast<float>(frame.width) / viewport.x;
            return frame.pixel(static_cast<int>(at.x * scale), static_cast<int>(at.y * scale));
        };
        REQUIRE(picture.parts.size() >= 2);
        for (const auto &part : picture.parts)
            for (const auto end :
                 {evo::LifeEnd::starved, evo::LifeEnd::aged, evo::LifeEnd::caught, evo::LifeEnd::alive})
                CHECK(is_color(pixel(part.bar.corner + Vec2{2, 2}), evo::life_color(end)) ==
                      (end == part.end));
        REQUIRE(picture.rings.size() == 2);
        for (const auto &ring : picture.rings) {
            const auto lit = [&](float turn) {
                const auto away =
                    kinetra::rotated(Vec2{0, -ring.radius}, turn * 2 * std::numbers::pi_v<float>);
                return is_color(pixel(ring.center + away), ring.color);
            };
            CAPTURE(ring.share);
            REQUIRE(ring.share > 0.1f);
            REQUIRE(ring.share < 0.9f);
            CHECK(lit(ring.share / 2));
            CHECK(lit(0.04f));
            CHECK_FALSE(lit(0.96f));
            CHECK_FALSE(lit((1 + ring.share) / 2));
        }

        const auto hue = [&](const evo::BuiltIcon &icon) {
            int most = 0;
            for (float y = icon.icon.top(); y < icon.icon.bottom(); ++y)
                for (float x = icon.icon.left(); x < icon.icon.right(); ++x)
                    most = std::max<int>(most, pixel({x, y})[0]);
            return most;
        };
        REQUIRE(picture.icons.size() == 8);
        bool lit = false, dim = false;
        for (const auto &icon : picture.icons) {
            CAPTURE(static_cast<int>(icon.built));
            CHECK((hue(icon) > 100) == icon.lit);
            lit = lit || icon.lit;
            dim = dim || !icon.lit;
        }
        CHECK(lit);
        CHECK(dim);
        CHECK(lit_pixels(runtime, picture.curve->bounds.corner,
                         picture.curve->bounds.corner + picture.curve->bounds.size) > 0);
    }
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
    application.touch(evo::HandTool::food, world.bounds().max - Vec2{4, 4});
    frame();
    const auto food = evo::food_grid(world, world.bounds(), evo::overlay_cell);
    const auto most = std::ranges::max_element(food.values()) - food.values().begin();
    const auto spot = food.center(food.cell(static_cast<std::size_t>(most)));
    const auto ground = pixel_at(runtime, spot);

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

    const auto scattered = world.tally().scattered;
    input.move_to(row.center()).click(kinetra::MouseButton::right);
    frame();
    CHECK(world.tally().scattered == scattered);
    CHECK_FALSE(evo::testing::hand_open(*session));
    CHECK(application.legend_hidden.empty());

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

TEST_CASE("the chronicle tells a raised store in words and with a card of its own (#580)") {
    const std::vector<evo::Event> chronicle{{2400, evo::EventKind::store_built, 0}};
    const auto feed = evo::chronicle_feed(chronicle, 270, 0.1f, kinetra::ui::Motion{});
    REQUIRE(feed.size() == 1);
    CHECK(feed[0].words == "raised a store");
    CHECK(feed[0].card == "evo.chronicle.store_built");
    CHECK_FALSE(feed[0].discovery);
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
    const std::vector<evo::Event> chronicle{{0, evo::EventKind::camp_founded, 0},
                                            {9000, evo::EventKind::fire_lit, 0}};
    const auto feed = evo::chronicle_feed(chronicle, 900, 0.1f, moving);
    CHECK(feed[0].alpha == 1);
    CHECK(feed[1].alpha == doctest::Approx(evo::feed_faintest));
    for (const auto &entry : evo::chronicle_feed(chronicle, 900, 0.1f, kinetra::ui::calm_motion))
        CHECK(entry.alpha == 1);
}

TEST_CASE("the chronicle feed ends at its corner with a row per entry, and in debug mode stands on the sheet "
          "above the picture, clear of the brain (#629, #1071)") {
    const auto &theme = kinetra::ui::default_theme();
    const Vec2 viewport{1280, 800};
    const float scale = kinetra::DebugMenu::scale(viewport);
    const auto layout = evo::feed_layout(5, theme, scale, {1268, 500});
    CHECK(layout.rows.size() == 5);
    CHECK(layout.bounds.right() == doctest::Approx(1268));
    CHECK(layout.bounds.bottom() == doctest::Approx(500));
    for (std::size_t row = 0; row < layout.rows.size(); ++row) {
        CHECK(layout.bounds.contains(layout.rows[row].center()));
        if (row > 0)
            CHECK(layout.rows[row].top() > layout.rows[row - 1].top());
    }
    evo::Application application(evo::stored_open_world());
    application.statistics = application.map_folded = true;
    const auto feed = [&](Vec2 window) {
        const auto sheet = evo::statistics_sheet(application, window, nullptr, theme);
        REQUIRE(sheet.has_value());
        if (sheet->chronicle)
            CHECK(sheet->chronicle->bounds.bottom() <= sheet->picture.bounds.top());
        return sheet->chronicle;
    };
    CHECK_FALSE(feed(viewport).has_value());
    application.debug = true;
    CHECK(feed(viewport).has_value());
    application.follow(application.world().creatures().front().id);
    REQUIRE(application.whole_brain() != nullptr);
    const auto brain = evo::attention_panel(viewport);
    if (const auto beside = feed(viewport))
        CHECK((beside->bounds.top() >= brain.max.y || beside->bounds.left() >= brain.max.x));
    const Vec2 tall{1280, 1800};
    const auto below = feed(tall);
    REQUIRE(below.has_value());
    CHECK(below->bounds.top() >= evo::attention_panel(tall).max.y);
}

TEST_CASE("Evo draws its touch controls only while touch is the device, and its statistics sheet across the "
          "bottom") {
    kinetra::Runtime runtime("Evo touch drawing", 844, 390);
    runtime.reader().read_back(true);
    auto session = evo::create_session(3, wanderers(1));
    session->application().time().set_paused(true);
    kinetra::SyntheticInput input;
    input.move_to({422, 195});
    auto layout = evo::touch_controls();
    layout.read(kinetra::SyntheticInput{}.next_frame(), evo::bindings(), {}, runtime.camera.viewport);
    const auto next_group = layout.states().back();
    const auto frame_at = [&](const kinetra::Input &frame_input) {
        REQUIRE(runtime.poll(false));
        session->advance(0, frame_input, runtime.camera);
        session->render(runtime);
        const auto pixel = runtime.reader().frame().pixel(int(next_group.center.x + next_group.radius - 2),
                                                          int(next_group.center.y));
        return std::array{pixel[0], pixel[1], pixel[2]};
    };
    const auto without = frame_at(input.next_frame());
    frame_at(input.touch_tap(1, {422, 100}).next_frame());
    const auto with = frame_at(input.next_frame());
    CHECK_MESSAGE(with != without, "the G button must show while touch is the device");

    auto shown = evo::touch_controls();
    kinetra::Actions<evo::PlayAction> touched;
    touched.device = kinetra::Device::touch;
    touched.read = true;
    shown.read(kinetra::SyntheticInput{}.next_frame(), evo::bindings(), touched, runtime.camera.viewport);
    REQUIRE(shown.shown());
    CHECK_FALSE(evo::statistics_sheet(session->application(), runtime.camera.viewport, &shown).has_value());
    session->application().statistics = true;
    const auto sheet = evo::statistics_sheet(session->application(), runtime.camera.viewport, &shown);
    REQUIRE(sheet.has_value());
    CHECK(sheet->bounds.left() == 0);
    CHECK(sheet->bounds.right() == runtime.camera.viewport.x);
    CHECK(sheet->bounds.bottom() == runtime.camera.viewport.y);
    CHECK_FALSE(sheet->strip.has_value());
    CHECK_FALSE(sheet->picture.parts.empty());
    CHECK(sheet->bounds.contains(sheet->picture.bounds.center()));
    const auto desk = evo::statistics_sheet(session->application(), runtime.camera.viewport, &layout);
    REQUIRE(desk.has_value());
    CHECK(desk->bounds.bottom() == runtime.camera.viewport.y);
    CHECK(desk->picture.parts.size() == sheet->picture.parts.size());
    session->application().statistics = false;

    frame_at(input.move_to({430, 195}).next_frame());
    CHECK_MESSAGE(frame_at(input.next_frame()) == without, "the mouse must hide the controls");
}

TEST_CASE(
    "a drought started from the menu draws its countdown and its band along the window's edges, a thin band "
    "already while its line is lit (#694)") {
    kinetra::Runtime runtime("Evo drought", 1280, 800);
    runtime.reader().read_back(true);
    auto session = evo::create_session(evo::stored_open_world());
    auto &application = session->application();
    application.set_view(evo::View::lab);
    application.time().set_paused(true);
    kinetra::SyntheticInput input;
    REQUIRE(runtime.poll(false));
    input.move_to({640, 500});
    session->advance(0, input.next_frame(), runtime.camera);
    const auto drought = kinetra::Color{0.86f, 0.74f, 0.42f};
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
    const auto edge = [&] {
        const auto &frame = runtime.reader().frame();
        const float scale = static_cast<float>(frame.width) / runtime.camera.viewport.x;
        std::vector<std::array<std::uint8_t, 4>> pixels;
        for (float x = 0; x < 4; ++x)
            pixels.push_back(
                frame.pixel(static_cast<int>((x + 0.5f) * scale), static_cast<int>(300 * scale)));
        return pixels;
    };
    const auto bare = edge();

    evo::testing::open_hand(*session, input, runtime.camera, {640, 500});
    REQUIRE(evo::testing::hand_open(*session));
    session->render(runtime);
    CHECK_MESSAGE(edge() == bare, "no band while another line is lit");
    input.move_to(kinetra_lab::testing::rect_of(*session, "evo.hand.drought").value().center());
    session->advance(0, input.next_frame(), runtime.camera);
    session->render(runtime);
    if (evo::drought_look == evo::DroughtLook::frame) {
        const auto lit = edge();
        CHECK(lit[0] != bare[0]);
        CHECK(lit[1] != bare[1]);
        CHECK(lit[2] == bare[2]);
        CHECK(lit[3] == bare[3]);
    }
    evo::testing::press_line(*session, input, runtime.camera, "evo.hand.drought");
    REQUIRE(application.world().drought_ticks() > 0);
    CHECK_FALSE(evo::testing::hand_open(*session));
    session->render(runtime);
    CHECK(drawn_in(15, right - 100, right - 12));
    if (evo::drought_look == evo::DroughtLook::frame) {
        CHECK(drawn_in(300, 0, 4));
        CHECK(drawn_in(300, right - 4, right));
    }
}

TEST_CASE("a flood is drawn as blue water that rises, stands and falls, with waves that lie still in a calm "
          "picture (#694)") {
    kinetra::Runtime runtime("Evo flood", 640, 480);
    runtime.reader().read_back(true);
    auto settings = evo::testing::bare(1, 0);
    settings.half_extents = {30, 30};
    settings.flood_seconds = 20;
    const auto dry = evo::testing::with_creature_at(
        evo::World(settings, 3, std::vector<evo::Founder>{{evo::testing::steady(0, 0), 0}}), 0, {-20, -20});
    auto flooded = dry;
    REQUIRE(flooded.start_flood({0, 0}));
    using Pixels = std::vector<std::array<std::uint8_t, 4>>;
    const auto line = [&](const evo::World &start, int ticks, bool calm = false) {
        auto world = start;
        evo::testing::run(world, ticks);
        auto memory = std::make_shared<kinetra_lab::GuideMemory>();
        memory->accessibility->calm = calm;
        auto session = evo::create_session(std::move(world), memory);
        session->application().time().set_paused(true);
        kinetra::SyntheticInput input;
        REQUIRE(runtime.poll(false));
        session->advance(0, input.next_frame(), runtime.camera);
        runtime.camera.position = {0, 0};
        runtime.camera.pixels_per_unit = 16;
        session->render(runtime);
        const auto &frame = runtime.reader().frame();
        const float scale = static_cast<float>(frame.width) / runtime.camera.viewport.x;
        Pixels pixels;
        for (int step = 0; step < 60; ++step) {
            const auto at = runtime.camera.world_to_screen({static_cast<float>(step) / 8, 0}) * scale;
            pixels.push_back(frame.pixel(static_cast<int>(at.x), static_cast<int>(at.y)));
        }
        return pixels;
    };
    const auto blue = [](const Pixels &pixels) {
        return std::ranges::count_if(
            pixels, [](const auto &pixel) { return pixel[2] > pixel[0] + 40 && pixel[2] > pixel[1] + 20; });
    };
    constexpr std::size_t near_the_edge = 40;
    const auto ground = line(dry, 0), standing = line(flooded, 300);
    CHECK(blue(ground) == 0);
    CHECK(blue(standing) >= 47);
    CHECK(blue(standing) <= 49);
    CHECK(standing.back() == ground.back());
    CHECK(line(flooded, 0)[near_the_edge] != standing[near_the_edge]);
    CHECK(line(flooded, 1195)[near_the_edge] != standing[near_the_edge]);
    CHECK(line(flooded, 330) != standing);
    CHECK(line(flooded, 330, true) == line(flooded, 300, true));
    CHECK(line(flooded, 1200) == ground);
}

TEST_CASE("a flood on a ford is drawn over the ford and the river and has its card there, in every view, and "
          "walls and rocks stand out of it (#694)") {
    kinetra::Runtime runtime("Evo flooded ford", 640, 480);
    runtime.reader().read_back(true);
    const kinetra::Color blue{0.11f, 0.27f, 0.42f}, rock{0.30f, 0.31f, 0.34f};
    struct Seen {
        int blue{}, flood{}, ford{};
        bool stone{};
    };
    const auto seen = [&](const evo::World &world, Vec2 middle, Vec2 spread, kinetra::SceneView view,
                          float zoom = 24) {
        auto memory = std::make_shared<kinetra_lab::GuideMemory>();
        memory->accessibility->calm = true;
        memory->view = view;
        auto session = evo::create_session(world, memory);
        session->application().time().set_paused(true);
        session->application().statistics = false;
        kinetra::SyntheticInput input;
        REQUIRE(runtime.poll(false));
        session->advance(0, input.next_frame(), runtime.camera);
        runtime.camera.position = middle;
        runtime.camera.pixels_per_unit = zoom;
        session->advance(0, input.next_frame(), runtime.camera);
        session->render(runtime);
        const kinetra::SceneCamera eye{runtime.camera, view};
        const auto &frame = runtime.reader().frame();
        const float scale = static_cast<float>(frame.width) / runtime.camera.viewport.x;
        Seen found;
        for (int across = 0; across < 10; ++across)
            for (int up = 0; up < 10; ++up) {
                const Vec2 share{(static_cast<float>(across) - 4.5f) / 5,
                                 (static_cast<float>(up) - 4.5f) / 5};
                const Vec2 at = middle + Vec2{spread.x * share.x, spread.y * share.y};
                const auto pixel = eye.screen(kinetra::at_height(at, 0));
                REQUIRE(pixel);
                const auto color =
                    frame.pixel(static_cast<int>(pixel->x * scale), static_cast<int>(pixel->y * scale));
                found.blue += is_color(color, blue) ? 1 : 0;
                found.stone = found.stone || is_color(color, rock);
                const auto *top = kinetra::ui::explained_at(session->explained(), *pixel, eye);
                REQUIRE(top);
                found.flood += top->card == "evo.object.flood" ? 1 : 0;
                found.ford += top->card.ends_with("_ford") ? 1 : 0;
            }
        return found;
    };
    const auto flooded = [](evo::World world, Vec2 at) {
        REQUIRE(world.start_flood(at));
        evo::testing::run(world, 300);
        return world;
    };
    auto settings = evo::regions_settings();
    settings.founders = settings.food_at_start = 0;
    settings.food_per_second = settings.material_per_second = 0;
    auto small = evo::river_settings();
    small.founders = small.food_at_start = 0;
    small.food_per_second = small.material_per_second = 0;
    using enum evo::Ford;
    for (const auto &[rules, ford] : {std::pair{settings, wide}, {small, narrow}}) {
        const evo::World dry(rules, 3, {});
        const auto &river = *dry.river();
        const Vec2 middle = river.ford_center(ford);
        const Vec2 half{(river.far_x - river.near_x) / 2,
                        river.ford_high[static_cast<std::size_t>(ford)] - middle.y};
        const auto open = seen(dry, middle, half, {});
        CHECK(open.ford == 100);
        CHECK(open.blue == 0);
        const auto wet = flooded(dry, middle);
        for (const auto view : {kinetra::SceneView{}, kinetra::angled_view, kinetra::perspective_view}) {
            if (ford == narrow && view != kinetra::SceneView{})
                continue;
            const auto shut = seen(wet, middle, half, view);
            CHECK(shut.flood == 100);
            CHECK(shut.blue > 60);
        }
        if (ford == wide) {
            const auto region = seen(wet, middle, half, {}, evo::region_zoom);
            CHECK(region.flood == 100);
            CHECK(region.blue > 60);
        }
    }
    const auto maze = evo::region_place(evo::Region::maze).area;
    const evo::World land(settings, 3, {});
    const auto at_the_wall = maze.min + Vec2{8, 10};
    CHECK(seen(flooded(land, at_the_wall), at_the_wall, {3, 3}, {}).stone);
}

TEST_CASE("the card of a flood ends with its water at the edge of a walled world (#694)") {
    auto settings = evo::testing::bare(1, 0);
    evo::World world(settings, 3, std::vector<evo::Founder>{{evo::testing::steady(0, 0), 0}});
    REQUIRE(world.start_flood({10, 0}));
    auto session = evo::create_session(std::move(world), std::make_shared<kinetra_lab::GuideMemory>());
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    kinetra::SyntheticInput input;
    session->advance(0, input.next_frame(), camera);
    camera.position = {12, 0};
    camera.pixels_per_unit = 30;
    session->advance(0, input.next_frame(), camera);
    const auto card = [&](Vec2 at) {
        const auto *top = kinetra::ui::explained_at(session->explained(), camera.world_to_screen(at), camera);
        return top ? top->card : std::string();
    };
    for (const float up : {-3.f, 0.f, 3.f}) {
        CHECK(card({11.9f, up}) == "evo.object.flood");
        CHECK(card({12.4f, up}) != "evo.object.flood");
    }
    CHECK(card({4.1f, 0}) == "evo.object.flood");
    CHECK(card({3.9f, 0}) != "evo.object.flood");
}

TEST_CASE("the bar of levels that gives way to the hand's menu is not drawn beside it (#694, #630)") {
    kinetra::Runtime runtime("Evo bar", 844, 390);
    runtime.reader().read_back(true);
    auto session = evo::create_session(evo::stored_open_world());
    auto &application = session->application();
    application.set_view(evo::View::lab);
    application.time().set_paused(true);
    application.rules_open = application.map_folded = false;
    kinetra::SyntheticInput input;
    REQUIRE(runtime.poll(false));
    evo::testing::wake_touch(*session, input, runtime.camera, runtime.camera.viewport / 2);
    application.follow(application.world().creatures().front().id);
    kinetra_lab::testing::run(*session, input, runtime.camera, 2);
    const auto bar = kinetra_lab::testing::rect_of(*session, "evo.zoom.bar");
    REQUIRE(bar);
    const auto shown = [&] {
        session->render(runtime);
        return has_color(runtime, {bar->left(), bar->bottom() - 8}, {bar->left() + 1, bar->bottom() - 4},
                         runtime.theme().colors.border);
    };
    CHECK(shown());
    evo::testing::open_hand(*session, input, runtime.camera, {700, 100});
    const auto menu = kinetra_lab::testing::rect_of(*session, "evo.hand.menu");
    REQUIRE(menu);
    REQUIRE_FALSE(kinetra_lab::testing::rect_of(*session, "evo.zoom.bar"));
    REQUIRE(menu->bottom() < bar->bottom() - 8);
    CHECK_FALSE(shown());
}

TEST_CASE(
    "the lit HUNTERS line fills in the hunters' red in LAB, and a click on it releases the pack (#694)") {
    kinetra::Runtime runtime("Evo hunters", 1280, 800);
    runtime.reader().read_back(true);
    std::mt19937 random(5);
    const evo::Founder hunter{evo::Brain::random(random, 0.6f), 1, evo::Role::hunter};
    auto session = evo::create_session(3, wanderers(0), {}, nullptr, hunter);
    auto &application = session->application();
    application.set_view(evo::View::lab);
    application.time().set_paused(true);
    kinetra::SyntheticInput input;
    REQUIRE(runtime.poll(false));
    const kinetra::Vec2 pointer{640, 420};
    input.move_to(pointer);
    session->advance(0, input.next_frame(), runtime.camera);
    const auto red = runtime.theme().colors.danger;
    const auto drawn_in = [&](float y, float x0, float x1) {
        const auto &frame = runtime.reader().frame();
        const float scale = static_cast<float>(frame.width) / runtime.camera.viewport.x;
        for (float x = x0; x < x1; x += 1.f / scale)
            if (is_color(frame.pixel(static_cast<int>(x * scale), static_cast<int>(y * scale)), red))
                return true;
        return false;
    };
    evo::testing::open_hand(*session, input, runtime.camera, pointer);
    const auto line = kinetra_lab::testing::rect_of(*session, "evo.hand.hunters");
    REQUIRE(line.has_value());
    const float middle = line->top() + 5;
    session->render(runtime);
    CHECK_FALSE(drawn_in(middle, line->left() + 4, line->left() + 8));

    input.move_to(line->center());
    session->advance(0, input.next_frame(), runtime.camera);
    session->render(runtime);
    CHECK(drawn_in(middle, line->left() + 4, line->left() + 8));

    const auto before = application.world().creatures().size();
    evo::testing::press_line(*session, input, runtime.camera, "evo.hand.hunters");
    CHECK(application.world().creatures().size() == before + 3);
    CHECK(application.world().tally().hand_hunters == 3);
}

TEST_CASE("Evo clicks for a press its settings toolbar takes, not for one on the world") {
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    const kinetra::Vec2 settings{kinetra::SettingsOverlay::settings_button_right / 2,
                                 kinetra::SettingsOverlay::toolbar_height / 2};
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

namespace {

int hand_ring_pixels(kinetra::Runtime &runtime, const evo::Application &application, Vec2 pointer) {
    const auto &frame = runtime.reader().frame();
    const float scale = static_cast<float>(frame.width) / runtime.camera.viewport.x;
    const auto aimed = runtime.camera.screen_to_world(pointer);
    const float radius =
        (runtime.camera.world_to_screen(aimed + Vec2{application.world().settings().hand_radius, 0}).x -
         pointer.x) *
        scale;
    const Vec2 center = pointer * scale;
    const kinetra::Color ring{0.45f, 0.85f, 0.30f};
    int green = 0;
    for (int y = static_cast<int>(center.y - radius) - 2; y <= static_cast<int>(center.y + radius) + 2; ++y)
        for (int x = static_cast<int>(center.x - radius) - 2; x <= static_cast<int>(center.x + radius) + 2;
             ++x)
            if (x >= 0 && y >= 0 && x < frame.width && y < frame.height &&
                std::abs(kinetra::distance(Vec2{static_cast<float>(x), static_cast<float>(y)}, center) -
                         radius) < 2)
                green += is_color(frame.pixel(x, y), ring) ? 1 : 0;
    return green;
}

}

TEST_CASE("the hand's ring waits for the menu, lies at the menu's place while the pointer moves on, by mouse "
          "and by "
          "finger, and goes with it (#694)") {
    for (const bool finger : {false, true}) {
        CAPTURE(finger);
        kinetra::Runtime runtime("Evo presentation", 1280, 800);
        runtime.reader().read_back(true);
        auto session = evo::create_session(3, wanderers(1));
        auto &application = session->application();
        application.time().set_paused(true);
        kinetra::SyntheticInput input;
        REQUIRE(runtime.poll(false));
        const Vec2 place = runtime.camera.viewport / 2 + Vec2{0, 60};
        const auto shown = [&] {
            session->render(runtime);
            return hand_ring_pixels(runtime, application, place);
        };
        session->advance(0, input.move_to(place).next_frame(), runtime.camera);
        CHECK(shown() == 0);
        if (finger)
            input.touch_tap(1, place);
        else
            input.click(kinetra::MouseButton::right);
        session->advance(0, input.next_frame(), runtime.camera);
        REQUIRE(evo::testing::hand_open(*session));
        const int ring = shown();
        CHECK(ring > 0);
        if (!finger) {
            session->advance(0, input.move_to(place / 2).next_frame(), runtime.camera);
            CHECK(shown() == ring);
        }
        const Vec2 aside = place + Vec2{0, 200};
        if (finger)
            input.touch_tap(2, aside);
        else
            input.move_to(aside).click();
        session->advance(0, input.next_frame(), runtime.camera);
        CHECK_FALSE(evo::testing::hand_open(*session));
        CHECK(shown() == 0);
    }
}

TEST_CASE("the hand's menu opens at the pointer the session was given, not under the desktop's (#1681)") {
    kinetra::Runtime runtime("Evo presentation", 1280, 800);
    runtime.reader().read_back(true);
    auto session = evo::create_session(3, wanderers(1));
    auto &application = session->application();
    application.time().set_paused(true);
    application.statistics = false;
    const Vec2 desktop{420, 400}, given{860, 400};
    point_on_desktop(runtime, SDL_GL_GetCurrentWindow(), desktop);
    kinetra::SyntheticInput input;
    const auto green_at_both = [&] {
        session->advance(0, input.next_frame(), runtime.camera);
        session->render(runtime);
        return std::pair{hand_ring_pixels(runtime, application, desktop),
                         hand_ring_pixels(runtime, application, given)};
    };
    const auto [bare_desktop, bare_given] = green_at_both();
    input.move_to(given).click(kinetra::MouseButton::right);
    const auto [away, ring] = green_at_both();
    CHECK(away == bare_desktop);
    CHECK(ring > bare_given);
    input.move_to(desktop).click(kinetra::MouseButton::right);
    const auto [moved_ring, left] = green_at_both();
    CHECK(moved_ring > bare_desktop);
    CHECK(left == bare_given);
}

TEST_CASE(
    "on the desktop the hand's ring stays off the open statistics sheet, which takes the click, and shows "
    "there with the sheet closed, and the drought's frame shows while its line is lit (#694, #1200)") {
    kinetra::Runtime runtime("Evo presentation", 1280, 800);
    runtime.reader().read_back(true);
    auto session = evo::create_session(3, wanderers(1));
    auto &application = session->application();
    application.time().set_paused(true);
    application.set_view(evo::View::lab);
    kinetra::SyntheticInput input;
    REQUIRE(runtime.poll(false));
    const auto frame_at = [&](Vec2 pointer) {
        REQUIRE(runtime.poll(false));
        session->advance(0, input.move_to(pointer).next_frame(), runtime.camera);
        session->render(runtime);
    };
    const auto edge_at = [&](float y) {
        const auto &frame = runtime.reader().frame();
        const float scale = static_cast<float>(frame.width) / runtime.camera.viewport.x;
        std::vector<std::array<std::uint8_t, 4>> pixels;
        for (int x = 0; x < static_cast<int>(4 * scale); ++x)
            pixels.push_back(frame.pixel(x, static_cast<int>(y * scale)));
        return pixels;
    };
    const auto viewport = runtime.camera.viewport;
    application.statistics = true;
    const auto sheet =
        evo::statistics_sheet(application, viewport, nullptr, kinetra::ui::overlay_theme(runtime));
    REQUIRE(sheet.has_value());
    const Vec2 on_sheet{viewport.x * 0.75f, (sheet->bounds.top() + sheet->bounds.bottom()) / 2};
    const Vec2 above{viewport.x / 2, (kinetra::SettingsOverlay::toolbar_height + sheet->bounds.top()) / 2};
    REQUIRE_FALSE(sheet->bounds.contains(above));
    for (const bool open : {true, false}) {
        INFO(open);
        application.statistics = open;
        input.click(kinetra::MouseButton::right);
        frame_at(on_sheet);
        CHECK(evo::testing::hand_open(*session) == !open);
        CHECK((hand_ring_pixels(runtime, application, on_sheet) > 0) == !open);
    }

    const auto line = [&](std::string_view card) {
        const auto rect = kinetra_lab::testing::rect_of(*session, card);
        REQUIRE(rect.has_value());
        return rect->center();
    };
    if (evo::drought_look != evo::DroughtLook::quiet) {
        frame_at(line("evo.hand.food"));
        const auto bare = edge_at(above.y);
        frame_at(line("evo.hand.drought"));
        CHECK(edge_at(above.y) != bare);
        frame_at(line("evo.hand.food"));
        CHECK(edge_at(above.y) == bare);
    }
    CHECK(application.world().drought_ticks() == 0);
}

TEST_CASE(
    "on a phone a tap on ? turns Evo's explain mode on, and it stays on after the finger lifts (#1167)") {
    kinetra::Runtime runtime("Evo phone", 412, 915);
    auto session = evo::create_session(3, wanderers(1));
    kinetra::SyntheticInput input;
    const auto frame = [&] {
        REQUIRE(runtime.poll(false));
        session->advance(1.0 / 60, input.next_frame(), runtime.camera);
        session->render(runtime);
    };
    frame();
    input.touch_tap(1, kinetra_lab::Guide::help_rect().center());
    frame();
    CHECK(session->explaining());
    for (int i = 0; i < 10; ++i)
        frame();
    CHECK_MESSAGE(session->explaining(), "the drawn frame took the lifted finger as a second tap");
}

TEST_CASE("in LAB each SEE button's layer changes the drawn world, and with all off the picture is the one "
          "without them (#1202)") {
    kinetra::Runtime runtime("Evo SEE", 1280, 800);
    runtime.reader().read_back(true);
    auto session =
        evo::create_session(1, evo::graduate_founders(evo::stored_schools()), evo::one_line_settings());
    auto &application = session->application();
    kinetra::SyntheticInput input;
    input.move_to({640, 700});
    const auto frame = [&](double elapsed) {
        REQUIRE(runtime.poll(false));
        session->advance(elapsed, input.next_frame(), runtime.camera);
        session->render(runtime);
    };
    const auto has_child = [&] {
        return std::ranges::any_of(application.world().creatures(),
                                   [](const evo::Creature &creature) { return creature.generation > 0; });
    };
    for (int second = 0; second < 600 && !has_child(); ++second)
        frame(1);
    REQUIRE(has_child());
    for (int step = 0; step < 24; ++step)
        frame(0.25);
    application.time().set_paused(true);
    application.set_view(evo::View::lab);
    for (const auto layer : evo::see_layers)
        if (application.sees(layer))
            application.toggle(layer);
    const auto picture = [&] {
        frame(0);
        std::vector<std::array<std::uint8_t, 4>> pixels;
        const auto &shown = runtime.reader().frame();
        for (int y = shown.height / 8; y < shown.height * 7 / 8; ++y)
            for (int x = 0; x < shown.width * 7 / 10; ++x)
                pixels.push_back(shown.pixel(x, y));
        return pixels;
    };
    const auto bare = picture();
    REQUIRE(picture() == bare);
    for (const auto layer : evo::see_layers) {
        CAPTURE(evo::see_label(layer));
        application.toggle(layer);
        const auto drawn = picture();
        std::size_t changed = 0;
        for (std::size_t pixel = 0; pixel < bare.size(); ++pixel)
            changed += drawn[pixel] != bare[pixel];
        CHECK(changed > 50);
        application.toggle(layer);
        CHECK(picture() == bare);
    }
}

TEST_CASE("in LAB a chosen creature's panel is drawn at the right on a desktop and as a sheet from the "
          "bottom on a phone, and PLAY draws neither (#1202)") {
    for (const auto &[width, height] : {std::pair{1280, 800}, std::pair{390, 844}}) {
        CAPTURE(width);
        const bool phone = width == 390;
        kinetra::Runtime runtime("Evo LAB panel", width, height);
        runtime.reader().read_back(true);
        auto session = evo::create_session(3, wanderers(1));
        auto &application = session->application();
        application.time().set_paused(true);
        kinetra::SyntheticInput input;
        const auto frame = [&] {
            REQUIRE(runtime.poll(false));
            session->advance(0, input.next_frame(), runtime.camera);
            session->render(runtime);
        };
        if (phone)
            input.touch_tap(1, runtime.camera.viewport * 0.5f);
        else
            input.move_to(runtime.camera.viewport * 0.5f);
        frame();
        frame();
        application.follow(application.world().creatures().front().id);
        frame();
        frame();
        const auto surface = runtime.theme().colors.surface;
        const Vec2 corner = phone ? Vec2{6, runtime.camera.viewport.y - 120}
                                  : Vec2{runtime.camera.viewport.x - 14, runtime.camera.viewport.y / 2};
        const auto beneath = [&] {
            const auto &shown = runtime.reader().frame();
            const float scale = static_cast<float>(shown.width) / runtime.camera.viewport.x;
            return shown.pixel(static_cast<int>(corner.x * scale), static_cast<int>(corner.y * scale));
        };
        const auto world = beneath();
        CHECK_FALSE(is_color(world, surface));
        application.set_view(evo::View::lab);
        frame();
        frame();
        CHECK(is_color(beneath(), surface));
        application.set_view(evo::View::play);
        frame();
        frame();
        CHECK(beneath() == world);
    }
}

TEST_CASE(
    "LAB draws each rule's knob at its value and its mark at the world's own, a dim knob where no night "
    "falls, and RESET dim until a rule is changed (#1203)") {
    kinetra::Runtime runtime("Evo rules", 1280, 800);
    const std::array founders{evo::Founder{.brain = evo::Brain{}, .tribe = 1}};
    runtime.reader().read_back(true);
    auto session = evo::create_session(evo::World(evo::testing::bare(1, 0), 4, founders));
    auto &application = session->application();
    application.time().set_paused(true);
    kinetra::SyntheticInput input;
    REQUIRE(runtime.poll(false));
    input.move_to({640, 700});
    session->advance(0, input.next_frame(), runtime.camera);
    application.set_view(evo::View::lab);
    session->advance(0, input.next_frame(), runtime.camera);
    const auto &colors = runtime.theme().colors;
    const auto panel =
        evo::rule_panel(application, runtime.camera.viewport, nullptr, kinetra::ui::overlay_theme(runtime));
    REQUIRE(panel.has_value());
    const auto drawn = [&](Vec2 at, kinetra::Color color) {
        const auto &frame = runtime.reader().frame();
        const float scale = static_cast<float>(frame.width) / runtime.camera.viewport.x;
        return is_color(frame.pixel(static_cast<int>(at.x * scale), static_cast<int>(at.y * scale)), color);
    };
    const auto lit_letters = [&] {
        const auto &box = panel->reset;
        for (float y = box.top() + 3; y < box.bottom() - 3; y += 0.5f)
            for (float x = box.left() + 3; x < box.right() - 3; x += 0.5f)
                if (drawn({x, y}, colors.text))
                    return true;
        return false;
    };
    session->render(runtime);
    const auto knob = [&](evo::LiveRule rule) {
        return panel->slider(rule).at(evo::rule_share(rule, application.rule(rule)));
    };
    CHECK(drawn(knob(evo::LiveRule::food), colors.bright));
    CHECK(drawn(knob(evo::LiveRule::hunters), colors.button));
    CHECK_FALSE(lit_letters());
    application.change_rule(evo::LiveRule::food, 2);
    application.change_rule(evo::LiveRule::speed, 0.25f);
    session->render(runtime);
    CHECK(lit_letters());
    for (const auto rule : {evo::LiveRule::food, evo::LiveRule::speed}) {
        CAPTURE(evo::rule_name(rule));
        CHECK(drawn(knob(rule), colors.bright));
        const auto mark = evo::rule_mark(*panel, application, rule);
        CHECK(drawn({mark.center().x, mark.top() + 1.5f}, colors.dim));
        CHECK(drawn({mark.center().x, mark.bottom() - 1.5f}, colors.dim));
    }
}

TEST_CASE("the large world shows its water, fords, walls and the rift with its gate, by day and by night") {
    kinetra::Runtime runtime("Evo regions", 1280, 800);
    runtime.reader().read_back(true);
    auto settings = evo::regions_settings();
    settings.founders = settings.food_at_start = 0;
    settings.food_per_second = settings.material_per_second = 0;
    evo::World world(settings, 3, {});
    const auto shown = [&](const evo::World &drawn, Vec2 at) {
        auto session = evo::create_session(drawn);
        session->application().time().set_paused(true);
        session->application().statistics = false;
        kinetra::SyntheticInput input;
        REQUIRE(runtime.poll(false));
        session->advance(0, input.next_frame(), runtime.camera);
        runtime.camera.position = at;
        runtime.camera.pixels_per_unit = 20;
        session->render(runtime);
        return pixel_at(runtime, at);
    };
    const auto river = evo::region_river();
    const float middle = (river.near_x + river.far_x) / 2;
    const Vec2 water{middle, 0}, far_water{middle, 900}, near{river.near_x - 3, 0}, far{river.far_x + 3, 0};
    const auto maze = evo::region_place(evo::Region::maze).area,
               rift = evo::region_place(evo::Region::rift).area;
    const auto gate = evo::region_rift_gate();
    const Vec2 wall = maze.min + Vec2{8, 10}, passage = maze.min + Vec2{16, 10};
    const Vec2 rift_wall{rift.min.x + 0.5f, rift.center().y};
    const kinetra::Color blue{0.11f, 0.27f, 0.42f}, rock{0.30f, 0.31f, 0.34f};

    CHECK(is_color(shown(world, water), blue));
    CHECK(is_color(shown(world, far_water), blue));
    CHECK_FALSE(is_color(shown(world, near), blue));
    CHECK(shown(world, near) != shown(world, far));
    for (const auto ford : evo::fords)
        CHECK_FALSE(is_color(shown(world, river.ford_center(ford)), blue));
    const auto stone = shown(world, wall);
    CHECK(is_color(stone, rock));
    CHECK(stone != shown(world, passage));
    CHECK(stone == shown(world, rift_wall));
    CHECK(shown(world, gate.center()) != stone);
    CHECK(shown(world, rift.center()) != shown(world, passage));

    const auto day = shown(world, near), shut_by_day = shown(world, rift.center());
    const auto until = [&world](bool moonlit) {
        while (!world.night_clock()->night || world.night_clock()->moonlit != moonlit)
            world.tick();
    };
    until(true);
    const auto moonlit = shown(world, near);
    CHECK(moonlit[2] > day[2]);
    until(false);
    const auto dark = shown(world, near), shut_by_night = shown(world, rift.center());
    CHECK(shut_by_night[0] < shut_by_day[0]);
    CHECK(dark[1] < day[1]);
    CHECK(dark[1] > 0);
}

TEST_CASE(
    "a body whose middle lies outside the view still shows its part inside, and one seen from far shows "
    "its color") {
    kinetra::Runtime runtime("Evo view edge", 1280, 800);
    runtime.reader().read_back(true);
    const std::array founders{evo::Founder{.brain = evo::Brain{}, .tribe = 1, .body = {.size = 2}}};
    auto session = evo::create_session(evo::World(evo::testing::bare(1, 0), 1, founders));
    auto &application = session->application();
    application.time().set_paused(true);
    application.statistics = false;
    kinetra::SyntheticInput input;
    REQUIRE(runtime.poll(false));
    session->advance(0, input.next_frame(), runtime.camera);
    const auto at = application.world().creatures().front().position;
    const auto body = evo::creature_color(1, {});
    runtime.camera.pixels_per_unit = 40;
    const auto half = runtime.camera.viewport / (2 * runtime.camera.pixels_per_unit);
    for (const Vec2 way : {Vec2{1, 0}, Vec2{-1, 0}, Vec2{0, 1}}) {
        CAPTURE(way.x);
        CAPTURE(way.y);
        runtime.camera.position = at + Vec2{way.x * (half.x + 0.5f), way.y * (half.y + 0.5f)};
        session->render(runtime);
        CHECK(is_color(pixel_at(runtime, at + way * 0.65f), body, 0.7f));
    }
    runtime.camera.position = at;
    runtime.camera.pixels_per_unit = 3;
    session->render(runtime);
    const auto behind_eye = at - application.world().creatures().front().facing * 0.5f;
    CHECK(is_color(pixel_at(runtime, behind_eye), body, 0.7f));
}

TEST_CASE(
    "far zoomed out a grazer keeps its spark and a camp its hearth stones, and a phone's view its eye") {
    kinetra::Runtime runtime("Evo details", 1280, 800);
    runtime.reader().read_back(true);
    const auto frame_of = [&](const evo::World &world, float zoom) {
        auto session = evo::create_session(world);
        session->application().time().set_paused(true);
        session->application().statistics = false;
        kinetra::SyntheticInput input;
        REQUIRE(runtime.poll(false));
        session->advance(0, input.next_frame(), runtime.camera);
        runtime.camera.position = world.creatures().front().position;
        runtime.camera.pixels_per_unit = zoom;
        session->render(runtime);
        return runtime.reader().frame().rgba;
    };
    auto settings = evo::testing::bare(1, 0);
    const auto grazer = [&](std::uint8_t know_how) {
        const std::array founders{evo::Founder{.brain = evo::Brain{}, .tribe = 1, .know_how = know_how}};
        return evo::World(settings, 1, founders);
    };
    const auto knowing = grazer(static_cast<std::uint8_t>(evo::Craft::fire)), unknowing = grazer(0);
    for (const float zoom : {2.f, 3.f, 5.3f}) {
        CAPTURE(zoom);
        CHECK(frame_of(knowing, zoom) != frame_of(unknowing, zoom));
    }
    static_cast<void>(frame_of(unknowing, 5.3f));
    const auto &creature = unknowing.creatures().front();
    const auto eye = creature.position + creature.facing * (0.55f * settings.creature_radius);
    CHECK(pixel_at(runtime, eye)[0] > 120);

    settings.settling = true;
    settings.rest_cost = settings.speed_cost = 0;
    settings.lifespan = 1000;
    settings.sense.radii = 64;
    settings.material_per_second = 4;
    evo::World camped(settings, 5, std::array{evo::Founder{.brain = evo::testing::chaser(), .tribe = 1}});
    while (camped.seconds() < 300 && (camped.camps().empty() || !camped.camps()[0].hearth))
        camped.tick();
    REQUIRE_FALSE(camped.camps().empty());
    REQUIRE(camped.camps()[0].hearth);
    std::istringstream lines(evo::testing::stored(camped));
    std::ostringstream bare_ground;
    for (std::string line; std::getline(lines, line);) {
        std::istringstream words(line);
        std::vector<std::string> parts{std::istream_iterator<std::string>(words), {}};
        if (!parts.empty() && parts[0] == "k") {
            constexpr std::size_t hearth_word = 6;
            REQUIRE(parts.at(hearth_word) == "1");
            parts[hearth_word] = "0";
            line.clear();
            for (const auto &part : parts)
                line += (line.empty() ? "" : " ") + part;
        }
        bare_ground << line << '\n';
    }
    std::istringstream edited(bare_ground.str());
    const auto without_stones = evo::World::restored(edited, settings);
    for (const float zoom : {2.f, 3.f}) {
        CAPTURE(zoom);
        CHECK(frame_of(camped, zoom) != frame_of(without_stones, zoom));
        CHECK(frame_of(camped, zoom) == frame_of(camped, zoom));
    }
}

TEST_CASE("the map draws a place as an empty outline until the line reaches it, and then filled (#1204)") {
    kinetra::Runtime runtime("Evo places", 1280, 800);
    runtime.set_theme(evo::theme());
    runtime.reader().read_back(true);
    const auto shown = [&](evo::Region start, evo::Region region) {
        auto session = evo::create_session(
            evo::World(evo::regions_settings(start), 3, evo::graduate_founders(evo::stored_schools())));
        auto &application = session->application();
        application.time().set_paused(true);
        kinetra::SyntheticInput input;
        input.move_to(runtime.camera.viewport - Vec2{2, 2});
        REQUIRE(runtime.poll(false));
        session->advance(0, input.next_frame(), runtime.camera);
        application.clear_selection();
        runtime.camera.position = {-60, 60};
        session->advance(0, input.next_frame(), runtime.camera);
        session->render(runtime);
        const auto theme = evo::theme();
        const auto layout = evo::map_layout(application, theme, runtime.camera.viewport);
        REQUIRE(layout.has_value());
        const auto content = evo::map_content(application, theme, evo::camera_view(runtime.camera));
        const kinetra::Input none{};
        kinetra::ui::FrameState state;
        const kinetra::ui::Frame frame(none, theme, evo::map_scale(theme, runtime.camera.viewport), state);
        const auto fit = kinetra::ui::minimap_fit(frame, layout->map, content.world);
        const auto box = kinetra::ui::snapped(fit.to_screen(evo::region_place(region).area));
        const auto pixel = [&](Vec2 at) {
            return runtime.reader().frame().pixel(static_cast<int>(at.x), static_cast<int>(at.y));
        };
        return std::array{pixel(box.center()), pixel({box.left(), box.center().y}),
                          pixel({layout->map.left() + 6, layout->map.center().y})};
    };
    for (const auto region : {evo::Region::maze, evo::Region::rift}) {
        CAPTURE(evo::region_name(region));
        const auto waiting = shown(evo::Region::meadow, region), reached = shown(region, region);
        CHECK(waiting[0] == waiting[2]);
        CHECK(waiting[1] != waiting[2]);
        CHECK(reached[0] != reached[2]);
        CHECK(reached[1] != waiting[1]);
    }
}

TEST_CASE("the end of a run is drawn as a card, gold in the tree after a win and red after a loss (#1206)") {
    const auto drawn = [](std::uint32_t seed, evo::WorldSettings settings) {
        kinetra::Runtime runtime("Evo end card", 390, 844);
        runtime.reader().read_back(true);
        auto session = evo::create_session(seed, evo::graduate_founders(evo::stored_schools()), settings);
        auto &application = session->application();
        application.ups = 6000;
        kinetra::SyntheticInput input;
        while (!application.run_end() && application.world().seconds() < 600)
            session->advance(1.0 / 60, input.next_frame(), runtime.camera);
        REQUIRE(application.run_end());
        for (int frame = 0; frame < 100; ++frame) {
            REQUIRE(runtime.poll(false));
            session->advance(1.0 / 60, input.next_frame(), runtime.camera);
        }
        session->render(runtime);
        REQUIRE(session->end_screen());
        kinetra::ui::Rect tree;
        for (const auto &entry : session->explained().entries())
            if (entry.card == "evo.end.tree")
                tree = entry.rect;
        REQUIRE(tree.size.x > 100);
        const auto &frame = runtime.reader().frame();
        const float scale = static_cast<float>(frame.width) / runtime.camera.viewport.x;
        const auto count = [&](kinetra::Color color) {
            int pixels = 0;
            for (int y = static_cast<int>(tree.top() * scale); y < static_cast<int>(tree.bottom() * scale);
                 ++y)
                for (int x = static_cast<int>(tree.left() * scale);
                     x < static_cast<int>(tree.right() * scale); ++x)
                    pixels += is_color(frame.pixel(x, y), color);
            return pixels;
        };
        const auto &colors = evo::theme().colors;
        return std::array{count(colors.warning), count(colors.danger), count(colors.dim)};
    };
    const auto [gold, no_cross, others] = drawn(1, evo::one_line_settings());
    CHECK(gold > 200);
    CHECK(no_cross == 0);
    CHECK(others > 50);
    auto starving = evo::one_line_settings();
    starving.food_per_second = 0;
    starving.food_at_start = 0;
    const auto [no_gold, cross, dead] = drawn(7, starving);
    CHECK(no_gold == 0);
    CHECK(cross > 5);
    CHECK(dead > 5);
}

TEST_CASE("the settings open over the card at the end of a run as over the world (#1206)") {
    for (const Vec2 window : {Vec2{390, 844}, Vec2{1280, 800}}) {
        CAPTURE(window.x);
        kinetra::Runtime runtime("Evo settings over the end card", static_cast<int>(window.x),
                                 static_cast<int>(window.y));
        runtime.reader().read_back(true);
        auto starving = evo::one_line_settings();
        starving.food_per_second = 0;
        starving.food_at_start = 0;
        const auto founders = evo::graduate_founders(evo::stored_schools());
        kinetra::SyntheticInput input;
        const auto play = [&](evo::Session &session, int frames) {
            for (int frame = 0; frame < frames; ++frame) {
                REQUIRE(runtime.poll(false));
                session.advance(1.0 / 60, input.next_frame(), runtime.camera);
            }
        };
        const auto panel_of = [&](evo::Session &session) {
            for (const auto &entry : session.explained().entries())
                if (entry.card == "evo.settings.panel")
                    return entry.rect;
            return kinetra::ui::Rect{};
        };
        const auto drawn = [&](evo::Session &session) {
            session.render(runtime);
            return runtime.reader().frame();
        };
        const auto open_settings = [&](evo::Session &session) {
            input.move_to({20, 12}).click();
            play(session, 1);
            input.move_to({2, window.y - 2});
            play(session, 2);
        };

        auto running = evo::create_session(7, founders, starving);
        open_settings(*running);
        const auto panel = panel_of(*running);
        REQUIRE(panel.size.x > 200);
        const auto over_world = drawn(*running);

        auto ended = evo::create_session(7, founders, starving);
        ended->application().ups = 6000;
        while (!ended->application().run_end() && ended->application().world().seconds() < 600)
            play(*ended, 1);
        play(*ended, 100);
        REQUIRE(ended->end_screen());
        const auto card = drawn(*ended);
        open_settings(*ended);
        REQUIRE(ended->end_screen());
        const auto over_card = drawn(*ended);

        const float scale = static_cast<float>(over_card.width) / window.x;
        const auto alike = [](const auto &one, const auto &other) {
            constexpr int shine_through = 24;
            return std::ranges::equal(
                one, other, [](int left, int right) { return std::abs(left - right) <= shine_through; });
        };
        const auto differing = [&](const auto &one, const auto &other) {
            int differ = 0, all = 0;
            for (int y = static_cast<int>(panel.top() * scale) + 2;
                 y < static_cast<int>(panel.bottom() * scale) - 2; ++y)
                for (int x = static_cast<int>(panel.left() * scale) + 2;
                     x < static_cast<int>(panel.right() * scale) - 2; ++x, ++all)
                    differ += !alike(one.pixel(x, y), other.pixel(x, y));
            return static_cast<float>(differ) / static_cast<float>(all);
        };
        CHECK(differing(over_card, over_world) < 0.01f);
        CHECK_MESSAGE(differing(over_card, card) > 0.05f, "the card alone is another picture");
        CHECK(panel_of(*ended).size == panel.size);
        CHECK(panel_of(*ended).corner == panel.corner);
    }
}

TEST_CASE(
    "the map draws the river over its whole height once the line reached it, and nothing of it before") {
    kinetra::Runtime runtime("Evo river on the map", 1280, 800);
    runtime.set_theme(evo::theme());
    runtime.reader().read_back(true);
    const auto river = evo::region_river();
    const float in_water = (river.near_x + river.far_x) / 2;
    const auto shown = [&](evo::Region start) {
        auto session = evo::create_session(
            evo::World(evo::regions_settings(start), 3, evo::graduate_founders(evo::stored_schools())));
        auto &application = session->application();
        application.time().set_paused(true);
        kinetra::SyntheticInput input;
        input.move_to(runtime.camera.viewport - Vec2{2, 2});
        REQUIRE(runtime.poll(false));
        session->advance(0, input.next_frame(), runtime.camera);
        application.clear_selection();
        runtime.camera.position = {-60, 60};
        session->advance(0, input.next_frame(), runtime.camera);
        session->render(runtime);
        const auto theme = evo::theme();
        const auto layout = evo::map_layout(application, theme, runtime.camera.viewport);
        REQUIRE(layout.has_value());
        const auto content = evo::map_content(application, theme, evo::camera_view(runtime.camera));
        const kinetra::Input none{};
        kinetra::ui::FrameState state;
        const kinetra::ui::Frame frame(none, theme, evo::map_scale(theme, runtime.camera.viewport), state);
        const auto fit = kinetra::ui::minimap_fit(frame, layout->map, content.world);
        std::vector<std::array<unsigned char, 4>> pixels;
        for (const float y : {130.f, 100.f, 60.f}) {
            for (const float x : {in_water, 12.f}) {
                const auto at = fit.to_screen(Vec2{x, y});
                REQUIRE(layout->map.contains(at));
                pixels.push_back(
                    runtime.reader().frame().pixel(static_cast<int>(at.x), static_cast<int>(at.y)));
            }
        }
        return pixels;
    };
    const auto waiting = shown(evo::Region::meadow), reached = shown(evo::Region::river);
    for (std::size_t row = 0; row < waiting.size(); row += 2) {
        CAPTURE(row);
        CHECK(waiting[row] == waiting[row + 1]);
        CHECK(reached[row] != reached[row + 1]);
    }
}

TEST_CASE("the map shows a group that stands under a place's name, over that name") {
    kinetra::Runtime runtime("Evo group under a name", 390, 844);
    runtime.set_theme(evo::theme());
    runtime.reader().read_back(true);
    auto session = evo::create_session(evo::World(evo::regions_settings(evo::Region::maze), 3,
                                                  evo::graduate_founders(evo::stored_schools())));
    auto &application = session->application();
    application.time().set_paused(true);
    kinetra::SyntheticInput input;
    input.move_to(runtime.camera.viewport - Vec2{2, 2});
    REQUIRE(runtime.poll(false));
    session->advance(0, input.next_frame(), runtime.camera);
    application.clear_selection();
    runtime.camera.position = {0, -200};
    session->advance(0, input.next_frame(), runtime.camera);
    session->render(runtime);
    const auto theme = evo::theme();
    const auto viewport = runtime.camera.viewport;
    const auto layout = evo::map_layout(application, theme, viewport);
    REQUIRE(layout.has_value());
    const auto content = evo::map_content(application, theme, evo::camera_view(runtime.camera));
    const float scale = evo::map_scale(theme, viewport);
    const kinetra::Input none{};
    kinetra::ui::FrameState state;
    const kinetra::ui::Frame frame(none, theme, scale, state);
    const auto fit = kinetra::ui::minimap_fit(frame, layout->map, content.world);
    const auto names = evo::map_names(theme, evo::map_name_scale(theme, viewport), fit, content.places);
    REQUIRE(content.marks.size() == 1);
    const auto &mark = content.marks.front();
    const Vec2 dot = fit.to_screen(mark.at);
    const auto over =
        std::ranges::find_if(names, [&](const evo::MapName &name) { return name.rect.contains(dot); });
    REQUIRE(over != names.end());
    const auto pixel = [&](Vec2 at) {
        const auto &shown = runtime.reader().frame();
        const float density = static_cast<float>(shown.width) / viewport.x;
        return shown.pixel(static_cast<int>(at.x * density), static_cast<int>(at.y * density));
    };
    const float reach = mark.radius * scale - 2;
    for (const Vec2 away : {Vec2{}, Vec2{reach, 0}, Vec2{-reach, 0}, Vec2{0, reach}, Vec2{0, -reach}}) {
        CAPTURE(away.x);
        CAPTURE(away.y);
        CHECK(is_color(pixel(dot + away), mark.color));
    }
    const auto &rect = over->rect;
    int named = 0;
    for (float x = rect.left() + 1; x < rect.right(); ++x)
        for (float y = rect.top() + 1; y < rect.bottom(); ++y)
            named += is_color(pixel({x, y}), theme.colors.bright);
    CHECK(named > 0);
}

TEST_CASE("the hand's ring lies on the floor around the menu's place in every view") {
    for (const auto &[name, view] : kinetra_lab::testing::scene_views) {
        CAPTURE(name);
        kinetra::Runtime runtime("Evo presentation", 960, 600);
        runtime.reader().read_back(true);
        runtime.renderer().smooth_edges(false);
        const auto memory = std::make_shared<kinetra_lab::GuideMemory>();
        memory->view = view;
        auto session = evo::create_session(3, wanderers(1), {}, memory);
        auto &application = session->application();
        application.time().set_paused(true);
        application.set_view(evo::View::lab);
        kinetra::SyntheticInput input;
        REQUIRE(runtime.poll(false));
        session->advance(0, input.next_frame(), runtime.camera);
        Vec2 pointer;
        for (float y = 200; y <= 400 && !kinetra_lab::testing::shows(*session, "evo.hand.drought"); y += 40)
            for (float x = 400; x <= 680 && !kinetra_lab::testing::shows(*session, "evo.hand.drought");
                 x += 40) {
                pointer = {x, y};
                input.move_to(pointer).click(kinetra::MouseButton::right);
                session->advance(0, input.next_frame(), runtime.camera);
                session->render(runtime);
            }
        REQUIRE(kinetra_lab::testing::shows(*session, "evo.hand.drought"));
        const kinetra::SceneCamera eye{runtime.camera, view};
        const auto preview = application.hand_preview(evo::HandTool::food, eye.ground(pointer));
        REQUIRE(preview.radius > 0);
        const auto &frame = runtime.reader().frame();
        const float scale = static_cast<float>(frame.width) / runtime.camera.viewport.x;
        const kinetra::Color ring{0.45f, 0.85f, 0.30f};
        constexpr int corners = 32;
        int lit = 0;
        for (int corner = 0; corner < corners; ++corner) {
            const Vec2 around =
                kinetra::rotated(Vec2{preview.radius, 0},
                                 static_cast<float>(corner) * 2 * std::numbers::pi_v<float> / corners);
            const Vec2 pixel = eye.screen(kinetra::at_height(preview.center + around, 0)).value() * scale;
            bool green = false;
            for (int y = -2; y <= 2; ++y)
                for (int x = -2; x <= 2; ++x)
                    green = green || is_color(frame.pixel(static_cast<int>(pixel.x) + x,
                                                          static_cast<int>(pixel.y) + y),
                                              ring);
            lit += green;
        }
        CHECK(lit > corners * 3 / 4);
    }
}

TEST_CASE("a line from elsewhere shows its name, its color in the panel, and the card of its end (#615)") {
    for (const auto window : {Vec2{390, 844}, Vec2{1280, 800}}) {
        CAPTURE(window.x);
        kinetra::Runtime runtime("Evo presentation", static_cast<int>(window.x), static_cast<int>(window.y));
        runtime.reader().read_back(true);
        evo::WorldSettings rules;
        rules.lifespan = 5;
        auto world = evo::stored_open_world(rules);
        std::vector<float> still(evo::gene_count_of(evo::BrainKind::reflex), 0.f);
        const auto tribe = world.admit_line(
            {evo::Brain(evo::BrainKind::reflex, std::move(still)), 0, evo::Role::grazer}, "YARA");
        auto session = evo::create_session(std::move(world));
        auto &application = session->application();
        kinetra::SyntheticInput input;
        const auto frame = [&] {
            REQUIRE(runtime.poll(false));
            session->advance(1.0 / 60, input.next_frame(), runtime.camera);
            session->render(runtime);
        };
        const auto place = [&](std::string_view card) -> kinetra::ui::Rect {
            for (const auto &entry : session->explained().entries())
                if (entry.card == card)
                    return entry.rect;
            FAIL("no " << card);
            return {};
        };
        const auto pixels = [&](kinetra::ui::Rect rect, kinetra::Color color) {
            const auto &shown = runtime.reader().frame();
            const float scale = static_cast<float>(shown.width) / runtime.camera.viewport.x;
            int found = 0;
            for (int y = static_cast<int>(rect.top() * scale); y < static_cast<int>(rect.bottom() * scale);
                 ++y)
                for (int x = static_cast<int>(rect.left() * scale);
                     x < static_cast<int>(rect.right() * scale); ++x)
                    found += is_color(shown.pixel(x, y), color) ? 1 : 0;
            return found;
        };
        application.time().set_paused(true);
        frame();
        application.follow(application.world().arrivals()[0]->first);
        frame();
        frame();
        const auto &colors = runtime.theme().colors;
        CHECK(pixels(place("evo.newcomer.name"), colors.bright) > 20);
        const auto panel = place("evo.newcomer.panel");
        CHECK(pixels(panel, colors.categories[tribe]) > 40);
        CHECK(pixels(panel, colors.categories[tribe + 1]) == 0);
        application.time().set_paused(false);
        application.ups = 1200;
        for (int count = 0; count < 6000 && !session->end_screen(); ++count) {
            REQUIRE(runtime.poll(false));
            session->advance(1.0 / 60, input.next_frame(), runtime.camera);
        }
        REQUIRE(session->end_screen());
        for (int count = 0; count < 60; ++count)
            frame();
        CHECK(session->end_screen()->title == "YARA'S LINE DIED OUT");
        CHECK(pixels(place("evo.end.line_died_out"), colors.bright) > 200);
        CHECK(pixels(place("evo.end.line_figures"), colors.bright) > 40);
    }
}

TEST_CASE("by touch, on a narrow phone and a desktop, LAB draws the panel of the lines and GROUND's legend "
          "apart, and with the map or STATS in its place the panel stays away (#615, #632)") {
    struct Shown {
        bool statistics{}, folded{}, panel{};
    };
    struct Screen {
        Vec2 window;
        std::array<Shown, 2> shown;
    };
    const std::array<Screen, 2> screens{{{{360, 800}, {{{.folded = true, .panel = true}, {}}}},
                                         {{1280, 800}, {{{.panel = true}, {.statistics = true}}}}}};
    namespace look = evo::ground_look;
    evo::WorldSettings rules;
    rules.ground.mode = evo::GroundMode::on;
    const auto founder = evo::graduate_founders(evo::stored_schools()).front();
    const std::array<std::string, 4> names{"YARA", std::string(24, 'W'), "Zed", "SAMI"};
    for (const auto &screen : screens) {
        CAPTURE(screen.window.x);
        kinetra::Runtime runtime("Evo presentation", static_cast<int>(screen.window.x),
                                 static_cast<int>(screen.window.y));
        runtime.reader().read_back(true);
        runtime.renderer().force_text_fallback(true);
        auto world = evo::stored_open_world(rules);
        std::vector<std::uint8_t> tribes;
        for (const auto &name : names)
            tribes.push_back(world.admit_line(founder, name));
        auto session = evo::create_session(std::move(world));
        auto &application = session->application();
        application.time().set_paused(true);
        kinetra::SyntheticInput input;
        const auto advance = [&] {
            REQUIRE(runtime.poll(false));
            session->advance(1.0 / 60, input.next_frame(), runtime.camera);
        };
        advance();
        evo::testing::wake_touch(*session, input, runtime.camera, screen.window / 2 + Vec2{0, 40});
        application.set_view(evo::View::lab);
        application.toggle(evo::SeeLayer::ground);
        const auto place = [&](std::string_view card) -> std::optional<kinetra::ui::Rect> {
            for (const auto &entry : session->explained().entries())
                if (entry.card == card && !entry.world)
                    return entry.rect;
            return std::nullopt;
        };
        const auto pixels = [&](Vec2 low, Vec2 high, kinetra::Color color) {
            const auto &frame = runtime.reader().frame();
            const float scale = static_cast<float>(frame.width) / screen.window.x;
            int found = 0;
            for (int y = static_cast<int>(low.y * scale); y < static_cast<int>(high.y * scale); ++y)
                for (int x = static_cast<int>(low.x * scale); x < static_cast<int>(high.x * scale); ++x)
                    found += is_color(frame.pixel(x, y), color) ? 1 : 0;
            return found;
        };
        for (const auto &shown : screen.shown) {
            CAPTURE(shown.panel);
            application.statistics = shown.statistics;
            application.map_folded = shown.folded;
            advance();
            session->render(runtime);
            const auto legend = place("evo.overlay.ground"), panel = place("evo.newcomer.panel");
            REQUIRE(legend);
            CHECK(panel.has_value() == shown.panel);
            const kinetra::ui::Rect whole{{}, screen.window};
            const kinetra::Aabb words{legend->corner, legend->corner + legend->size};
            CHECK(whole.contains(words.min));
            CHECK(whole.contains(words.max));
            const auto row = evo::see_row(application, screen.window, nullptr, evo::theme());
            REQUIRE(row);
            REQUIRE(row->ground);
            for (std::size_t index = 0; index < look::marks.size(); ++index) {
                CAPTURE(look::marks[index].name);
                const auto at = legend->corner + row->ground->marks[index];
                CHECK(pixels(at + Vec2{12, 0}, at + Vec2{60, 9},
                             look::number_color(look::marks[index].richness)) >= 30);
            }
            if (!panel)
                continue;
            const kinetra::Aabb box{panel->corner, panel->corner + panel->size};
            CHECK_FALSE(box.overlaps(words));
            CHECK(whole.contains(box.min));
            CHECK(whole.contains(box.max));
            for (const auto tribe : tribes) {
                CAPTURE(tribe);
                CHECK(pixels(box.min, box.max, runtime.theme().colors.categories[tribe]) >= 40);
            }
        }
    }
}

TEST_CASE(
    "the documentary draws its caption: the box over the meadow, its words in it, and a line from it to its "
    "subject (#647)") {
    for (const auto window : {Vec2{390, 844}, Vec2{1280, 800}}) {
        CAPTURE(window.x);
        kinetra::Runtime runtime("Evo presentation", static_cast<int>(window.x), static_cast<int>(window.y));
        runtime.reader().read_back(true);
        auto session = evo::create_session(evo::stored_open_world({}));
        auto &application = session->application();
        kinetra::SyntheticInput input;
        const auto advance = [&](double seconds) {
            REQUIRE(runtime.poll(false));
            session->advance(seconds, input.next_frame(), runtime.camera);
        };
        const auto place = [&]() -> std::optional<kinetra::ui::Rect> {
            for (const auto &entry : session->explained().entries())
                if (entry.card == "evo.cinema.caption")
                    return entry.rect;
            return std::nullopt;
        };
        advance(0);
        application.set_documentary(true);
        for (int count = 0; count < 200 && !place(); ++count)
            advance(0.05);
        const auto box = place();
        REQUIRE(box);
        application.time().set_paused(true);
        advance(0);
        REQUIRE(place() == box);
        session->render(runtime);
        const auto with = runtime.reader().frame();
        const auto subject = runtime.camera.world_to_screen(application.scene_place());
        input.move_to(box->center());
        advance(0);
        session->render(runtime);
        const auto pointed_at = runtime.reader().frame();
        int marks = 0;
        const int below_bar = static_cast<int>(evo::chrome_bottom(application, window)) * with.height /
                              static_cast<int>(window.y);
        for (int y = below_bar; y < with.height; ++y)
            for (int x = 0; x < with.width; ++x)
                marks += pointed_at.pixel(x, y) != with.pixel(x, y) ? 1 : 0;
        CHECK_MESSAGE(marks == 0, "the hand shows no place under the caption");
        application.set_documentary(false);
        advance(0);
        REQUIRE_FALSE(place());
        input.move_to({0, 0});
        advance(0);
        session->render(runtime);
        const auto without = runtime.reader().frame();
        REQUIRE(without.width == with.width);

        const float scale = static_cast<float>(with.width) / window.x;
        const auto bright = runtime.theme().colors.bright;
        const auto is_bright = [&](const kinetra::FramePixels &frame, int x, int y) {
            return is_color(frame.pixel(x, y), bright);
        };
        int inside = 0, covered = 0, words = 0, bright_before = 0, line = 0;
        const kinetra::Aabb between = kinetra::Aabb{subject, subject}.merged({box->center(), box->center()});
        for (int y = 0; y < with.height; ++y)
            for (int x = 0; x < with.width; ++x) {
                const Vec2 at = Vec2{static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f} / scale;
                const bool changed = with.pixel(x, y) != without.pixel(x, y);
                if (box->contains(at)) {
                    ++inside;
                    covered += changed ? 1 : 0;
                    words += is_bright(with, x, y) ? 1 : 0;
                    bright_before += is_bright(without, x, y) ? 1 : 0;
                } else if (between.expanded({2, 2}).overlaps({at, at}))
                    line += changed && is_bright(with, x, y) && !is_bright(without, x, y) ? 1 : 0;
            }
        CHECK(inside > 2000);
        CHECK(covered == inside);
        CHECK(bright_before == 0);
        CHECK(words > 40);
        CHECK(line > 50);
    }
}
