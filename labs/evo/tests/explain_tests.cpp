// Window-free tests of Evo's explain cards (labs/evo/docs/cards.md): every world the
// launcher starts, with the statistics, every layer and the debug menu open, and with the settings
// panel open, shows nothing without a card and names its configuration's card; the `?` button,
// the hand's toolbar and the habitat's title keep apart on the top row; a first start shows
// neither a tour nor a hint strip; a followed grazer, mind, hunter and caller, their brain panel,
// the naming line and each debug layer on them show nothing without a card; a camp with every
// craft, a grazer that carries and the open world's shaded squares keep their cards over what
// lies beneath them; a rift grazer's stones and wedge keep their card; every row of the debug
// menu has a card.
#include "../src/cards.h"
#include "evo/application.h"
#include "evo/brain.h"
#include "evo/configuration.h"
#include "evo/graduates.h"
#include "evo/open_world.h"
#include "evo/presentation/presentation.h"
#include "evo/presentation/session.h"
#include "evo/presentation/theme.h"
#include "kinetra_lab/settings.h"

#include <kinetra/runtime/settings_view.h>
#include <kinetra/view/synthetic_input.h>
#include <kinetra/view/ui/explain.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <optional>
#include <random>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace {
using kinetra::SyntheticInput;
using kinetra::Vec2;

/// The center of the `?` button, in the toolbar's help cell right of SETTINGS.
constexpr Vec2 help_button{kinetra::SettingsOverlay::settings_button_right + 12, 12};
/// Where the pointer rests between clicks: over the world, away from the panels.
constexpr Vec2 rest{640, 400};

kinetra::Camera2D window(Vec2 viewport = {1280, 800}) {
    kinetra::Camera2D camera;
    camera.viewport = viewport;
    return camera;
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
    case Configuration::settlers:
        settings.settling = true;
        break;
    case Configuration::one_line:
        settings = evo::one_line_settings();
        break;
    }
    return settings;
}

/// A session of `configuration` from random founders, a grazer's and a hunter's, or the stored
/// open world, with the explain guide over `guide`; its hand has a hunter founder, in the stored
/// open world the one stored with it (#910), as the launcher gives them.
std::unique_ptr<evo::Session> session_of(evo::Configuration configuration,
                                         const std::shared_ptr<kinetra_lab::GuideMemory> &guide) {
    const auto settings = settings_of(configuration);
    if (configuration == evo::Configuration::open_world)
        return evo::create_session(evo::stored_open_world(settings), guide, evo::stored_open_world_hunter());
    std::mt19937 random(7);
    std::vector<evo::Founder> founders{{evo::Brain::random(random, 0.6f), 0},
                                       {evo::Brain::random(random, 0.6f), 1}};
    // The hand's hunter founder, as the launcher gives every habitat one; a founder of the world
    // too where it has hunters.
    const evo::Founder hunter{evo::Brain::random(random, 0.6f), 2, evo::Role::hunter};
    if (settings.hunters > 0)
        founders.push_back(hunter);
    return evo::create_session(7, std::move(founders), settings, guide, hunter);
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

/// A float as World::store() writes it: its bits in eight hexadecimal digits.
std::string stored_float(float value) {
    char text[9];
    std::snprintf(text, sizeof text, "%08x", static_cast<unsigned>(std::bit_cast<std::uint32_t>(value)));
    return text;
}
float float_stored(const std::string &text) {
    return std::bit_cast<float>(static_cast<std::uint32_t>(std::stoul(text, nullptr, 16)));
}
std::string stored_point(Vec2 point) {
    return stored_float(point.x) + " " + stored_float(point.y);
}

/// The words of a line of a stored world.
std::vector<std::string> words_of(const std::string &line) {
    std::istringstream in(line);
    std::vector<std::string> words;
    for (std::string word; in >> word;)
        words.push_back(word);
    return words;
}
std::string line_of(const std::vector<std::string> &words) {
    std::string line;
    for (const auto &word : words)
        line += (line.empty() ? "" : " ") + word;
    return line;
}

/// Where the crafted camp of crafted_world() has its pieces, and the grazer that carries.
struct CraftedCamp {
    Vec2 center{};
    std::array<Vec2, 3> huts{};
    Vec2 field{}, kiln{}, mine{};
    /// Where the grazer stands, and its id.
    Vec2 grazer{};
    std::uint32_t id{};
};

/// The pieces of a camp at `center` with every craft: three huts, a field, a kiln and a mine
/// on its six sites, `site` from the center; a grazer of its tribe stands to the north-east.
CraftedCamp crafted_at(Vec2 center, float site) {
    CraftedCamp camp;
    camp.center = center;
    const auto on_site = [&](float degrees) {
        const float angle = degrees * 3.14159265f / 180;
        return center + Vec2{std::cos(angle), std::sin(angle)} * site;
    };
    camp.huts = {on_site(0), on_site(60), on_site(120)};
    camp.field = on_site(180);
    camp.kiln = on_site(240);
    camp.mine = on_site(300);
    camp.grazer = center + Vec2{5.5f, 5.5f};
    return camp;
}

/// Whether `point` of the stored world `world` lies clear of its creatures, food, loose
/// material and, with `rocks`, its rocks, so what lies there shows its own card.
bool clear_of(const evo::World &world, Vec2 point, bool rocks = true) {
    const auto &rules = world.settings();
    for (const auto &creature : world.creatures())
        if (kinetra::distance(point, creature.position) < 4 * rules.creature_radius * evo::size_range[1])
            return false;
    for (const auto piece : world.food())
        if (kinetra::distance(point, piece) < 1)
            return false;
    for (const auto &piece : world.materials())
        if (kinetra::distance(point, piece.position) < 1.5f)
            return false;
    if (!rocks)
        return true;
    bool rocky = false;
    world.open_terrain()->each({point - Vec2{4, 4}, point + Vec2{4, 4}}, [&](const evo::OpenTile &tile) {
        rocky = rocky || (tile.rock.radius > 0 &&
                          kinetra::distance(point, tile.rock.position) < tile.rock.radius + 1.5f);
    });
    return !rocky;
}

/// The stored open world, with one of its camps given every craft: a pile of wood, stone and
/// metal, a burning fire, three huts, a field with seeds, a working kiln, an engine, a mine and
/// two carts. A grazer of its tribe that knows every craft stands beside it with a cart and a
/// load. The camp is the first whose pieces lie clear of creatures, food, material and rocks.
/// A stored world with every craft, rather than a long run.
std::pair<evo::World, CraftedCamp> crafted_world(const evo::WorldSettings &settings) {
    const auto plain = evo::stored_open_world(settings);
    std::optional<CraftedCamp> chosen;
    std::uint8_t tribe = 0;
    for (const auto &camp : plain.camps()) {
        const auto candidate = crafted_at(camp.center, settings.site_distance);
        const auto unit = settings.creature_radius;
        const std::array points{candidate.center,
                                candidate.center + Vec2{.6f, -3},
                                candidate.huts[0],
                                candidate.huts[1],
                                candidate.huts[2],
                                candidate.field,
                                candidate.kiln,
                                candidate.mine,
                                candidate.field + Vec2{0, .75f * settings.field_radius},
                                candidate.center + Vec2{-5, -6},
                                candidate.grazer,
                                candidate.grazer + Vec2{0, 3 * unit}};
        bool clear = true;
        for (const auto point : points)
            clear = clear && clear_of(plain, point);
        // Away from the other camps' light.
        for (const auto &other : plain.camps())
            clear = clear && (&other == &camp || kinetra::distance(other.center, camp.center) > 20);
        if (clear) {
            chosen = candidate;
            tribe = camp.tribe;
            break;
        }
    }
    REQUIRE(chosen.has_value());
    const auto grazer = std::ranges::find_if(plain.creatures(), [&](const evo::Creature &creature) {
        return creature.role == evo::Role::grazer && creature.tribe == tribe;
    });
    REQUIRE(grazer != plain.creatures().end());
    chosen->id = grazer->id;

    std::string text;
    {
        std::ostringstream out;
        plain.store(out);
        text = out.str();
    }
    std::istringstream in(text);
    std::string edited, line;
    bool camps = false;
    std::vector<std::string> crafted_camp;
    const std::string one = stored_float(1);
    while (std::getline(in, line)) {
        auto words = words_of(line);
        if (!words.empty() && words[0] == "camps")
            camps = true;
        if (!words.empty() && words[0] == "c" && words[1] == std::to_string(chosen->id)) {
            words[7] = "127"; // know-how: every craft
            words[10] = "2";  // wood carried
            words[11] = "1";  // stone carried
            words[12] = "1";  // a cart
            words[15] = stored_float(chosen->grazer.x);
            words[16] = stored_float(chosen->grazer.y);
            // Standing still, facing east: its cart lies west of it, its load above it.
            words[17] = words[18] = words[20] = stored_float(0);
            words[19] = one;
            line = line_of(words);
        }
        if (camps && !words.empty() && words[0] == "k" &&
            Vec2{float_stored(words[1]), float_stored(words[2])} == chosen->center) {
            // Center, tribe, stock of wood and stone, hearth, fire, burn left, shows, huts.
            line = "k " + stored_point(chosen->center) + " " + std::to_string(tribe) + " 8 6 1 1 " + one +
                   " 0 3 " + stored_point(chosen->huts[0]) + " " + stored_point(chosen->huts[1]) + " " +
                   stored_point(chosen->huts[2]) +
                   // Carts, metal, an engine, its due and sowings; the field, the kiln and the mine.
                   " 2 3 1 " + one + " 0 1 " + stored_point(chosen->field) + " 2 " + one + " 1 " +
                   stored_point(chosen->kiln) + " " + one + " 1 1 " + stored_point(chosen->mine) +
                   " 20 0000000000000000";
            camps = false;
        }
        edited += line + "\n";
    }
    std::istringstream stored(edited);
    auto world = evo::World::restored(stored, settings);
    REQUIRE_FALSE(world.camps().empty());
    return {std::move(world), *chosen};
}

/// The card on top at the world point `at` in the last frame of `session`, or empty.
std::string_view top_at(const kinetra_lab::Session &session, const kinetra::Camera2D &camera, Vec2 at) {
    const auto *top = kinetra::ui::explained_at(session.explained(), camera.world_to_screen(at), camera);
    return top ? std::string_view{top->card} : std::string_view{};
}

/// The screen elements of the last frame of `session` on the toolbar's row from its left edge
/// to where the DEBUG cell ends, left to right (#939).
std::vector<kinetra::ui::ExplainEntry> toolbar(const kinetra_lab::Session &session) {
    using Overlay = kinetra::SettingsOverlay;
    std::vector<kinetra::ui::ExplainEntry> cells;
    for (const auto &entry : session.explained().entries())
        if (!entry.world && entry.rect.corner.y < Overlay::toolbar_height &&
            entry.rect.corner.x < Overlay::debug_button_right)
            cells.push_back(entry);
    std::ranges::sort(cells, {}, [](const kinetra::ui::ExplainEntry &entry) { return entry.rect.corner.x; });
    return cells;
}

/// Checks that the toolbar of the last frame of `session` (toolbar()) holds the buttons with
/// `cards`, in that order, side by side and none past the DEBUG cell (#939).
void check_toolbar(const kinetra_lab::Session &session, const std::vector<std::string> &cards) {
    const auto cells = toolbar(session);
    std::string shown, expected;
    for (const auto &cell : cells)
        shown += cell.card + " ";
    for (const auto &card : cards)
        expected += card + " ";
    CHECK(shown == expected);
    for (std::size_t index = 1; index < cells.size(); ++index)
        CHECK(cells[index - 1].rect.corner.x + cells[index - 1].rect.size.x <= cells[index].rect.corner.x);
    if (!cells.empty())
        CHECK(cells.back().rect.corner.x + cells.back().rect.size.x <=
              kinetra::SettingsOverlay::debug_button_right);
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
        auto session = session_of(configuration, std::make_shared<kinetra_lab::GuideMemory>());
        auto &application = session->application();
        auto camera = window();
        SyntheticInput input;
        input.move_to(rest);
        run(*session, input, camera, 30);
        CHECK(unexplained(*session) == 0);
        // The habitat's title, and the ground under the pointer, carry the world's card; in
        // one line the ladder's chips take the title's place, and the founder's ring shows (#1032).
        if (configuration == evo::Configuration::one_line) {
            for (const auto chip :
                 {"evo.line.child", "evo.line.camp", "evo.line.fire", "evo.line.hut", "evo.line.field"})
                CHECK(shows(*session, chip));
            CHECK(shows(*session, "evo.line.ring", true));
            CHECK(shows(*session, "evo.object.name"));
        } else {
            CHECK(shows(*session, card));
        }
        CHECK(shows(*session, card, true));
        CHECK(shows(*session, "evo.object.grazer", true));
        CHECK(shows(*session, "evo.hud.census"));
        for (const auto row : {"evo.hud.tribe", "evo.hud.food", "evo.hud.births", "evo.hud.deaths"}) {
            INFO(row);
            CHECK(shows(*session, row));
        }
        CHECK(shows(*session, "evo.hud.generation"));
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
        if (configuration == evo::Configuration::meadow_with_hunters) {
            CHECK(shows(*session, "evo.object.hunter", true));
            CHECK(shows(*session, "evo.hud.hunters"));
        }
        if (configuration == evo::Configuration::meadow_with_camps) {
            CHECK(shows(*session, "evo.hud.camps"));
            CHECK(shows(*session, "evo.hud.crafts"));
        }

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

        // OVERLAYS open, every overlay on, with their legend.
        application.overlays = {true, true, true, true, true, true};
        click_card(*session, input, camera, "evo.menu.overlays");
        run(*session, input, camera);
        CHECK(shows(*session, "evo.overlay.energy"));
        CHECK(shows(*session, "evo.overlay.legend"));
        CHECK(shows(*session, "evo.overlay.territory", true));
        CHECK(unexplained(*session) == 0);

        // The settings panel, which hides the hand's toolbar.
        click_card(*session, input, camera, "evo.settings.settings_button");
        CHECK(shows(*session, "evo.settings.panel"));
        CHECK(shows(*session, "evo.settings.habitats"));
        CHECK_FALSE(shows(*session, "evo.hand.toolbar"));
        // The `?` button hides with the toolbar while the panel is open (#936).
        CHECK_FALSE(shows(*session, "evo.hud.help"));
        CHECK(unexplained(*session) == 0);
    }
}

TEST_CASE("every card of the census panel is a card of the docs") {
    const auto cards = evo::evo_cards();
    for (const auto card :
         {"evo.hud.census", "evo.hud.tribe", "evo.hud.crafts", "evo.hud.hunters", "evo.hud.generation"}) {
        INFO(card);
        CHECK(cards.contains(card));
    }
    for (const auto card : evo::census_rate_cards) {
        INFO(card);
        CHECK(cards.contains(card));
    }
    CHECK_FALSE(cards.contains("evo.hud.creatures"));
    CHECK_FALSE(cards.contains("evo.hud.know_how"));
}

TEST_CASE("every card of the chronicle feed is a card of the docs (#629)") {
    const auto cards = evo::evo_cards();
    CHECK(cards.contains("evo.hud.chronicle"));
    CHECK_FALSE(cards.contains("evo.hud.event"));
    CHECK(cards.contains("evo.hud.night_clock"));
    for (const auto kind :
         {evo::EventKind::camp_founded, evo::EventKind::craft_found, evo::EventKind::fire_lit,
          evo::EventKind::fire_out, evo::EventKind::built, evo::EventKind::camp_left,
          evo::EventKind::night_lit, evo::EventKind::night_dark, evo::EventKind::died_in_night}) {
        const auto card = evo::event_card(kind);
        INFO(card);
        CHECK(card.starts_with("evo.chronicle."));
        CHECK(cards.contains(card));
    }
}

TEST_CASE("a settling world's chronicle feed shows its cards, one per entry (#629)") {
    auto session = evo::create_session(evo::stored_open_world(settings_of(evo::Configuration::open_world)),
                                       std::make_shared<kinetra_lab::GuideMemory>());
    auto &application = session->application();
    const auto &world = application.world();
    REQUIRE_FALSE(world.chronicle().empty());
    application.statistics = true;
    application.time().set_paused(true);
    auto camera = window();
    SyntheticInput input;
    input.move_to(rest);
    run(*session, input, camera);
    CHECK(shows(*session, "evo.hud.chronicle"));
    CHECK(shows(*session, evo::event_card(world.chronicle().back().kind)));
    CHECK(unexplained(*session) == 0);
}

TEST_CASE("the ? button, the hand's toolbar and the habitat's title keep apart on the top row") {
    // The launcher's smallest window, and a large one.
    for (const Vec2 viewport : {Vec2{640, 480}, Vec2{1280, 800}}) {
        INFO(viewport.x);
        for (const auto configuration :
             {evo::Configuration::meadow_with_hunters, evo::Configuration::meadow_with_camps}) {
            auto session = session_of(configuration, std::make_shared<kinetra_lab::GuideMemory>());
            auto camera = window(viewport);
            SyntheticInput input;
            input.move_to({viewport.x / 2, viewport.y / 2});
            run(*session, input, camera);
            const auto help = rect_of(*session, "evo.hud.help");
            const auto hand = rect_of(*session, "evo.hand.toolbar");
            const auto food = rect_of(*session, "evo.hand.food");
            const auto fire = rect_of(*session, "evo.hand.fire");
            const auto stone = rect_of(*session, "evo.hand.stone");
            const auto drought = rect_of(*session, "evo.hand.drought");
            const auto hunters = rect_of(*session, "evo.hand.hunters");
            const auto title = rect_of(*session, evo::configuration_card(configuration));
            REQUIRE(help.has_value());
            REQUIRE(hand.has_value());
            REQUIRE(food.has_value());
            REQUIRE(fire.has_value());
            REQUIRE(stone.has_value());
            REQUIRE(drought.has_value());
            REQUIRE(hunters.has_value());
            REQUIRE(title.has_value());
            CHECK(help->corner.x + help->size.x <= hand->corner.x);
            CHECK(hand->corner.x + hand->size.x <= food->corner.x);
            CHECK(fire->corner.x + fire->size.x <= stone->corner.x);
            CHECK(stone->corner.x + stone->size.x <= drought->corner.x);
            CHECK(drought->corner.x + drought->size.x <= hunters->corner.x);
            // The last tool's cell ends before the title starts.
            CHECK(hunters->corner.x + hunters->size.x < title->corner.x);
            CHECK(title->corner.x + title->size.x <= viewport.x);
            CHECK_FALSE(overlap(*title, *hunters));
        }
    }
}

TEST_CASE("one line's ladder keeps to the top row: after the hand's toolbar, inside the window and clear of "
          "the top-right lines, in the launcher's smallest window and a large one (#1032)") {
    for (const Vec2 viewport : {Vec2{640, 480}, Vec2{1280, 800}}) {
        INFO(viewport.x);
        auto session = session_of(evo::Configuration::one_line, std::make_shared<kinetra_lab::GuideMemory>());
        auto camera = window(viewport);
        SyntheticInput input;
        input.move_to(viewport / 2);
        run(*session, input, camera);
        evo::Commands drought;
        drought.pick = evo::HandTool::drought;
        drought.hand = Vec2{0, 0};
        session->application().advance(0, drought, camera);
        REQUIRE(session->application().world().drought_ticks() > 0);
        run(*session, input, camera);
        const auto hunters = rect_of(*session, "evo.hand.hunters");
        const auto countdown = rect_of(*session, "evo.hand.drought_countdown");
        REQUIRE(hunters.has_value());
        REQUIRE(countdown.has_value());
        CHECK(countdown->corner.x + countdown->size.x <= viewport.x);
        std::optional<kinetra::ui::Rect> before = hunters;
        for (const auto *card :
             {"evo.line.child", "evo.line.camp", "evo.line.fire", "evo.line.hut", "evo.line.field"}) {
            INFO(card);
            const auto chip = rect_of(*session, card);
            REQUIRE(chip.has_value());
            CHECK(before->corner.x + before->size.x < chip->corner.x);
            CHECK(chip->corner.x + chip->size.x <= viewport.x);
            CHECK_FALSE(overlap(*chip, *countdown));
            before = chip;
        }
        CHECK(unexplained(*session) == 0);
    }
}

TEST_CASE("a dimmed HUNTERS says why: a stored world without a hunter founder has no hunter to release, "
          "the release's world has the one stored with it (#694, #910)") {
    for (const bool offered : {false, true}) {
        INFO(offered);
        // The release's stored world as `kinetra_evo --load-world` opens a world stored without a
        // hunter founder, and as the launcher opens it.
        const auto settings = settings_of(evo::Configuration::open_world);
        auto session =
            offered ? session_of(evo::Configuration::open_world, std::make_shared<kinetra_lab::GuideMemory>())
                    : evo::create_session(evo::stored_open_world(settings),
                                          std::make_shared<kinetra_lab::GuideMemory>());
        REQUIRE(session->application().tool_available(evo::HandTool::hunters) == offered);
        auto camera = window({1280, 800});
        SyntheticInput input;
        input.move_to({640, 400});
        run(*session, input, camera);
        const auto button = evo::HandToolbar::button(4);
        const auto shown =
            offered ? rect_of(*session, "evo.hand.hunters") : rect_of(*session, "evo.hand.hunters_absent");
        REQUIRE(shown.has_value());
        CHECK(shown->corner.x == button.min.x);
        CHECK_FALSE(rect_of(*session, offered ? "evo.hand.hunters_absent" : "evo.hand.hunters").has_value());
        CHECK(unexplained(*session) == 0);
        // The touch button 5 says the same.
        input.touch_tap(1, {640, 400});
        run(*session, input, camera);
        REQUIRE(session->device() == kinetra::Device::touch);
        CHECK(rect_of(*session, "evo.hand.hunters_button").has_value() == offered);
        if (!offered) {
            const auto absent = std::ranges::count_if(session->explained().entries(), [](const auto &entry) {
                return entry.card == "evo.hand.hunters_absent";
            });
            // The toolbar's cell, the touch button and the name beside it (#1053).
            CHECK(absent == 3);
        }
    }
    const auto cards = evo::evo_cards();
    const auto *card = cards.find("evo.hand.hunters_absent");
    REQUIRE(card != nullptr);
    CHECK(card->what.find("no hunter to release") != std::string::npos);
}

TEST_CASE("a running drought's countdown has its card at the top right, under the frame-time graph while "
          "that shows (#694)") {
    for (const Vec2 viewport : {Vec2{640, 480}, Vec2{1280, 800}}) {
        INFO(viewport.x);
        auto session = session_of(evo::Configuration::meadow, std::make_shared<kinetra_lab::GuideMemory>());
        auto camera = window(viewport);
        SyntheticInput input;
        input.move_to(viewport / 2);
        run(*session, input, camera);
        CHECK_FALSE(rect_of(*session, "evo.hand.drought_countdown").has_value());
        evo::Commands drought;
        drought.pick = evo::HandTool::drought;
        drought.hand = Vec2{0, 0};
        session->application().advance(0, drought, camera);
        REQUIRE(session->application().world().drought_ticks() > 0);
        run(*session, input, camera);
        const auto countdown = rect_of(*session, "evo.hand.drought_countdown");
        REQUIRE(countdown.has_value());
        CHECK(countdown->corner.x + countdown->size.x <= viewport.x);
        CHECK(countdown->corner.y < 24);
        CHECK(unexplained(*session) == 0);

        session->application().frame_times = true;
        run(*session, input, camera);
        const auto graph = rect_of(*session, "evo.hud.frame_times");
        const auto below = rect_of(*session, "evo.hand.drought_countdown");
        REQUIRE(graph.has_value());
        REQUIRE(below.has_value());
        CHECK_FALSE(overlap(*graph, *below));
        CHECK(below->corner.y >= graph->corner.y + graph->size.y);
    }
}

TEST_CASE(
    "a first start shows neither a tour nor a hint strip, with the launcher's memory or without (#938)") {
    for (const bool launched : {true, false}) {
        INFO(launched);
        auto session = session_of(evo::Configuration::maze,
                                  launched ? std::make_shared<kinetra_lab::GuideMemory>() : nullptr);
        auto &application = session->application();
        auto camera = window();
        SyntheticInput input;
        input.move_to(rest);
        run(*session, input, camera, 30);
        CHECK(shows(*session, "evo.hud.help"));
        CHECK_FALSE(shows(*session, "evo.hud.hints"));
        CHECK(count_shown(*session, "evo.habitat.maze") <= 1);
        CHECK_FALSE(application.time().paused());
        CHECK(application.ticks_run() > 0);
        CHECK(application.selected() == nullptr);
        // `?` turns explain mode on and starts nothing else: the world keeps running.
        input.move_to(help_button).click();
        run(*session, input, camera, 1);
        input.move_to(rest);
        run(*session, input, camera, 30);
        CHECK_FALSE(application.time().paused());
        CHECK(application.ticks_run() > 0);
        CHECK(application.selected() == nullptr);
        CHECK(unexplained(*session) == 0);
    }
}

TEST_CASE("a followed creature, its brain and each layer on it show nothing without an explain card") {
    auto session =
        session_of(evo::Configuration::meadow_with_hunters, std::make_shared<kinetra_lab::GuideMemory>());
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
        // A creature followed with SENSES on, and TERRAIN too.
        application.time().set_paused(true);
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
        application.time().set_paused(true);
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
    auto session =
        evo::create_session(7, std::move(founders), settings, std::make_shared<kinetra_lab::GuideMemory>());
    auto &application = session->application();
    const auto &world = application.world();
    auto camera = window();
    SyntheticInput input;
    input.move_to(rest);
    run(*session, input, camera, 30);
    application.time().set_paused(true);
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

TEST_CASE("a camp with every craft, a grazer that carries and the open world's squares keep their cards") {
    const auto settings = settings_of(evo::Configuration::open_world);
    auto [crafted, camp] = crafted_world(settings);
    auto session = evo::create_session(std::move(crafted), std::make_shared<kinetra_lab::GuideMemory>());
    auto &application = session->application();
    const auto &world = application.world();
    const auto &rules = world.settings();
    const float unit = rules.creature_radius;
    auto camera = window();
    SyntheticInput input;
    input.move_to(rest);
    // Paused, so the camp stays as stored: its kiln works and its fire burns.
    application.time().set_paused(true);
    run(*session, input, camera, 1);
    camera.position = camp.center + Vec2{0, 1};
    camera.pixels_per_unit = 36;
    run(*session, input, camera);
    REQUIRE(evo::camera_view(camera).overlaps({camp.grazer, camp.grazer}));
    CHECK(unexplained(*session) == 0);
    for (const auto card : {"evo.camp.ground", "evo.camp.pile", "evo.camp.hearth", "evo.camp.fire",
                            "evo.camp.glow", "evo.camp.hut", "evo.camp.shelter", "evo.camp.field",
                            "evo.camp.cart", "evo.camp.kiln", "evo.camp.smoke", "evo.camp.engine",
                            "evo.camp.mine", "evo.object.spark", "evo.object.load", "evo.object.square"}) {
        INFO(card);
        CHECK(shows(*session, card, true));
    }
    CHECK(shows(*session, "evo.hud.camps"));
    CHECK(shows(*session, "evo.hud.crafts"));

    SUBCASE("each piece keeps its card over the ground beneath it") {
        // The ground: the smoke beyond the light, the light beyond the camp, the camp's ring
        // beside its pile, the shelter beside a hut and the field beside the engine.
        CHECK(top_at(*session, camera, camp.kiln + Vec2{-.5f * rules.smoke_reach, -3}) == "evo.camp.smoke");
        CHECK(top_at(*session, camera, camp.center + Vec2{-5, -6} * .5f) == "evo.camp.glow");
        CHECK(top_at(*session, camera, camp.center + Vec2{.6f, -.75f * rules.camp_radius}) ==
              "evo.camp.ground");
        CHECK(top_at(*session, camera, camp.huts[0] + Vec2{0, -.9f * rules.hut_shelter}) ==
              "evo.camp.shelter");
        CHECK(top_at(*session, camera, camp.field + Vec2{0, -.3f * rules.field_radius}) == "evo.camp.field");
        // What stands on it: the fire inside its hearth, inside the camp's ring.
        CHECK(top_at(*session, camera, camp.center) == "evo.camp.fire");
        CHECK(top_at(*session, camera, camp.center + Vec2{1.1f * unit, 0}) == "evo.camp.hearth");
        const auto &stored = world.camps();
        const auto at =
            std::ranges::find_if(stored, [&](const evo::Camp &one) { return one.center == camp.center; });
        REQUIRE(at != stored.end());
        CHECK(top_at(*session, camera,
                     camp.center + Vec2{-.8f * rules.camp_radius, -.55f * rules.camp_radius} +
                         Vec2{.2f * unit, -.15f * unit}) == "evo.camp.pile");
        CHECK(
            top_at(*session, camera, camp.center + Vec2{.6f * rules.camp_radius, .55f * rules.camp_radius}) ==
            "evo.camp.cart");
        for (const auto hut : camp.huts)
            CHECK(top_at(*session, camera, hut) == "evo.camp.hut");
        CHECK(top_at(*session, camera, camp.kiln) == "evo.camp.kiln");
        CHECK(top_at(*session, camera, camp.mine) == "evo.camp.mine");
        CHECK(top_at(*session, camera, camp.field + Vec2{0, .75f * rules.field_radius}) == "evo.camp.engine");
    }

    SUBCASE("the grazer's spark, cart and load keep their cards over and beside its body") {
        const auto grazer = std::ranges::find_if(world.creatures(),
                                                 [&](const evo::Creature &one) { return one.id == camp.id; });
        REQUIRE(grazer != world.creatures().end());
        CHECK(grazer->cart);
        const auto pose = application.drawn(*grazer);
        const auto scale = evo::scale_of(grazer->body);
        const float radius = unit * grazer->body.size * scale.width;
        const float core = unit * grazer->body.size * scale.length - radius;
        const auto spine =
            evo::body_spine(pose, core, radius, application.gait_phase(grazer->id).value_or(0));
        const auto tail = kinetra::normalized(spine.back() - spine[spine.size() - 2]);
        const auto behind = core > 0 && tail != Vec2{} ? tail : -pose.facing;
        CHECK(top_at(*session, camera, spine.back() + behind * (.45f * radius)) == "evo.object.spark");
        CHECK(top_at(*session, camera, spine.back() + behind * (1.7f * radius)) == "evo.camp.cart");
        CHECK(top_at(*session, camera, pose.position + Vec2{.3f * radius, 1.4f * radius}) ==
              "evo.object.load");
        CHECK(top_at(*session, camera, spine.front()) == "evo.object.grazer");
    }

    SUBCASE("hovering the camp and the grazer in explain mode shows their cards with live values (#629)") {
        input.move_to(help_button).click();
        run(*session, input, camera, 1);
        const auto hover = [&](Vec2 at) {
            input.move_to(camera.world_to_screen(at));
            run(*session, input, camera, 40);
            REQUIRE(session->shown_card());
            return *session->shown_card();
        };
        const auto &stored = world.camps();
        const auto here = std::ranges::find_if(
            stored, [&](const evo::Camp &one) { return kinetra::distance(one.center, camp.center) < 1e-3f; });
        REQUIRE(here != stored.end());
        REQUIRE(top_at(*session, camera, camp.huts[0]) == "evo.camp.hut");
        const auto hut = hover(camp.huts[0]);
        CHECK(hut.id == "evo.camp.hut");
        CHECK(hut.title == session->cards().find("evo.camp.hut")->title);
        const std::string tribe = evo::tribe_origin(world, here->tribe);
        CHECK(hut.what.starts_with(
            "Camp of " + tribe + ": fire burns. Store: " + std::to_string(here->stock[0]) + " wood, " +
            std::to_string(here->stock[1]) + " stone, " + std::to_string(here->metal) + " metal pieces."));
        CHECK(hut.what.find(". Crafts made here: ") != std::string::npos);
        CHECK(hut.what.ends_with(session->cards().find("evo.camp.hut")->what));

        const auto grazer = std::ranges::find_if(world.creatures(),
                                                 [&](const evo::Creature &one) { return one.id == camp.id; });
        REQUIRE(grazer != world.creatures().end());
        // A name given while it was followed stays on its card after the selection ends.
        application.follow(grazer->id);
        application.rename_selected("Ada");
        application.clear_selection();
        const auto at = application.drawn(*grazer).position;
        REQUIRE(top_at(*session, camera, at) == "evo.object.grazer");
        const auto body = hover(at);
        CHECK(body.id == "evo.object.grazer");
        char age[96];
        std::snprintf(age, sizeof age, "Age %.0f of %.0f s, energy %.1f of %.1f",
                      static_cast<double>(grazer->age), static_cast<double>(rules.lifespan),
                      static_cast<double>(grazer->energy), static_cast<double>(rules.energy_limit));
        CHECK(body.what.starts_with("Ada, Grazer of " + evo::tribe_origin(world, grazer->tribe)));
        CHECK(body.what.find(age) != std::string::npos);
        CHECK(body.what.find("Carries ") != std::string::npos);
        CHECK(body.what.find(". Knows fire") != std::string::npos);

        // Off every creature and camp, the card is the docs' own.
        input.move_to(rest);
        camera.position = camp.center + Vec2{400, 0};
        run(*session, input, camera, 40);
        REQUIRE(session->shown_card());
        CHECK(session->shown_card()->what == session->cards().find(session->shown_card()->id)->what);
    }
    SUBCASE("a shaded square keeps its card over the open ground, and a rock on it its own") {
        // Zoomed out, where squares lie clear of the camps' light.
        camera.pixels_per_unit = 8;
        run(*session, input, camera, 1);
        CHECK(unexplained(*session) == 0);
        bool square = false, rock = false;
        world.open_terrain()->each(evo::camera_view(camera), [&](const evo::OpenTile &tile) {
            const auto middle = tile.area.center();
            bool lit = false;
            for (const auto &one : world.camps())
                lit = lit || kinetra::distance(one.center, middle) < rules.smoke_reach + 3;
            if (!tile.shaded || lit || !clear_of(world, middle + Vec2{3, 3}))
                return;
            if (!square) {
                square = true;
                CHECK(top_at(*session, camera, middle + Vec2{3, 3}) == "evo.object.square");
            }
            if (!rock && tile.rock.radius > 0 && clear_of(world, tile.rock.position, false)) {
                rock = true;
                CHECK(top_at(*session, camera, tile.rock.position) == "evo.object.rock");
            }
        });
        CHECK(square);
        CHECK(rock);
    }
}

TEST_CASE("a rift grazer's stones and wedge keep their card above its body") {
    const auto settings = settings_of(evo::Configuration::rift_with_tools);
    const auto plain =
        session_of(evo::Configuration::rift_with_tools, std::make_shared<kinetra_lab::GuideMemory>());
    const auto &before = plain->application().world();
    const float unit = settings.creature_radius;
    // A grazer clear of the others, of food and of rocks.
    const auto clear = [&](const evo::Creature &grazer) {
        const auto above = grazer.position + Vec2{0, 1.4f * unit * grazer.body.size};
        for (const auto &other : before.creatures())
            if (&other != &grazer && kinetra::distance(other.position, grazer.position) < 6 * unit)
                return false;
        for (const auto &rock : before.rocks())
            if (kinetra::distance(rock.position, above) < rock.radius + 3 * unit)
                return false;
        for (const auto piece : before.food())
            if (kinetra::distance(piece, above) < 2 * unit ||
                kinetra::distance(piece, grazer.position) < 2 * unit)
                return false;
        return grazer.role == evo::Role::grazer;
    };
    const auto grazer = std::ranges::find_if(before.creatures(), clear);
    REQUIRE(grazer != before.creatures().end());
    const auto id = grazer->id;
    for (const auto materials : {evo::Materials::two_stones, evo::Materials::wedge}) {
        CAPTURE(static_cast<int>(materials));
        // The grazer's line, as World::store() writes it, with what it carries: the first word
        // after its facing that is not a run of eight-digit floats.
        std::ostringstream out;
        before.store(out);
        std::istringstream in(out.str());
        std::string edited, line;
        bool found = false;
        while (std::getline(in, line)) {
            auto words = words_of(line);
            if (words.size() > 21 && words[0] == "c" && words[1] == std::to_string(id)) {
                for (std::size_t word = 21; word < words.size(); ++word)
                    if (words[word].size() % 8 != 0) {
                        words[word] = std::to_string(static_cast<unsigned>(materials));
                        found = true;
                        break;
                    }
                line = line_of(words);
            }
            edited += line + "\n";
        }
        REQUIRE(found);
        std::istringstream stored(edited);
        auto session = evo::create_session(evo::World::restored(stored, settings),
                                           std::make_shared<kinetra_lab::GuideMemory>());
        auto &application = session->application();
        const auto &world = application.world();
        const auto carrier =
            std::ranges::find_if(world.creatures(), [&](const evo::Creature &one) { return one.id == id; });
        REQUIRE(carrier != world.creatures().end());
        CHECK(carrier->crafting.materials == materials);
        auto camera = window();
        SyntheticInput input;
        input.move_to(rest);
        application.time().set_paused(true);
        run(*session, input, camera, 1);
        camera.position = carrier->position;
        camera.pixels_per_unit = 60;
        run(*session, input, camera);
        CHECK(shows(*session, "evo.object.carried", true));
        CHECK(unexplained(*session) == 0);
        const auto pose = application.drawn(*carrier);
        const float radius = unit * carrier->body.size * evo::scale_of(carrier->body).width;
        CHECK(top_at(*session, camera, pose.position + Vec2{.3f * radius, 1.4f * radius}) ==
              "evo.object.carried");
        CHECK(top_at(*session, camera, pose.position) == "evo.object.grazer");
    }
}

TEST_CASE("a mind's brain panel shows its attention, and its surprise while rewarded") {
    auto settings = settings_of(evo::Configuration::meadow);
    settings.brain_kind = evo::BrainKind::mind;
    settings.reward_rate = 0.05f;
    std::mt19937 random(7);
    std::vector<evo::Founder> founders{{evo::Brain::random(random, 0.6f, evo::BrainKind::mind), 0}};
    auto session =
        evo::create_session(7, std::move(founders), settings, std::make_shared<kinetra_lab::GuideMemory>());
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
    application.time().set_paused(true);
    run(*session, input, camera, 1);
    REQUIRE(application.selected() != nullptr);
    CHECK(shows(*session, "evo.brain.surprise"));
    CHECK(unexplained(*session) == 0);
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

TEST_CASE("the touch controls have cards, clear the statistics' lines, and rest the corner panels") {
    // A large, a phone-landscape and a portrait window.
    for (const Vec2 viewport : {Vec2{1280, 800}, Vec2{844, 390}, Vec2{390, 844}}) {
        for (const auto configuration : {evo::Configuration::meadow, evo::Configuration::meadow_with_camps}) {
            INFO(viewport.x);
            INFO(evo::configuration_card(configuration));
            auto session = session_of(configuration, std::make_shared<kinetra_lab::GuideMemory>());
            auto camera = window(viewport);
            SyntheticInput input;
            // The mouse rests away from the origin, where an empty frame would put the pointer.
            input.move_to(viewport / 2);
            run(*session, input, camera);
            CHECK_FALSE(shows(*session, "evo.hud.move_stick"));
            CHECK(shows(*session, "evo.hud.census"));
            // A first touch shows the controls from the next frame.
            input.touch_tap(1, viewport / 2);
            run(*session, input, camera);
            CHECK(session->device() == kinetra::Device::touch);
            CHECK(unexplained(*session) == 0);
            for (const std::string_view panel : {"evo.hud.census", "evo.hud.history", "evo.hud.flows"})
                CHECK_FALSE(shows(*session, panel));
            for (const std::string_view control :
                 {"evo.hud.move_stick", "evo.hand.food_button", "evo.hand.fire_button",
                  "evo.hand.stone_button", "evo.hand.drought_button", "evo.hand.hunters_button"}) {
                INFO(control);
                REQUIRE(rect_of(*session, control).has_value());
                // Every element with the control's card: the button, and a tool's name beside it.
                for (const auto &shown : session->explained().entries()) {
                    if (shown.world || shown.card != control)
                        continue;
                    for (const auto &entry : session->explained().entries())
                        if (!entry.world &&
                            (entry.card == "evo.hud.time" || entry.card == "evo.hud.generation" ||
                             entry.card == "evo.hud.camps")) {
                            INFO(entry.card);
                            CHECK_FALSE(overlap(shown.rect, entry.rect));
                            CHECK(entry.rect.corner.y + entry.rect.size.y <= viewport.y);
                        }
                }
            }
            // A key hides them again, and the corner panels come back.
            input.tap(kinetra::Key::w);
            run(*session, input, camera);
            CHECK_FALSE(shows(*session, "evo.hud.move_stick"));
            CHECK(shows(*session, "evo.hud.census"));
        }
    }
}

TEST_CASE("the move stick pans, and a held tool button makes a tap the hand's") {
    auto session = session_of(evo::Configuration::meadow, std::make_shared<kinetra_lab::GuideMemory>());
    auto camera = window();
    SyntheticInput input;
    input.move_to(rest);
    input.touch_tap(1, rest);
    run(*session, input, camera);
    const auto stick = rect_of(*session, "evo.hud.move_stick");
    const auto food = rect_of(*session, "evo.hand.food_button");
    REQUIRE(stick.has_value());
    REQUIRE(food.has_value());
    auto &application = session->application();
    application.clear_selection();

    SUBCASE("the move stick pans the camera") {
        const auto start = camera.position;
        input.touch_down(2, stick->center());
        run(*session, input, camera, 1);
        input.touch_move(2, stick->center() + Vec2{stick->size.x / 2, 0});
        run(*session, input, camera, 30);
        input.touch_up(2);
        run(*session, input, camera, 1);
        CHECK_MESSAGE(camera.position.x > start.x, "the stick pushed right must pan right");
        CHECK(session->device() == kinetra::Device::touch);
    }
    SUBCASE("a tap drops food only while a finger holds the FOOD button") {
        input.touch_tap(2, rest);
        run(*session, input, camera);
        CHECK(application.world().tally().scattered == 0);
        input.touch_down(3, food->center());
        run(*session, input, camera, 1);
        input.touch_tap(2, rest);
        run(*session, input, camera, 1);
        input.touch_up(3);
        run(*session, input, camera, 1);
        CHECK(application.world().tally().scattered > 0);
        CHECK(application.hand_tool == evo::HandTool::food);
    }
}

TEST_CASE(
    "Space, T and V, the Lab's time keys, pause, step and slow the meadow in debug mode only, as RUNNING "
    "shows (#939)") {
    auto session = session_of(evo::Configuration::meadow, std::make_shared<kinetra_lab::GuideMemory>());
    auto camera = window();
    SyntheticInput input;
    input.move_to(rest);
    run(*session, input, camera);
    auto &application = session->application();
    REQUIRE_FALSE(application.time().paused());
    const auto running = [&] {
        for (const auto &entry : application.debug_entries())
            if (entry.label == "RUNNING")
                return entry.active();
        FAIL("no RUNNING row");
        return false;
    };
    CHECK(running());

    INFO("with debug mode off, which is Evo's start, the keys change nothing");
    REQUIRE_FALSE(application.debug);
    for (const kinetra::Key key : {kinetra::Key::space, kinetra::Key::t, kinetra::Key::v}) {
        input.tap(key);
        run(*session, input, camera, 1);
    }
    CHECK_FALSE(application.time().paused());
    CHECK(application.time().speed() == 1.0);

    application.debug = true;
    input.tap(kinetra::Key::space);
    run(*session, input, camera, 1);
    CHECK(application.time().paused());
    CHECK_FALSE(running());
    const auto ticks = application.world().ticks();
    run(*session, input, camera, 30);
    CHECK(application.world().ticks() == ticks);

    input.tap(kinetra::Key::t);
    run(*session, input, camera, 1);
    CHECK(application.world().ticks() == ticks + 1);
    CHECK(application.time().paused());
    run(*session, input, camera, 10);
    CHECK(application.world().ticks() == ticks + 1);

    input.tap(kinetra::Key::v);
    run(*session, input, camera, 1);
    CHECK(application.time().speed() == 0.5);
    input.tap(kinetra::Key::space);
    run(*session, input, camera, 1);
    CHECK_FALSE(application.time().paused());
    CHECK(running());
}

TEST_CASE("a tap on the `?` button is the guide's and leaves the followed creature") {
    auto session = session_of(evo::Configuration::meadow, std::make_shared<kinetra_lab::GuideMemory>());
    auto camera = window();
    SyntheticInput input;
    input.move_to(rest);
    run(*session, input, camera);
    auto &application = session->application();
    const auto followed = application.world().creatures().front().id;
    application.follow(followed);
    run(*session, input, camera, 1);
    REQUIRE(application.selected());
    input.touch_tap(1, help_button);
    run(*session, input, camera, 1);
    REQUIRE(application.selected());
    CHECK(application.selected()->id == followed);
    CHECK(session->device() == kinetra::Device::touch);
}

TEST_CASE(
    "the open world's map sits under the top bar, clear of the touch controls and the brain, and moves the "
    "camera (#631)") {
    for (const Vec2 viewport : {Vec2{1280, 800}, Vec2{844, 390}}) {
        INFO(viewport.x);
        auto session =
            session_of(evo::Configuration::open_world, std::make_shared<kinetra_lab::GuideMemory>());
        auto camera = window(viewport);
        SyntheticInput input;
        input.move_to(viewport / 2);
        run(*session, input, camera);
        CHECK(unexplained(*session) == 0);
        const auto map = rect_of(*session, "evo.hud.map");
        const auto button = rect_of(*session, "evo.hud.next_group");
        REQUIRE(map.has_value());
        REQUIRE(button.has_value());
        CHECK(map->corner.y >= evo::flows_panel_clear_top);
        CHECK(overlap(*map, *button));
        const auto layout = evo::map_layout(session->application(), kinetra::ui::default_theme(), viewport);
        REQUIRE(layout.has_value());
        // The brain panel's place at the top right, while a creature is followed.
        const auto brain = evo::brain_panel(viewport).bounds;
        CHECK_FALSE(overlap(layout->bounds, {brain.min, brain.max - brain.min}));

        // Touch: the controls keep to the bottom corners, the map stays where it was.
        input.touch_tap(1, viewport / 2);
        run(*session, input, camera);
        REQUIRE(session->device() == kinetra::Device::touch);
        CHECK(unexplained(*session) == 0);
        CHECK(rect_of(*session, "evo.hud.map") == map);
        for (const std::string_view control :
             {"evo.hud.move_stick", "evo.hand.food_button", "evo.hand.fire_button", "evo.hand.stone_button",
              "evo.hand.drought_button", "evo.hand.hunters_button"}) {
            INFO(control);
            const auto shown = rect_of(*session, control);
            REQUIRE(shown.has_value());
            CHECK_FALSE(overlap(*shown, layout->bounds));
        }
        // The G button above the stick: the second rectangle with NEXT GROUP's card.
        std::size_t next_buttons = 0;
        for (const auto &entry : session->explained().entries())
            if (!entry.world && entry.card == "evo.hud.next_group" && entry.rect != *button) {
                ++next_buttons;
                CHECK_FALSE(overlap(entry.rect, layout->bounds));
            }
        CHECK(next_buttons == 1);
        input.tap(kinetra::Key::w);
        run(*session, input, camera);

        // A press on the map looks there; NEXT GROUP and G go to the largest group first.
        const auto &application = session->application();
        const auto content =
            evo::map_content(application, kinetra::ui::default_theme(), evo::camera_view(camera));
        REQUIRE_FALSE(application.clusters().empty());
        kinetra::ui::FrameState state;
        const kinetra::Input none{};
        const kinetra::ui::Frame frame(none, kinetra::ui::default_theme(),
                                       kinetra::DebugMenu::scale(viewport), state);
        const auto fit = kinetra::ui::minimap_fit(frame, layout->map, content.world);
        const auto target = application.clusters().back().center;
        input.move_to(fit.to_screen(target)).click();
        run(*session, input, camera, 1);
        // Within a few of the map's pixels: the explored ground, and so the map's scale, can grow
        // while the frames run.
        CHECK(kinetra::distance(camera.position, target) < 3 / fit.pixels_per_unit);
        const auto largest = application.clusters().front().center;
        input.move_to(layout->button.center()).click();
        run(*session, input, camera, 1);
        CHECK(camera.position == largest);
        input.move_to(viewport / 2).tap(kinetra::Key::g);
        run(*session, input, camera, 1);
        if (application.clusters().size() > 1)
            CHECK(camera.position != largest);
    }
}

TEST_CASE("a walled world has no map, and its overlays' legend keeps its place") {
    auto session = session_of(evo::Configuration::meadow, std::make_shared<kinetra_lab::GuideMemory>());
    auto camera = window();
    SyntheticInput input;
    input.move_to(Vec2{640, 400});
    run(*session, input, camera);
    CHECK_FALSE(shows(*session, "evo.hud.map"));
    CHECK_FALSE(evo::map_layout(session->application(), kinetra::ui::default_theme(), camera.viewport));
    CHECK(evo::map_clear_top(session->application(), kinetra::ui::default_theme(), camera.viewport) ==
          evo::flows_panel_clear_top);
}

TEST_CASE("Evo's toolbar holds SETTINGS and ?, DEBUG beside ? in debug mode only, and the hand's row starts "
          "right of them (#939)") {
    // The launcher's smallest window, and a large one.
    for (const Vec2 viewport : {Vec2{640, 480}, Vec2{1280, 800}}) {
        INFO(viewport.x);
        auto session =
            session_of(evo::Configuration::meadow_with_camps, std::make_shared<kinetra_lab::GuideMemory>());
        auto &application = session->application();
        auto camera = window(viewport);
        SyntheticInput input;
        input.move_to({viewport.x / 2, viewport.y / 2});
        run(*session, input, camera);
        const std::vector<std::string> two{"evo.settings.settings_button", "evo.hud.help"},
            three{"evo.settings.settings_button", "evo.hud.help", "evo.settings.debug_button"};
        // The hand's row, whose first cell is its HAND label, starts right of every toolbar button.
        const auto check_hand = [&] {
            const auto hand = rect_of(*session, "evo.hand.toolbar");
            REQUIRE(hand.has_value());
            for (const auto &cell : toolbar(*session)) {
                INFO(cell.card);
                CHECK(cell.rect.corner.x + cell.rect.size.x <= hand->corner.x);
                CHECK_FALSE(overlap(cell.rect, *hand));
            }
        };
        {
            INFO("Evo starts without debug mode: two buttons");
            REQUIRE_FALSE(application.debug);
            check_toolbar(*session, two);
            check_hand();
        }
        application.debug = true;
        run(*session, input, camera, 1);
        {
            INFO("debug mode on: three buttons, DEBUG left of the hand's row");
            check_toolbar(*session, three);
            check_hand();
            CHECK(unexplained(*session) == 0);
        }
    }
}

TEST_CASE("one line shows its founder by the seed's name in its first frame, and its chronicle in the "
          "window (#1050)") {
    auto session =
        evo::create_session(1, evo::graduate_founders(evo::stored_schools()), evo::one_line_settings(),
                            std::make_shared<kinetra_lab::GuideMemory>(), std::nullopt);
    auto &application = session->application();
    auto camera = window();
    SyntheticInput input;
    input.move_to(rest);
    run(*session, input, camera, 1);
    // The founder's name is drawn above it from the first frame: seed 1's YARA.
    REQUIRE(application.selected());
    CHECK(application.name_of(application.selected()->id) == "YARA");
    CHECK(shows(*session, "evo.object.name"));
    CHECK(shows(*session, "evo.line.ring", true));
    // The chronicle, whose lines feed_origin() tells of "Yara's line", is drawn in this world.
    REQUIRE(
        run_until(*session, input, camera, [&] { return !application.world().chronicle().empty(); }, 7200));
    run(*session, input, camera, 1);
    CHECK(shows(*session, "evo.hud.chronicle"));
}

TEST_CASE("one line explains its first child's mark, and a click opens the brain of whom it shows") {
    auto session =
        evo::create_session(1, evo::graduate_founders(evo::stored_schools()), evo::one_line_settings(),
                            std::make_shared<kinetra_lab::GuideMemory>(), std::nullopt);
    auto &application = session->application();
    auto camera = window();
    SyntheticInput input;
    input.move_to(rest);
    REQUIRE(run_until(*session, input, camera, [&] { return application.first_child().has_value(); }, 3600));
    run(*session, input, camera, 1);
    CHECK(unexplained(*session) == 0);
    CHECK(shows(*session, "evo.line.first_child"));
    // The camera's own follow keeps the brain panel closed; a click on the founder opens it.
    CHECK_FALSE(shows(*session, "evo.brain.panel"));
    const auto *ada = application.selected();
    REQUIRE(ada);
    input.move_to(camera.world_to_screen(application.drawn(*ada).position)).click();
    run(*session, input, camera, 2);
    CHECK_FALSE(application.following_line());
    CHECK(shows(*session, "evo.brain.panel"));
    CHECK(unexplained(*session) == 0);
}

TEST_CASE("on a phone one finger does three things: a hold places the picked tool, a drag pans, a tap "
          "selects (#1053)") {
    auto session = session_of(evo::Configuration::open_world, std::make_shared<kinetra_lab::GuideMemory>());
    auto &application = session->application();
    application.time().set_paused(true);
    auto camera = window({390, 844});
    SyntheticInput input;
    const Vec2 meadow{195, 420};
    input.touch_tap(1, meadow);
    run(*session, input, camera);
    application.clear_selection();
    const auto fire = rect_of(*session, "evo.hand.fire_button");
    REQUIRE(fire.has_value());
    // A frame of 1/60 s: 0.4 s are 24 frames.
    constexpr int hold_frames = 30, short_frames = 12;
    const auto fires = [&] { return application.world().tally().hand_fires; };
    const auto creature_on_screen = [&] {
        for (const auto &creature : application.world().creatures()) {
            const auto at = camera.world_to_screen(application.drawn(creature).position);
            if (at.x > 60 && at.x < 300 && at.y > 340 && at.y < 600)
                return std::optional{std::pair{creature.id, at}};
        }
        return std::optional<std::pair<std::uint32_t, Vec2>>{};
    };

    INFO("a tap on FIRE picks it, with one thumb");
    input.touch_down(2, fire->center());
    run(*session, input, camera, 2);
    input.touch_up(2);
    run(*session, input, camera, 2);
    REQUIRE(application.hand_tool == evo::HandTool::fire);
    REQUIRE(fires() == 0);

    SUBCASE("held still for 0.4 s the finger lights a fire there, once") {
        input.touch_down(3, meadow);
        run(*session, input, camera, short_frames);
        CHECK_MESSAGE(fires() == 0, "a finger down for 0.2 s places nothing yet");
        run(*session, input, camera, hold_frames);
        CHECK(fires() == 1);
        run(*session, input, camera, hold_frames);
        CHECK_MESSAGE(fires() == 1, "a hold places once");
        input.touch_up(3);
        run(*session, input, camera, 2);
        CHECK(fires() == 1);
    }
    SUBCASE("a hold over a creature places there, and its lift selects nothing") {
        // FOOD, which lands on a creature too; a camp fire wants free ground.
        const auto food = rect_of(*session, "evo.hand.food_button");
        REQUIRE(food.has_value());
        input.touch_down(4, food->center());
        run(*session, input, camera, 2);
        input.touch_up(4);
        run(*session, input, camera, 2);
        REQUIRE(application.hand_tool == evo::HandTool::food);
        const auto target = creature_on_screen();
        REQUIRE(target.has_value());
        input.touch_down(3, target->second);
        run(*session, input, camera, hold_frames);
        CHECK(application.world().tally().scattered > 0);
        const auto cues = session->sounds().size();
        input.touch_up(3);
        run(*session, input, camera, 2);
        CHECK_MESSAGE(!application.selected(), "the lift of a hold is no tap: it selects nothing");
        CHECK_MESSAGE(session->sounds().size() == cues,
                      "the lift of a hold is a press on the world: no click");
    }
    SUBCASE("a quick tap selects the creature under it and places nothing") {
        const auto target = creature_on_screen();
        REQUIRE(target.has_value());
        input.touch_down(3, target->second);
        run(*session, input, camera, short_frames);
        input.touch_up(3);
        run(*session, input, camera, 2);
        REQUIRE(application.selected());
        CHECK(application.selected()->id == target->first);
        CHECK(fires() == 0);
    }
    SUBCASE("a drag moves the camera with the finger, places nothing and selects nothing") {
        run(*session, input, camera, 2);
        const auto start = camera.position;
        const float units = 100 / camera.pixels_per_unit;
        input.touch_down(3, meadow);
        run(*session, input, camera, 1);
        for (int step = 1; step <= 10; ++step) {
            input.touch_move(3, meadow + Vec2{10.f * static_cast<float>(step), 0});
            run(*session, input, camera, 1);
        }
        // Held still at the end of the drag for longer than a hold: a drag stays a drag.
        run(*session, input, camera, hold_frames);
        input.touch_up(3);
        run(*session, input, camera, 2);
        // The first tap slop's 10 pixels are no drag yet (kinetra::GestureThresholds).
        CHECK(camera.position.x == doctest::Approx(start.x - 0.9f * units).epsilon(0.01));
        CHECK(camera.position.y == doctest::Approx(start.y).epsilon(0.01));
        CHECK(fires() == 0);
        CHECK_FALSE(application.selected());
    }
    SUBCASE("a finger that held and placed then moves pans nothing") {
        input.touch_down(3, meadow);
        run(*session, input, camera, hold_frames);
        REQUIRE(fires() == 1);
        const auto start = camera.position;
        input.touch_move(3, meadow + Vec2{80, 0});
        run(*session, input, camera, 2);
        input.touch_up(3);
        run(*session, input, camera, 2);
        CHECK(camera.position.x == start.x);
    }
    SUBCASE("with a thumb on the move stick, a hold on the meadow still places") {
        // FOOD, which lands anywhere: the stick pans the camera off the hearths meanwhile.
        application.hand_tool = evo::HandTool::food;
        const auto scattered = [&] { return application.world().tally().scattered; };
        const auto stick = rect_of(*session, "evo.hud.move_stick");
        REQUIRE(stick.has_value());
        input.touch_down(5, stick->center());
        run(*session, input, camera, 1);
        input.touch_move(5, stick->center() + Vec2{stick->size.x / 2, 0});
        const auto start = camera.position;
        input.touch_down(3, meadow);
        run(*session, input, camera, hold_frames);
        CHECK(scattered() > 0);
        const auto once = scattered();
        CHECK_MESSAGE(camera.position.x > start.x, "the stick goes on panning");
        input.touch_up(3);
        run(*session, input, camera, 2);
        input.touch_up(5);
        run(*session, input, camera, 2);
        CHECK(scattered() == once);
        CHECK_FALSE(application.selected());
    }
    SUBCASE("a hold on a tool button or the top bar places nothing") {
        input.touch_down(3, fire->center());
        run(*session, input, camera, hold_frames);
        input.touch_up(3);
        run(*session, input, camera, 2);
        input.touch_down(4, {200, 10});
        run(*session, input, camera, hold_frames);
        input.touch_up(4);
        run(*session, input, camera, 2);
        CHECK(fires() == 0);
    }
    SUBCASE("a hold on a tool's name beside its button places nothing") {
        // The name explains as its button does: the second element with the button's card.
        std::vector<kinetra::ui::Rect> food;
        for (const auto &entry : session->explained().entries())
            if (!entry.world && entry.card == "evo.hand.food_button")
                food.push_back(entry.rect);
        REQUIRE(food.size() == 2);
        input.touch_down(4, food[0].center());
        run(*session, input, camera, 2);
        input.touch_up(4);
        run(*session, input, camera, 2);
        REQUIRE(application.hand_tool == evo::HandTool::food);
        const auto before = application.world().tally().scattered;
        input.touch_down(5, food[1].center());
        run(*session, input, camera, hold_frames);
        input.touch_up(5);
        run(*session, input, camera, 2);
        CHECK(application.world().tally().scattered == before);
    }
    SUBCASE("a right drag of the mouse pans nothing: the right button places, as before") {
        const auto start = camera.position;
        input.move_to(meadow).press_button(kinetra::MouseButton::right);
        run(*session, input, camera, 1);
        input.move_to(meadow + Vec2{80, 0});
        run(*session, input, camera, 2);
        input.release_button(kinetra::MouseButton::right);
        run(*session, input, camera, 1);
        CHECK(camera.position.x == start.x);
        CHECK(fires() == 1);
    }
}

TEST_CASE("on a phone a tap reaches the map's fold button, the overlays' legend, SETTINGS and the debug "
          "menu's time rows (#1053)") {
    auto guide = std::make_shared<kinetra_lab::GuideMemory>();
    auto session = session_of(evo::Configuration::open_world, guide);
    auto &application = session->application();
    auto camera = window({390, 844});
    SyntheticInput input;
    const Vec2 meadow{195, 600};
    // A finger's tap as a thumb makes it: down in one frame, up in a later one.
    const auto tap = [&](Vec2 at) {
        input.touch_down(9, at);
        run(*session, input, camera, 1);
        input.touch_up(9);
        run(*session, input, camera, 2);
    };
    tap(meadow);
    REQUIRE(session->device() == kinetra::Device::touch);

    SUBCASE("the map folds to its title row and opens again") {
        const auto open = evo::map_layout(application, evo::theme(), camera.viewport);
        REQUIRE(open.has_value());
        const auto fold = rect_of(*session, "evo.hud.map_fold");
        REQUIRE(fold.has_value());
        tap(fold->center());
        CHECK(application.map_folded);
        const auto folded = evo::map_layout(application, evo::theme(), camera.viewport);
        REQUIRE(folded.has_value());
        CHECK(folded->bounds.size.y < open->bounds.size.y / 3);
        CHECK_MESSAGE(count_shown(*session, "evo.hud.map") == 1, "folded, only the panel's title row shows");
        CHECK(unexplained(*session) == 0);
        // The meadow the map covered takes a hold now.
        application.hand_tool = evo::HandTool::food;
        const auto scattered = application.world().tally().scattered;
        input.touch_down(9, open->map.center());
        run(*session, input, camera, 30);
        input.touch_up(9);
        run(*session, input, camera, 2);
        CHECK(application.world().tally().scattered > scattered);
        tap(rect_of(*session, "evo.hud.map_fold")->center());
        CHECK_FALSE(application.map_folded);
        CHECK(count_shown(*session, "evo.hud.map") == 2);
    }
    SUBCASE("the overlays' legend folds by a tap on its title") {
        application.debug = true;
        application.overlays.territory = true;
        run(*session, input, camera, 2);
        const auto legend = rect_of(*session, "evo.overlay.legend");
        REQUIRE(legend.has_value());
        REQUIRE(application.legend_open);
        const auto selected = application.selected();
        // The title row, at the legend's top.
        tap(legend->corner + Vec2{legend->size.x / 2, 6});
        CHECK_FALSE(application.legend_open);
        CHECK(application.selected() == selected);
    }
    SUBCASE("SETTINGS, DEBUG MODE, DEBUG, then RUNNING pauses and SINGLE TICK steps") {
        kinetra::Accessibility accessibility;
        kinetra::SoundSettings sound;
        const auto data = kinetra_lab::data_rows_of(guide);
        const auto mirror = evo::make_settings(application, accessibility, sound, data);
        const auto settings = rect_of(*session, "evo.settings.settings_button");
        REQUIRE(settings.has_value());
        tap(settings->center());
        REQUIRE(rect_of(*session, "evo.settings.resume").has_value());
        tap(mirror.row_point(camera.viewport, kinetra_lab::settings_row("DEBUG MODE", data.size())));
        CHECK(application.debug);
        tap(rect_of(*session, "evo.settings.resume")->center());
        const auto debug = rect_of(*session, "evo.settings.debug_button");
        REQUIRE(debug.has_value());
        tap(debug->center());
        const auto running = rect_of(*session, "evo.menu.running");
        REQUIRE(running.has_value());
        REQUIRE_FALSE(application.time().paused());
        tap(running->center());
        CHECK(application.time().paused());
        const auto ticks = application.world().ticks();
        tap(rect_of(*session, "evo.menu.single_tick")->center());
        CHECK(application.world().ticks() == ticks + 1);
        tap(rect_of(*session, "evo.menu.running")->center());
        CHECK_FALSE(application.time().paused());
    }
}

namespace {
/// A session of the stored open world on a phone, paused, whose first tap made the device touch,
/// with FOOD in the hand: each placement scatters food (World::Tally::scattered), wherever it lands.
struct PhoneHand {
    std::unique_ptr<evo::Session> session =
        session_of(evo::Configuration::open_world, std::make_shared<kinetra_lab::GuideMemory>());
    evo::Application &application = session->application();
    kinetra::Camera2D camera = window({390, 844});
    SyntheticInput input;
    static constexpr Vec2 meadow{195, 420};
    /// 1/60 s frames: more than the 0.4 s of a hold.
    static constexpr int hold_frames = 30;

    PhoneHand() {
        application.time().set_paused(true);
        input.touch_tap(1, meadow);
        run(*session, input, camera);
        application.clear_selection();
        application.hand_tool = evo::HandTool::food;
    }
    std::uint64_t scattered() const { return application.world().tally().scattered; }
    void frames(int count) { run(*session, input, camera, count); }
    /// One finger down at `from`, dragged 60 pixels right and down, then lifted.
    void drag_from(Vec2 from) {
        input.touch_down(3, from);
        frames(1);
        for (int step = 1; step <= 6; ++step) {
            input.touch_move(3, from + Vec2{10, 10} * static_cast<float>(step));
            frames(1);
        }
        input.touch_up(3);
        frames(2);
    }
};
} // namespace

TEST_CASE("on a phone a drag that starts on the map, the HAND toolbar or the brain panel moves no camera "
          "(#1053)") {
    PhoneHand phone;
    auto &application = phone.application;
    const auto map = evo::map_layout(application, evo::theme(), phone.camera.viewport);
    REQUIRE(map.has_value());
    const auto still = [&](Vec2 from) {
        const auto start = phone.camera.position;
        phone.drag_from(from);
        CHECK(phone.camera.position.x == start.x);
        CHECK(phone.camera.position.y == start.y);
    };
    SUBCASE("the map's title row") {
        still(map->bounds.corner + Vec2{30, 6});
    }
    SUBCASE("NEXT GROUP") {
        still(map->button.center());
    }
    SUBCASE("the HAND toolbar") {
        still({200, 10});
    }
    SUBCASE("the brain panel") {
        const auto &creature = application.world().creatures().front();
        application.follow(creature.id);
        phone.frames(2);
        REQUIRE(application.chosen());
        const auto panel = evo::brain_panel(phone.camera.viewport);
        still((panel.bounds.min + panel.bounds.max) * 0.5f);
        CHECK(application.chosen());
    }
}

TEST_CASE("on a phone two fingers that place one after the other each place once, and the first, still "
          "down, places nothing more and pans nothing (#1053)") {
    PhoneHand phone;
    constexpr Vec2 second{120, 520};
    phone.input.touch_down(3, PhoneHand::meadow);
    phone.frames(PhoneHand::hold_frames);
    const auto first = phone.scattered();
    REQUIRE_MESSAGE(first > 0, "the first finger's hold places");
    phone.input.touch_down(4, second);
    phone.frames(PhoneHand::hold_frames);
    const auto both = phone.scattered();
    REQUIRE_MESSAGE(both > first, "the second finger's hold places");
    SUBCASE("the first finger rests on") {
        phone.frames(2 * PhoneHand::hold_frames);
        CHECK_MESSAGE(phone.scattered() == both, "each finger places once");
    }
    SUBCASE("the first finger moves") {
        const auto start = phone.camera.position;
        for (int step = 1; step <= 6; ++step) {
            phone.input.touch_move(3, PhoneHand::meadow + Vec2{10, 10} * static_cast<float>(step));
            phone.frames(1);
        }
        CHECK(phone.camera.position.x == start.x);
        CHECK(phone.camera.position.y == start.y);
        CHECK(phone.scattered() == both);
    }
    phone.input.touch_up(3);
    phone.input.touch_up(4);
    phone.frames(2);
    CHECK(phone.scattered() == both);
    CHECK_FALSE(phone.application.chosen());
}

TEST_CASE("on a phone a finger that lands beside a held tool button places once, also when it then rests "
          "(#1053)") {
    PhoneHand phone;
    const auto food = rect_of(*phone.session, "evo.hand.food_button");
    REQUIRE(food.has_value());
    phone.input.touch_down(5, food->center());
    phone.frames(2);
    const auto before = phone.scattered();
    phone.input.touch_down(3, PhoneHand::meadow);
    phone.frames(2);
    const auto landed = phone.scattered();
    REQUIRE_MESSAGE(landed > before, "the landing finger places, as a right click");
    phone.frames(PhoneHand::hold_frames);
    CHECK_MESSAGE(phone.scattered() == landed, "one finger, one placement: its rest places nothing more");
    phone.input.touch_up(3);
    phone.input.touch_up(5);
    phone.frames(2);
    CHECK(phone.scattered() == landed);
}

TEST_CASE("on a phone a hold places nothing after a pinch, after a focus loss or in explain mode (#1053)") {
    PhoneHand phone;
    auto &input = phone.input;
    SUBCASE("a pinch, then one finger left at rest: no hold, and its lift selects nothing") {
        input.touch_down(3, PhoneHand::meadow);
        input.touch_down(4, PhoneHand::meadow + Vec2{60, 0});
        phone.frames(1);
        input.touch_move(4, PhoneHand::meadow + Vec2{120, 0});
        phone.frames(2);
        input.touch_up(4);
        phone.frames(PhoneHand::hold_frames);
        input.touch_up(3);
        phone.frames(2);
        CHECK(phone.scattered() == 0);
        CHECK_FALSE(phone.application.selected());
    }
    SUBCASE("a focus loss ends the hold: the next touch starts its 0.4 s anew") {
        input.touch_down(3, PhoneHand::meadow);
        phone.frames(18);
        input.lose_focus();
        phone.frames(1);
        input.touch_down(4, PhoneHand::meadow);
        phone.frames(12);
        CHECK_MESSAGE(phone.scattered() == 0, "0.3 s, then 0.2 s, are no hold");
        phone.frames(PhoneHand::hold_frames);
        CHECK(phone.scattered() > 0);
    }
    SUBCASE("in explain mode a hold explains and places nothing") {
        input.touch_tap(9, help_button);
        phone.frames(2);
        input.touch_down(3, PhoneHand::meadow);
        phone.frames(PhoneHand::hold_frames);
        input.touch_up(3);
        phone.frames(2);
        CHECK(phone.scattered() == 0);
    }
}
