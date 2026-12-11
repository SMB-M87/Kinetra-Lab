// Window-free tests of Evo's explain cards (labs/evo/README.md, "On screen"): every world the
// launcher starts, with the statistics, every layer and the debug menu open, and with the settings
// panel open, shows nothing without a card and names its configuration's card; the `?` button,
// the hand's toolbar and the habitat's title keep apart on the top row; the tour starts by itself
// only with the launcher's memory, pauses the world while it shows and runs it on at its end and
// at Skip; the hand's hint goes once the hand is used; a followed grazer, mind, hunter and caller,
// their brain panel, the naming line and each debug layer on them show nothing without a card, and
// the creature's hint goes at the first selection; every row of the debug menu has a card.
#include "../src/cards.h"
#include "evo/application.h"
#include "evo/brain.h"
#include "evo/configuration.h"
#include "evo/open_world.h"
#include "evo/presentation/session.h"

#include <kinetra/runtime/settings_view.h>
#include <kinetra/runtime/ui/hints.h>
#include <kinetra/view/synthetic_input.h>
#include <kinetra/view/ui/explain.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <vector>

namespace {
using kinetra::SyntheticInput;
using kinetra::Vec2;

/// The center of the `?` button, right of the toolbar's DEBUG cell.
constexpr Vec2 help_button{kinetra::SettingsOverlay::debug_button_right + 12, 12};
/// Where the pointer rests between clicks: over the world, away from the panels.
constexpr Vec2 rest{640, 400};

kinetra::Camera2D window(Vec2 viewport = {1280, 800}) {
    kinetra::Camera2D camera;
    camera.viewport = viewport;
    return camera;
}

/// A guide memory whose hints already went, so none covers what a test clicks.
std::shared_ptr<kinetra_lab::GuideMemory> quiet_guide() {
    auto guide = std::make_shared<kinetra_lab::GuideMemory>();
    guide->tour_due = false;
    guide->hints.gone = {"explain", "hand", "habitats", "creature"};
    return guide;
}

/// The settings that the launcher starts `configuration` with, as launcher/src/applications.cpp
/// does, without its schools.
evo::WorldSettings settings_of(evo::Configuration configuration) {
    using evo::Configuration;
    evo::WorldSettings settings;
    settings.movement = evo::default_movement;
    switch (configuration) {
    case Configuration::meadow:
        break;
    case Configuration::meadow_with_hunters:
        settings.hunters = 8;
        break;
    case Configuration::maze:
        settings.habitat = evo::Habitat::maze;
        break;
    case Configuration::maze_with_hunters:
        settings.habitat = evo::Habitat::maze;
        settings.hunters = 8;
        break;
    case Configuration::rift:
        settings.habitat = evo::Habitat::rift;
        break;
    case Configuration::rift_with_tools:
        settings.habitat = evo::Habitat::rift;
        settings.tools = true;
        break;
    case Configuration::meadow_with_camps:
        settings.hunters = 8;
        settings.settling = true;
        break;
    case Configuration::open_world:
        settings.habitat = evo::Habitat::open;
        settings.settling = true;
        break;
    }
    return settings;
}

/// A session of `configuration` from random founders, a grazer's and a hunter's, or the stored
/// open world, with the explain guide over `guide`.
std::unique_ptr<evo::Session> session_of(evo::Configuration configuration,
                                         const std::shared_ptr<kinetra_lab::GuideMemory> &guide) {
    const auto settings = settings_of(configuration);
    if (configuration == evo::Configuration::open_world)
        return evo::create_session(evo::stored_open_world(settings), guide);
    std::mt19937 random(7);
    std::vector<evo::Founder> founders{{evo::Brain::random(random, 0.6f), 0},
                                       {evo::Brain::random(random, 0.6f), 1}};
    if (settings.hunters > 0)
        founders.push_back({evo::Brain::random(random, 0.6f), 2, evo::Role::hunter});
    return evo::create_session(7, std::move(founders), settings, guide);
}

/// Every element the last frame of `session` showed without a card of Evo's.
std::size_t unexplained(const kinetra_lab::Session &session) {
    const auto missing = kinetra::ui::unexplained(session.explained(), session.cards());
    for (const auto &entry : missing)
        MESSAGE("no card for '" << entry.card << "' at " << entry.rect.corner.x << ","
                                << entry.rect.corner.y);
    return missing.size();
}

/// How many screen elements, not world objects, of the last frame of `session` carry `card`.
std::size_t count_shown(const kinetra_lab::Session &session, std::string_view card) {
    std::size_t count = 0;
    for (const auto &entry : session.explained().entries())
        count += !entry.world && entry.card == card ? std::size_t{1} : std::size_t{0};
    return count;
}

/// Whether the last frame of `session` showed an element, or a world object, with `card`.
bool shows(const kinetra_lab::Session &session, std::string_view card, bool world = false) {
    for (const auto &entry : session.explained().entries())
        if (entry.card == card && entry.world == world)
            return true;
    return false;
}

void run(kinetra_lab::Session &session, SyntheticInput &input, kinetra::Camera2D &camera, int frames = 3) {
    for (int frame = 0; frame < frames; ++frame)
        session.advance(1.0 / 60, input.next_frame(), camera);
}

/// Runs `session` a frame at a time until `done` holds, at most `frames` frames; whether it did.
template <class Done>
bool run_until(kinetra_lab::Session &session, SyntheticInput &input, kinetra::Camera2D &camera, Done done,
               int frames = 1200) {
    for (int frame = 0; frame < frames && !done(); ++frame)
        run(session, input, camera, 1);
    return done();
}

/// The first living creature of `application` for which `pick` holds, followed by the camera, or
/// null for none.
template <class Pick> const evo::Creature *follow(evo::Application &application, Pick pick) {
    for (const auto &creature : application.world().creatures())
        if (pick(creature)) {
            application.follow(creature.id);
            return application.selected();
        }
    return nullptr;
}

/// The rectangle of the first screen element with `card` in the last frame of `session`.
std::optional<kinetra::ui::Rect> rect_of(const kinetra_lab::Session &session, std::string_view card) {
    for (const auto &entry : session.explained().entries())
        if (!entry.world && entry.card == card)
            return entry.rect;
    return std::nullopt;
}

/// Clicks the first screen element with `card` in the last frame of `session`, then moves the
/// pointer away.
void click_card(kinetra_lab::Session &session, SyntheticInput &input, kinetra::Camera2D &camera,
                std::string_view card) {
    const auto rect = rect_of(session, card);
    INFO(card);
    REQUIRE(rect.has_value());
    input.move_to(rect->center()).click();
    run(session, input, camera, 1);
    input.move_to(rest);
    run(session, input, camera, 1);
}

bool overlap(const kinetra::ui::Rect &a, const kinetra::ui::Rect &b) {
    return a.corner.x < b.corner.x + b.size.x && b.corner.x < a.corner.x + a.size.x &&
           a.corner.y < b.corner.y + b.size.y && b.corner.y < a.corner.y + a.size.y;
}

/// The screen elements registered with the tour step on `card`: the last two are Next (or
/// DONE) and Skip.
std::vector<Vec2> step_elements(const kinetra_lab::Session &session, std::string_view card) {
    std::vector<Vec2> step;
    for (const auto &entry : session.explained().entries())
        if (!entry.world && entry.card == card)
            step.push_back(entry.rect.center());
    return step;
}

/// Presses the tour's button `from_end` places from the end on the step on `card`: 2 is Next,
/// 1 is Skip.
void press_tour(kinetra_lab::Session &session, SyntheticInput &input, kinetra::Camera2D &camera,
                std::string_view card, std::size_t from_end) {
    const auto step = step_elements(session, card);
    INFO(card);
    REQUIRE(step.size() >= 2);
    input.move_to(step[step.size() - from_end]).click();
    run(session, input, camera, 1);
    input.move_to(rest);
    run(session, input, camera, 1);
}
} // namespace

TEST_CASE("the launcher's configurations are named, and a mix is named by the nearest") {
    for (const auto configuration : evo::configurations) {
        CAPTURE(evo::configuration_label(configuration));
        CHECK(evo::configuration_of(settings_of(configuration)) == configuration);
        CHECK(evo::evo_cards().contains(evo::configuration_card(configuration)));
    }
    CHECK(evo::configuration_label(evo::Configuration::maze_with_hunters) == "MAZE WITH HUNTERS");
    // A settling maze with hunters, which the program's options allow, is the maze with hunters.
    auto mixed = settings_of(evo::Configuration::maze_with_hunters);
    mixed.settling = true;
    CHECK(evo::configuration_of(mixed) == evo::Configuration::maze_with_hunters);
    auto tools = settings_of(evo::Configuration::meadow);
    tools.tools = true;
    CHECK(evo::configuration_of(tools) == evo::Configuration::meadow);
}

TEST_CASE("every world shows nothing without an explain card, and names its configuration") {
    for (const auto configuration : evo::configurations) {
        const auto card = evo::configuration_card(configuration);
        INFO(card);
        auto session = session_of(configuration, quiet_guide());
        auto &application = session->application();
        auto camera = window();
        SyntheticInput input;
        input.move_to(rest);
        run(*session, input, camera, 30);
        CHECK(unexplained(*session) == 0);
        // The habitat's title, and the ground under the pointer, carry the world's card.
        CHECK(shows(*session, card));
        CHECK(shows(*session, card, true));
        CHECK(shows(*session, "evo.object.grazer", true));
        CHECK(shows(*session, "evo.hud.creatures"));
        CHECK(shows(*session, "evo.hud.history"));
        CHECK(shows(*session, "evo.hand.toolbar"));
        CHECK(shows(*session, "evo.hand.food"));
        CHECK(shows(*session, "evo.hand.fire"));
        if (configuration == evo::Configuration::maze)
            CHECK(shows(*session, "evo.object.wall", true));
        if (configuration == evo::Configuration::rift)
            CHECK(shows(*session, "evo.object.rift_gate", true));
        if (configuration == evo::Configuration::rift_with_tools)
            CHECK(shows(*session, "evo.hud.tools"));
        if (configuration == evo::Configuration::meadow_with_hunters)
            CHECK(shows(*session, "evo.object.hunter", true));
        if (configuration == evo::Configuration::meadow_with_camps)
            CHECK(shows(*session, "evo.hud.camps"));

        // The debug menu, with LAYERS open, every layer on and the frame times shown.
        application.debug = application.frame_times = true;
        application.layers = {true, true, true, true};
        run(*session, input, camera, 1);
        click_card(*session, input, camera, "evo.settings.debug_button");
        CHECK(shows(*session, "evo.menu.panel"));
        click_card(*session, input, camera, "evo.menu.layers");
        run(*session, input, camera);
        CHECK(shows(*session, "evo.layer.terrain"));
        CHECK(shows(*session, "evo.hud.frame_times"));
        CHECK(unexplained(*session) == 0);

        // The settings panel, which hides the hand's toolbar.
        click_card(*session, input, camera, "evo.settings.settings_button");
        CHECK(shows(*session, "evo.settings.panel"));
        CHECK(shows(*session, "evo.settings.habitats"));
        CHECK_FALSE(shows(*session, "evo.hand.toolbar"));
        CHECK(unexplained(*session) == 0);
    }
}

TEST_CASE("the ? button, the hand's toolbar and the habitat's title keep apart on the top row") {
    // The launcher's smallest window, and a large one.
    for (const Vec2 viewport : {Vec2{640, 480}, Vec2{1280, 800}}) {
        INFO(viewport.x);
        for (const auto configuration :
             {evo::Configuration::meadow_with_hunters, evo::Configuration::meadow_with_camps}) {
            auto session = session_of(configuration, quiet_guide());
            auto camera = window(viewport);
            SyntheticInput input;
            input.move_to({viewport.x / 2, viewport.y / 2});
            run(*session, input, camera);
            const auto help = rect_of(*session, "evo.hud.help");
            const auto hand = rect_of(*session, "evo.hand.toolbar");
            const auto food = rect_of(*session, "evo.hand.food");
            const auto fire = rect_of(*session, "evo.hand.fire");
            const auto title = rect_of(*session, evo::configuration_card(configuration));
            REQUIRE(help.has_value());
            REQUIRE(hand.has_value());
            REQUIRE(food.has_value());
            REQUIRE(fire.has_value());
            REQUIRE(title.has_value());
            CHECK(help->corner.x + help->size.x <= hand->corner.x);
            CHECK(hand->corner.x + hand->size.x <= food->corner.x);
            CHECK(fire->corner.x + fire->size.x < title->corner.x);
            CHECK(title->corner.x + title->size.x <= viewport.x);
            CHECK_FALSE(overlap(*title, *fire));
        }
    }
}

TEST_CASE("the hint strip stays above the statistics, and hides while the debug menu shows") {
    for (const auto configuration : {evo::Configuration::meadow, evo::Configuration::meadow_with_camps}) {
        INFO(evo::configuration_card(configuration));
        auto session = session_of(configuration, nullptr);
        session->application().debug = true;
        auto camera = window({640, 480});
        SyntheticInput input;
        input.move_to(rest);
        run(*session, input, camera);
        const auto hints = rect_of(*session, "evo.hud.hints");
        REQUIRE(hints.has_value());
        for (const auto &entry : session->explained().entries())
            if (!entry.world && entry.card.starts_with("evo.hud.") && entry.card != "evo.hud.hints" &&
                entry.card != "evo.hud.help") {
                INFO(entry.card);
                CHECK_FALSE(overlap(*hints, entry.rect));
            }
        click_card(*session, input, camera, "evo.settings.debug_button");
        CHECK(shows(*session, "evo.menu.panel"));
        CHECK_FALSE(shows(*session, "evo.hud.hints"));
    }
}

TEST_CASE("the hand's hint goes once the hand drops food") {
    auto guide = std::make_shared<kinetra_lab::GuideMemory>();
    guide->tour_due = false;
    guide->hints.gone = {"explain"};
    auto session = session_of(evo::Configuration::meadow, guide);
    auto camera = window();
    SyntheticInput input;
    input.move_to(rest);
    run(*session, input, camera);
    CHECK(shows(*session, "evo.hud.hints"));
    CHECK_FALSE(kinetra::ui::hint_gone(guide->hints, "hand"));
    input.move_to(rest).click(kinetra::MouseButton::right);
    run(*session, input, camera);
    CHECK(session->application().world().tally().scattered > 0);
    CHECK(kinetra::ui::hint_gone(guide->hints, "hand"));
}

TEST_CASE(
    "the tour starts by itself with the launcher's memory, pauses the world and runs it on at its end") {
    // Without the launcher's memory, as in tools and tests, no tour starts by itself.
    {
        auto session = session_of(evo::Configuration::meadow, nullptr);
        auto camera = window();
        SyntheticInput input;
        input.move_to(rest);
        run(*session, input, camera, 30);
        CHECK(count_shown(*session, "evo.habitat.meadow") <= 1);
        CHECK_FALSE(session->application().paused);
        CHECK(session->application().ticks_run() > 0);
    }
    const auto guide = std::make_shared<kinetra_lab::GuideMemory>();
    auto session = session_of(evo::Configuration::maze, guide);
    auto &application = session->application();
    auto camera = window();
    SyntheticInput input;
    input.move_to(rest);
    run(*session, input, camera);
    CHECK_FALSE(guide->tour_due);
    const std::string_view tour[]{"evo.habitat.maze", "evo.hud.creatures", "evo.hand.food",
                                  "evo.brain.panel",  "evo.layer.senses",  "evo.settings.settings_button"};
    for (const auto card : tour) {
        INFO(card);
        CHECK(count_shown(*session, card) >= 2);
        CHECK(unexplained(*session) == 0);
        CHECK(application.paused);
        CHECK(application.ticks_run() == 0);
        press_tour(*session, input, camera, card, 2);
    }
    // DONE ended the tour and the world runs on, following the grazer the tour chose with SENSES on.
    CHECK(count_shown(*session, tour[0]) <= 1);
    REQUIRE(application.selected() != nullptr);
    CHECK(application.selected()->role == evo::Role::grazer);
    CHECK(application.camera_locked());
    CHECK(application.layers.senses);
    CHECK_FALSE(application.paused);
    run(*session, input, camera);
    CHECK(application.ticks_run() > 0);

    // The next world of the run does not start it again; `?` does.
    auto next = session_of(evo::Configuration::meadow, guide);
    run(*next, input, camera);
    CHECK(count_shown(*next, "evo.habitat.meadow") <= 1);
    input.move_to(help_button).click();
    run(*next, input, camera, 1);
    input.move_to(rest);
    run(*next, input, camera);
    CHECK(count_shown(*next, "evo.habitat.meadow") >= 2);
    CHECK(next->application().paused);
}

TEST_CASE("Skip ends the tour and the hints, and a world paused before it stays paused") {
    const auto guide = std::make_shared<kinetra_lab::GuideMemory>();
    auto session = session_of(evo::Configuration::meadow, guide);
    auto camera = window();
    SyntheticInput input;
    input.move_to(rest);
    run(*session, input, camera);
    REQUIRE(count_shown(*session, "evo.habitat.meadow") >= 2);
    press_tour(*session, input, camera, "evo.habitat.meadow", 1);
    run(*session, input, camera);
    CHECK(count_shown(*session, "evo.habitat.meadow") <= 1);
    CHECK_FALSE(shows(*session, "evo.hud.hints"));
    CHECK_FALSE(session->application().paused);

    auto paused = session_of(evo::Configuration::meadow, quiet_guide());
    paused->application().paused = true;
    run(*paused, input, camera);
    input.move_to(help_button).click();
    run(*paused, input, camera, 1);
    input.move_to(rest);
    run(*paused, input, camera);
    REQUIRE(count_shown(*paused, "evo.habitat.meadow") >= 2);
    press_tour(*paused, input, camera, "evo.habitat.meadow", 1);
    run(*paused, input, camera);
    CHECK(paused->application().paused);
}

TEST_CASE("a followed creature, its brain and each layer on it show nothing without an explain card") {
    auto session = session_of(evo::Configuration::meadow_with_hunters, quiet_guide());
    auto &application = session->application();
    const auto &world = application.world();
    auto camera = window();
    SyntheticInput input;
    input.move_to(rest);
    run(*session, input, camera, 30);
    const std::string_view panel[]{
        "evo.brain.panel",   "evo.brain.title",   "evo.brain.camera", "evo.brain.name",
        "evo.brain.goal",    "evo.brain.speed",   "evo.brain.hunger", "evo.brain.neighbors",
        "evo.brain.rocks",   "evo.brain.hunters", "evo.brain.hear",   "evo.brain.hidden",
        "evo.brain.weights", "evo.brain.forward", "evo.brain.left",   "evo.brain.call"};

    SUBCASE("a grazer, then a hunter, with their rings and goals") {
        for (const auto role : {evo::Role::grazer, evo::Role::hunter}) {
            const auto *chosen =
                follow(application, [role](const evo::Creature &creature) { return creature.role == role; });
            REQUIRE(chosen != nullptr);
            run(*session, input, camera, 1);
            chosen = application.selected();
            REQUIRE(chosen != nullptr);
            CHECK(unexplained(*session) == 0);
            for (const auto card : panel) {
                INFO(card);
                CHECK(shows(*session, card));
            }
            CHECK_FALSE(shows(*session, "evo.brain.attention"));
            CHECK(shows(*session, "evo.object.selection", true));
            CHECK(shows(*session, "evo.object.reach", true));
            CHECK(shows(*session, "evo.object.goal", true) == world.attractor_of(*chosen).has_value());
        }
    }

    SUBCASE("each layer on its own, then all of them") {
        REQUIRE(follow(application, [](const evo::Creature &) { return true; }) != nullptr);
        application.debug = true;
        const std::string_view cards[]{"evo.layer.velocity", "evo.layer.senses", "evo.layer.goals",
                                       "evo.layer.terrain"};
        const bool terrain = !world.walls().empty() || !world.rocks().empty();
        bool goals = false;
        for (const auto &creature : world.creatures())
            goals = goals || world.attractor_of(creature).has_value();
        const bool expected[]{true, true, goals, terrain};
        for (std::size_t layer = 0; layer <= 4; ++layer) {
            INFO(layer);
            application.layers = {layer == 0 || layer == 4, layer == 1 || layer == 4,
                                  layer == 2 || layer == 4, layer == 3 || layer == 4};
            run(*session, input, camera, 1);
            CHECK(unexplained(*session) == 0);
            for (std::size_t card = 0; card < 4; ++card) {
                INFO(cards[card]);
                CHECK(shows(*session, cards[card], true) ==
                      ((card == layer || layer == 4) && expected[card]));
            }
        }
        // The layers hang under the bodies: a creature keeps its card under its own lines.
        const auto &registry = session->explained();
        const auto *top = kinetra::ui::explained_at(
            registry, camera.world_to_screen(application.selected()->position), camera);
        REQUIRE(top != nullptr);
        CHECK((top->card == "evo.object.grazer" || top->card == "evo.object.hunter"));
    }

    SUBCASE("food and rocks inside a creature's circles keep their own cards") {
        // As the tour leaves it: a creature followed with SENSES on, and TERRAIN too.
        application.paused = true;
        application.debug = true;
        application.layers = {false, true, false, true};
        const float radius = world.settings().creature_radius;
        const auto reach_of = [&](const evo::Creature &creature) {
            return radius * creature.body.size * (1 + world.settings().sense.radii);
        };
        // Away from every body, and from the followed creature's goal line.
        const auto clear = [&](Vec2 piece, const evo::Creature &chosen) {
            for (const auto &creature : world.creatures())
                if (kinetra::distance(piece, creature.position) < 3 * radius * creature.body.size)
                    return false;
            if (const auto goal = world.attractor_of(chosen)) {
                const auto along = *goal - chosen.position;
                const float length = kinetra::length(along);
                const float share =
                    length > 0 ? std::clamp(kinetra::dot(piece - chosen.position, along) / (length * length),
                                            0.f, 1.f)
                               : 0.f;
                if (kinetra::distance(piece, chosen.position + along * share) < radius)
                    return false;
            }
            return true;
        };
        std::optional<Vec2> food;
        for (const auto &creature : world.creatures()) {
            for (const auto piece : world.food())
                if (kinetra::distance(piece, creature.position) < reach_of(creature) &&
                    clear(piece, creature)) {
                    application.follow(creature.id);
                    food = piece;
                    break;
                }
            if (food)
                break;
        }
        REQUIRE(food.has_value());
        run(*session, input, camera, 1);
        CHECK(shows(*session, "evo.layer.senses", true));
        CHECK(shows(*session, "evo.object.reach", true));
        const auto *top =
            kinetra::ui::explained_at(session->explained(), camera.world_to_screen(*food), camera);
        REQUIRE(top != nullptr);
        CHECK(top->card == "evo.object.food");
        // TERRAIN outlines a rock, which keeps its card inside the outline.
        for (const auto &rock : world.rocks()) {
            const auto at = camera.world_to_screen(rock.position);
            bool crowded = at.x < 0 || at.y < 0 || at.x >= camera.viewport.x || at.y >= camera.viewport.y;
            for (const auto &creature : world.creatures())
                crowded =
                    crowded || kinetra::distance(rock.position, creature.position) < rock.radius + 3 * radius;
            if (crowded)
                continue;
            const auto *over = kinetra::ui::explained_at(session->explained(), at, camera);
            REQUIRE(over != nullptr);
            CHECK(over->card == "evo.object.rock");
            // Just outside it, the outline answers.
            const auto rim = rock.position + Vec2{rock.radius + camera.world_length(1.5f), 0};
            bool food_there = false;
            for (const auto piece : world.food())
                food_there = food_there || kinetra::distance(piece, rim) < 2 * world.settings().food_radius;
            if (food_there)
                continue;
            const auto *outline =
                kinetra::ui::explained_at(session->explained(), camera.world_to_screen(rim), camera);
            REQUIRE(outline != nullptr);
            CHECK(outline->card == "evo.layer.terrain");
        }
        CHECK(unexplained(*session) == 0);
    }

    SUBCASE("a caller and its listeners") {
        REQUIRE(run_until(*session, input, camera, [&] {
            for (const auto &creature : world.creatures())
                if (creature.heard_from)
                    for (const auto &caller : world.creatures())
                        if (caller.id == *creature.heard_from)
                            return true;
            return false;
        }));
        std::uint32_t caller = 0;
        for (const auto &creature : world.creatures())
            if (creature.heard_from)
                caller = *creature.heard_from;
        application.paused = true;
        application.follow(caller);
        run(*session, input, camera, 1);
        CHECK(unexplained(*session) == 0);
        CHECK(shows(*session, "evo.object.listener", true));
        CHECK(shows(*session, "evo.brain.heard_by"));
    }

    SUBCASE("a name, and the line while one is typed") {
        REQUIRE(follow(application, [](const evo::Creature &) { return true; }) != nullptr);
        application.rename_selected("ADA");
        run(*session, input, camera, 1);
        CHECK(shows(*session, "evo.object.name"));
        click_card(*session, input, camera, "evo.brain.name");
        CHECK(shows(*session, "evo.brain.naming"));
        CHECK_FALSE(shows(*session, "evo.hand.toolbar"));
        CHECK(unexplained(*session) == 0);
    }
}

TEST_CASE("a followed creature's reach keeps its card over a patch of food") {
    auto settings = settings_of(evo::Configuration::meadow);
    settings.food_patches = 4;
    std::mt19937 random(7);
    std::vector<evo::Founder> founders{{evo::Brain::random(random, 0.6f), 0}};
    auto session = evo::create_session(7, std::move(founders), settings, quiet_guide());
    auto &application = session->application();
    const auto &world = application.world();
    auto camera = window();
    SyntheticInput input;
    input.move_to(rest);
    run(*session, input, camera, 30);
    application.paused = true;
    REQUIRE_FALSE(world.patches().empty());
    const float radius = world.settings().creature_radius;
    // A point of a creature's reach inside a patch, clear of food, bodies and the goal line.
    const auto clear = [&](Vec2 point, const evo::Creature &chosen) {
        for (const auto piece : world.food())
            if (kinetra::distance(piece, point) < 3 * world.settings().food_radius)
                return false;
        for (const auto &creature : world.creatures())
            if (kinetra::distance(point, creature.position) < 3 * radius * creature.body.size)
                return false;
        if (const auto goal = world.attractor_of(chosen)) {
            const auto along = *goal - chosen.position;
            const float length = kinetra::length(along);
            const float share =
                length > 0
                    ? std::clamp(kinetra::dot(point - chosen.position, along) / (length * length), 0.f, 1.f)
                    : 0.f;
            if (kinetra::distance(point, chosen.position + along * share) < radius)
                return false;
        }
        return true;
    };
    const Vec2 directions[]{{1, 0},       {-1, 0},       {0, 1},        {0, -1},
                            {0.7f, 0.7f}, {-0.7f, 0.7f}, {0.7f, -0.7f}, {-0.7f, -0.7f}};
    std::optional<Vec2> point;
    for (const auto &creature : world.creatures()) {
        const float reach = radius * creature.body.size * (1 + world.settings().sense.radii);
        for (const auto direction : directions)
            for (const float share : {0.6f, 0.8f}) {
                const auto candidate = creature.position + direction * (reach * share);
                bool in_patch = false;
                for (const auto &patch : world.patches())
                    in_patch = in_patch ||
                               kinetra::distance(candidate, patch.center) < world.settings().patch_radius;
                if (!point && in_patch && clear(candidate, creature)) {
                    application.follow(creature.id);
                    point = candidate;
                }
            }
        if (point)
            break;
    }
    REQUIRE(point.has_value());
    run(*session, input, camera, 1);
    CHECK(shows(*session, "evo.object.patch", true));
    const auto *top = kinetra::ui::explained_at(session->explained(), camera.world_to_screen(*point), camera);
    REQUIRE(top != nullptr);
    CHECK(top->card == "evo.object.reach");
    CHECK(unexplained(*session) == 0);
}

TEST_CASE("a mind's brain panel shows its attention, and its surprise while rewarded") {
    auto settings = settings_of(evo::Configuration::meadow);
    settings.brain_kind = evo::BrainKind::mind;
    settings.reward_rate = 0.05f;
    std::mt19937 random(7);
    std::vector<evo::Founder> founders{{evo::Brain::random(random, 0.6f, evo::BrainKind::mind), 0}};
    auto session = evo::create_session(7, std::move(founders), settings, quiet_guide());
    auto &application = session->application();
    auto camera = window();
    SyntheticInput input;
    input.move_to(rest);
    run(*session, input, camera, 3);
    REQUIRE(follow(application, [](const evo::Creature &) { return true; }) != nullptr);
    run(*session, input, camera, 1);
    CHECK(shows(*session, "evo.brain.attention"));
    CHECK(unexplained(*session) == 0);
    // Follow one mind after another until one is surprised.
    REQUIRE(run_until(*session, input, camera, [&] {
        if (!application.selected())
            follow(application, [](const evo::Creature &) { return true; });
        for (const auto &creature : application.world().creatures())
            if (creature.mind.surprise != 0) {
                application.follow(creature.id);
                return true;
            }
        return false;
    }));
    application.paused = true;
    run(*session, input, camera, 1);
    REQUIRE(application.selected() != nullptr);
    CHECK(shows(*session, "evo.brain.surprise"));
    CHECK(unexplained(*session) == 0);
}

TEST_CASE("the creature's hint goes at the first selection") {
    auto guide = std::make_shared<kinetra_lab::GuideMemory>();
    guide->tour_due = false;
    guide->hints.gone = {"explain", "hand", "habitats"};
    auto session = session_of(evo::Configuration::meadow, guide);
    auto &application = session->application();
    auto camera = window();
    SyntheticInput input;
    input.move_to(rest);
    run(*session, input, camera);
    CHECK(shows(*session, "evo.hud.hints"));
    CHECK_FALSE(kinetra::ui::hint_gone(guide->hints, "creature"));
    application.paused = true;
    const auto &creature = application.world().creatures().front();
    input.move_to(camera.world_to_screen(application.drawn(creature).position)).click();
    run(*session, input, camera, 1);
    input.move_to(rest);
    run(*session, input, camera);
    CHECK(application.selected() != nullptr);
    CHECK(kinetra::ui::hint_gone(guide->hints, "creature"));
}

TEST_CASE("every row of the debug menu has an explain card") {
    const auto cards = evo::evo_cards();
    std::mt19937 random(7);
    evo::Application application(7, {{evo::Brain::random(random, 0.6f), 0}}, {});
    for (const auto &row : application.debug_entries())
        if (row.label == "LAYERS" && row.depth == 0 && !row.active())
            row.action();
    const auto rows = application.debug_entries();
    CHECK(rows.size() > 8);
    for (const auto &row : rows) {
        INFO(row.label);
        CHECK(cards.contains(row.card));
    }
}
