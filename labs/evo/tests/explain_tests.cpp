#include "../src/cards.h"
#include "../src/presentation/world_drawing.h"
#include "deaths_told.h"
#include "evo/application.h"
#include "evo/brain.h"
#include "evo/configuration.h"
#include "evo/ecology.h"
#include "evo/graduates.h"
#include "evo/ground.h"
#include "evo/hand.h"
#include "evo/hand_menu.h"
#include "evo/inspection.h"
#include "evo/open_world.h"
#include "evo/overlays.h"
#include "evo/presentation/births_deaths.h"
#include "evo/presentation/documentary_view.h"
#include "evo/presentation/ground_look.h"
#include "evo/presentation/hand_menu_view.h"
#include "evo/presentation/lab_view.h"
#include "evo/presentation/newcomer_view.h"
#include "evo/presentation/presentation.h"
#include "evo/presentation/rule_panel.h"
#include "evo/presentation/session.h"
#include "evo/presentation/theme.h"
#include "evo/regions.h"
#include "evo/zoom_levels.h"
#include "hand_session.h"
#include "kinetra_lab/input.h"
#include "kinetra_lab/settings.h"
#include "kinetra_lab/testing/device_words.h"
#include "kinetra_lab/testing/explain_session.h"
#include "kinetra_lab/testing/menu_ids.h"
#include "kinetra_lab/testing/scene_views.h"
#include "kinetra_lab/testing/touch_session.h"
#include "test_worlds.h"

#include <kinetra/runtime/hud_text.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/simulation/log.h>
#include <kinetra/view/synthetic_input.h>
#include <kinetra/view/ui/explain.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <memory>
#include <optional>
#include <random>
#include <set>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {
using evo::testing::close_hand;
using evo::testing::hand_open;
using evo::testing::hold;
using evo::testing::open_hand;
using evo::testing::press_line;
using evo::testing::wake_touch;
using kinetra::SyntheticInput;
using kinetra::Vec2;
using kinetra_lab::testing::check_toolbar;
using kinetra_lab::testing::click_card;
using kinetra_lab::testing::count_shown;
using kinetra_lab::testing::overlap;
using kinetra_lab::testing::rect_of;
using kinetra_lab::testing::run;
using kinetra_lab::testing::unexplained;

constexpr Vec2 help_button{kinetra::SettingsOverlay::settings_button_right + 12, 12};
constexpr Vec2 rest{640, 400};
constexpr float toolbar_right =
    kinetra::SettingsOverlay::debug_button_right + evo::stats_button_width + evo::cinema_button_width;

kinetra::Camera2D window(Vec2 viewport = {1280, 800}) {
    kinetra::Camera2D camera;
    camera.viewport = viewport;
    return camera;
}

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
    case Configuration::river:
        settings = evo::river_settings();
        break;
    }
    return settings;
}

std::unique_ptr<evo::Session> session_with(const evo::WorldSettings &settings,
                                           const std::shared_ptr<kinetra_lab::GuideMemory> &guide) {
    if (evo::configuration_of(settings) == evo::Configuration::open_world)
        return evo::create_session(evo::stored_open_world(settings), guide, evo::stored_open_world_hunter());
    std::mt19937 random(7);
    std::vector<evo::Founder> founders{{evo::Brain::random(random, 0.6f), 0},
                                       {evo::Brain::random(random, 0.6f), 1}};
    const evo::Founder hunter{evo::Brain::random(random, 0.6f), 2, evo::Role::hunter};
    if (settings.hunters > 0)
        founders.push_back(hunter);
    return evo::create_session(7, std::move(founders), settings, guide, hunter);
}

std::unique_ptr<evo::Session> session_of(evo::Configuration configuration,
                                         const std::shared_ptr<kinetra_lab::GuideMemory> &guide,
                                         evo::GroundMode ground = evo::GroundMode::off) {
    auto settings = settings_of(configuration);
    settings.ground.mode = ground;
    return session_with(settings, guide);
}

bool shows(const kinetra_lab::Session &session, std::string_view card, bool world = false) {
    for (const auto &entry : session.explained().entries())
        if (entry.card == card && entry.world == world)
            return true;
    return false;
}

template <class Done>
bool run_until(kinetra_lab::Session &session, SyntheticInput &input, kinetra::Camera2D &camera, Done done,
               int frames = 1200) {
    for (int frame = 0; frame < frames && !done(); ++frame)
        run(session, input, camera, 1);
    return done();
}

template <class Pick> const evo::Creature *follow(evo::Application &application, Pick pick) {
    for (const auto &creature : application.world().creatures())
        if (pick(creature)) {
            application.follow(creature.id);
            return application.selected();
        }
    return nullptr;
}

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

struct CraftedCamp {
    Vec2 center{};
    std::array<Vec2, 3> huts{};
    Vec2 field{}, kiln{}, mine{};
    Vec2 grazer{};
    std::uint32_t id{};
};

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
            words[7] = "127";
            words[10] = "2";
            words[11] = "1";
            words[12] = "1";
            words[15] = stored_float(chosen->grazer.x);
            words[16] = stored_float(chosen->grazer.y);
            words[17] = words[18] = words[20] = stored_float(0);
            words[19] = one;
            line = line_of(words);
        }
        if (camps && !words.empty() && words[0] == "k" &&
            Vec2{float_stored(words[1]), float_stored(words[2])} == chosen->center) {
            line = "k " + stored_point(chosen->center) + " " + std::to_string(tribe) + " 8 6 1 1 " + one +
                   " 0 3 " + stored_point(chosen->huts[0]) + " " + stored_point(chosen->huts[1]) + " " +
                   stored_point(chosen->huts[2]) + " 2 3 1 " + one + " 0 1 " + stored_point(chosen->field) +
                   " 2 " + one + " 1 " + stored_point(chosen->kiln) + " " + one + " 1 1 " +
                   stored_point(chosen->mine) + " 20 0000000000000000";
            camps = false;
        }
        edited += line + "\n";
    }
    std::istringstream stored(edited);
    auto world = evo::World::restored(stored, settings);
    REQUIRE_FALSE(world.camps().empty());
    return {std::move(world), *chosen};
}

std::string_view top_at(const kinetra_lab::Session &session, const kinetra::Camera2D &camera, Vec2 at) {
    const auto *top = kinetra::ui::explained_at(session.explained(), camera.world_to_screen(at), camera);
    return top ? std::string_view{top->card} : std::string_view{};
}

}

TEST_CASE("the launcher's configurations are named, and a mix is named by the nearest") {
    for (const auto configuration : evo::configurations) {
        CAPTURE(evo::configuration_label(configuration));
        CHECK(evo::configuration_of(settings_of(configuration)) == configuration);
        CHECK(evo::evo_cards().contains(evo::configuration_card(configuration)));
    }
    CHECK(evo::configuration_label(evo::Configuration::maze_with_hunters) == "MAZE WITH HUNTERS");
    auto mixed = settings_of(evo::Configuration::maze_with_hunters);
    mixed.settling = true;
    CHECK(evo::configuration_of(mixed) == evo::Configuration::maze_with_hunters);
    auto tools = settings_of(evo::Configuration::meadow);
    tools.tools = true;
    CHECK(evo::configuration_of(tools) == evo::Configuration::meadow);
}

namespace {
std::vector<std::pair<evo::Configuration, evo::GroundMode>> worlds_with_and_without_ground() {
    std::vector<std::pair<evo::Configuration, evo::GroundMode>> worlds;
    for (const auto ground : {evo::GroundMode::off, evo::GroundMode::on})
        for (const auto configuration : evo::configurations)
            worlds.emplace_back(configuration, ground);
    return worlds;
}
}

TEST_CASE("every world shows nothing without an explain card, and names its configuration") {
    for (const auto &[configuration, ground] : worlds_with_and_without_ground()) {
        const auto card = evo::configuration_card(configuration);
        const bool on_ground = ground == evo::GroundMode::on;
        INFO(card);
        CAPTURE(on_ground);
        auto session = session_of(configuration, std::make_shared<kinetra_lab::GuideMemory>(), ground);
        auto &application = session->application();
        auto camera = window();
        SyntheticInput input;
        input.move_to(rest);
        run(*session, input, camera, 30);
        CHECK(unexplained(*session) == 0);
        if (configuration == evo::Configuration::one_line || configuration == evo::Configuration::river) {
            for (const auto chip :
                 {"evo.line.child", "evo.line.camp", "evo.line.fire", "evo.line.hut", "evo.line.field"})
                CHECK(shows(*session, chip));
            CHECK(shows(*session, "evo.line.across") == (configuration == evo::Configuration::river));
            CHECK(shows(*session, "evo.line.ring", true));
            CHECK(shows(*session, "evo.object.name"));
        } else {
            CHECK(shows(*session, card));
        }
        CHECK(shows(*session, card, true));
        CHECK(shows(*session, "evo.object.grazer", true));
        for (const auto hidden : {"evo.hud.statistics", "evo.hud.census", "evo.hud.generation",
                                  "evo.hud.history", "evo.hud.chronicle"}) {
            INFO("the play screen holds no statistics: " << hidden);
            CHECK_FALSE(shows(*session, hidden));
        }
        CHECK(shows(*session, "evo.hud.stats"));
        application.statistics = true;
        run(*session, input, camera);
        CHECK(unexplained(*session) == 0);
        CHECK(shows(*session, "evo.hud.statistics"));
        CHECK(shows(*session, "evo.hud.statistics_close"));
        for (const auto part : {"evo.hud.lives", "evo.hud.alive", "evo.hud.history", "evo.hud.energy",
                                "evo.hud.generation", "evo.hud.time"}) {
            INFO(part);
            CHECK(shows(*session, part));
        }
        for (const auto detail :
             {"evo.hud.census", "evo.hud.chronicle", "evo.hud.rate", "evo.hud.seed", "evo.hud.counts"}) {
            INFO("only debug mode shows the details: " << detail);
            CHECK_FALSE(shows(*session, detail));
        }
        CHECK_FALSE_MESSAGE(hand_open(*session), "the hand's menu waits for a click");
        if (configuration == evo::Configuration::maze)
            CHECK(shows(*session, "evo.object.wall", true));
        if (configuration == evo::Configuration::rift)
            CHECK(shows(*session, "evo.object.rift_gate", true));
        if (configuration == evo::Configuration::rift_with_tools)
            CHECK(shows(*session, "evo.hud.tools"));
        CHECK(shows(*session, "evo.hud.camps") == application.world().settings().settling);
        CHECK(shows(*session, "evo.hud.diligence") == application.world().settings().settling);

        application.debug = application.map_folded = true;
        run(*session, input, camera);
        CHECK(unexplained(*session) == 0);
        for (const auto detail :
             {"evo.hud.lives", "evo.hud.census", "evo.hud.tribe", "evo.hud.food", "evo.hud.births",
              "evo.hud.deaths", "evo.hud.rate", "evo.hud.seed", "evo.hud.counts"}) {
            INFO(detail);
            CHECK(shows(*session, detail));
        }
        if (configuration == evo::Configuration::meadow_with_hunters) {
            CHECK(shows(*session, "evo.object.hunter", true));
            CHECK(shows(*session, "evo.hud.hunters"));
        }
        if (configuration == evo::Configuration::meadow_with_camps)
            CHECK(shows(*session, "evo.hud.crafts"));
        application.debug = application.map_folded = false;

        application.statistics = false;
        application.set_view(evo::View::lab);
        CHECK(evo::see_row_layers(application).size() == evo::see_layers.size() + (on_ground ? 1 : 0));
        for (const auto layer : evo::see_row_layers(application))
            if (!application.sees(layer))
                application.toggle(layer);
        run(*session, input, camera);
        CHECK(unexplained(*session) == 0);
        for (const auto button :
             {"evo.lab.play", "evo.lab.lab", "evo.lab.see", "evo.lab.see_senses", "evo.lab.see_goals",
              "evo.lab.see_trails", "evo.lab.see_family", "evo.lab.see_density"}) {
            INFO(button);
            CHECK(shows(*session, button));
        }
        CHECK(shows(*session, "evo.layer.senses", true));
        CHECK(shows(*session, "evo.object.walk", true));
        CHECK(shows(*session, "evo.overlay.density", true));
        CHECK(shows(*session, "evo.lab.see_ground") == on_ground);
        CHECK(shows(*session, "evo.overlay.ground") == on_ground);
        CHECK(shows(*session, "evo.overlay.ground", true) == on_ground);
        application.set_view(evo::View::play);
        application.statistics = true;
        run(*session, input, camera, 1);
        CHECK_FALSE(shows(*session, "evo.lab.see"));
        CHECK_FALSE(shows(*session, "evo.layer.senses", true));
        CHECK_FALSE(shows(*session, "evo.overlay.ground", true));

        application.debug = application.frame_times = true;
        application.layers = {true, true, true, true};
        run(*session, input, camera, 1);
        click_card(*session, input, camera, "evo.settings.debug_button", rest);
        CHECK(shows(*session, "evo.menu.panel"));
        click_card(*session, input, camera, "evo.menu.layers", rest);
        run(*session, input, camera);
        CHECK(shows(*session, "evo.layer.terrain"));
        CHECK(shows(*session, "evo.hud.frame_times"));
        CHECK(unexplained(*session) == 0);

        application.overlays = {true, true, true, true, true, true};
        click_card(*session, input, camera, "evo.menu.overlays", rest);
        run(*session, input, camera);
        CHECK(shows(*session, "evo.overlay.energy"));
        CHECK(shows(*session, "evo.overlay.legend"));
        CHECK(shows(*session, "evo.overlay.territory", true));
        CHECK(unexplained(*session) == 0);

        click_card(*session, input, camera, "evo.menu.systems", rest);
        run(*session, input, camera);
        CHECK(shows(*session, "evo.system.decide"));
        CHECK(shows(*session, "evo.system.turn_night"));
        CHECK(unexplained(*session) == 0);

        click_card(*session, input, camera, "evo.settings.settings_button", rest);
        CHECK(shows(*session, "evo.settings.panel"));
        CHECK(shows(*session, "evo.settings.habitats"));
        CHECK_FALSE(shows(*session, "evo.hud.help"));
        CHECK(unexplained(*session) == 0);
    }
}

TEST_CASE(
    "in every world the hand's menu shows nothing without a card, its lines by the view, and SETTINGS puts "
    "it away (#694)") {
    for (const auto &[configuration, ground] : worlds_with_and_without_ground()) {
        CAPTURE(evo::configuration_label(configuration));
        for (const bool lab : {false, true}) {
            CAPTURE(lab);
            auto session = session_of(configuration, std::make_shared<kinetra_lab::GuideMemory>(), ground);
            auto &application = session->application();
            application.time().set_paused(true);
            application.set_view(lab ? evo::View::lab : evo::View::play);
            auto camera = window();
            SyntheticInput input;
            input.move_to(rest);
            run(*session, input, camera, 1);
            const auto check = [&](Vec2 at, evo::HandTarget target) {
                open_hand(*session, input, camera, at);
                REQUIRE(hand_open(*session));
                CHECK(unexplained(*session) == 0);
                const auto tools = evo::tools_for(target, lab);
                for (const auto tool : evo::hand_tools) {
                    CAPTURE(evo::hand_tool_label(tool));
                    const auto card = evo::hand_tool_card(tool, application.tool_available(tool));
                    CHECK(shows(*session, card) == (std::ranges::find(tools, tool) != tools.end()));
                }
            };
            const auto &creature = application.world().creatures().front();
            camera.position = creature.position;
            run(*session, input, camera, 1);
            check(camera.world_to_screen(creature.position), evo::HandTarget::creature);
            if (!application.world().camps().empty()) {
                const Vec2 center = application.world().camps().front().center;
                camera.position = center;
                run(*session, input, camera, 1);
                evo::TerrainLook look;
                if (evo::thing_at(application, look, kinetra::SceneCamera{camera, {}},
                                  camera.world_to_screen(center), std::nullopt)
                        .target == evo::HandTarget::camp)
                    check(camera.world_to_screen(center), evo::HandTarget::camp);
            }
            input.tap(kinetra::Key::control);
            run(*session, input, camera, 1);
            CHECK(shows(*session, "evo.settings.panel"));
            CHECK_FALSE(hand_open(*session));
        }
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
          evo::EventKind::night_lit, evo::EventKind::night_dark, evo::EventKind::died_in_night,
          evo::EventKind::crossed, evo::EventKind::reached, evo::EventKind::store_built}) {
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
    application.statistics = application.debug = application.map_folded = true;
    application.time().set_paused(true);
    auto camera = window();
    SyntheticInput input;
    input.move_to(rest);
    run(*session, input, camera);
    CHECK(shows(*session, "evo.hud.chronicle"));
    CHECK(shows(*session, evo::event_card(world.chronicle().back().kind)));
    CHECK(unexplained(*session) == 0);
}

TEST_CASE("a card that sends the player to a hand tool names no key, and says LAB for a tool play does not "
          "offer (#694, #1201, #1202)") {
    const auto names = [](std::string_view text, const std::string &phrase) {
        for (auto at = text.find(phrase); at != std::string_view::npos; at = text.find(phrase, at + 1)) {
            const auto end = at + phrase.size();
            const bool starts = at == 0 || text[at - 1] == ' ' || text[at - 1] == '(';
            const bool ends = end == text.size() || std::isalpha(static_cast<unsigned char>(text[end])) == 0;
            if (starts && ends)
                return true;
        }
        return false;
    };
    const auto cards = evo::evo_cards();
    for (const auto &card : cards.cards()) {
        INFO(card.id);
        const std::string_view text = card.try_this;
        for (const auto tool : evo::hand_tools) {
            const std::string label{evo::hand_tool_label(tool)};
            if (!evo::play_tool(tool)) {
                bool sends = false;
                for (const auto &phrase : {"Choose " + label, "choose " + label, "with " + label,
                                           "or " + label, "press " + label, "Press " + label})
                    sends = sends || names(text, phrase);
                CHECK((!sends || text.find("LAB") != std::string_view::npos));
            }
            for (char digit = '1'; digit <= '6'; ++digit) {
                CHECK_FALSE(names(text, label + " with " + digit));
                CHECK_FALSE(names(text, label + " (" + digit + ")"));
            }
        }
    }
}

TEST_CASE("the ? button, STATS and the habitat's title keep apart on the top row, in play and in debug mode "
          "(#1201, #1229)") {
    for (const Vec2 viewport : {Vec2{640, 480}, Vec2{1280, 800}}) {
        INFO(viewport.x);
        for (const auto configuration :
             {evo::Configuration::meadow_with_hunters, evo::Configuration::meadow_with_camps}) {
            for (const bool debug : {false, true}) {
                INFO(debug);
                auto session = session_of(configuration, std::make_shared<kinetra_lab::GuideMemory>());
                session->application().debug = debug;
                auto camera = window(viewport);
                SyntheticInput input;
                input.move_to({viewport.x / 2, viewport.y / 2});
                run(*session, input, camera);
                const auto help = rect_of(*session, "evo.hud.help");
                const auto stats = rect_of(*session, "evo.hud.stats");
                const auto title = rect_of(*session, evo::configuration_card(configuration));
                REQUIRE(help.has_value());
                REQUIRE(stats.has_value());
                REQUIRE(title.has_value());
                CHECK(help->right() <= stats->left());
                CHECK(stats->right() < title->left());
                CHECK(title->right() <= viewport.x);
            }
        }
    }
}

TEST_CASE(
    "one line's ladder stands right of PLAY and LAB in a wide window and on a second row in the launcher's "
    "smallest, inside the window and clear of the top-right lines (#1032, #1202)") {
    for (const Vec2 viewport : {Vec2{640, 480}, Vec2{1280, 800}}) {
        INFO(viewport.x);
        auto session = session_of(evo::Configuration::one_line, std::make_shared<kinetra_lab::GuideMemory>());
        auto camera = window(viewport);
        SyntheticInput input;
        input.move_to(viewport / 2);
        run(*session, input, camera);
        evo::Commands drought;
        drought.hand = evo::HandUse{evo::HandTool::drought, {0, 0}};
        session->application().set_view(evo::View::lab);
        session->application().advance(0, drought, camera);
        session->application().set_view(evo::View::play);
        REQUIRE(session->application().world().drought_ticks() > 0);
        run(*session, input, camera);
        const auto countdown = rect_of(*session, "evo.hand.drought_countdown");
        REQUIRE(countdown.has_value());
        CHECK(countdown->corner.x + countdown->size.x <= viewport.x);
        const auto stats = rect_of(*session, "evo.hud.stats"), lab = rect_of(*session, "evo.lab.lab");
        REQUIRE(stats.has_value());
        REQUIRE(lab.has_value());
        CHECK(stats->right() < rect_of(*session, "evo.lab.play")->left());
        CHECK(lab->right() <= viewport.x);
        const bool wide = viewport.x == 1280;
        std::optional<kinetra::ui::Rect> before = wide ? *lab : kinetra::ui::Rect{};
        for (const auto *card :
             {"evo.line.child", "evo.line.camp", "evo.line.fire", "evo.line.hut", "evo.line.field"}) {
            INFO(card);
            const auto chip = rect_of(*session, card);
            REQUIRE(chip.has_value());
            CHECK(before->corner.x + before->size.x < chip->corner.x);
            CHECK(chip->corner.x + chip->size.x <= viewport.x);
            CHECK((chip->top() < kinetra::SettingsOverlay::toolbar_height) == wide);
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
        const auto settings = settings_of(evo::Configuration::open_world);
        auto session =
            offered ? session_of(evo::Configuration::open_world, std::make_shared<kinetra_lab::GuideMemory>())
                    : evo::create_session(evo::stored_open_world(settings),
                                          std::make_shared<kinetra_lab::GuideMemory>());
        session->application().set_view(evo::View::lab);
        REQUIRE(session->application().tool_available(evo::HandTool::hunters) == offered);
        auto camera = window({1280, 800});
        SyntheticInput input;
        input.move_to({640, 400});
        run(*session, input, camera);
        session->application().time().set_paused(true);
        const auto &world = session->application().world();
        const auto &bounds = world.bounds();
        camera.position = bounds.max - Vec2{6, 6};
        run(*session, input, camera, 1);
        for (const bool touch : {false, true}) {
            CAPTURE(touch);
            if (touch)
                wake_touch(*session, input, camera, {640, 400});
            REQUIRE((session->device() == kinetra::Device::touch) == touch);
            open_hand(*session, input, camera, {640, 400});
            CHECK(rect_of(*session, "evo.hand.hunters").has_value() == offered);
            CHECK(rect_of(*session, "evo.hand.hunters_absent").has_value() == !offered);
            CHECK(unexplained(*session) == 0);
            press_line(*session, input, camera, offered ? "evo.hand.hunters" : "evo.hand.hunters_absent");
            if (!offered) {
                press_line(*session, input, camera, "evo.hand.hunters_absent");
                CHECK(world.tally().hand_hunters == 0);
                CHECK_MESSAGE(hand_open(*session), "a line that cannot work keeps the menu, with its reason");
            }
        }
        session->application().set_view(evo::View::play);
        run(*session, input, camera);
        CHECK(hand_open(*session));
        CHECK_MESSAGE(!rect_of(*session, "evo.hand.hunters").has_value(),
                      "in PLAY the hand holds FOOD, WOOD and STONE only; HUNTERS waits for LAB (#1201)");
        CHECK_FALSE(rect_of(*session, "evo.hand.hunters_absent").has_value());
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
        session->application().set_view(evo::View::lab);
        auto camera = window(viewport);
        SyntheticInput input;
        input.move_to(viewport / 2);
        run(*session, input, camera);
        CHECK_FALSE(rect_of(*session, "evo.hand.drought_countdown").has_value());
        evo::Commands drought;
        drought.hand = evo::HandUse{evo::HandTool::drought, {0, 0}};
        session->application().advance(0, drought, camera);
        session->application().set_view(evo::View::play);
        REQUIRE(session->application().world().drought_ticks() > 0);
        run(*session, input, camera);
        const auto countdown = rect_of(*session, "evo.hand.drought_countdown");
        REQUIRE(countdown.has_value());
        CHECK(countdown->corner.x + countdown->size.x <= viewport.x);
        if (viewport.x == 1280)
            CHECK(countdown->corner.y < 24);
        else {
            const float rows = evo::chrome_bottom(session->application(), viewport);
            CHECK(countdown->top() >= rows);
            CHECK(countdown->top() < rows + 24);
        }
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

TEST_CASE("a running flood has its card on the water and its countdown beside a drought's, each with its own "
          "place (#694)") {
    for (const Vec2 viewport : {Vec2{390, 844}, Vec2{844, 390}, Vec2{1280, 800}}) {
        INFO(viewport.x);
        auto session = session_of(evo::Configuration::meadow, std::make_shared<kinetra_lab::GuideMemory>());
        auto &application = session->application();
        auto camera = window(viewport);
        SyntheticInput input;
        run(*session, input, camera);
        CHECK_FALSE(shows(*session, "evo.hand.flood_countdown"));
        CHECK_FALSE(shows(*session, "evo.object.flood", true));
        application.set_view(evo::View::lab);
        application.touch(evo::HandTool::flood, {0, 0});
        application.set_view(evo::View::play);
        run(*session, input, camera);
        CHECK(shows(*session, "evo.object.flood", true));
        const auto alone = rect_of(*session, "evo.hand.flood_countdown");
        REQUIRE(alone.has_value());
        CHECK(alone->right() <= viewport.x);
        application.set_view(evo::View::lab);
        application.touch(evo::HandTool::drought, {0, 0});
        application.set_view(evo::View::play);
        run(*session, input, camera);
        const auto flood = rect_of(*session, "evo.hand.flood_countdown");
        const auto drought = rect_of(*session, "evo.hand.drought_countdown");
        REQUIRE(flood.has_value());
        REQUIRE(drought.has_value());
        CHECK_FALSE(overlap(*flood, *drought));
        CHECK(unexplained(*session) == 0);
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
        application.debug = true;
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
        const auto &registry = session->explained();
        const auto *top = kinetra::ui::explained_at(
            registry, camera.world_to_screen(application.selected()->position), camera);
        REQUIRE(top != nullptr);
        CHECK((top->card == "evo.object.grazer" || top->card == "evo.object.hunter"));
    }

    SUBCASE("food and rocks inside a creature's circles keep their own cards") {
        application.time().set_paused(true);
        application.debug = true;
        application.layers = {false, true, false, true};
        const float radius = world.settings().creature_radius;
        const auto reach_of = [&](const evo::Creature &creature) {
            return radius * creature.body.size * (1 + world.settings().sense.radii);
        };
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
        application.debug = true;
        application.follow(caller);
        run(*session, input, camera, 1);
        CHECK(unexplained(*session) == 0);
        CHECK(shows(*session, "evo.object.listener", true));
        CHECK(shows(*session, "evo.brain.heard_by"));
    }

    SUBCASE("a name, and the line while one is typed") {
        REQUIRE(follow(application, [](const evo::Creature &) { return true; }) != nullptr);
        application.debug = true;
        application.rename_selected("ADA");
        run(*session, input, camera, 1);
        CHECK(shows(*session, "evo.object.name"));
        open_hand(*session, input, camera, {400, 300});
        REQUIRE(hand_open(*session));
        click_card(*session, input, camera, "evo.brain.name", rest);
        CHECK(shows(*session, "evo.brain.naming"));
        CHECK_FALSE(hand_open(*session));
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
    application.set_view(evo::View::lab);
    application.layers.senses = false;
    run(*session, input, camera, 1);
    CHECK(shows(*session, "evo.object.patch", true));
    const auto *top = kinetra::ui::explained_at(session->explained(), camera.world_to_screen(*point), camera);
    REQUIRE(top != nullptr);
    CHECK(top->card == "evo.object.reach");
    CHECK(unexplained(*session) == 0);
}

TEST_CASE("the goal line of whoever follows a road home with a load ends at its camp (#580)") {
    evo::WorldSettings settings;
    settings.settling = true;
    settings.movement = evo::Movement::body;
    settings.sense.radii = 32;
    settings.roads.mode = evo::RoadMode::on;
    settings.roads.road_from = 1;
    settings.roads.most_counted = 2;
    evo::World world(settings, 1, evo::graduate_founders(evo::stored_schools()));
    const auto turned_aside = [&] {
        return std::ranges::find_if(world.creatures(), [&](const evo::Creature &creature) {
            const auto goal = world.goal_of(creature), aim = world.attractor_of(creature);
            return goal && aim && kinetra::distance(creature.position, *goal) > 8 &&
                   kinetra::distance(*goal, *aim) > 3;
        });
    };
    while (world.seconds() < 300 && turned_aside() == world.creatures().end())
        for (int tick = 0; tick < 30; ++tick)
            world.tick();
    REQUIRE(turned_aside() != world.creatures().end());
    const auto id = turned_aside()->id;
    const auto goal = *world.goal_of(*turned_aside()), aim = *world.attractor_of(*turned_aside());
    REQUIRE(std::ranges::find(world.camps(), goal, &evo::Camp::center) != world.camps().end());

    auto session = evo::create_session(std::move(world), std::make_shared<kinetra_lab::GuideMemory>());
    auto &application = session->application();
    auto camera = window();
    SyntheticInput input;
    input.move_to(rest);
    application.time().set_paused(true);
    application.follow(id);
    application.debug = true;
    application.layers = {.goals = true};
    run(*session, input, camera, 1);
    for (const std::string_view card : {"evo.object.goal", "evo.layer.goals"}) {
        CAPTURE(card);
        const auto reaches = [&](Vec2 point) {
            return std::ranges::any_of(session->explained().entries(), [&](const auto &entry) {
                return entry.card == card &&
                       kinetra::ui::explains_point(session->explained(), entry, camera.world_to_screen(point),
                                                   camera);
            });
        };
        CHECK(reaches(goal));
        CHECK_FALSE(reaches(aim));
    }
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
    application.statistics = true;
    run(*session, input, camera);
    CHECK(shows(*session, "evo.hud.camps"));
    CHECK_FALSE(shows(*session, "evo.hud.crafts"));
    application.debug = application.map_folded = true;
    run(*session, input, camera);
    CHECK(shows(*session, "evo.hud.crafts"));
    application.debug = application.map_folded = false;
    application.statistics = false;
    run(*session, input, camera);

    SUBCASE("each piece keeps its card over the ground beneath it") {
        CHECK(top_at(*session, camera, camp.kiln + Vec2{-.5f * rules.smoke_reach, -3}) == "evo.camp.smoke");
        CHECK(top_at(*session, camera, camp.center + Vec2{-5, -6} * .5f) == "evo.camp.glow");
        CHECK(top_at(*session, camera, camp.center + Vec2{.6f, -.75f * rules.camp_radius}) ==
              "evo.camp.ground");
        CHECK(top_at(*session, camera, camp.huts[0] + Vec2{0, -.9f * rules.hut_shelter}) ==
              "evo.camp.shelter");
        CHECK(top_at(*session, camera, camp.field + Vec2{0, -.3f * rules.field_radius}) == "evo.camp.field");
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
                      static_cast<double>(grazer->energy),
                      static_cast<double>(evo::most_energy(*grazer, rules)));
        CHECK(body.what.starts_with("Ada, Grazer of " + evo::tribe_origin(world, grazer->tribe)));
        CHECK(body.what.find(age) != std::string::npos);
        CHECK(body.what.find("Carries ") != std::string::npos);
        CHECK(body.what.find(". Knows fire") != std::string::npos);

        input.move_to(rest);
        camera.position = camp.center + Vec2{400, 0};
        run(*session, input, camera, 40);
        REQUIRE(session->shown_card());
        CHECK(session->shown_card()->what == session->cards().find(session->shown_card()->id)->what);
    }
    SUBCASE("a shaded square keeps its card over the open ground, and a rock on it its own") {
        camera.pixels_per_unit = 8.5f;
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
    application.debug = true;
    REQUIRE(follow(application, [](const evo::Creature &) { return true; }) != nullptr);
    run(*session, input, camera, 1);
    CHECK(shows(*session, "evo.brain.attention"));
    CHECK(unexplained(*session) == 0);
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

TEST_CASE("no card and no settings row of Evo names WASD, the arrow keys, a gamepad or a stick (#1075)") {
    for (const std::string_view named :
         {"WASD / ARROWS  FREE CAMERA", "use the arrow keys", "a Gamepad", "MOVE STICK", "the joystick"})
        CHECK_FALSE(kinetra_lab::testing::device_words(named).empty());
    for (const std::string_view drawn :
         {"Watch the arrows turn.", "an arrow per creature", "sticky", "padding"})
        CHECK(kinetra_lab::testing::device_words(drawn).empty());
    const auto cards = evo::evo_cards();
    for (const auto &card : cards.cards())
        for (const auto &text : kinetra_lab::testing::texts_of(card)) {
            INFO(card.id << ": " << text);
            CHECK(kinetra_lab::testing::device_words(text).empty());
        }
    std::mt19937 random(7);
    evo::Application application(7, {{evo::Brain::random(random, 0.6f), 0}}, {});
    kinetra::Accessibility accessibility;
    kinetra::SoundSettings sound;
    kinetra::ViewSettings view;
    const auto rows =
        evo::settings_panel_rows(application, accessibility, sound, {}, kinetra::view_row(view));
    const auto texts = kinetra_lab::testing::texts_of(rows);
    CHECK(std::find(texts.begin(), texts.end(), "SIM CONTROLS") != texts.end());
    for (const auto &text : texts) {
        INFO(text);
        CHECK(kinetra_lab::testing::device_words(text).empty());
    }
}

TEST_CASE("every row of the debug menu has an explain card") {
    const auto cards = evo::evo_cards();
    std::mt19937 random(7);
    evo::Application application(7, {{evo::Brain::random(random, 0.6f), 0}}, {});
    using Section = std::pair<std::string_view, std::string_view>;
    for (const auto &[section, last] :
         {Section{"LAYERS", "TERRAIN"}, {"OVERLAYS", "ENERGY"}, {"SYSTEMS", "TURN NIGHT"}}) {
        for (const auto &row : application.debug_entries())
            if (row.label == section && row.depth == 0 && !row.active())
                row.action();
        const auto rows = application.debug_entries();
        CHECK(std::ranges::find(rows, last, &kinetra::DebugEntry::label) != rows.end());
        for (const auto &row : rows) {
            INFO(row.label);
            CHECK(cards.contains(row.card));
        }
    }
}

TEST_CASE("in every state of Evo's debug menu a row has a card, and FIRE LIGHT, KILN SMOKE and the headings "
          "keep the cards they name (#1277)") {
    std::mt19937 random(7);
    evo::Application application(7, {{evo::Brain::random(random, 0.6f), 0}}, {});
    const auto menu = kinetra_lab::testing::menu_ids([&] { return application.debug_entries(); });
    for (const auto &problem : menu.problems)
        FAIL_CHECK(problem);
    CHECK(menu.cards.size() > 15);
    for (const auto &missing : kinetra_lab::testing::rows_without_card(menu, evo::evo_cards()))
        FAIL_CHECK(missing);
    using RowCard = std::pair<std::string_view, std::string_view>;
    for (const auto &[row, card] : {RowCard{"evo.overlays.fire_light", "evo.overlay.light"},
                                    {"evo.overlays.kiln_smoke", "evo.overlay.smoke"},
                                    {"evo.sections.layers", "evo.menu.layers"},
                                    {"evo.sections.overlays", "evo.menu.overlays"},
                                    {"evo.sections.systems", "evo.menu.systems"}}) {
        CAPTURE(row);
        const auto found = menu.cards.find(std::string(row));
        REQUIRE(found != menu.cards.end());
        CHECK(found->second == card);
    }
}

TEST_CASE("the touch controls have cards, and the open statistics lie on the sheet, the same by mouse and by "
          "touch (#1200, #1071)") {
    for (const Vec2 viewport : {Vec2{1280, 800}, Vec2{844, 390}, Vec2{390, 844}}) {
        for (const auto configuration : {evo::Configuration::meadow, evo::Configuration::meadow_with_camps}) {
            INFO(viewport.x);
            INFO(evo::configuration_card(configuration));
            auto session = session_of(configuration, std::make_shared<kinetra_lab::GuideMemory>());
            session->application().statistics = true;
            auto camera = window(viewport);
            SyntheticInput input;
            input.move_to(viewport / 2);
            run(*session, input, camera);
            CHECK_FALSE(shows(*session, "evo.hud.move_stick"));
            CHECK(shows(*session, "evo.hud.lives"));
            wake_touch(*session, input, camera, viewport / 2);
            CHECK(session->device() == kinetra::Device::touch);
            CHECK(unexplained(*session) == 0);
            CHECK(shows(*session, "evo.hud.lives"));
            CHECK_FALSE(shows(*session, "evo.hud.move_stick"));
            const auto sheet = rect_of(*session, "evo.hud.statistics");
            REQUIRE(sheet.has_value());
            for (const auto &entry : session->explained().entries())
                if (!entry.world && (entry.card == "evo.hud.lives" || entry.card == "evo.hud.generation" ||
                                     entry.card == "evo.hud.camps")) {
                    INFO(entry.card);
                    CHECK(entry.rect.corner.y >= sheet->top());
                    CHECK(entry.rect.corner.y + entry.rect.size.y <= viewport.y);
                }
            input.move_to(viewport / 2 + Vec2{0, 7});
            run(*session, input, camera);
            CHECK(shows(*session, "evo.hud.lives"));
        }
    }
}

TEST_CASE(
    "a drag pans by mouse and by touch, no key or gamepad does, and a tap drops food only on the menu's "
    "line") {
    auto session = session_of(evo::Configuration::meadow, std::make_shared<kinetra_lab::GuideMemory>());
    auto camera = window();
    SyntheticInput input;
    input.move_to(rest);
    wake_touch(*session, input, camera, rest);
    CHECK_FALSE(shows(*session, "evo.hud.move_stick"));
    auto &application = session->application();
    application.clear_selection();

    SUBCASE("a finger dragged left pans right") {
        const auto start = camera.position;
        input.touch_down(2, rest);
        run(*session, input, camera, 1);
        input.touch_move(2, rest - Vec2{80, 0});
        run(*session, input, camera, 1);
        input.touch_up(2);
        run(*session, input, camera, 1);
        CHECK(camera.position.x > start.x);
        CHECK(session->device() == kinetra::Device::touch);
    }
    SUBCASE("the mouse dragged left pans right and keeps the followed creature, a still click follows") {
        input.move_to(rest);
        run(*session, input, camera, 1);
        const auto creatures = application.world().creatures();
        const auto nearest = std::ranges::min_element(creatures, {}, [&](const evo::Creature &creature) {
            return kinetra::distance(creature.position, camera.position);
        });
        REQUIRE(nearest != creatures.end());
        input.move_to(camera.world_to_screen(nearest->position)).click();
        run(*session, input, camera, 1);
        REQUIRE(application.selected());
        const std::string followed{application.selected_name()};
        const auto start = camera.position;
        const Vec2 grip = rest + Vec2{0, 120};
        input.move_to(grip).press_button(kinetra::MouseButton::left);
        run(*session, input, camera, 1);
        CHECK(application.selected_name() == followed);
        input.move_to(grip - Vec2{80, 0});
        run(*session, input, camera, 1);
        input.release_button(kinetra::MouseButton::left);
        run(*session, input, camera, 1);
        CHECK(camera.position.x > start.x);
        CHECK_MESSAGE(application.selected_name() == followed, "a drag selects nothing");
    }
    SUBCASE("no arrow key, WASD or gamepad button pans the camera") {
        input.move_to(rest);
        run(*session, input, camera, 1);
        const auto start = camera.position;
        REQUIRE(session->device() == kinetra::Device::touch);
        for (const kinetra::Key key : kinetra_lab::steering_keys) {
            input.press(key);
            run(*session, input, camera, 10);
            input.release(key);
            run(*session, input, camera, 1);
        }
        CHECK(camera.position == start);
        CHECK_MESSAGE(session->device() == kinetra::Device::touch,
                      "no such key reaches Evo, so none hides the controls");
    }
    SUBCASE("a tap on the world opens the menu there and drops nothing, a tap on its line drops food") {
        input.touch_tap(2, rest);
        run(*session, input, camera);
        CHECK(application.world().tally().scattered == 0);
        REQUIRE(hand_open(*session));
        press_line(*session, input, camera, "evo.hand.food");
        CHECK(application.world().tally().scattered > 0);
    }
}

TEST_CASE(
    "the arrow keys and a gamepad walk Evo's open settings to a row and set it, as a click does, and move "
    "nothing in the world (#1075, #481)") {
    auto guide = std::make_shared<kinetra_lab::GuideMemory>();
    auto session = session_of(evo::Configuration::meadow, guide);
    auto &application = session->application();
    auto camera = window();
    SyntheticInput input;
    input.move_to(rest);
    run(*session, input, camera);
    input.tap(kinetra::Key::control);
    run(*session, input, camera, 1);
    REQUIRE(rect_of(*session, "evo.settings.resume").has_value());
    REQUIRE_FALSE(application.debug);
    const auto data = kinetra_lab::data_rows_of(guide);
    const std::size_t debug_row = kinetra_lab::settings_row("DEBUG MODE", data.size(), true);
    const std::array<std::pair<kinetra::Key, kinetra::Key>, 2> walks{
        std::pair{kinetra::Key::down, kinetra::Key::enter},
        std::pair{kinetra::Key::pad_down, kinetra::Key::pad_a}};
    const auto start = camera;
    for (const auto &[next, confirm] : walks) {
        input.tap(kinetra::Key::control);
        run(*session, input, camera, 1);
        REQUIRE_FALSE(rect_of(*session, "evo.settings.resume").has_value());
        input.tap(next);
        run(*session, input, camera, 1);
        input.tap(kinetra::Key::control);
        run(*session, input, camera, 1);
        const auto before = application.world().fingerprint();
        const bool was = application.debug;
        for (std::size_t step = 0; step <= debug_row; ++step) {
            input.tap(next);
            run(*session, input, camera, 1);
        }
        input.tap(confirm);
        run(*session, input, camera, 1);
        CHECK_MESSAGE(application.debug != was,
                      "the key pressed while the panel was closed counts for nothing");
        CHECK(application.world().fingerprint() == before);
    }
    CHECK(camera.position == start.position);
    CHECK(camera.pixels_per_unit == start.pixels_per_unit);
    CHECK_FALSE(application.debug);
    REQUIRE(rect_of(*session, "evo.settings.resume").has_value());

    kinetra::Accessibility accessibility;
    kinetra::SoundSettings sound;
    kinetra::ViewSettings view;
    const auto mirror = evo::make_settings(application, accessibility, sound, data, kinetra::view_row(view));
    input.move_to(mirror.row_point(camera.viewport, debug_row)).click();
    run(*session, input, camera, 1);
    CHECK_MESSAGE(application.debug, "a click on DEBUG MODE sets it");
}

TEST_CASE("a mouse drag from the meadow keeps the grabbed point under the pointer while it crosses the debug "
          "menu (#1075)") {
    auto session = session_of(evo::Configuration::meadow, std::make_shared<kinetra_lab::GuideMemory>());
    auto &application = session->application();
    auto camera = window();
    SyntheticInput input;
    input.move_to(rest);
    run(*session, input, camera);
    application.clear_selection();
    application.debug = true;
    run(*session, input, camera, 1);
    click_card(*session, input, camera, "evo.settings.debug_button", rest);
    const auto menu = rect_of(*session, "evo.menu.panel");
    REQUIRE(menu.has_value());
    const Vec2 inside = menu->center();
    const Vec2 meadow{menu->right() + 160, inside.y};
    const Vec2 step = (inside - meadow) / 4;
    input.move_to(meadow);
    run(*session, input, camera, 1);
    const Vec2 grabbed = camera.screen_to_world(meadow);
    input.press_button(kinetra::MouseButton::left);
    run(*session, input, camera, 1);
    for (int moved = 1; moved <= 4; ++moved) {
        const Vec2 at = meadow + step * float(moved);
        input.move_to(at);
        run(*session, input, camera, 1);
        const std::string where = menu->contains(at) ? "over the debug menu" : "over the meadow";
        INFO("step " << moved << ", " << where);
        CHECK(camera.screen_to_world(at).x == doctest::Approx(grabbed.x));
        CHECK(camera.screen_to_world(at).y == doctest::Approx(grabbed.y));
    }
    input.release_button(kinetra::MouseButton::left);
    run(*session, input, camera, 1);
    CHECK(shows(*session, "evo.menu.panel"));
}

TEST_CASE("a mouse click held a moment uses a line of the menu at its release, and a drag from the menu uses "
          "and pans nothing (#694, #1075)") {
    auto session = session_of(evo::Configuration::meadow, std::make_shared<kinetra_lab::GuideMemory>());
    auto &application = session->application();
    application.set_view(evo::View::lab);
    application.time().set_paused(true);
    auto camera = window();
    SyntheticInput input;
    input.move_to(rest);
    run(*session, input, camera);
    camera.position = application.world().bounds().max - Vec2{4, 4};
    open_hand(*session, input, camera, rest);
    const auto drought = rect_of(*session, "evo.hand.drought");
    const auto food = rect_of(*session, "evo.hand.food");
    REQUIRE(drought.has_value());
    REQUIRE(food.has_value());
    const auto &tally = application.world().tally();

    const auto start = camera.position;
    input.move_to(food->center()).press_button(kinetra::MouseButton::left);
    run(*session, input, camera, 1);
    for (const float down : {40.f, 120.f, 200.f}) {
        input.move_to(food->center() - Vec2{0, down});
        run(*session, input, camera, 1);
    }
    input.release_button(kinetra::MouseButton::left);
    run(*session, input, camera, 2);
    CHECK(tally.scattered == 0);
    CHECK_MESSAGE(camera.position == start, "a drag pans only from the meadow");
    REQUIRE(hand_open(*session));

    input.move_to(drought->center()).press_button(kinetra::MouseButton::left);
    run(*session, input, camera, 6);
    CHECK(tally.droughts == 0);
    input.release_button(kinetra::MouseButton::left);
    run(*session, input, camera, 2);
    CHECK(tally.droughts == 1);
    CHECK_FALSE_MESSAGE(hand_open(*session), "a strong tool closes the menu");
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
        const auto brain = evo::brain_panel(viewport).bounds;
        CHECK_FALSE(overlap(layout->bounds, {brain.min, brain.max - brain.min}));

        wake_touch(*session, input, camera, viewport / 2);
        REQUIRE(session->device() == kinetra::Device::touch);
        CHECK(unexplained(*session) == 0);
        CHECK(rect_of(*session, "evo.hud.map") == map);
        std::size_t next_buttons = 0;
        for (const auto &entry : session->explained().entries())
            if (!entry.world && entry.card == "evo.hud.next_group" && entry.rect != *button) {
                ++next_buttons;
                CHECK_FALSE(overlap(entry.rect, layout->bounds));
            }
        CHECK(next_buttons == 1);
        input.move_to(viewport / 2 + Vec2{0, 7});
        run(*session, input, camera);

        const auto &application = session->application();
        const auto content =
            evo::map_content(application, kinetra::ui::default_theme(), evo::camera_view(camera));
        const auto on_map = [&](Vec2 point) {
            return std::ranges::any_of(content.areas,
                                       [&](const auto &area) { return area.area.overlaps({point, point}); });
        };
        const auto &terrain = *application.world().open_terrain();
        for (const auto cell : terrain.revealed()) {
            const auto *tile = terrain.at(kinetra::grid_cell_center(cell, evo::OpenTerrain::tile_size));
            CHECK(on_map(tile->area.center()) == tile->explored);
        }
        REQUIRE_FALSE(application.clusters().empty());
        kinetra::ui::FrameState state;
        const kinetra::Input none{};
        const kinetra::ui::Theme theme = kinetra::ui::default_theme();
        const kinetra::ui::Frame frame(none, theme, kinetra::DebugMenu::scale(viewport), state);
        const auto fit = kinetra::ui::minimap_fit(frame, layout->map, content.world);
        const auto target = application.clusters().back().center;
        input.move_to(fit.to_screen(target)).click();
        run(*session, input, camera, 1);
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

TEST_CASE("Evo's toolbar holds SETTINGS, ?, STATS and CINEMA, DEBUG between ? and STATS in debug mode only "
          "(#939, #1200)") {
    for (const Vec2 viewport : {Vec2{640, 480}, Vec2{1280, 800}}) {
        INFO(viewport.x);
        auto session =
            session_of(evo::Configuration::meadow_with_camps, std::make_shared<kinetra_lab::GuideMemory>());
        auto &application = session->application();
        auto camera = window(viewport);
        SyntheticInput input;
        input.move_to({viewport.x / 2, viewport.y / 2});
        run(*session, input, camera);
        const std::vector<std::string> two{"evo.settings.settings_button", "evo.hud.help", "evo.hud.stats",
                                           "evo.hud.cinema"},
            three{"evo.settings.settings_button", "evo.hud.help", "evo.settings.debug_button",
                  "evo.hud.stats", "evo.hud.cinema"};
        {
            INFO("Evo starts without debug mode: SETTINGS, ?, STATS and CINEMA");
            REQUIRE_FALSE(application.debug);
            check_toolbar(*session, two, toolbar_right);
        }
        application.debug = true;
        run(*session, input, camera, 1);
        {
            INFO("debug mode on: DEBUG between ? and STATS, all above the hand");
            check_toolbar(*session, three, toolbar_right);
            CHECK(unexplained(*session) == 0);
        }
    }
}

TEST_CASE("one line shows its founder by the seed's name in its first frame, and its chronicle on the "
          "statistics sheet in debug mode (#1050, #1200, #1071)") {
    auto session =
        evo::create_session(1, evo::graduate_founders(evo::stored_schools()), evo::one_line_settings(),
                            std::make_shared<kinetra_lab::GuideMemory>(), std::nullopt);
    auto &application = session->application();
    auto camera = window();
    SyntheticInput input;
    input.move_to(rest);
    run(*session, input, camera, 1);
    REQUIRE(application.selected());
    CHECK(application.name_of(application.selected()->id) == "YARA");
    CHECK(shows(*session, "evo.object.name"));
    CHECK(shows(*session, "evo.line.ring", true));
    REQUIRE(
        run_until(*session, input, camera, [&] { return !application.world().chronicle().empty(); }, 7200));
    run(*session, input, camera, 1);
    CHECK_FALSE(shows(*session, "evo.hud.chronicle"));
    application.statistics = true;
    run(*session, input, camera, 1);
    CHECK_FALSE(shows(*session, "evo.hud.chronicle"));
    application.debug = application.map_folded = true;
    run(*session, input, camera, 1);
    CHECK(shows(*session, "evo.hud.chronicle"));
}

namespace {
void check_founder_clicked(kinetra::MouseButton button, bool chooses) {
    auto session = evo::create_session(
        1, evo::graduate_founders(evo::stored_schools()), evo::regions_settings(evo::Region::meadow),
        std::make_shared<kinetra_lab::GuideMemory>(), evo::stored_open_world_hunter());
    auto &application = session->application();
    auto camera = window();
    SyntheticInput input;
    input.move_to(rest);
    run(*session, input, camera, 1);
    REQUIRE(application.selected());
    REQUIRE(application.selected_name() == "YARA");
    const auto founder = application.selected()->id;
    input.move_to(camera.world_to_screen(application.drawn(*application.selected()).position)).click(button);
    run(*session, input, camera, 1);
    REQUIRE(hand_open(*session));
    CHECK((application.chosen() != nullptr) == chooses);
    while (application.selected() && application.selected()->id == founder &&
           application.world().seconds() < 120)
        application.advance(1, {}, camera);
    REQUIRE(application.selected());
    CHECK(application.selected()->id != founder);
    CHECK(application.chosen() == nullptr);
    while (application.world().seconds() < 120)
        application.advance(1, {}, camera);
    REQUIRE(application.selected());
    CHECK(application.selected_name() == "MIRA");
    CHECK(application.camera_locked());
    CHECK(camera.position == application.drawn(*application.selected()).position);
    run(*session, input, camera, 1);
    CHECK_FALSE(hand_open(*session));
}
}

TEST_CASE("a left click on YARA in the launcher's ONE LINE opens her menu and chooses her, and after two "
          "minutes the camera is with MIRA (#1885)") {
    check_founder_clicked(kinetra::MouseButton::left, true);
}

TEST_CASE("a right click on YARA in the launcher's ONE LINE opens her menu and chooses nobody, and after two "
          "minutes the camera is with MIRA (#1885)") {
    check_founder_clicked(kinetra::MouseButton::right, false);
}

TEST_CASE("a player who clicks YARA, drops FOOD from her menu and closes it with a click beside it keeps the "
          "camera passing on (#1885)") {
    auto session = evo::create_session(
        1, evo::graduate_founders(evo::stored_schools()), evo::regions_settings(evo::Region::meadow),
        std::make_shared<kinetra_lab::GuideMemory>(), evo::stored_open_world_hunter());
    auto &application = session->application();
    auto camera = window();
    SyntheticInput input;
    input.move_to(rest);
    run(*session, input, camera, 1);
    REQUIRE(application.selected());
    const auto founder = application.selected()->id;
    input.move_to(camera.world_to_screen(application.drawn(*application.selected()).position)).click();
    run(*session, input, camera, 1);
    REQUIRE(hand_open(*session));
    press_line(*session, input, camera, "evo.hand.food");
    CHECK(application.world().tally().scattered > 0);
    REQUIRE(hand_open(*session));
    input.move_to(rest).click();
    run(*session, input, camera, 1);
    CHECK_FALSE(hand_open(*session));
    REQUIRE(application.chosen());
    REQUIRE(application.chosen()->id == founder);
    while (application.selected() && application.selected()->id == founder &&
           application.world().seconds() < 120)
        application.advance(1, {}, camera);
    REQUIRE(application.selected());
    CHECK(application.selected()->id != founder);
    CHECK(application.following_line());
    CHECK(application.camera_locked());
}

TEST_CASE("one line explains its first child's mark, and LAB opens the panel of whom it shows"
          " (#1202)") {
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
    CHECK_FALSE(shows(*session, "evo.lab.panel"));
    const auto *ada = application.selected();
    REQUIRE(ada);
    input.move_to(camera.world_to_screen(application.drawn(*ada).position)).click();
    run(*session, input, camera, 2);
    CHECK_FALSE(application.following_line());
    CHECK_FALSE_MESSAGE(shows(*session, "evo.lab.panel"), "in PLAY a click only follows");
    CHECK(unexplained(*session) == 0);
    application.set_view(evo::View::lab);
    run(*session, input, camera, 1);
    CHECK(shows(*session, "evo.lab.panel"));
    CHECK_FALSE(shows(*session, "evo.brain.panel"));
    CHECK(unexplained(*session) == 0);
}

TEST_CASE("on a phone one finger does three things: a hold opens the hand's menu, a drag pans, a tap selects "
          "and opens it too (#694, #1053)") {
    auto session = session_of(evo::Configuration::open_world, std::make_shared<kinetra_lab::GuideMemory>());
    auto &application = session->application();
    application.time().set_paused(true);
    auto camera = window({390, 844});
    SyntheticInput input;
    const Vec2 meadow{195, 330};
    wake_touch(*session, input, camera, meadow);
    application.clear_selection();
    const auto &camps = application.world().camps();
    const auto quiet = std::ranges::find_if(
        camps, [&](const evo::Camp &camp) { return !application.creature_near(camp.center); });
    REQUIRE(quiet != camps.end());
    camera.position += quiet->center - camera.screen_to_world(meadow);
    run(*session, input, camera);
    constexpr int hold_frames = 30, short_frames = 12;
    const auto gifts = [&] {
        return application.world().tally().hand_wood /
               static_cast<std::uint64_t>(application.world().settings().hand_wood);
    };
    const auto creature_on_screen = [&] {
        const auto on_screen_ui = [&](Vec2 at) {
            return std::ranges::any_of(session->explained().entries(), [&](const auto &entry) {
                return !entry.world && kinetra::ui::inset(entry.rect, -8.f).contains(at);
            });
        };
        for (const auto &creature : application.world().creatures()) {
            const auto at = camera.world_to_screen(application.drawn(creature).position);
            if (at.x > 30 && at.x < 360 && at.y > 60 && at.y < 800 && !on_screen_ui(at))
                return std::optional{std::pair{creature.id, at}};
        }
        return std::optional<std::pair<std::uint32_t, Vec2>>{};
    };

    SUBCASE(
        "held still for 0.4 s the finger opens the menu of the camp there, whose line gives it wood once") {
        input.touch_down(3, meadow);
        run(*session, input, camera, short_frames);
        CHECK_FALSE_MESSAGE(hand_open(*session), "a finger down for 0.2 s opens nothing yet");
        run(*session, input, camera, hold_frames);
        CHECK(hand_open(*session));
        run(*session, input, camera, hold_frames);
        input.touch_up(3);
        run(*session, input, camera, 2);
        REQUIRE(hand_open(*session));
        CHECK_MESSAGE(gifts() == 0, "the hold itself gives nothing");
        press_line(*session, input, camera, "evo.hand.wood");
        CHECK_MESSAGE(gifts() == 0, "the first tap on a line shows what it will do");
        press_line(*session, input, camera, "evo.hand.wood");
        CHECK(gifts() == 1);
        CHECK_MESSAGE(hand_open(*session), "with a charge left the menu stays");
    }
    SUBCASE("a hold over a creature opens its menu, and its lift selects nothing") {
        const auto target = creature_on_screen();
        REQUIRE(target.has_value());
        input.touch_down(3, target->second);
        run(*session, input, camera, hold_frames);
        CHECK(hand_open(*session));
        CHECK_FALSE(rect_of(*session, "evo.hand.wood").has_value());
        const auto cues = session->sounds().size();
        input.touch_up(3);
        run(*session, input, camera, 2);
        CHECK_MESSAGE(!application.selected(), "the lift of a hold is no tap: it selects nothing");
        CHECK_MESSAGE(session->sounds().size() == cues,
                      "the lift of a hold is a press on the world: no click");
        press_line(*session, input, camera, "evo.hand.food");
        CHECK(application.world().tally().scattered > 0);
        CHECK_FALSE(application.selected());
    }
    SUBCASE("a quick tap selects the creature under it, opens its menu and places nothing") {
        const auto target = creature_on_screen();
        REQUIRE(target.has_value());
        input.touch_down(3, target->second);
        run(*session, input, camera, short_frames);
        input.touch_up(3);
        run(*session, input, camera, 2);
        REQUIRE(application.selected());
        CHECK(application.selected()->id == target->first);
        CHECK(hand_open(*session));
        CHECK(gifts() == 0);
    }
    SUBCASE("a drag moves the camera with the finger, opens nothing and selects nothing") {
        run(*session, input, camera, 2);
        const auto start = camera.position;
        const float units = 100 / camera.pixels_per_unit;
        input.touch_down(3, meadow);
        run(*session, input, camera, 1);
        for (int step = 1; step <= 10; ++step) {
            input.touch_move(3, meadow + Vec2{10.f * static_cast<float>(step), 0});
            run(*session, input, camera, 1);
        }
        run(*session, input, camera, hold_frames);
        input.touch_up(3);
        run(*session, input, camera, 2);
        CHECK(camera.position.x == doctest::Approx(start.x - 0.9f * units).epsilon(0.01));
        CHECK(camera.position.y == doctest::Approx(start.y).epsilon(0.01));
        CHECK_FALSE(hand_open(*session));
        CHECK_FALSE(application.selected());
    }
    SUBCASE("a finger that held and opened the menu then moves pans nothing") {
        input.touch_down(3, meadow);
        run(*session, input, camera, hold_frames);
        REQUIRE(hand_open(*session));
        const auto start = camera.position;
        input.touch_move(3, meadow + Vec2{80, 0});
        run(*session, input, camera, 2);
        input.touch_up(3);
        run(*session, input, camera, 2);
        CHECK(camera.position.x == start.x);
    }
    SUBCASE(
        "a hold on the top bar opens nothing, and a slow tap on the open menu's line uses it like a tap") {
        hold(*session, input, camera, 4, {200, 10});
        CHECK_FALSE(hand_open(*session));
        hold(*session, input, camera, 5, meadow);
        const auto menu = rect_of(*session, "evo.hand.menu");
        const auto food = rect_of(*session, "evo.hand.food");
        REQUIRE(menu.has_value());
        REQUIRE(food.has_value());
        input.touch_down(6, food->center());
        run(*session, input, camera, hold_frames);
        CHECK(application.world().tally().scattered == 0);
        input.touch_up(6);
        run(*session, input, camera, 2);
        CHECK(rect_of(*session, "evo.hand.menu") == menu);
        CHECK(application.world().tally().scattered > 0);
    }
    SUBCASE("a right drag of the mouse pans nothing: the right button opens the menu") {
        const auto start = camera.position;
        input.move_to(meadow).press_button(kinetra::MouseButton::right);
        run(*session, input, camera, 1);
        input.move_to(meadow + Vec2{80, 0});
        run(*session, input, camera, 2);
        input.release_button(kinetra::MouseButton::right);
        run(*session, input, camera, 1);
        CHECK(camera.position.x == start.x);
        CHECK(hand_open(*session));
        CHECK(gifts() == 0);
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
    const auto tap = [&](Vec2 at) {
        input.touch_down(9, at);
        run(*session, input, camera, 1);
        input.touch_up(9);
        run(*session, input, camera, 2);
    };
    wake_touch(*session, input, camera, meadow);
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
        REQUIRE_FALSE(hand_open(*session));
        hold(*session, input, camera, 9, open->map.center());
        CHECK_MESSAGE(hand_open(*session), "the folded map gives its place back to the world");
        input.touch_tap(11, open->map.center());
        run(*session, input, camera, 2);
        REQUIRE_FALSE(hand_open(*session));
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
        tap(legend->corner + Vec2{legend->size.x / 2, 6});
        CHECK_FALSE(application.legend_open);
        CHECK(application.selected() == selected);
    }
    SUBCASE("SETTINGS, DEBUG MODE, DEBUG, then RUNNING pauses and SINGLE TICK steps") {
        kinetra::Accessibility accessibility;
        kinetra::SoundSettings sound;
        kinetra::ViewSettings view;
        const auto data = kinetra_lab::data_rows_of(guide);
        const auto mirror =
            evo::make_settings(application, accessibility, sound, data, kinetra::view_row(view));
        const auto settings = rect_of(*session, "evo.settings.settings_button");
        REQUIRE(settings.has_value());
        tap(settings->center());
        REQUIRE(rect_of(*session, "evo.settings.resume").has_value());
        tap(mirror.row_point(camera.viewport, kinetra_lab::settings_row("DEBUG MODE", data.size(), true)));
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
struct PhoneHand {
    std::unique_ptr<evo::Session> session =
        session_of(evo::Configuration::open_world, std::make_shared<kinetra_lab::GuideMemory>());
    evo::Application &application = session->application();
    kinetra::Camera2D camera = window({390, 844});
    SyntheticInput input;
    static constexpr Vec2 meadow{195, 330};
    static constexpr int hold_frames = 30;

    PhoneHand() {
        application.time().set_paused(true);
        wake_touch(*session, input, camera, meadow);
        application.clear_selection();
    }
    std::uint64_t scattered() const { return application.world().tally().scattered; }
    std::optional<kinetra::ui::Rect> menu() const { return rect_of(*session, "evo.hand.menu"); }
    void frames(int count) { run(*session, input, camera, count); }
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
}

TEST_CASE("on a phone a drag that starts on the map, the top row or the brain panel moves no camera "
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
    SUBCASE("the top row") {
        still({200, 10});
    }
    SUBCASE("the brain panel") {
        const auto &creature = application.world().creatures().front();
        application.debug = true;
        application.follow(creature.id);
        phone.frames(2);
        REQUIRE(application.chosen());
        const auto panel = evo::brain_panel(phone.camera.viewport);
        still((panel.bounds.min + panel.bounds.max) * 0.5f);
        CHECK(application.chosen());
    }
}

TEST_CASE(
    "on a phone two fingers that rest one after the other each open the menu at their own place, and the "
    "first, still down, opens nothing more and pans nothing (#694, #1053)") {
    PhoneHand phone;
    constexpr Vec2 second{120, 520};
    phone.input.touch_down(3, PhoneHand::meadow);
    phone.frames(PhoneHand::hold_frames);
    const auto first = phone.menu();
    REQUIRE_MESSAGE(first.has_value(), "the first finger's hold opens the menu");
    phone.input.touch_down(4, second);
    phone.frames(PhoneHand::hold_frames);
    const auto both = phone.menu();
    REQUIRE(both.has_value());
    REQUIRE_MESSAGE(*both != *first, "the second finger's hold opens it at its own place");
    SUBCASE("the first finger rests on") {
        phone.frames(2 * PhoneHand::hold_frames);
        CHECK_MESSAGE(phone.menu() == both, "each finger opens it once");
    }
    SUBCASE("the first finger moves") {
        const auto start = phone.camera.position;
        for (int step = 1; step <= 6; ++step) {
            phone.input.touch_move(3, PhoneHand::meadow + Vec2{10, 10} * static_cast<float>(step));
            phone.frames(1);
        }
        CHECK(phone.camera.position.x == start.x);
        CHECK(phone.camera.position.y == start.y);
        CHECK(phone.menu() == both);
    }
    phone.input.touch_up(3);
    phone.input.touch_up(4);
    phone.frames(2);
    CHECK(phone.menu() == both);
    CHECK_FALSE(phone.application.chosen());
}

TEST_CASE("on a phone a hold opens no menu after a pinch, after a focus loss or in explain mode (#1053)") {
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
        CHECK_FALSE(phone.menu().has_value());
        CHECK_FALSE(phone.application.selected());
    }
    SUBCASE("a focus loss ends the hold: the next touch starts its 0.4 s anew") {
        input.touch_down(3, PhoneHand::meadow);
        phone.frames(18);
        input.lose_focus();
        phone.frames(1);
        input.touch_down(4, PhoneHand::meadow);
        phone.frames(12);
        CHECK_MESSAGE(!phone.menu().has_value(), "0.3 s, then 0.2 s, are no hold");
        phone.frames(PhoneHand::hold_frames);
        CHECK(phone.menu().has_value());
    }
    SUBCASE("in explain mode a hold explains and opens nothing") {
        input.touch_tap(9, help_button);
        phone.frames(2);
        input.touch_down(3, PhoneHand::meadow);
        phone.frames(PhoneHand::hold_frames);
        input.touch_up(3);
        phone.frames(2);
        CHECK_FALSE(phone.menu().has_value());
    }
}

namespace {
struct PhoneScreen {
    std::unique_ptr<evo::Session> session;
    kinetra::Camera2D camera;
    SyntheticInput input;
    PhoneScreen(evo::Configuration configuration, Vec2 viewport)
        : session(session_of(configuration, std::make_shared<kinetra_lab::GuideMemory>())),
          camera(window(viewport)) {
        session->application().time().set_paused(true);
        wake_touch(*session, input, camera, {viewport.x / 2, viewport.y / 3});
        session->application().clear_selection();
        run(*session, input, camera);
    }
    evo::Application &application() { return session->application(); }
};

bool inside(const kinetra::ui::Rect &inner, const kinetra::ui::Rect &outer) {
    constexpr float slack = 0.5f;
    return inner.left() >= outer.left() - slack && inner.right() <= outer.right() + slack &&
           inner.top() >= outer.top() - slack && inner.bottom() <= outer.bottom() + slack;
}
}

TEST_CASE("on a phone the top rows hold SETTINGS, ?, STATS, CINEMA and the title inside the window, the "
          "map takes at most half the width, and STATS opens the statistics as a "
          "sheet from the bottom that its close button or STATS closes (#1200)") {
    for (const Vec2 viewport : {Vec2{390, 844}, Vec2{844, 390}}) {
        INFO(viewport.x);
        auto session =
            session_of(evo::Configuration::open_world, std::make_shared<kinetra_lab::GuideMemory>());
        auto &application = session->application();
        application.time().set_paused(true);
        auto camera = window(viewport);
        SyntheticInput input;
        wake_touch(*session, input, camera, viewport / 2);
        application.clear_selection();
        run(*session, input, camera);
        REQUIRE(session->device() == kinetra::Device::touch);
        CHECK(unexplained(*session) == 0);

        const auto help = rect_of(*session, "evo.hud.help");
        const auto stats = rect_of(*session, "evo.hud.stats");
        REQUIRE(help.has_value());
        REQUIRE(stats.has_value());
        CHECK(stats->left() >= help->right());
        CHECK(stats->bottom() <= kinetra::SettingsOverlay::toolbar_height);
        const auto title = rect_of(*session, evo::configuration_card(evo::Configuration::open_world));
        REQUIRE(title.has_value());
        CHECK(title->right() <= viewport.x);
        CHECK(title->left() >= stats->right());
        const auto cinema = rect_of(*session, "evo.hud.cinema");
        const auto lab = rect_of(*session, "evo.lab.play");
        REQUIRE(cinema.has_value());
        REQUIRE(lab.has_value());
        CHECK(cinema->left() >= stats->right());
        CHECK(cinema->right() <= lab->left());
        const bool upright = viewport.y > viewport.x;
        CHECK_MESSAGE(title->bottom() <= kinetra::SettingsOverlay::toolbar_height * (upright ? 2 : 1),
                      "beside CINEMA an upright phone has no room for the title, so it gets the second row");
        CHECK_FALSE(overlap(*title, *cinema));

        const auto map = evo::map_layout(application, evo::theme(), viewport);
        REQUIRE(map.has_value());
        CHECK(title->bottom() <= map->bounds.top());
        CHECK(map->bounds.right() <= viewport.x / 2);

        INFO("the play screen shows no statistics until STATS opens them");
        REQUIRE_FALSE(application.statistics);
        for (const std::string_view card : {"evo.hud.statistics", "evo.hud.time", "evo.hud.generation",
                                            "evo.hud.camps", "evo.hud.statistics_close"})
            CHECK_FALSE(rect_of(*session, card).has_value());

        input.touch_tap(2, stats->center());
        run(*session, input, camera);
        REQUIRE(application.statistics);
        const auto sheet = rect_of(*session, "evo.hud.statistics");
        REQUIRE(sheet.has_value());
        CHECK(sheet->left() == doctest::Approx(0));
        CHECK(sheet->right() == doctest::Approx(viewport.x));
        CHECK(sheet->bottom() == doctest::Approx(viewport.y));
        CHECK(sheet->top() >= map->bounds.bottom());
        CHECK(sheet->top() <= viewport.y * (1 - evo::statistics_sheet_share) + 0.5f);
        for (const std::string_view card : {"evo.hud.lives", "evo.hud.history", "evo.hud.camps"}) {
            INFO(card);
            const auto row = rect_of(*session, card);
            REQUIRE(row.has_value());
            CHECK(row->size.y + 0.01f >= kinetra::ui::text_height(evo::theme(), kinetra::ui::TextRole::body) *
                                             evo::statistics_smallest_scale);
            CHECK(inside(*row, *sheet));
        }
        CHECK_MESSAGE(rect_of(*session, "evo.hud.lives")->top() < rect_of(*session, "evo.hud.camps")->top(),
                      "the sheet starts with the lives, as the sketch does");

        const auto close = rect_of(*session, "evo.hud.statistics_close");
        REQUIRE(close.has_value());
        CHECK(inside(*close, *sheet));
        input.touch_tap(3, close->center());
        run(*session, input, camera);
        CHECK_FALSE(application.statistics);
        CHECK_FALSE(rect_of(*session, "evo.hud.statistics").has_value());

        input.touch_tap(4, stats->center());
        run(*session, input, camera);
        CHECK(application.statistics);
        input.touch_tap(5, stats->center());
        run(*session, input, camera);
        CHECK_FALSE(application.statistics);

        input.touch_tap(6, {stats->right() + 60, stats->center().y});
        run(*session, input, camera);
        CHECK_FALSE(hand_open(*session));
    }
}

TEST_CASE("Evo's desktop opens the same sheet by STATS: the lives, the curve and the generation sit on it, "
          "and nothing of them on the play screen (#1200)") {
    for (const Vec2 viewport : {Vec2{1280, 800}, Vec2{640, 480}}) {
        INFO(viewport.x);
        auto session =
            session_of(evo::Configuration::meadow_with_camps, std::make_shared<kinetra_lab::GuideMemory>());
        auto &application = session->application();
        auto camera = window(viewport);
        SyntheticInput input;
        input.move_to(viewport / 2);
        run(*session, input, camera);
        REQUIRE_FALSE(application.statistics);
        for (const std::string_view card : {"evo.hud.statistics", "evo.hud.census", "evo.hud.history",
                                            "evo.hud.time", "evo.hud.generation", "evo.hud.chronicle"})
            CHECK_FALSE(rect_of(*session, card).has_value());
        const auto stats = rect_of(*session, "evo.hud.stats");
        REQUIRE(stats.has_value());
        input.move_to(stats->center()).click();
        run(*session, input, camera);
        REQUIRE(application.statistics);
        const auto sheet = rect_of(*session, "evo.hud.statistics");
        REQUIRE(sheet.has_value());
        CHECK(sheet->left() == doctest::Approx(0));
        CHECK(sheet->right() == doctest::Approx(viewport.x));
        CHECK(sheet->bottom() == doctest::Approx(viewport.y));
        CHECK(sheet->top() > kinetra::SettingsOverlay::toolbar_height);
        for (const std::string_view card : {"evo.hud.lives", "evo.hud.history", "evo.hud.generation"}) {
            INFO(card);
            const auto panel = rect_of(*session, card);
            REQUIRE(panel.has_value());
            CHECK(inside(*panel, *sheet));
        }
        CHECK(unexplained(*session) == 0);
        const auto close = rect_of(*session, "evo.hud.statistics_close");
        REQUIRE(close.has_value());
        input.move_to(close->center()).click();
        run(*session, input, camera);
        CHECK_FALSE(application.statistics);
        CHECK(application.selected() == nullptr);
    }
}

namespace {
evo::HandControls touched_controls(Vec2 viewport) {
    auto controls = evo::touch_controls();
    kinetra::Actions<evo::PlayAction> touched;
    touched.device = kinetra::Device::touch;
    touched.read = true;
    controls.read(SyntheticInput{}.next_frame(), evo::bindings(), touched, viewport);
    return controls;
}

evo::StatisticsSheet sheet_of(const evo::Application &application, Vec2 viewport, bool phone = false) {
    const auto controls = touched_controls(viewport);
    auto sheet = evo::statistics_sheet(application, viewport, phone ? &controls : nullptr, evo::theme());
    REQUIRE(sheet.has_value());
    return std::move(*sheet);
}

evo::StatisticsStrip debug_strip(const evo::Application &application, Vec2 viewport, bool phone = false) {
    auto sheet = sheet_of(application, viewport, phone);
    REQUIRE(sheet.strip.has_value());
    return std::move(*sheet.strip);
}
}

TEST_CASE("Evo's touch statistics keep their start when a line grows (#1156)") {
    for (const Vec2 viewport : {Vec2{390, 844}, Vec2{844, 390}}) {
        CAPTURE(viewport.x);
        PhoneScreen phone(evo::Configuration::open_world, viewport);
        phone.application().statistics = phone.application().debug = true;
        phone.application().time().set_paused(false);
        const auto narrow = debug_strip(phone.application(), viewport, true);
        phone.application().time().set_paused(true);
        const auto wide = debug_strip(phone.application(), viewport, true);
        REQUIRE_FALSE(narrow.rows.empty());
        REQUIRE_FALSE(wide.rows.empty());
        CHECK(wide.layout.panel.left() == narrow.layout.panel.left());
    }
}

TEST_CASE("on the common phone sizes the statistics sheet stays on screen, below the top row, across the "
          "width and at the bottom, holds its rows, and keeps the map clear in portrait (#1200)") {
    for (const Vec2 viewport :
         {Vec2{360, 640}, Vec2{640, 360}, Vec2{412, 915}, Vec2{915, 412}, Vec2{390, 844}, Vec2{844, 390},
          Vec2{375, 667}, Vec2{667, 375}, Vec2{568, 320}, Vec2{320, 568}, Vec2{740, 360}}) {
        INFO(viewport.x);
        INFO(viewport.y);
        PhoneScreen phone(evo::Configuration::open_world, viewport);
        REQUIRE(phone.session->device() == kinetra::Device::touch);
        phone.application().statistics = true;
        run(*phone.session, phone.input, phone.camera);
        CHECK(unexplained(*phone.session) == 0);
        const auto sheet = rect_of(*phone.session, "evo.hud.statistics");
        REQUIRE(sheet.has_value());
        CHECK(sheet->left() == doctest::Approx(0));
        CHECK(sheet->right() == doctest::Approx(viewport.x));
        CHECK(sheet->top() >= kinetra::SettingsOverlay::toolbar_height);
        CHECK(sheet->bottom() == doctest::Approx(viewport.y));
        CHECK(count_shown(*phone.session, "evo.hud.time") > 0);
        CHECK(count_shown(*phone.session, "evo.hud.generation") > 0);
        if (viewport.y > viewport.x)
            if (const auto map = evo::map_layout(phone.application(), evo::theme(), viewport))
                CHECK(sheet->top() >= map->bounds.bottom());
        for (const auto &entry : phone.session->explained().entries()) {
            const std::string_view card = entry.card;
            if (entry.world || card == "evo.hud.statistics" || !card.starts_with("evo.hud.") ||
                !overlap(entry.rect, *sheet))
                continue;
            const bool own = card != "evo.hud.next_group" && card != "evo.hud.help" &&
                             card != "evo.hud.move_stick" && !card.starts_with("evo.hud.map");
            if (own)
                CHECK_MESSAGE(inside(entry.rect, *sheet), entry.card);
        }
    }
}

TEST_CASE(
    "on a phone the sheet covers the world: a hold or a tap on its body opens no menu, places nothing and "
    "leaves it open (#694, #1200)") {
    PhoneScreen phone(evo::Configuration::open_world, {390, 844});
    auto &application = phone.application();
    application.statistics = true;
    run(*phone.session, phone.input, phone.camera);
    const auto sheet = rect_of(*phone.session, "evo.hud.statistics");
    const auto close = rect_of(*phone.session, "evo.hud.statistics_close");
    REQUIRE(sheet.has_value());
    REQUIRE(close.has_value());
    const auto scattered = application.world().tally().scattered;
    for (const Vec2 body : {Vec2{sheet->left() + 12, sheet->bottom() - 6}, sheet->center()}) {
        INFO(body.x);
        REQUIRE_FALSE(close->contains(body));
        hold(*phone.session, phone.input, phone.camera, 7, body);
        CHECK_FALSE(hand_open(*phone.session));
        CHECK(application.world().tally().scattered == scattered);
        CHECK(application.statistics);
        phone.input.touch_tap(8, body);
        run(*phone.session, phone.input, phone.camera);
        CHECK(application.statistics);
        CHECK(application.selected() == nullptr);
        CHECK_FALSE(hand_open(*phone.session));
    }
}

TEST_CASE("with the statistics closed a phone shows no sheet and no close button, and STATS stays (#1200)") {
    PhoneScreen phone(evo::Configuration::open_world, {390, 844});
    phone.application().statistics = false;
    run(*phone.session, phone.input, phone.camera);
    CHECK_FALSE(rect_of(*phone.session, "evo.hud.statistics").has_value());
    CHECK_FALSE(rect_of(*phone.session, "evo.hud.statistics_close").has_value());
    CHECK(rect_of(*phone.session, "evo.hud.stats").has_value());
    CHECK_FALSE(evo::statistics_sheet(phone.application(), phone.camera.viewport, nullptr).has_value());
}

TEST_CASE(
    "in debug mode Evo's counts stand on the calm strip, clear of the picture and the panels beside it, "
    "on a phone and on a desktop (#1237, #1071)") {
    for (const auto world : {evo::Configuration::open_world, evo::Configuration::one_line})
        for (const Vec2 viewport : {Vec2{390, 844}, Vec2{1280, 800}, Vec2{1920, 1080}, Vec2{640, 480}}) {
            CAPTURE(viewport.x);
            const bool phone = viewport.x < viewport.y;
            PhoneScreen screen(world, viewport);
            if (!phone)
                screen.input.move_to({viewport.x / 2, viewport.y / 2});
            screen.application().statistics = screen.application().debug = true;
            run(*screen.session, screen.input, screen.camera);
            REQUIRE((screen.session->device() == kinetra::Device::touch) == phone);
            const auto sheet = sheet_of(screen.application(), viewport, phone);
            REQUIRE(sheet.strip.has_value());
            const auto &strip = *sheet.strip;
            CHECK(strip.scale >= evo::statistics_smallest_scale);
            CHECK(inside(strip.layout.panel, sheet.bounds));
            CHECK_FALSE(overlap(strip.layout.panel, sheet.close));
            for (const std::string_view card :
                 {"evo.hud.census", "evo.hud.chronicle", "evo.hud.lives", "evo.hud.flows"})
                if (const auto other = rect_of(*screen.session, card)) {
                    INFO(card);
                    CHECK_FALSE(overlap(strip.layout.panel, *other));
                }
            CHECK(strip.layout.panel.left() == doctest::Approx(sheet.picture.bounds.left()));
            CHECK(strip.layout.panel.bottom() <= sheet.picture.bounds.top());
            for (const auto &row : strip.rows)
                for (const auto &item : row) {
                    INFO(item.name);
                    CHECK((item.name.empty() || item.name == "UPS" ||
                           std::ranges::count_if(item.name,
                                                 [](unsigned char c) { return std::isupper(c) != 0; }) == 1));
                }
        }
}

TEST_CASE("Evo's UPS meter shows the reached rate against the set rate, and slow motion lowers the set rate "
          "(#1237)") {
    PhoneScreen screen(evo::Configuration::meadow, {1280, 800});
    auto &application = screen.application();
    application.statistics = application.debug = true;
    const auto ups = [&] {
        const auto strip = debug_strip(application, {1280, 800});
        const auto &item = strip.rows.front()[1];
        REQUIRE(item.name == "UPS");
        REQUIRE(item.meter.has_value());
        return item;
    };
    const auto play = [&] {
        for (int frame = 0; frame < 120; ++frame)
            application.advance(1. / 60, {}, screen.camera);
    };
    application.time().set_paused(true);
    play();
    CHECK(ups().value == "0 / 60");
    CHECK(*ups().meter == 0);
    application.time().set_paused(false);
    play();
    CHECK(ups().value == "60 / 60");
    CHECK(*ups().meter == doctest::Approx(1).epsilon(0.05));
    application.time().slower();
    play();
    CHECK(ups().value.ends_with(" / 30"));
    CHECK(*ups().meter == doctest::Approx(1).epsilon(0.1));
    application.time().faster();
    application.ups = 600;
    application.tick_limit = 5;
    play();
    CHECK(ups().value == "300 / 600");
    CHECK(*ups().meter == doctest::Approx(0.5).epsilon(0.05));
}

namespace {
evo::World counted(const evo::World &world, const evo::WorldSettings &settings, std::uint64_t unit,
                   bool by_hand = true) {
    evo::World source = world;
    REQUIRE((source.drought_ticks() > 0 || source.start_drought()));
    std::ostringstream out;
    source.store(out);
    std::istringstream in(out.str());
    std::string edited, line;
    bool tallied = false, handled = false;
    while (std::getline(in, line)) {
        auto words = words_of(line);
        if (!words.empty() && words[0] == "tally") {
            REQUIRE(words.size() == 30);
            for (std::size_t count = 1; count < words.size(); ++count)
                words[count] = std::to_string(unit + count);
            words[15] = std::to_string(2 * unit + 100);
            if (!by_hand)
                words[28] = words[29] = "0";
            line = line_of(words);
            tallied = true;
        } else if (!words.empty() && words[0] == "hand") {
            line = by_hand ? "hand stones " + std::to_string(unit + 41) + " wood " +
                                 std::to_string(unit + 42) + " droughts " + std::to_string(unit + 43) +
                                 " hunters " + std::to_string(unit + 44)
                           : "hand";
            handled = true;
        }
        edited += line + "\n";
    }
    REQUIRE(tallied);
    REQUIRE(handled);
    std::istringstream stored(edited);
    return evo::World::restored(stored, settings);
}

using Shown = std::vector<std::pair<std::string, std::string>>;

Shown shown_under(const evo::StatisticsStrip &strip, std::string_view card) {
    Shown shown;
    REQUIRE(strip.rows.size() == strip.cards.size());
    for (std::size_t row = 0; row < strip.rows.size(); ++row) {
        REQUIRE(strip.rows[row].size() == strip.cards[row].size());
        for (std::size_t item = 0; item < strip.rows[row].size(); ++item)
            if (strip.cards[row][item] == card)
                shown.emplace_back(strip.rows[row][item].name, strip.rows[row][item].value);
    }
    return shown;
}

std::string decimals(double value, int places) {
    char text[32];
    std::snprintf(text, sizeof text, "%.*f", places, value);
    return text;
}
}

namespace {
void check_picture(const evo::StatisticsSheet &sheet) {
    const auto &picture = sheet.picture;
    CHECK(inside(picture.bounds, sheet.bounds));
    std::vector<std::pair<std::string, kinetra::ui::Rect>> drawn;
    for (const auto &text : picture.texts)
        drawn.emplace_back(text.words, text.rect);
    for (const auto &icon : picture.icons)
        drawn.emplace_back("icon", icon.icon);
    if (picture.curve)
        drawn.emplace_back("curve", picture.curve->bounds);
    for (std::size_t one = 0; one < drawn.size(); ++one) {
        CAPTURE(drawn[one].first);
        CHECK(inside(drawn[one].second, picture.bounds));
        CHECK_FALSE(overlap(drawn[one].second, sheet.close));
        for (std::size_t two = one + 1; two < drawn.size(); ++two) {
            CAPTURE(drawn[two].first);
            CHECK_FALSE(overlap(drawn[one].second, drawn[two].second));
        }
    }
    for (std::size_t part = 0; part < picture.parts.size(); ++part) {
        const auto &shown = picture.parts[part];
        CHECK(shown.count > 0);
        CHECK(shown.bar.size.x > 0);
        CHECK(inside(shown.bar, picture.band));
        CHECK(shown.label.size.x > 0);
        CHECK(inside(shown.label, shown.inside ? shown.bar : picture.bounds));
        if (!shown.inside)
            CHECK_FALSE(overlap(shown.label, picture.band));
        if (part > 0)
            CHECK(shown.bar.left() >= picture.parts[part - 1].bar.right());
    }
    for (const auto &ring : picture.rings) {
        const float reach = ring.radius + ring.width / 2;
        CHECK(inside({ring.center - Vec2{reach, reach}, {2 * reach, 2 * reach}}, picture.bounds));
        CHECK(ring.share >= 0);
        CHECK(ring.share <= 1);
    }
    if (picture.curve)
        for (const auto &line : {picture.curve->living, picture.curve->hunters})
            for (const auto point : line)
                CHECK(inside({point, {}}, picture.curve->bounds));
    const auto cards = evo::evo_cards();
    for (const auto &[rect, card] : picture.cards) {
        CAPTURE(card);
        CHECK(cards.contains(card));
        CHECK(inside(rect, picture.bounds));
    }
}

bool says(const evo::StatisticsPicture &picture, std::string_view words) {
    return std::ranges::any_of(picture.texts, [&](const auto &text) { return text.words == words; });
}

Shown parts_of(const evo::StatisticsPicture &picture) {
    constexpr std::array<std::string_view, 4> names{"Starved", "Old age", "Caught", "Alive"};
    Shown shown;
    for (const auto &part : picture.parts)
        shown.emplace_back(names[static_cast<std::size_t>(part.end)], std::to_string(part.count));
    return shown;
}

std::vector<std::string> icons_of(const evo::StatisticsPicture &picture) {
    std::vector<std::string> values;
    for (const auto &icon : picture.icons) {
        CHECK(icon.lit == !icon.value.empty());
        values.push_back(icon.value);
    }
    return values;
}

void check_foot(const evo::StatisticsPicture &picture, const evo::World &world) {
    CHECK_FALSE(picture.curve.has_value());
    CHECK(says(picture, "Generation " + std::to_string(evo::census(world).max_generation)));
    const auto births = evo::count_text(world.tally().births);
    CHECK(std::ranges::any_of(picture.texts, [&](const auto &text) {
        return text.words.starts_with(births + " birth") || text.words == "No births yet";
    }));
    for (const std::string_view card : {"evo.hud.generation", "evo.hud.time", "evo.hud.lives"}) {
        CAPTURE(card);
        CHECK(std::ranges::count(picture.cards, card, &evo::PictureCard::card) >= 1);
    }
}

bool finite(const kinetra::ui::Rect &rect) {
    return std::ranges::all_of(std::array{rect.corner.x, rect.corner.y, rect.size.x, rect.size.y},
                               [](float value) { return std::isfinite(value); });
}

void check_finite(const evo::StatisticsSheet &sheet) {
    const auto &picture = sheet.picture;
    std::vector<kinetra::ui::Rect> places{sheet.bounds, sheet.close, picture.bounds, picture.band};
    for (const auto &text : picture.texts) {
        CHECK(std::isfinite(text.size));
        places.push_back(text.rect);
    }
    for (const auto &part : picture.parts)
        places.insert(places.end(), {part.bar, part.label});
    for (const auto &icon : picture.icons)
        places.insert(places.end(), {icon.icon, icon.cell});
    for (const auto &ring : picture.rings)
        places.push_back({ring.center, {ring.radius, ring.width}});
    for (const auto &card : picture.cards)
        places.push_back(card.rect);
    if (picture.curve) {
        places.push_back(picture.curve->bounds);
        for (const auto &line : {picture.curve->living, picture.curve->hunters})
            for (const auto point : line)
                places.push_back({point, {}});
    }
    if (sheet.strip) {
        places.push_back(sheet.strip->layout.panel);
        for (const auto &row : sheet.strip->layout.rows)
            for (const auto &item : row)
                places.insert(places.end(), {item.item, item.value});
    }
    for (const auto &place : places) {
        CHECK(finite(place));
        CHECK(place.size.x >= 0);
        CHECK(place.size.y >= 0);
    }
}

kinetra::ui::Rect rect_from(kinetra::Aabb box) {
    return {box.min, box.max - box.min};
}

evo::Application &open_statistics(evo::Application &application) {
    application.statistics = true;
    return application;
}
}

TEST_CASE("the statistics show the world's own numbers as one bar, a curve, two rings, the generation and "
          "icons, and debug mode adds the rest of the counts (#1237, #1071)") {
    constexpr Vec2 wide{1280, 720};
    const auto settings = settings_of(evo::Configuration::open_world);
    const auto world = counted(crafted_world(settings).first, settings, 1000);
    evo::Application application{evo::World(world)};
    open_statistics(application);
    const auto count = evo::census(world);
    for (const bool phone : {false, true}) {
        CAPTURE(phone);
        const auto sheet = sheet_of(application, phone ? Vec2{390, 844} : wide, phone);
        const auto &picture = sheet.picture;
        check_picture(sheet);
        CHECK_FALSE(sheet.strip.has_value());
        CHECK(picture.wide == !phone);
        CHECK(parts_of(picture) == Shown{{"Starved", "1002"},
                                         {"Old age", "1003"},
                                         {"Caught", "1005"},
                                         {"Alive", std::to_string(count.population)}});
        CHECK(says(picture, std::to_string(3010 + count.population) + " lives so far"));
        CHECK(says(picture, "1001 births in " + evo::duration_text(world.seconds())));
        REQUIRE(picture.rings.size() == 2);
        CHECK(picture.rings[0].share == doctest::Approx(count.mean_energy / settings.energy_limit));
        CHECK(says(picture,
                   decimals(100 * static_cast<double>(count.mean_energy / settings.energy_limit), 0) + "%"));
        CHECK(picture.rings[1].share == doctest::Approx(count.diligence));
        CHECK(says(picture, decimals(100 * static_cast<double>(count.diligence), 0) + "%"));
        CHECK(says(picture, (phone ? "Generation " : "") + std::to_string(count.max_generation)));
        const auto shown = [](std::size_t number) { return number > 0 ? std::to_string(number) : ""; };
        CHECK(icons_of(picture) ==
              std::vector<std::string>{shown(count.camps), shown(count.fires), shown(count.huts),
                                       shown(count.fields), shown(count.carts), shown(count.kilns),
                                       shown(count.metal), shown(count.engines), shown(count.mines)});
        for (const auto &text : picture.texts)
            for (const std::string_view moved : {"Seed", "UPS", "Running", "Paused"})
                CHECK(text.words.find(moved) == std::string::npos);
    }
    application.debug = true;
    const auto strip = debug_strip(application, {3840, 2160});
    const Shown time{{"Time", decimals(world.seconds(), 0) + " s"}};
    CHECK(shown_under(strip, "evo.hud.time") == time);
    CHECK(shown_under(strip, "evo.hud.seed") == Shown{{"Seed", std::to_string(application.seed())}});
    CHECK(shown_under(strip, "evo.hud.rate").size() == 2);
    CHECK(shown_under(strip, "evo.hud.counts") ==
          Shown{{"Eaten", "1004"},
                {"Calling", std::to_string(count.calling)},
                {"Mean generation", decimals(static_cast<double>(count.mean_generation), 1)},
                {"Mean energy", decimals(static_cast<double>(count.mean_energy), 2) + " / " +
                                    decimals(static_cast<double>(settings.energy_limit), 1)},
                {"Delivered", "1012"},
                {"Stone mined", "1027"},
                {"Food by hand", "1028"},
                {"Wood by hand", "1042"},
                {"Stone by hand", "1041"},
                {"Fire by hand", "1029"},
                {"Drought by hand", "1043"},
                {"Hunters by hand", "1044"}});
}

TEST_CASE("the energy ring is the mean share of what each body can hold, also where bodies differ in size "
          "(#1071)") {
    std::mt19937 random(7);
    const auto brain = evo::Brain::random(random, 0.6f);
    std::vector<evo::Founder> founders(2, {brain, 0});
    founders[0].body.size = 0.7f;
    founders[1].body.size = 1.4f;
    evo::WorldSettings settings;
    settings.founders = 8;
    evo::Application application(evo::World(settings, 7, founders));
    float shares = 0;
    std::set<float> most;
    for (const auto &creature : application.world().creatures()) {
        shares += evo::energy_share(creature, settings);
        most.insert(evo::most_energy(creature, settings));
    }
    REQUIRE(most.size() > 1);
    const auto count = static_cast<float>(application.world().creatures().size());
    const auto picture = sheet_of(open_statistics(application), {1280, 720}).picture;
    REQUIRE_FALSE(picture.rings.empty());
    CHECK(picture.rings.front().share == doctest::Approx(shares / count));
    CHECK(picture.rings.front().share !=
          doctest::Approx(evo::census(application.world()).mean_energy / settings.energy_limit));
}

TEST_CASE("the rift, the wedges and the mines have an icon only in a world that has them, and a world "
          "without settling has no village and no diligence (#1071)") {
    constexpr Vec2 wide{1280, 720};
    const auto built = [](const evo::StatisticsPicture &picture) {
        std::vector<evo::Built> kinds;
        for (const auto &icon : picture.icons)
            kinds.push_back(icon.built);
        return kinds;
    };
    std::mt19937 random(7);
    const std::vector<evo::Founder> founders{{evo::Brain::random(random, 0.6f), 0}};
    const auto rift = settings_of(evo::Configuration::rift_with_tools);
    const auto picture_of = [&](evo::World world) {
        evo::Application application(std::move(world));
        const auto sheet = sheet_of(open_statistics(application), wide);
        check_picture(sheet);
        return sheet.picture;
    };
    const auto hit = picture_of(counted(evo::World(rift, 7, founders), rift, 1000, false));
    CHECK(built(hit) == std::vector{evo::Built::wedges, evo::Built::rift});
    CHECK(icons_of(hit) == std::vector<std::string>{"1008", "12/12"});
    CHECK(hit.rings.size() == 1);
    const auto untouched = picture_of(evo::World(rift, 7, founders));
    INFO("a count of zero has no number");
    CHECK(icons_of(untouched) == std::vector<std::string>{"", ""});
    CHECK(picture_of(evo::World(settings_of(evo::Configuration::meadow), 7, founders)).icons.empty());
    const auto settled =
        built(picture_of(evo::World(settings_of(evo::Configuration::settlers), 7, founders)));
    CHECK(settled == std::vector{evo::Built::camps, evo::Built::fires, evo::Built::huts, evo::Built::fields,
                                 evo::Built::carts, evo::Built::kilns, evo::Built::metal,
                                 evo::Built::engines});
    const auto from = [&](evo::Region start) {
        return built(picture_of(evo::World(evo::regions_settings(start), 7, founders)));
    };
    CHECK_MESSAGE(from(evo::Region::meadow) == settled, "a rift not yet seen has no icon");
    REQUIRE(from(evo::Region::rift).size() == settled.size() + 1);
    CHECK(from(evo::Region::rift).back() == evo::Built::rift);
}

TEST_CASE("the bar of lives tells a world without a death, with one cause of death, with nobody left and "
          "with nothing at all (#1071)") {
    const auto one_line = evo::one_line_settings();
    const auto founders = evo::graduate_founders(evo::stored_schools());
    for (const bool phone : {false, true}) {
        CAPTURE(phone);
        const Vec2 viewport = phone ? Vec2{390, 844} : Vec2{1280, 720};
        evo::Application fresh(evo::World(one_line, 1, founders));
        const auto first = sheet_of(open_statistics(fresh), viewport, phone);
        check_picture(first);
        CHECK(parts_of(first.picture) == Shown{{"Alive", "1"}});
        CHECK(first.picture.parts.front().bar.size.x == doctest::Approx(first.picture.band.size.x));
        CHECK(says(first.picture, "1 life so far"));
        CHECK(says(first.picture, "No births yet"));
        REQUIRE(first.picture.curve.has_value());

        auto hungry = one_line;
        hungry.food_at_start = 0;
        hungry.food_per_second = 0;
        evo::Application dying(evo::World(hungry, 1, founders));
        kinetra::Camera2D camera = window(viewport);
        dying.ups = 6000;
        for (int frame = 0; frame < 2000 && !dying.world().creatures().empty(); ++frame)
            dying.advance(1. / 60, {}, camera);
        REQUIRE(dying.world().creatures().empty());
        const auto last = sheet_of(open_statistics(dying), viewport, phone);
        check_picture(last);
        CHECK(parts_of(last.picture) == Shown{{"Starved", "1"}});
        CHECK(says(last.picture, "0 alive"));
        CHECK(says(last.picture, phone ? "Nobody lives" : "-"));
        for (const auto &ring : last.picture.rings)
            CHECK(ring.share == 0);
        CHECK(std::ranges::count(last.picture.cards, std::string_view{"evo.hud.alive"},
                                 &evo::PictureCard::card) == 1);

        evo::Application empty(evo::World(evo::WorldSettings{.founders = 0}, 1, founders));
        REQUIRE(empty.world().creatures().empty());
        const auto none = sheet_of(open_statistics(empty), viewport, phone);
        check_picture(none);
        CHECK(none.picture.parts.empty());
        CHECK(says(none.picture, "No lives yet"));
    }
}

TEST_CASE("hunters that come by night are no lives of the family, and hunters that live in a world are, in "
          "red on its curve (#1071)") {
    std::mt19937 random(7);
    const auto brain = evo::Brain::random(random, 0.6f);
    const std::vector<evo::Founder> both{{brain, 0}, {brain, 1, evo::Role::hunter}};
    evo::Application hunted(evo::World(settings_of(evo::Configuration::meadow_with_hunters), 7, both));
    REQUIRE(evo::census(hunted.world()).hunters > 0);
    CHECK(evo::lives_of(hunted.world()).alive == hunted.world().creatures().size());
    CHECK_FALSE(sheet_of(open_statistics(hunted), {1280, 720}).picture.curve->hunters.empty());
    auto night = evo::one_line_settings();
    evo::Application line(evo::World(night, 1, evo::graduate_founders(evo::stored_schools())));
    auto camera = window();
    line.ups = 6000;
    const auto hunters = [&] { return evo::census(line.world()).hunters; };
    for (int frame = 0; frame < 2000 && hunters() == 0 && !line.world().creatures().empty(); ++frame)
        line.advance(1. / 60, {}, camera);
    REQUIRE(hunters() > 0);
    CHECK(evo::lives_of(line.world()).alive == line.world().creatures().size() - hunters());
    const auto &tally = line.world().tally();
    CHECK(evo::lives_of(line.world()).total() ==
          line.world().creatures().size() - hunters() + tally.starved + tally.aged + tally.caught);
    CHECK(sheet_of(open_statistics(line), {1280, 720}).picture.curve->hunters.empty());
}

TEST_CASE("the curve ends at who lives now, reaches its top at the peak, and a loaded world says how far "
          "back it knows (#1071)") {
    auto settings = settings_of(evo::Configuration::settlers);
    std::mt19937 random(7);
    const std::vector<evo::Founder> founders{{evo::Brain::random(random, 0.6f), 0},
                                             {evo::Brain::random(random, 0.6f), 1}};
    evo::Application application(7, founders, settings);
    auto camera = window();
    application.ups = 600;
    while (application.world().seconds() < 90)
        application.advance(1. / 60, {}, camera);
    open_statistics(application);
    const auto told = [](const evo::Application &shown) { return sheet_of(shown, {1280, 720}).picture; };
    const auto picture = told(application);
    const auto &curve = *picture.curve;
    std::size_t most = application.world().creatures().size();
    for (const auto &sample : application.history())
        most = std::max<std::size_t>(most, sample.population);
    CHECK(says(picture, "How many lived"));
    CHECK(says(picture, std::to_string(most) + " at most"));
    const auto top = std::ranges::min(curve.living, {}, &Vec2::y);
    CHECK(top.y == doctest::Approx(curve.bounds.top()));
    CHECK(curve.living.front().x == doctest::Approx(curve.bounds.left()));
    CHECK(curve.living.back().x == doctest::Approx(curve.bounds.right()));
    const float now = static_cast<float>(application.world().creatures().size()) / static_cast<float>(most);
    CHECK(curve.living.back().y ==
          doctest::Approx(curve.bounds.bottom() - curve.bounds.size.y * now).epsilon(0.001));

    std::stringstream saved;
    application.world().store(saved);
    evo::Application loaded(evo::World::restored(saved, settings));
    open_statistics(loaded);
    CHECK(parts_of(told(loaded)) == parts_of(picture));
    CHECK(says(told(loaded), "Alive now"));
    CHECK(says(told(loaded), std::to_string(loaded.world().creatures().size())));
    const double opened = loaded.world().seconds();
    while (loaded.world().seconds() < opened + 20)
        loaded.advance(1. / 60, {}, camera);
    CHECK_FALSE(says(told(loaded), "How many lived"));
    CHECK(std::ranges::any_of(told(loaded).texts, [](const auto &text) {
        return text.words.starts_with("Last ") && text.words.ends_with(" seconds");
    }));
}

TEST_CASE("numbers and times on the statistics stay short (#1071)") {
    CHECK(evo::count_text(0) == "0");
    CHECK(evo::count_text(9999) == "9999");
    CHECK(evo::count_text(99'999) == "99999");
    CHECK(evo::count_text(100'000) == "100K");
    CHECK(evo::count_text(999'999) == "999K");
    CHECK(evo::count_text(1'000'000) == "1.0M");
    CHECK(evo::count_text(12'345'678) == "12.3M");
    CHECK(evo::duration_text(0) == "0 seconds");
    CHECK(evo::duration_text(1.9) == "1 second");
    CHECK(evo::duration_text(59.9) == "59 seconds");
    CHECK(evo::duration_text(60) == "1 minute");
    CHECK(evo::duration_text(119 * 60) == "119 minutes");
    CHECK(evo::duration_text(7200) == "2 hours");
}

TEST_CASE("the statistics keep every part readable, inside the sheet and clear of each other for any count, "
          "in PLAY and LAB, from a small phone to a large window (#1237, #1071)") {
    const auto settings = settings_of(evo::Configuration::open_world);
    const auto crafted = crafted_world(settings).first;
    for (const std::uint64_t unit : {std::uint64_t{0}, std::uint64_t{1000}, std::uint64_t{1'000'000}})
        for (const bool phone : {false, true})
            for (const Vec2 viewport : phone ? std::vector<Vec2>{{390, 844},
                                                                 {844, 390},
                                                                 {360, 640},
                                                                 {320, 568},
                                                                 {568, 320},
                                                                 {640, 360},
                                                                 {740, 360},
                                                                 {667, 375},
                                                                 {812, 375}}
                                             : std::vector<Vec2>{{640, 480},
                                                                 {480, 900},
                                                                 {800, 600},
                                                                 {719, 800},
                                                                 {1024, 768},
                                                                 {1280, 720},
                                                                 {1920, 1080},
                                                                 {2560, 600},
                                                                 {2560, 1440}})
                for (const bool lab : {false, true}) {
                    CAPTURE(unit);
                    CAPTURE(phone);
                    CAPTURE(viewport.x);
                    CAPTURE(viewport.y);
                    CAPTURE(lab);
                    auto session = evo::create_session(
                        unit > 0 ? counted(crafted, settings, unit) : evo::World(crafted),
                        std::make_shared<kinetra_lab::GuideMemory>(), evo::stored_open_world_hunter());
                    auto &application = session->application();
                    application.time().set_paused(true);
                    application.set_view(lab ? evo::View::lab : evo::View::play);
                    auto camera = window(viewport);
                    SyntheticInput input;
                    if (phone)
                        input.touch_tap(1, {viewport.x / 2, viewport.y / 3});
                    else
                        input.move_to({viewport.x / 2, viewport.y / 3});
                    run(*session, input, camera);
                    application.clear_selection();
                    application.close_panel();
                    application.statistics = true;
                    run(*session, input, camera);
                    REQUIRE((session->device() == kinetra::Device::touch) == phone);
                    const auto sheet = sheet_of(application, viewport, phone);
                    check_picture(sheet);
                    if (lab && phone && viewport.y <= 360 && viewport.x > viewport.y)
                        check_foot(sheet.picture, application.world());
                    else {
                        CHECK(sheet.picture.curve.has_value());
                        CHECK(sheet.picture.icons.size() >= 8);
                    }
                    CHECK(sheet.bounds.size.y >= viewport.y * evo::statistics_sheet_share - 0.5f);
                    CHECK(sheet.picture.scale >= evo::statistics_smallest_scale);
                    for (const auto &part : sheet.picture.parts)
                        CHECK(part.label.size.y >=
                              kinetra::ui::text_height(evo::theme(), kinetra::ui::TextRole::body) * 0.99f);
                    CHECK(unexplained(*session) == 0);
                }
}

TEST_CASE("in a window too low for the picture the statistics draw less, never smaller, and nothing gets a "
          "place that is no number (#1071)") {
    for (const auto configuration : {evo::Configuration::open_world, evo::Configuration::one_line})
        for (const bool lab : {false, true})
            for (const bool debug : {false, true})
                for (const Vec2 viewport : {Vec2{640, 200}, Vec2{480, 160}, Vec2{300, 200}, Vec2{400, 180},
                                            Vec2{480, 80}, Vec2{640, 240}, Vec2{640, 280}}) {
                    CAPTURE(evo::configuration_label(configuration));
                    CAPTURE(lab);
                    CAPTURE(debug);
                    CAPTURE(viewport.x);
                    CAPTURE(viewport.y);
                    PhoneScreen phone(configuration, viewport);
                    auto &application = phone.application();
                    application.set_view(lab ? evo::View::lab : evo::View::play);
                    application.debug = debug;
                    application.statistics = true;
                    run(*phone.session, phone.input, phone.camera);
                    const auto sheet = sheet_of(application, viewport, true);
                    check_finite(sheet);
                    check_picture(sheet);
                    CHECK(sheet.bounds.bottom() == doctest::Approx(viewport.y));
                    CHECK(sheet.picture.scale >= evo::statistics_smallest_scale);
                    for (const auto &text : sheet.picture.texts) {
                        CAPTURE(text.words);
                        CHECK(text.size >= 0.8f);
                    }
                    if (viewport == Vec2{640, 200} && lab) {
                        CHECK(sheet.picture.texts.empty());
                        CHECK(sheet.picture.parts.empty());
                    }
                }
}

TEST_CASE("on a low landscape phone the statistics keep the births and the generation in LAB, where the "
          "thumbs leave no room for the curve and the village (#1071)") {
    int without_curve = 0;
    for (const auto configuration : {evo::Configuration::open_world, evo::Configuration::one_line})
        for (const Vec2 viewport :
             {Vec2{568, 320}, Vec2{600, 340}, Vec2{640, 360}, Vec2{667, 375}, Vec2{740, 360}, Vec2{780, 370},
              Vec2{812, 375}, Vec2{820, 380}, Vec2{844, 390}}) {
            CAPTURE(evo::configuration_label(configuration));
            CAPTURE(viewport.x);
            CAPTURE(viewport.y);
            PhoneScreen phone(configuration, viewport);
            auto &application = phone.application();
            application.set_view(evo::View::lab);
            application.statistics = true;
            run(*phone.session, phone.input, phone.camera);
            const auto sheet = sheet_of(application, viewport, true);
            check_picture(sheet);
            CHECK(sheet.picture.parts.size() > 0);
            CHECK(unexplained(*phone.session) == 0);
            if (sheet.picture.curve) {
                CHECK(sheet.picture.icons.size() == 8);
                CHECK(shows(*phone.session, "evo.hud.generation"));
                CHECK(shows(*phone.session, "evo.hud.time"));
                continue;
            }
            ++without_curve;
            check_foot(sheet.picture, application.world());
        }
    CHECK(without_curve > 0);
}

TEST_CASE("at 1280x720 and on a 390x844 phone the statistics cover the lower third (#1071)") {
    for (const bool phone : {false, true}) {
        CAPTURE(phone);
        const Vec2 viewport = phone ? Vec2{390, 844} : Vec2{1280, 720};
        evo::Application application(
            evo::World(evo::one_line_settings(), 1, evo::graduate_founders(evo::stored_schools())));
        const auto sheet = sheet_of(open_statistics(application), viewport, phone);
        CHECK(sheet.bounds.size.y / viewport.y == doctest::Approx(evo::statistics_sheet_share).epsilon(0.03));
        CHECK(sheet.picture.icons.size() == 8);
    }
}

TEST_CASE("each shown number opens its own card, with the pointer and under a finger on a phone (#1071)") {
    const auto settings = settings_of(evo::Configuration::open_world);
    const auto world = counted(crafted_world(settings).first, settings, 1000);
    for (const bool phone : {false, true}) {
        CAPTURE(phone);
        const Vec2 viewport = phone ? Vec2{390, 844} : Vec2{1280, 720};
        auto session = evo::create_session(evo::World(world), std::make_shared<kinetra_lab::GuideMemory>());
        auto &application = session->application();
        application.time().set_paused(true);
        auto camera = window(viewport);
        SyntheticInput input;
        if (phone)
            input.touch_tap(1, {viewport.x / 2, viewport.y / 3});
        else
            input.move_to({viewport.x / 2, viewport.y / 3});
        run(*session, input, camera);
        application.clear_selection();
        application.statistics = true;
        run(*session, input, camera);
        const auto help = rect_of(*session, "evo.hud.help");
        REQUIRE(help.has_value());
        if (phone)
            input.touch_tap(2, help->center());
        else
            input.move_to(help->center()).click();
        run(*session, input, camera);
        REQUIRE(session->explaining());
        const auto picture = sheet_of(application, viewport, phone).picture;
        std::set<std::string_view> cards;
        std::int64_t finger = 10;
        for (const auto &[rect, card] : picture.cards) {
            if (rect == picture.band)
                continue;
            CAPTURE(card);
            cards.insert(card);
            if (phone)
                input.touch_down(++finger, rect.center());
            else
                input.move_to(rect.center());
            run(*session, input, camera, 60);
            REQUIRE(session->shown_card().has_value());
            CHECK(session->shown_card()->id == card);
            if (phone)
                input.touch_up(finger);
            run(*session, input, camera, 2);
            CHECK(application.statistics);
        }
        CHECK(cards == std::set<std::string_view>{
                           "evo.hud.lives", "evo.hud.starved", "evo.hud.aged", "evo.hud.caught",
                           "evo.hud.alive", "evo.hud.time", "evo.hud.history", "evo.hud.energy",
                           "evo.hud.diligence", "evo.hud.generation", "evo.hud.camps", "evo.hud.fires",
                           "evo.hud.huts", "evo.hud.fields", "evo.hud.carts", "evo.hud.kilns",
                           "evo.hud.metal", "evo.hud.engines", "evo.hud.mines"});
    }
}

namespace {
constexpr std::uint64_t minute_of_ticks = 3600;

evo::WorldSettings short_dark_nights(int pack) {
    auto settings = evo::one_line_settings();
    settings.night.day_seconds = 4;
    settings.night.night_seconds = 2;
    settings.night.shelter = false;
    settings.night.pack = pack;
    return settings;
}

evo::World with_deaths(const evo::World &world, const evo::WorldSettings &settings,
                       const std::array<std::uint64_t, 3> &starved_aged_caught) {
    std::ostringstream out;
    world.store(out);
    std::istringstream in(out.str());
    std::string edited, line;
    bool tallied = false;
    while (std::getline(in, line)) {
        auto words = words_of(line);
        if (!words.empty() && words[0] == "tally") {
            REQUIRE(words.size() > 5);
            words[2] = std::to_string(starved_aged_caught[0]);
            words[3] = std::to_string(starved_aged_caught[1]);
            words[5] = std::to_string(starved_aged_caught[2]);
            line = line_of(words);
            tallied = true;
        }
        edited += line + "\n";
    }
    REQUIRE(tallied);
    std::istringstream stored(edited);
    return evo::World::restored(stored, settings);
}

std::size_t grazers_in(const evo::World &world) {
    return static_cast<std::size_t>(
        std::ranges::count(world.creatures(), evo::Role::grazer, &evo::Creature::role));
}
}

TEST_CASE("every life is counted once: at each tick the lives so far are the founders, the births and the "
          "rescued, with hunters that live in the world and through nights with a pack (#1071)") {
    std::mt19937 random(7);
    const auto brain = evo::Brain::random(random, 0.6f);
    const std::vector<evo::Founder> both{{brain, 0}, {brain, 1, evo::Role::hunter}};
    const auto line = evo::graduate_founders(evo::stored_schools());
    auto nights = short_dark_nights(2);
    nights.founders = 12;
    const auto check = [](evo::World world, std::uint64_t ticks) {
        const auto founders = evo::lives_of(world).total();
        CHECK(founders == world.creatures().size());
        bool even = true;
        while (world.ticks() < ticks) {
            world.tick();
            const auto &tally = world.tally();
            even = even && evo::lives_of(world).total() == founders + tally.births + tally.rescued;
        }
        CHECK(even);
        return world;
    };
    const auto hunted =
        check(evo::World(settings_of(evo::Configuration::meadow_with_hunters), 7, both), minute_of_ticks);
    CHECK(hunted.tally().starved > 0);
    CHECK(hunted.tally().caught > 0);
    const auto dark = check(evo::World(nights, 1, line), minute_of_ticks / 3);
    CHECK(dark.tally().nights == 3);
    CHECK(dark.tally().night_hunters == 6);
}

TEST_CASE("hunters released by hand in a world with nights are lives like any other, for they stay after "
          "dawn and can starve (#1071)") {
    std::mt19937 random(7);
    const evo::Founder hunter{evo::Brain::random(random, 0.6f), 0, evo::Role::hunter};
    evo::World world(short_dark_nights(1), 1, evo::graduate_founders(evo::stored_schools()));
    const auto founders = evo::lives_of(world).total();
    const auto released = world.release_hunters(world.bounds().center(), hunter);
    REQUIRE(released > 0);
    REQUIRE_FALSE(world.night());
    CHECK(evo::lives_of(world).alive == world.creatures().size());
    bool even = true;
    while (world.ticks() < minute_of_ticks) {
        world.tick();
        const auto &tally = world.tally();
        even = even &&
               evo::lives_of(world).total() == founders + tally.births + tally.rescued + tally.hand_hunters;
    }
    CHECK(even);
}

TEST_CASE("a family the night took shows no energy, no diligence and no generation while its hunters still "
          "roam (#1071)") {
    auto settings = short_dark_nights(64);
    settings.night.night_seconds = 60;
    evo::World world(settings, 1, evo::graduate_founders(evo::stored_schools()));
    while (world.ticks() < minute_of_ticks && (grazers_in(world) > 0 || world.creatures().empty()))
        world.tick();
    REQUIRE(grazers_in(world) == 0);
    REQUIRE_FALSE(world.creatures().empty());
    REQUIRE(world.tally().caught > 0);
    evo::Application application(std::move(world));
    open_statistics(application);
    for (const bool phone : {false, true}) {
        CAPTURE(phone);
        const auto picture = sheet_of(application, phone ? Vec2{390, 844} : Vec2{1280, 720}, phone).picture;
        CHECK(says(picture, "0 alive"));
        REQUIRE(picture.rings.size() == 2);
        CHECK(picture.rings[0].share == 0);
        CHECK(picture.rings[1].share == 0);
        CHECK(says(picture, "Nobody lives") == phone);
        INFO("a dash in each ring, and for the generation where it has no words");
        CHECK(std::ranges::count(picture.texts, std::string{"-"}, &evo::PictureText::words) ==
              (phone ? 2 : 3));
    }
}

TEST_CASE("by night the energy ring is the family's mean, without the hunters that came with the dark "
          "(#1071)") {
    evo::World world(short_dark_nights(8), 1, evo::graduate_founders(evo::stored_schools()));
    while (!world.night())
        world.tick();
    const auto family = grazers_in(world);
    REQUIRE(family > 0);
    REQUIRE(world.creatures().size() == family + 8);
    double energy = 0;
    for (const auto &creature : world.creatures())
        if (creature.role == evo::Role::grazer)
            energy += static_cast<double>(creature.energy);
    const double share =
        energy / static_cast<double>(family) / static_cast<double>(world.settings().energy_limit);
    evo::Application application(std::move(world));
    const auto picture = sheet_of(open_statistics(application), {1280, 720}).picture;
    CHECK(picture.rings.front().share == doctest::Approx(share).epsilon(0.001));
}

TEST_CASE("the bar's parts fill it in the order starved, old age, caught, alive, as wide as their share, and "
          "a single life among a million keeps a part and a number (#1071)") {
    const auto settings = settings_of(evo::Configuration::settlers);
    std::mt19937 random(7);
    const evo::World world(settings, 7, std::vector<evo::Founder>{{evo::Brain::random(random, 0.6f), 0}});
    const auto alive = static_cast<std::uint64_t>(world.creatures().size());
    for (const auto &deaths :
         {std::array<std::uint64_t, 3>{6 * alive, 2 * alive, alive},
          std::array<std::uint64_t, 3>{1, 1, 1'000'000}, std::array<std::uint64_t, 3>{1'000'000, 1, 1},
          std::array<std::uint64_t, 3>{1, 1'000'000, 1}, std::array<std::uint64_t, 3>{1, 1, 1},
          std::array<std::uint64_t, 3>{0, 1'000'000, 0}})
        for (const Vec2 viewport : {Vec2{1280, 720}, Vec2{390, 844}, Vec2{320, 568}}) {
            CAPTURE(deaths[0]);
            CAPTURE(deaths[1]);
            CAPTURE(deaths[2]);
            CAPTURE(viewport.x);
            const bool phone = viewport.x < 1000;
            evo::Application application(with_deaths(world, settings, deaths));
            const auto sheet = sheet_of(open_statistics(application), viewport, phone);
            check_picture(sheet);
            const auto &picture = sheet.picture;
            Shown expected;
            for (const auto &[name, count] :
                 {std::pair{"Starved", deaths[0]}, std::pair{"Old age", deaths[1]},
                  std::pair{"Caught", deaths[2]}, std::pair{"Alive", alive}})
                if (count > 0)
                    expected.emplace_back(name, std::to_string(count));
            REQUIRE(parts_of(picture) == expected);
            CHECK(picture.parts.front().bar.left() == doctest::Approx(picture.band.left()));
            CHECK(picture.parts.back().bar.right() == doctest::Approx(picture.band.right()));
            const double total = static_cast<double>(deaths[0] + deaths[1] + deaths[2] + alive);
            for (const auto &part : picture.parts) {
                CHECK(part.bar.size.x >= 2);
                const double share = static_cast<double>(part.count) / total;
                if (share > 0.05)
                    CHECK(static_cast<double>(part.bar.size.x / picture.band.size.x) ==
                          doctest::Approx(share).epsilon(0.1));
                for (const auto &other : picture.parts)
                    if (other.count > part.count)
                        CHECK(other.bar.size.x >= part.bar.size.x);
            }
        }
}

TEST_CASE("the rift's icon counts the hits of the twelve and says Open once the gate broke (#1071)") {
    evo::WorldSettings settings;
    settings.habitat = evo::Habitat::rift;
    settings.half_extents = {12, 10};
    settings.rocks = settings.food_at_start = settings.rescue_below = 0;
    settings.founders = 96;
    settings.mutate_founders = false;
    settings.food_per_second = settings.rest_cost = settings.speed_cost = 0;
    evo::Genome genome{};
    genome[(evo::senses::count + 1) * evo::hidden_count + evo::hidden_count] = 4;
    evo::World world(settings, 7, std::vector<evo::Founder>{{evo::Brain(genome), 0}});
    const auto rift_of = [](const evo::World &shown) {
        evo::Application application{evo::World(shown)};
        const auto sheet = sheet_of(open_statistics(application), {1280, 720});
        check_picture(sheet);
        REQUIRE(sheet.picture.icons.size() == 1);
        REQUIRE(sheet.picture.icons.front().built == evo::Built::rift);
        return sheet.picture.icons.front();
    };
    CHECK_FALSE(rift_of(world).lit);
    int told = 0;
    for (int tick = 0; tick < 60 * 60 && world.rift_gate(); ++tick) {
        const auto before = world.rift_damage();
        world.tick();
        if (world.rift_gate() && world.rift_damage() != before) {
            CHECK(rift_of(world).value == std::to_string(world.rift_damage()) + "/12");
            CHECK(rift_of(world).lit);
            ++told;
        }
    }
    CHECK(told > 0);
    REQUIRE(world.beyond_rift().has_value());
    CHECK(rift_of(world).value == "Open");
    CHECK(rift_of(world).lit);
}

TEST_CASE("on a phone the curve touches its top whenever the peak it names lies in its samples, also a "
          "moment after a short boom late in a long run (#1071)") {
    evo::WorldSettings settings;
    settings.founders = 1;
    settings.rescue_below = settings.hunter_rescue_below = 0;
    settings.food_at_start = 0;
    settings.food_per_second = 0;
    settings.rest_cost = 0.5f;
    std::mt19937 random(7);
    const auto brain = evo::Brain::random(random, 0.6f);
    evo::Application application(evo::World(settings, 7, std::vector<evo::Founder>{{brain, 0}}));
    application.give_hunter_founder({brain, 0, evo::Role::hunter});
    open_statistics(application);
    auto camera = window({390, 844});
    application.ups = 3600;
    while (application.world().seconds() < 500)
        application.advance(1. / 60, {}, camera);
    REQUIRE(application.world().creatures().empty());
    application.set_view(evo::View::lab);
    application.touch(evo::HandTool::hunters, application.world().bounds().center());
    REQUIRE(application.world().creatures().size() == 3);
    application.set_view(evo::View::play);
    application.ups = 60;
    int after_the_boom = 0;
    for (int second = 0; second < 20; ++second) {
        for (int frame = 0; frame < 60; ++frame)
            application.advance(1. / 60, {}, camera);
        const auto picture = sheet_of(application, {390, 844}, true).picture;
        REQUIRE(picture.curve.has_value());
        CAPTURE(second);
        CAPTURE(application.world().creatures().size());
        REQUIRE(says(picture, "3 at most"));
        const auto top = std::ranges::min(picture.curve->living, {}, &Vec2::y);
        CHECK(top.y == doctest::Approx(picture.curve->bounds.top()));
        if (application.world().creatures().empty())
            ++after_the_boom;
    }
    CHECK(after_the_boom > 0);
}

TEST_CASE("the curve counts hunters released by hand in a world with nights, in red at its foot, and leaves "
          "out the pack beside them (#1071)") {
    std::mt19937 random(7);
    const evo::Founder hunter{evo::Brain::random(random, 0.6f), 0, evo::Role::hunter};
    evo::Application application(
        evo::World(short_dark_nights(8), 1, evo::graduate_founders(evo::stored_schools())));
    application.give_hunter_founder(hunter);
    open_statistics(application);
    auto camera = window();
    application.set_view(evo::View::lab);
    application.touch(evo::HandTool::hunters, application.world().bounds().center());
    application.set_view(evo::View::play);
    REQUIRE(application.world().tally().hand_hunters == 3);
    std::vector<std::size_t> living, resident_hunters;
    const auto watch = [&] {
        const auto hunters = evo::census(application.world()).hunters;
        const std::size_t pack = application.world().night() ? 8 : 0;
        REQUIRE(hunters >= pack);
        living.push_back(application.world().creatures().size() - pack);
        resident_hunters.push_back(hunters - pack);
    };
    while (application.world().seconds() < 5) {
        application.advance(1. / 60, {}, camera);
        if (application.world().ticks() % 60 == 0)
            watch();
    }
    REQUIRE(application.world().night());
    REQUIRE(living.size() == application.history().size() - 1);
    REQUIRE(resident_hunters.back() > 0);
    const auto picture = sheet_of(application, {1280, 720}).picture;
    const auto &curve = *picture.curve;
    REQUIRE(curve.living.size() == application.history().size() + 1);
    REQUIRE(curve.hunters.size() == curve.living.size());
    const auto most = static_cast<float>(std::ranges::max(living));
    CHECK(says(picture, std::to_string(std::ranges::max(living)) + " at most"));
    const auto shown = [&](Vec2 point) {
        return (curve.bounds.bottom() - point.y) / curve.bounds.size.y * most;
    };
    for (std::size_t second = 0; second < living.size(); ++second) {
        CAPTURE(second);
        CHECK(shown(curve.living[second + 1]) ==
              doctest::Approx(static_cast<float>(living[second])).epsilon(0.001));
        CHECK(shown(curve.hunters[second + 1]) ==
              doctest::Approx(static_cast<float>(resident_hunters[second])).epsilon(0.001));
    }
}

TEST_CASE("a world saved by night with released hunters beside the pack opens with the same lives, rings and "
          "generation (#1071)") {
    std::mt19937 random(7);
    const evo::Founder hunter{evo::Brain::random(random, 0.6f), 0, evo::Role::hunter};
    const auto settings = short_dark_nights(8);
    evo::World world(settings, 1, evo::graduate_founders(evo::stored_schools()));
    REQUIRE(world.release_hunters(world.bounds().center(), hunter) == 3);
    while (!world.night())
        world.tick();
    const auto lives = evo::lives_of(world);
    REQUIRE(lives.alive == world.creatures().size() - 8);
    REQUIRE(lives.alive > grazers_in(world));
    std::stringstream saved;
    world.store(saved);
    evo::Application kept(std::move(world)), loaded(evo::World::restored(saved, settings));
    CHECK(evo::lives_of(loaded.world()).total() == lives.total());
    const auto before = sheet_of(open_statistics(kept), {1280, 720}).picture;
    const auto after = sheet_of(open_statistics(loaded), {1280, 720}).picture;
    CHECK(parts_of(after) == parts_of(before));
    REQUIRE(after.rings.size() == before.rings.size());
    for (std::size_t ring = 0; ring < after.rings.size(); ++ring)
        CHECK(after.rings[ring].share == doctest::Approx(before.rings[ring].share));
    CHECK(says(after, std::to_string(lives.alive)));
    CHECK(std::ranges::equal(after.texts, before.texts, {}, &evo::PictureText::words,
                             &evo::PictureText::words));
}

TEST_CASE("by night the exact means of debug mode are the family's, like the ring beside them (#1071)") {
    evo::Application application(
        evo::World(short_dark_nights(8), 1, evo::graduate_founders(evo::stored_schools())));
    auto camera = window();
    while (!application.world().night())
        application.advance(1. / 60, {}, camera);
    open_statistics(application).debug = true;
    double energy = 0, generation = 0;
    for (const auto &creature : application.world().creatures())
        if (creature.role == evo::Role::grazer) {
            energy += static_cast<double>(creature.energy);
            generation += creature.generation;
        }
    const auto family = static_cast<double>(grazers_in(application.world()));
    REQUIRE(family > 0);
    const auto rows = shown_under(debug_strip(application, {3840, 2160}), "evo.hud.counts");
    const auto value = [&](std::string_view name) {
        const auto row = std::ranges::find(rows, name, &std::pair<std::string, std::string>::first);
        REQUIRE(row != rows.end());
        return row->second;
    };
    const auto limit = static_cast<double>(application.world().settings().energy_limit);
    CHECK(value("Mean energy") == decimals(energy / family, 2) + " / " + decimals(limit, 1));
    CHECK(value("Mean generation") == decimals(generation / family, 1));
}

namespace {
evo::World flowing_open_world() {
    auto settings = settings_of(evo::Configuration::open_world);
    settings.ecology = evo::Ecology::flow;
    std::mt19937 random(7);
    std::vector<evo::Founder> founders;
    for (std::uint8_t tribe = 0; tribe < 3; ++tribe)
        founders.push_back({evo::Brain::random(random, 0.6f), tribe});
    return evo::World(settings, 7, founders);
}
}

TEST_CASE("in debug mode the census, the flows and the chronicle stand above the picture where there is "
          "room, never over the map, each other, the counts or a chosen creature's brain (#1237, #1071)") {
    const auto told = evo::stored_open_world(settings_of(evo::Configuration::open_world));
    const auto flowing = flowing_open_world();
    bool whole = false, bare = false, flows = false, beside = false;
    for (const Vec2 viewport :
         {Vec2{480, 800}, Vec2{640, 480}, Vec2{800, 600}, Vec2{1024, 768}, Vec2{1280, 720}, Vec2{1280, 800},
          Vec2{1366, 768}, Vec2{1920, 1080}, Vec2{2560, 1440}})
        for (const auto *world : {&told, &flowing})
            for (const bool lab : {false, true})
                for (const bool folded : {false, true})
                    for (const bool chosen : {false, true}) {
                        CAPTURE(viewport.x);
                        CAPTURE(viewport.y);
                        CAPTURE((world == &flowing));
                        CAPTURE(lab);
                        CAPTURE(folded);
                        CAPTURE(chosen);
                        auto session = evo::create_session(evo::World(*world),
                                                           std::make_shared<kinetra_lab::GuideMemory>());
                        auto &application = session->application();
                        application.time().set_paused(true);
                        application.set_view(lab ? evo::View::lab : evo::View::play);
                        application.statistics = application.debug = true;
                        application.map_folded = folded;
                        auto camera = window(viewport);
                        SyntheticInput input;
                        input.move_to({viewport.x / 2, viewport.y / 3});
                        run(*session, input, camera);
                        application.clear_selection();
                        if (chosen)
                            application.follow(application.world().creatures().back().id);
                        run(*session, input, camera, 1);
                        REQUIRE((application.whole_brain() != nullptr) == chosen);
                        const auto sheet = sheet_of(application, viewport);
                        check_picture(sheet);
                        const auto map = evo::map_layout(application, evo::theme(), viewport);
                        REQUIRE(map.has_value());
                        std::vector<kinetra::ui::Rect> panels{sheet.strip->layout.panel,
                                                              sheet.picture.bounds};
                        if (sheet.census)
                            panels.push_back(sheet.census->bounds);
                        if (sheet.chronicle)
                            panels.push_back(sheet.chronicle->bounds);
                        if (sheet.flows)
                            panels.push_back(rect_from(sheet.flows->bounds));
                        const auto brain = rect_from(
                            evo::brain_panel(viewport, evo::brain_lowered(application, viewport)).bounds);
                        for (std::size_t one = 0; one < panels.size(); ++one) {
                            CAPTURE(one);
                            CHECK(inside(panels[one], sheet.bounds));
                            if (one > 1)
                                CHECK_FALSE(overlap(panels[one], map->bounds));
                            if (chosen && (one > 1 || viewport.x >= 640))
                                CHECK_FALSE(overlap(panels[one], brain));
                            for (std::size_t two = one + 1; two < panels.size(); ++two)
                                CHECK_FALSE(overlap(panels[one], panels[two]));
                        }
                        if (chosen && viewport.x >= 640)
                            CHECK_FALSE(overlap(sheet.close, brain));
                        CHECK(rect_of(*session, "evo.hud.chronicle").has_value() ==
                              sheet.chronicle.has_value());
                        CHECK(rect_of(*session, "evo.hud.census").has_value() == sheet.census.has_value());
                        CHECK(rect_of(*session, "evo.hud.flows").has_value() == sheet.flows.has_value());
                        CHECK(unexplained(*session) == 0);
                        whole = whole || (sheet.census && sheet.chronicle);
                        bare = bare || (!sheet.census && !sheet.chronicle);
                        flows = flows || sheet.flows;
                        beside = beside || (chosen && sheet.picture.bounds.right() <= brain.left());
                    }
    CHECK(whole);
    CHECK(bare);
    CHECK(flows);
    CHECK(beside);
}

TEST_CASE("the film of the energy flows, 1920x1080 in debug mode with the statistics and the map open, shows "
          "the flows panel, and without debug mode it does not (#1071)") {
    constexpr Vec2 film{1920, 1080};
    evo::Application application(flowing_open_world());
    open_statistics(application);
    REQUIRE_FALSE(application.map_folded);
    CHECK_FALSE(sheet_of(application, film).flows.has_value());
    application.debug = true;
    CHECK(sheet_of(application, film).flows.has_value());
}

TEST_CASE("Evo's UPS meter stays full in every slow motion while the world keeps up (#1237)") {
    auto session = session_of(evo::Configuration::meadow, std::make_shared<kinetra_lab::GuideMemory>());
    auto &application = session->application();
    auto camera = window();
    SyntheticInput input;
    input.move_to(rest);
    application.statistics = application.debug = true;
    for (std::size_t speed = 0; speed < kinetra::TimeControl::speeds.size(); ++speed) {
        CAPTURE(application.time().speed());
        run(*session, input, camera, 240);
        double least = 1;
        for (int frame = 0; frame < 240; ++frame) {
            run(*session, input, camera, 1);
            const auto strip = debug_strip(application, camera.viewport);
            least = std::min(least, strip.rows.front()[1].meter.value());
        }
        CHECK(least >= 0.9);
        application.time().slower();
    }
}

TEST_CASE("Evo's UPS meter sets its rate by the SPEED rule, slower and faster than usual (#1237)") {
    auto session = session_of(evo::Configuration::meadow, std::make_shared<kinetra_lab::GuideMemory>());
    session->run_every_due_tick();
    auto &application = session->application();
    auto camera = window();
    SyntheticInput input;
    input.move_to(rest);
    application.statistics = application.debug = true;
    for (const auto &[speed, set] : {std::pair{0.5f, " / 30"}, std::pair{4.f, " / 240"}}) {
        CAPTURE(speed);
        application.change_rule(evo::LiveRule::speed, speed);
        run(*session, input, camera, 130);
        const auto ups = debug_strip(application, camera.viewport).rows.front()[1];
        CHECK(ups.value.ends_with(set));
        CHECK(ups.meter.value() == doctest::Approx(1).epsilon(0.1));
    }
}

TEST_CASE("Evo's statistics say Paused with an empty UPS meter while SETTINGS holds the world, and Running "
          "after RESUME (#1237)") {
    auto session = session_of(evo::Configuration::meadow, std::make_shared<kinetra_lab::GuideMemory>());
    auto &application = session->application();
    auto camera = window();
    SyntheticInput input;
    input.move_to(rest);
    application.statistics = application.debug = true;
    const auto first_row = [&] { return debug_strip(application, camera.viewport).rows.front(); };
    run(*session, input, camera, 120);
    CHECK(first_row()[0].value == "Running");
    CHECK(first_row()[1].meter.value() >= 0.9);
    click_card(*session, input, camera, "evo.settings.settings_button", rest);
    run(*session, input, camera, 120);
    CHECK(first_row()[0].value == "Paused");
    CHECK(first_row()[1].value == "0 / 60");
    CHECK(first_row()[1].meter == 0);
    click_card(*session, input, camera, "evo.settings.resume", rest);
    run(*session, input, camera, 120);
    CHECK(first_row()[0].value == "Running");
    CHECK(first_row()[1].meter.value() >= 0.9);
}

TEST_CASE(
    "on a phone one line's ladder stands on a second row under PLAY and LAB and keeps inside the window, "
    "in portrait and in landscape (#1057, #1202)") {
    for (const Vec2 viewport : {Vec2{360, 640}, Vec2{390, 844}, Vec2{844, 390}}) {
        INFO(viewport.x);
        PhoneScreen phone(evo::Configuration::one_line, viewport);
        const auto help = rect_of(*phone.session, "evo.hud.help");
        REQUIRE(help.has_value());
        const auto stats = rect_of(*phone.session, "evo.hud.stats"),
                   play = rect_of(*phone.session, "evo.lab.play"),
                   lab = rect_of(*phone.session, "evo.lab.lab");
        REQUIRE(stats.has_value());
        REQUIRE(play.has_value());
        REQUIRE(lab.has_value());
        CHECK(help->right() <= stats->left());
        CHECK(stats->right() < play->left());
        CHECK(lab->right() <= viewport.x);
        float left = 0;
        for (const auto *card :
             {"evo.line.child", "evo.line.camp", "evo.line.fire", "evo.line.hut", "evo.line.field"}) {
            INFO(card);
            const auto chip = rect_of(*phone.session, card);
            REQUIRE(chip.has_value());
            CHECK(chip->left() > left);
            CHECK(chip->top() >= lab->bottom());
            CHECK(chip->right() <= viewport.x);
            left = chip->right();
        }
    }
}

TEST_CASE("the map keeps its size where half the window has room for it: a desktop and a phone in landscape "
          "(#1057)") {
    for (const Vec2 viewport : {Vec2{1280, 800}, Vec2{1920, 1080}, Vec2{844, 390}}) {
        INFO(viewport.x);
        CHECK(evo::map_scale(evo::theme(), viewport) == kinetra::DebugMenu::scale(viewport));
    }
    for (const Vec2 viewport : {Vec2{360, 640}, Vec2{390, 844}}) {
        INFO(viewport.x);
        CHECK(evo::map_scale(evo::theme(), viewport) < kinetra::DebugMenu::scale(viewport));
    }
}

TEST_CASE(
    "on a small phone the open statistics leave the map open, and its fold folds only the map (#1200)") {
    PhoneScreen phone(evo::Configuration::open_world, {320, 568});
    auto &application = phone.application();
    REQUIRE_FALSE(application.statistics);
    REQUIRE_FALSE(application.map_folded);
    REQUIRE(count_shown(*phone.session, "evo.hud.next_group") == 2);

    phone.input.touch_tap(2, rect_of(*phone.session, "evo.hud.stats")->center());
    run(*phone.session, phone.input, phone.camera);
    REQUIRE(application.statistics);
    CHECK_FALSE(application.map_folded);
    const auto sheet = rect_of(*phone.session, "evo.hud.statistics");
    const auto fold = rect_of(*phone.session, "evo.hud.map_fold");
    REQUIRE(sheet.has_value());
    REQUIRE(fold.has_value());
    CHECK(fold->bottom() <= sheet->top());

    phone.input.touch_tap(3, fold->center());
    run(*phone.session, phone.input, phone.camera);
    CHECK(application.statistics);
    CHECK(application.map_folded);
}

TEST_CASE("on a phone the statistics sheet takes no pointer path from another control and gives none away: "
          "the overlays' legend, a chosen creature's brain panel, a finger that rests on or above it, and a "
          "short screen (#1200)") {
    SUBCASE("the overlays' legend ends above the sheet, and a tap on the close button leaves the legend") {
        for (const Vec2 viewport : {Vec2{320, 480}, Vec2{844, 390}}) {
            INFO(viewport.x);
            INFO(viewport.y);
            PhoneScreen phone(evo::Configuration::open_world, viewport);
            auto &application = phone.application();
            application.debug = true;
            application.overlays.territory = true;
            application.statistics = true;
            run(*phone.session, phone.input, phone.camera);
            const auto legend = rect_of(*phone.session, "evo.overlay.legend");
            const auto sheet = rect_of(*phone.session, "evo.hud.statistics");
            REQUIRE(legend.has_value());
            REQUIRE(sheet.has_value());
            INFO("legend " << legend->top() << " " << legend->bottom() << " sheet " << sheet->top());
            CHECK_FALSE(overlap(*legend, *sheet));
            const bool legend_open = application.legend_open;
            phone.input.touch_tap(2, rect_of(*phone.session, "evo.hud.statistics_close")->center());
            run(*phone.session, phone.input, phone.camera);
            CHECK_FALSE(application.statistics);
            CHECK(application.legend_open == legend_open);
        }
    }
    SUBCASE("a tap where the brain panel lies over the open sheet is the brain panel's") {
        PhoneScreen phone(evo::Configuration::open_world, {360, 640});
        auto &application = phone.application();
        application.statistics = true;
        const auto id = application.world().creatures().front().id;
        application.debug = true;
        application.follow(id);
        run(*phone.session, phone.input, phone.camera);
        REQUIRE(application.chosen());
        const auto panel = evo::brain_panel(phone.camera.viewport);
        const auto sheet = rect_of(*phone.session, "evo.hud.statistics");
        REQUIRE(sheet.has_value());
        const Vec2 under{std::max(panel.bounds.min.x, sheet->left()) + 4, sheet->top() + 4};
        REQUIRE_MESSAGE(panel.bounds.overlaps(kinetra::Aabb{under, under}),
                        "the brain panel lies over the sheet's top at this size");
        phone.input.touch_tap(2, under);
        run(*phone.session, phone.input, phone.camera);
        CHECK(application.statistics);
        REQUIRE(application.chosen());
        CHECK(application.chosen()->id == id);
    }
    SUBCASE(
        "a finger that rests on the sheet over a camp opens no menu, and without the sheet or above it the "
        "camp's menu gives stone") {
        PhoneScreen phone(evo::Configuration::open_world, {844, 390});
        auto &application = phone.application();
        application.statistics = true;
        run(*phone.session, phone.input, phone.camera);
        const auto sheet = rect_of(*phone.session, "evo.hud.statistics");
        REQUIRE(sheet.has_value());
        REQUIRE_FALSE(application.world().camps().empty());
        const Vec2 camp = application.world().camps().front().center;
        const auto rest_on = [&](Vec2 at) {
            phone.camera.position += camp - phone.camera.screen_to_world(at);
            open_hand(*phone.session, phone.input, phone.camera, at);
        };
        const Vec2 body{sheet->center().x, sheet->bottom() - 6}, meadow{sheet->center().x, sheet->top() - 60};
        const auto stones = [&] { return application.world().tally().hand_stones; };
        const auto given = stones();
        rest_on(body);
        CHECK_FALSE(hand_open(*phone.session));
        application.statistics = false;
        run(*phone.session, phone.input, phone.camera);
        rest_on(body);
        CHECK(hand_open(*phone.session));
        close_hand(*phone.session, phone.input, phone.camera);
        application.statistics = true;
        run(*phone.session, phone.input, phone.camera);
        rest_on(meadow);
        CHECK(application.statistics);
        press_line(*phone.session, phone.input, phone.camera, "evo.hand.stone");
        CHECK(stones() == given);
        press_line(*phone.session, phone.input, phone.camera, "evo.hand.stone");
        CHECK(application.statistics);
        CHECK(stones() > given);
    }
    SUBCASE("on a short screen the sheet stays below the top row, keeps every part inside, and drops whole "
            "rows but never the lives") {
        bool cut = false;
        for (const bool debug : {false, true})
            for (const Vec2 viewport : {Vec2{320, 480}, Vec2{480, 320}, Vec2{320, 568}, Vec2{320, 440},
                                        Vec2{360, 480}, Vec2{320, 420}, Vec2{300, 400}, Vec2{360, 440},
                                        Vec2{320, 380}, Vec2{480, 160}, Vec2{400, 180}, Vec2{480, 80}}) {
                INFO(viewport.x);
                INFO(viewport.y);
                CAPTURE(debug);
                PhoneScreen phone(evo::Configuration::open_world, viewport);
                auto &application = phone.application();
                application.statistics = true;
                application.debug = debug;
                run(*phone.session, phone.input, phone.camera);
                const auto sheet = sheet_of(application, viewport, true);
                CHECK(sheet.bounds.top() >= kinetra::SettingsOverlay::toolbar_height);
                CHECK(sheet.bounds.bottom() <= viewport.y + 0.5f);
                check_picture(sheet);
                CHECK(shows(*phone.session, "evo.hud.lives"));
                CHECK(sheet.strip.has_value() == debug);
                if (sheet.strip)
                    CHECK(inside(sheet.strip->layout.panel, sheet.bounds));
                cut = cut || !sheet.picture.curve;
            }
        CHECK_MESSAGE(cut, "at least one size is short enough that a row drops");
    }
}

TEST_CASE("on a phone Evo's explain card keeps clear of its touch buttons wherever the finger rests") {
    auto session = session_of(evo::Configuration::open_world, std::make_shared<kinetra_lab::GuideMemory>());
    kinetra_lab::testing::TouchSession touch{*session, window({844, 390})};
    touch.show_controls();
    REQUIRE(touch.shows("evo.hud.next_group"));
    const auto areas = kinetra_lab::testing::shown_areas(evo::touch_controls(), touch.camera.viewport);
    touch.tap_help();
    REQUIRE(session->explaining());
    const auto sweep = kinetra_lab::testing::sweep_explain_cards(touch, areas);
    CHECK(sweep.shown > 0);
    for (const Vec2 point : sweep.covering)
        FAIL_CHECK("the card covers a button with the finger at " << point.x << "," << point.y);
}

TEST_CASE("Evo hides its touch buttons for digits typed into its debug menu") {
    auto session = session_of(evo::Configuration::meadow, std::make_shared<kinetra_lab::GuideMemory>());
    kinetra_lab::testing::TouchSession touch{*session, window()};
    touch.show_controls();
    REQUIRE(touch.shows("evo.hud.next_group"));
    const auto seen = kinetra_lab::testing::type_digit_on_debug_row(touch, "evo.hud.next_group");
    REQUIRE_MESSAGE(seen.shown_with_finger, "the buttons show while a finger rests on the menu");
    CHECK_FALSE_MESSAGE(seen.shown_after_digit, "a digit the debug menu kept still hides them");
}

namespace {
std::unique_ptr<evo::Session> desktop_session(evo::Configuration configuration, kinetra::Camera2D &camera,
                                              SyntheticInput &input) {
    auto session = session_of(configuration, std::make_shared<kinetra_lab::GuideMemory>());
    session->application().time().set_paused(true);
    input.move_to(camera.viewport / 2);
    run(*session, input, camera);
    session->application().clear_selection();
    return session;
}

kinetra::ui::Rect open_sheet(kinetra_lab::Session &session, SyntheticInput &input,
                             kinetra::Camera2D &camera) {
    const auto stats = rect_of(session, "evo.hud.stats");
    REQUIRE(stats.has_value());
    input.move_to(stats->center()).click();
    run(session, input, camera);
    input.move_to(rest);
    run(session, input, camera);
    const auto sheet = rect_of(session, "evo.hud.statistics");
    REQUIRE(sheet.has_value());
    return *sheet;
}
}

TEST_CASE("on the desktop a right click on the open statistics sheet opens no menu of the world beneath it, "
          "where the same right click with the sheet closed does (#1200)") {
    for (const Vec2 viewport : {Vec2{1280, 800}, Vec2{640, 480}}) {
        for (const bool open : {false, true}) {
            INFO(viewport.x << (open ? " open" : " closed"));
            auto camera = window(viewport);
            SyntheticInput input;
            auto session = desktop_session(evo::Configuration::meadow, camera, input);
            auto &application = session->application();
            const Vec2 low{viewport.x == 640 ? 40.f : 640.f, viewport.y - 24};
            if (open)
                REQUIRE(open_sheet(*session, input, camera).contains(low));
            application.set_view(evo::View::lab);
            open_hand(*session, input, camera, low);
            CHECK(hand_open(*session) == !open);
            CHECK(application.statistics == open);
        }
    }
}

TEST_CASE("on the desktop a mouse drag that starts on the open statistics sheet moves no camera (#1200)") {
    auto camera = window();
    SyntheticInput input;
    auto session = desktop_session(evo::Configuration::meadow, camera, input);
    const auto sheet = open_sheet(*session, input, camera);
    const Vec2 grip{camera.viewport.x / 2, sheet.bottom() - 24};
    const auto start = camera.position;
    input.move_to(grip).press_button(kinetra::MouseButton::left);
    run(*session, input, camera, 1);
    input.move_to(grip - Vec2{120, 60});
    run(*session, input, camera, 1);
    input.release_button(kinetra::MouseButton::left);
    run(*session, input, camera, 1);
    CHECK(camera.position.x == doctest::Approx(start.x));
    CHECK(camera.position.y == doctest::Approx(start.y));
    CHECK(session->application().statistics);
}

TEST_CASE("on the desktop the open world keeps its map with the statistics open, and a click on the map's "
          "NEXT GROUP or fold reaches the map wherever the sheet lies behind it (#1200)") {
    for (const Vec2 viewport : {Vec2{1280, 800}, Vec2{1024, 768}, Vec2{640, 480}}) {
        for (const bool open : {false, true}) {
            INFO(viewport.x << "x" << viewport.y << (open ? " open" : " closed"));
            auto camera = window(viewport);
            SyntheticInput input;
            auto session = desktop_session(evo::Configuration::open_world, camera, input);
            auto &application = session->application();
            if (open)
                open_sheet(*session, input, camera);
            const auto next = rect_of(*session, "evo.hud.next_group");
            REQUIRE(next.has_value());
            const auto start = camera.position;
            input.move_to(next->center()).click();
            run(*session, input, camera);
            input.move_to(rest);
            run(*session, input, camera);
            CHECK(distance(camera.position, start) > 1.f);
            CHECK(application.statistics == open);
            const auto fold = rect_of(*session, "evo.hud.map_fold");
            REQUIRE(fold.has_value());
            input.move_to(fold->center()).click();
            run(*session, input, camera);
            CHECK(application.map_folded);
            CHECK(application.statistics == open);
        }
    }
}

TEST_CASE("the statistics sheet never reaches STATS: on every window, by mouse and by touch, STATS opens the "
          "sheet and closes it again from the same place (#1200)") {
    for (const Vec2 viewport :
         {Vec2{1280, 800}, Vec2{640, 480}, Vec2{480, 320}, Vec2{320, 240}, Vec2{320, 180}}) {
        INFO("mouse " << viewport.x << "x" << viewport.y);
        auto camera = window(viewport);
        SyntheticInput input;
        auto session = desktop_session(evo::Configuration::meadow_with_camps, camera, input);
        auto &application = session->application();
        const auto stats = rect_of(*session, "evo.hud.stats");
        REQUIRE(stats.has_value());
        const auto sheet = open_sheet(*session, input, camera);
        REQUIRE(application.statistics);
        CHECK(sheet.top() >= stats->bottom());
        CHECK(sheet.bottom() == doctest::Approx(viewport.y));
        input.move_to(stats->center()).click();
        run(*session, input, camera);
        CHECK_FALSE(application.statistics);
    }
    for (const Vec2 viewport :
         {Vec2{390, 844}, Vec2{844, 390}, Vec2{568, 320}, Vec2{480, 320}, Vec2{320, 240}}) {
        INFO("touch " << viewport.x << "x" << viewport.y);
        PhoneScreen phone(evo::Configuration::meadow_with_camps, viewport);
        auto &application = phone.application();
        const auto stats = rect_of(*phone.session, "evo.hud.stats");
        REQUIRE(stats.has_value());
        phone.input.touch_tap(7, stats->center());
        run(*phone.session, phone.input, phone.camera);
        REQUIRE(application.statistics);
        const auto sheet = rect_of(*phone.session, "evo.hud.statistics");
        REQUIRE(sheet.has_value());
        CHECK(sheet->top() >= stats->bottom());
        CHECK(sheet->size.y >= viewport.y / 3 - 0.5f);
        phone.input.touch_tap(8, stats->center());
        run(*phone.session, phone.input, phone.camera);
        CHECK_FALSE(application.statistics);
    }
}

TEST_CASE("in debug mode STATS opens the statistics from its cell after DEBUG, and DEBUG's cell before it "
          "leaves them closed (#1200)") {
    auto camera = window();
    SyntheticInput input;
    auto session = desktop_session(evo::Configuration::meadow, camera, input);
    auto &application = session->application();
    application.debug = true;
    run(*session, input, camera);
    const auto stats = rect_of(*session, "evo.hud.stats");
    REQUIRE(stats.has_value());
    const auto moved = evo::stats_button(true), plain = evo::stats_button(false);
    CHECK(stats->left() == doctest::Approx(moved.left()));
    CHECK(moved.left() >= plain.right());
    input.move_to(plain.center()).click();
    run(*session, input, camera);
    CHECK_FALSE(application.statistics);
    input.move_to(rest);
    run(*session, input, camera);
    input.move_to(stats->center()).click();
    run(*session, input, camera);
    CHECK(application.statistics);
}

TEST_CASE("on a phone GIF and STATS stand side by side, and each tap reaches only its own button (#498)") {
    constexpr auto shown = kinetra::GifButton::shown;
    const Vec2 gif = kinetra::SettingsOverlay::gif_cell(shown).center();
    for (const Vec2 viewport : {Vec2{320, 568}, Vec2{390, 844}, Vec2{844, 390}})
        for (const bool debug : {false, true}) {
            INFO(viewport.x << "x" << viewport.y << " debug " << debug);
            auto guide = std::make_shared<kinetra_lab::GuideMemory>();
            guide->gif = std::make_shared<kinetra_lab::GifPress>();
            auto session = session_of(evo::Configuration::meadow, guide);
            auto camera = window(viewport);
            auto &application = session->application();
            application.debug = debug;
            application.time().set_paused(true);
            SyntheticInput input;
            wake_touch(*session, input, camera, {viewport.x / 2, viewport.y / 3});
            const auto stats = rect_of(*session, "evo.hud.stats");
            REQUIRE(stats.has_value());
            CHECK(stats->left() >= kinetra::SettingsOverlay::gif_cell(shown).right());
            CHECK(stats->right() <= viewport.x);
            CHECK_FALSE(guide->gif->take());
            input.touch_tap(2, gif);
            run(*session, input, camera);
            CHECK(guide->gif->take());
            CHECK_FALSE(application.statistics);
            input.touch_tap(3, stats->center());
            run(*session, input, camera);
            CHECK_FALSE(guide->gif->take());
            CHECK(application.statistics);
        }
}

TEST_CASE("beside GIF the narrow bar keeps STATS, RULES, PLAY and LAB apart and whole (#498)") {
    for (const auto configuration : {evo::Configuration::one_line, evo::Configuration::open_world})
        for (const Vec2 viewport : {Vec2{320, 568}, Vec2{360, 640}, Vec2{390, 844}, Vec2{844, 390}})
            for (const bool debug : {false, true}) {
                INFO(viewport.x << "x" << viewport.y << " debug " << debug);
                auto guide = std::make_shared<kinetra_lab::GuideMemory>();
                guide->gif = std::make_shared<kinetra_lab::GifPress>();
                auto session = session_of(configuration, guide);
                auto camera = window(viewport);
                auto &application = session->application();
                application.debug = debug;
                application.set_view(evo::View::lab);
                application.rules_open = false;
                application.time().set_paused(true);
                SyntheticInput input;
                wake_touch(*session, input, camera, {viewport.x / 2, viewport.y / 2});
                float free = kinetra::SettingsOverlay::gif_cell(kinetra::GifButton::shown).right();
                for (const std::string_view card :
                     {"evo.hud.stats", "evo.lab.rules", "evo.lab.play", "evo.lab.lab"}) {
                    INFO(card);
                    const auto button = rect_of(*session, card);
                    REQUIRE(button.has_value());
                    CHECK(button->left() >= free);
                    CHECK(button->size.x >= kinetra::text_width(card.ends_with("play") ? "PLAY" : "LAB"));
                    free = button->right();
                }
                CHECK(free <= viewport.x);
                CHECK_FALSE(rect_of(*session, "evo.lab.rule_panel").has_value());
                input.touch_tap(2, rect_of(*session, "evo.lab.rules")->center());
                run(*session, input, camera);
                CHECK(rect_of(*session, "evo.lab.rule_panel").has_value());
                input.touch_tap(3, rect_of(*session, "evo.lab.play")->center());
                run(*session, input, camera);
                CHECK_FALSE(application.lab());
                CHECK_FALSE(guide->gif->take());
            }
}

TEST_CASE(
    "on the desktop the open sheet holds the flows and the chronicle as well, with and without a chosen "
    "creature (#1200)") {
    auto settings = settings_of(evo::Configuration::settlers);
    settings.ecology = evo::Ecology::flow;
    std::mt19937 random(7);
    std::vector<evo::Founder> founders{{evo::Brain::random(random, 0.6f), 0},
                                       {evo::Brain::random(random, 0.6f), 1}};
    auto session = evo::create_session(7, std::move(founders), settings,
                                       std::make_shared<kinetra_lab::GuideMemory>(), std::nullopt);
    auto &application = session->application();
    auto camera = window();
    SyntheticInput input;
    input.move_to(rest);
    REQUIRE(application.world().plants() != nullptr);
    REQUIRE(
        run_until(*session, input, camera, [&] { return !application.world().chronicle().empty(); }, 20000));
    application.time().set_paused(true);
    application.clear_selection();
    application.debug = true;
    run(*session, input, camera);
    open_sheet(*session, input, camera);
    for (const bool chosen : {false, true}) {
        INFO("chosen " << chosen);
        if (chosen)
            REQUIRE(follow(application, [](const evo::Creature &) { return true; }));
        run(*session, input, camera);
        const auto sheet = rect_of(*session, "evo.hud.statistics");
        REQUIRE(sheet.has_value());
        for (const std::string_view card : {"evo.hud.flows", "evo.hud.chronicle", "evo.hud.census"}) {
            INFO(card);
            const auto panel = rect_of(*session, card);
            if (chosen && !panel)
                continue;
            REQUIRE(panel.has_value());
            CHECK(inside(*panel, *sheet));
        }
    }
}

namespace {
struct Screen {
    Vec2 viewport;
    bool touch;
};
constexpr Screen screens[]{
    {{1280, 800}, false}, {{640, 480}, false}, {{390, 844}, true}, {{360, 640}, true}, {{844, 390}, true}};

struct Window {
    std::unique_ptr<evo::Session> session;
    kinetra::Camera2D camera;
    SyntheticInput input;
    bool touch;
    std::int64_t finger{10};

    Window(evo::Configuration configuration, Screen screen)
        : Window(session_of(configuration, std::make_shared<kinetra_lab::GuideMemory>()), screen) {}
    Window(std::unique_ptr<evo::Session> given, Screen screen)
        : session(std::move(given)), camera(window(screen.viewport)), touch(screen.touch) {
        application().time().set_paused(true);
        const Vec2 free = screen.viewport * 0.5f;
        if (touch)
            wake_touch(*session, input, camera, free);
        else
            input.move_to(free);
        frames();
        application().clear_selection();
        frames();
    }
    evo::Application &application() { return session->application(); }
    void frames(int count = 3) { run(*session, input, camera, count); }
    bool sees(std::string_view card) const { return shows(*session, card); }
    void press(Vec2 at) {
        if (touch)
            input.touch_tap(finger++, at);
        else
            input.move_to(at).click();
        frames();
    }
    void press(std::string_view card) {
        INFO(card);
        const auto rect = rect_of(*session, card);
        REQUIRE(rect.has_value());
        press(rect->center());
    }
    void open_lab() {
        press("evo.lab.lab");
        REQUIRE(application().lab());
    }
    const evo::Creature &press_creature() {
        if (const auto rules = rect_of(*session, "evo.lab.rule_panel");
            rules && rules->contains(camera.viewport / 2))
            press("evo.lab.rule_close");
        const auto &creature = application().world().creatures().front();
        camera.position = creature.position;
        press(camera.world_to_screen(creature.position));
        REQUIRE(application().chosen());
        return *application().chosen();
    }
};
}

TEST_CASE("by mouse and by finger LAB and PLAY switch the view and move nothing: the tick, the camera, the "
          "chosen creature and the fingerprint stay (#1202)") {
    for (const auto &screen : screens) {
        CAPTURE(screen.viewport.x);
        Window seen(evo::Configuration::meadow_with_camps, screen);
        auto &application = seen.application();
        seen.press_creature();
        const auto fingerprint = application.world().fingerprint();
        const auto ticks = application.world().ticks();
        const auto chosen = application.chosen()->id;
        const auto camera = seen.camera;
        CHECK_FALSE_MESSAGE(seen.sees("evo.lab.panel"), "a press in PLAY only follows");
        for (const auto *card :
             {"evo.lab.lab", "evo.lab.lab", "evo.lab.play", "evo.lab.play", "evo.lab.lab"}) {
            seen.press(card);
            CHECK(application.lab() == (std::string_view(card) == "evo.lab.lab"));
            CHECK(seen.sees("evo.lab.panel") == application.lab());
            CHECK(seen.sees("evo.lab.see") == application.lab());
            CHECK_MESSAGE(shows(*seen.session, "evo.object.reach", true) == application.lab(),
                          "PLAY draws no senses around the followed creature");
            REQUIRE(application.chosen());
            CHECK(application.chosen()->id == chosen);
            CHECK(seen.camera.position == camera.position);
            CHECK(seen.camera.pixels_per_unit == camera.pixels_per_unit);
            CHECK(application.world().ticks() == ticks);
            CHECK(application.world().fingerprint() == fingerprint);
        }
    }
}

TEST_CASE("in LAB a press on a creature opens its panel, x closes it and leaves the creature followed, the "
          "tabs switch, and FOLLOW lets the camera go (#1202)") {
    for (const auto &screen : screens) {
        CAPTURE(screen.viewport.x);
        Window seen(evo::Configuration::meadow_with_camps, screen);
        auto &application = seen.application();
        seen.open_lab();
        CHECK_FALSE(seen.sees("evo.lab.panel"));
        seen.press_creature();
        CHECK(seen.sees("evo.lab.panel"));
        CHECK(seen.sees("evo.lab.title"));
        CHECK_FALSE_MESSAGE(seen.sees("evo.brain.panel"), "the whole brain is debug mode's");
        CHECK(unexplained(*seen.session) == 0);
        seen.press("evo.lab.close");
        CHECK_FALSE(seen.sees("evo.lab.panel"));
        REQUIRE(application.chosen());
        CHECK(application.camera_locked());
        const auto start = seen.camera.position;
        seen.press_creature();
        CHECK(seen.sees("evo.lab.panel"));
        CHECK(kinetra::distance(start, seen.camera.position) < 1);

        const std::array<std::string_view, 3> tabs{"evo.lab.tab_senses", "evo.lab.tab_goal",
                                                   "evo.lab.tab_brain"};
        const std::array<std::string_view, 3> bodies{"evo.lab.food", "evo.lab.goal", "evo.lab.brain"};
        const bool tabbed = seen.sees(tabs[0]);
        CHECK(tabbed == (screen.viewport.x != 1280));
        for (std::size_t tab = 0; tab < tabs.size() && tabbed; ++tab) {
            seen.press(tabs[tab]);
            for (std::size_t body = 0; body < bodies.size(); ++body) {
                CAPTURE(bodies[body]);
                CHECK(seen.sees(bodies[body]) == (body == tab));
            }
            CHECK(unexplained(*seen.session) == 0);
        }
        if (!tabbed)
            for (const auto body : bodies)
                CHECK(seen.sees(body));
        else
            seen.press("evo.lab.tab_goal");
        REQUIRE(application.camera_locked());
        seen.press("evo.lab.follow");
        CHECK_FALSE(application.camera_locked());
        CHECK(seen.sees("evo.lab.panel"));
        seen.press("evo.lab.follow");
        CHECK(application.camera_locked());
    }
}

namespace {
Window friends_window(Screen screen, bool bonds = true) {
    Window seen(evo::create_session(evo::testing::family_and_friends(bonds),
                                    std::make_shared<kinetra_lab::GuideMemory>()),
                screen);
    seen.application().set_view(evo::View::lab);
    seen.application().lab_tab = evo::LabTab::goal;
    seen.frames();
    return seen;
}

std::optional<evo::LabPanel> panel_shown(Window &seen) {
    const auto controls = touched_controls(seen.camera.viewport);
    return evo::lab_panel(seen.application(), seen.camera.viewport, seen.touch ? &controls : nullptr,
                          evo::theme());
}

std::vector<evo::RelationRow> relations_shown(Window &seen) {
    const auto panel = panel_shown(seen);
    return panel ? evo::relation_rows(seen.application(), *panel) : std::vector<evo::RelationRow>{};
}

void press_name(Window &seen, std::string_view card, std::size_t name) {
    const auto rows = relations_shown(seen);
    const auto row = std::ranges::find(rows, card, &evo::RelationRow::card);
    REQUIRE(row != rows.end());
    REQUIRE(name < row->names.size());
    const auto shown = rect_of(*seen.session, card);
    REQUIRE(shown.has_value());
    seen.press(shown->corner - row->bounds.corner + row->names[name].bounds.center());
}
}

TEST_CASE("the panel names the followed creature's partner, parents and children and counts whom it knows, "
          "and a press on a name goes there (#638)") {
    for (const auto &screen : screens) {
        CAPTURE(screen.viewport.x);
        auto seen = friends_window(screen);
        auto &application = seen.application();
        const auto id = [&](std::size_t creature) { return application.world().creatures()[creature].id; };
        application.follow(id(0));
        seen.frames();
        const auto rows = relations_shown(seen);
        REQUIRE(rows.size() == 4);
        CHECK(rows[0].names.front().id == id(1));
        CHECK(rows[1].names.front().words == "NONE");
        CHECK(rows[2].names.front().id == id(3));
        CHECK(rows[3].names.front().words == "2 CREATURES");
        const auto panel = panel_shown(seen);
        for (std::size_t row = 0; row < rows.size(); ++row) {
            CAPTURE(rows[row].label);
            CHECK(seen.sees(rows[row].card));
            CHECK(inside(rows[row].bounds, panel->bounds));
            CHECK_FALSE(overlap(rows[row].bounds, *panel->goal));
            CHECK_FALSE((panel->brain && overlap(rows[row].bounds, *panel->brain)));
            for (std::size_t other = row + 1; other < rows.size(); ++other)
                CHECK_FALSE(overlap(rows[row].bounds, rows[other].bounds));
            for (const auto &name : rows[row].names)
                CHECK(inside(name.bounds, rows[row].bounds));
        }
        CHECK(unexplained(*seen.session) == 0);

        const auto ticks = application.world().ticks();
        press_name(seen, "evo.lab.children", 0);
        REQUIRE(application.inspected());
        CHECK(application.inspected()->id == id(3));
        CHECK(application.camera_locked());
        press_name(seen, "evo.lab.parents", 0);
        REQUIRE(application.inspected());
        CHECK(application.inspected()->id == id(0));
        press_name(seen, "evo.lab.partner", 0);
        REQUIRE(application.inspected());
        CHECK(application.inspected()->id == id(1));
        press_name(seen, "evo.lab.knows", 0);
        CHECK(application.inspected()->id == id(1));
        CHECK(application.world().ticks() == ticks);
    }
}

TEST_CASE("the panel and the line in the world say that a fed grazer goes to its partner, on every screen "
          "(#638)") {
    auto settings = evo::testing::choosing(2, 2);
    settings.bonds.acts.stays_near = true;
    const evo::Founder still{evo::testing::steady(0, 0), 0};
    evo::World world(settings, 1, std::vector{still});
    world = evo::testing::with_creature_at(world, 0, {-3, 0});
    world = evo::testing::with_creature_at(world, 1, {3, 0});
    world = evo::testing::with_energy(world, 0, settings.breed_energy * 1.05f);
    world = evo::testing::befriended(world, {{1, 2}});
    std::vector<Screen> sizes(std::begin(screens), std::end(screens));
    sizes.insert(sizes.end(), {{{667, 375}, true}, {{740, 360}, true}});
    for (const auto &screen : sizes) {
        CAPTURE(screen.viewport.x);
        CAPTURE(screen.viewport.y);
        Window seen(evo::create_session(world, std::make_shared<kinetra_lab::GuideMemory>()), screen);
        auto &application = seen.application();
        application.set_view(evo::View::lab);
        application.lab_tab = evo::LabTab::goal;
        application.time().set_paused(true);
        application.follow(1);
        seen.frames();
        const auto panel = panel_shown(seen);
        REQUIRE(panel.has_value());
        REQUIRE(panel->goal.has_value());
        REQUIRE(application.inspected());
        const auto words = evo::goal_words(application.world(), *application.inspected());
        CHECK(words == "To its partner");
        CHECK(kinetra::text_width(words) <= panel->goal->size.x);
        CHECK(shows(*seen.session, "evo.object.goal", true));
        application.follow(2);
        seen.frames();
        CHECK_FALSE(shows(*seen.session, "evo.object.goal", true));
    }
}

TEST_CASE("a press on words of the panel's rows that name nobody alive goes nowhere, however close the names "
          "above and below them (#638)") {
    const auto family = evo::testing::family_and_friends();
    REQUIRE(family.creatures().size() == 4);
    const auto parent = family.creatures()[0].id, child = family.creatures()[3].id;
    auto orphaned = evo::testing::with_last_days(family, {{0, evo::Cause::aged}});
    evo::testing::run(orphaned, 1);
    REQUIRE(orphaned.creatures().size() == 3);
    std::vector<Screen> sizes(std::begin(screens), std::end(screens));
    sizes.push_back({{667, 375}, true});
    for (const auto &screen : sizes) {
        CAPTURE(screen.viewport.x);
        CAPTURE(screen.touch);
        const auto stays = [&](const evo::World &world, std::uint32_t followed, std::string_view card,
                               std::string_view words) {
            CAPTURE(words);
            Window seen(evo::create_session(world, std::make_shared<kinetra_lab::GuideMemory>()), screen);
            auto &application = seen.application();
            application.set_view(evo::View::lab);
            application.lab_tab = evo::LabTab::goal;
            application.follow(followed);
            seen.frames();
            const auto rows = relations_shown(seen);
            const auto row = std::ranges::find(rows, card, &evo::RelationRow::card);
            REQUIRE(row != rows.end());
            REQUIRE(row->names.front().words.ends_with(words));
            const auto place = seen.camera.position;
            press_name(seen, card, 0);
            REQUIRE(application.inspected());
            CHECK(application.inspected()->id == followed);
            CHECK(application.camera_locked());
            CHECK(application.lab_tab == evo::LabTab::goal);
            CHECK(seen.camera.position == place);
            CHECK_FALSE(seen.sees("evo.brain.naming"));
        };
        stays(family, parent, "evo.lab.parents", "NONE");
        stays(family, parent, "evo.lab.knows", "2 CREATURES");
        stays(family, child, "evo.lab.children", "NONE YET");
        stays(orphaned, child, "evo.lab.parents", "GONE");
    }
}

TEST_CASE("PARENTS names two parents side by side in every window, a press on either goes there, and one "
          "that is gone keeps its place and goes nowhere (#638)") {
    const auto family = evo::testing::couple_with_a_child();
    REQUIRE(family.creatures().size() == 3);
    auto widowed = evo::testing::with_last_days(family, {{1, evo::Cause::aged}});
    evo::testing::run(widowed, 1);
    REQUIRE(widowed.creatures().size() == 2);
    std::vector<Screen> sizes(std::begin(screens), std::end(screens));
    for (const bool touch : {false, true}) {
        sizes.push_back({{667, 375}, touch});
        sizes.push_back({{740, 360}, touch});
    }
    for (const auto &screen : sizes)
        for (const auto named : {std::string_view{}, std::string_view{"WWWWWWWWWWWWWWWWWWWWWWWW"}}) {
            CAPTURE(screen.viewport.x);
            CAPTURE(screen.touch);
            CAPTURE(named);
            const auto shown = [&](const evo::World &world) {
                Window seen(evo::create_session(world, std::make_shared<kinetra_lab::GuideMemory>()), screen);
                auto &application = seen.application();
                application.set_view(evo::View::lab);
                application.lab_tab = evo::LabTab::goal;
                for (const auto &creature : world.creatures()) {
                    application.follow(creature.id);
                    application.rename_selected(named);
                }
                application.follow(3);
                seen.frames();
                return seen;
            };
            const auto parents = [](Window &seen) {
                const auto rows = relations_shown(seen);
                const auto row = std::ranges::find(rows, "evo.lab.parents", &evo::RelationRow::card);
                REQUIRE(row != rows.end());
                REQUIRE(row->names.size() == 2);
                for (const auto &name : row->names) {
                    CAPTURE(name.words);
                    CHECK(inside(name.bounds, row->bounds));
                    CHECK(name.scale >= 1);
                    CHECK(name.words.find('+') == std::string::npos);
                }
                CHECK(row->names[0].bounds.right() < row->names[1].bounds.left());
                return row->names;
            };
            for (const std::size_t parent : {0u, 1u}) {
                auto seen = shown(family);
                REQUIRE(parents(seen)[parent].id == parent + 1);
                press_name(seen, "evo.lab.parents", parent);
                REQUIRE(seen.application().inspected());
                CHECK(seen.application().inspected()->id == parent + 1);
            }
            auto seen = shown(widowed);
            const auto names = parents(seen);
            CHECK(names[0].id == 1);
            CHECK(names[1].words.ends_with(", GONE"));
            CHECK_FALSE(names[1].id.has_value());
            press_name(seen, "evo.lab.parents", 1);
            REQUIRE(seen.application().inspected());
            CHECK(seen.application().inspected()->id == 3);
        }
}

TEST_CASE("the card of a bond names the seconds side by side that the rule asks of the fondest and of the "
          "least fond (#638)") {
    const evo::BondSettings rule;
    const auto seconds = [&](float times) {
        return std::to_string(static_cast<int>(std::lround(rule.bond / (rule.closeness * times))));
    };
    const auto cards = evo::evo_cards();
    const auto *card = cards.find("evo.object.bond");
    REQUIRE(card);
    CHECK(card->why.find("takes " + seconds(2) + " to " + seconds(0.5f) + " seconds") !=
          std::string_view::npos);
}

TEST_CASE("a line of a young child that is gold has one card, and the line to the other parent keeps its "
          "own (#638)") {
    for (const auto &[view_name, view] : kinetra_lab::testing::scene_views) {
        CAPTURE(view_name);
        const auto guide = std::make_shared<kinetra_lab::GuideMemory>();
        guide->view = view;
        Window seen(evo::create_session(evo::testing::couple_with_a_child(), guide), screens[0]);
        auto &application = seen.application();
        application.set_view(evo::View::lab);
        application.time().set_paused(true);
        const auto lines = [&](std::string_view card) {
            const auto entries = seen.session->explained().entries();
            return std::ranges::count_if(
                entries, [&](const auto &entry) { return entry.world && entry.card == card; });
        };
        application.clear_selection();
        seen.frames();
        CHECK(lines("evo.object.parent_line") == 2);
        CHECK(lines("evo.object.family") == 0);
        for (const std::uint32_t followed : {1u, 2u, 3u}) {
            CAPTURE(followed);
            application.follow(followed);
            seen.frames();
            CHECK(lines("evo.object.parent_line") == (followed == 3 ? 0 : 1));
            CHECK(lines("evo.object.family") == (followed == 3 ? 2 : 1));
            CHECK(unexplained(*seen.session) == 0);
        }
        application.clear_selection();
        application.toggle(evo::SeeLayer::bonds);
        seen.frames();
        CHECK(lines("evo.object.parent_line") == 0);
        CHECK(lines("evo.object.family") == 2);
    }
}

TEST_CASE("without bonds the panel keeps PARENTS and CHILDREN, and nothing tells of partners (#638)") {
    for (const auto &screen : screens) {
        CAPTURE(screen.viewport.x);
        auto seen = friends_window(screen, false);
        auto &application = seen.application();
        application.follow(application.world().creatures()[0].id);
        seen.frames();
        CHECK(relations_shown(seen).size() == 2);
        CHECK(seen.sees("evo.lab.parents"));
        CHECK(seen.sees("evo.lab.children"));
        for (const auto *card : {"evo.lab.partner", "evo.lab.knows", "evo.lab.see_bonds"})
            CHECK_FALSE(seen.sees(card));
        CHECK(shows(*seen.session, "evo.object.family", true));
        for (const auto *card : {"evo.object.bond", "evo.object.acquaintance"})
            CHECK_FALSE(shows(*seen.session, card, true));
    }
}

TEST_CASE("many children fit on one row with a count of those left out (#638)") {
    auto settings = evo::testing::calm(1, 12);
    settings.energy_limit = 1000;
    settings.breed_energy = 2.5f;
    evo::World world(settings, 3, std::vector<evo::Founder>{{evo::testing::steady(0, 0), 0}});
    world = evo::testing::with_energy(world, 0, 2.5f + 2 * 11);
    evo::testing::run(world, 30);
    REQUIRE(world.creatures().size() == 12);
    for (const auto &screen : screens) {
        CAPTURE(screen.viewport.x);
        Window seen(evo::create_session(world, std::make_shared<kinetra_lab::GuideMemory>()), screen);
        seen.application().set_view(evo::View::lab);
        seen.application().lab_tab = evo::LabTab::goal;
        seen.application().follow(world.creatures()[0].id);
        seen.frames();
        const auto rows = relations_shown(seen);
        REQUIRE(rows.size() == 2);
        const auto &names = rows[1].names;
        REQUIRE(names.size() > 1);
        CHECK(names.back().words == "+" + std::to_string(11 - (names.size() - 1)));
        CHECK_FALSE(names.back().id.has_value());
        CHECK(names.back().bounds.right() <= rows[1].bounds.right());
    }
}

TEST_CASE(
    "in an old world, where the numbers of the creatures are long, every name of the panel's rows and the "
    "count of those left out stay inside their row (#638)") {
    auto settings = evo::testing::calm(3, 10);
    settings.energy_limit = 1000;
    settings.breed_energy = 2.5f;
    settings.bodies = false;
    settings.mutation_chance = 0;
    settings.bonds.on = true;
    evo::World world(settings, 3, std::vector<evo::Founder>{{evo::testing::steady(0, 0), 0}});
    for (std::size_t creature = 0; creature < 3; ++creature)
        world = evo::testing::with_creature_at(world, creature, {static_cast<float>(creature), 0});
    world = evo::testing::with_energy(world, 0, 2.5f + 2 * 7);
    world = evo::testing::stores::restored(
        evo::testing::stores::changed(evo::testing::stored(world), "\nnext 4 ", "\nnext 1234 "), settings);
    evo::testing::run(world, 12 * evo::ticks_per_second(settings));
    REQUIRE(world.creatures().size() == 10);
    REQUIRE(world.creatures()[3].id == 1234);
    std::vector<Screen> sizes(std::begin(screens), std::end(screens));
    sizes.push_back({{667, 375}, true});
    sizes.push_back({{740, 360}, false});
    for (const auto &screen : sizes) {
        CAPTURE(screen.viewport.x);
        Window seen(evo::create_session(world, std::make_shared<kinetra_lab::GuideMemory>()), screen);
        seen.application().set_view(evo::View::lab);
        seen.application().lab_tab = evo::LabTab::goal;
        for (const std::size_t followed : {0u, 1u, 3u}) {
            CAPTURE(followed);
            seen.application().follow(world.creatures()[followed].id);
            seen.frames();
            const auto rows = relations_shown(seen);
            REQUIRE(rows.size() == 4);
            for (const auto &row : rows)
                for (const auto &name : row.names) {
                    CAPTURE(name.words);
                    CHECK(inside(name.bounds, row.bounds));
                }
        }
    }
}

TEST_CASE(
    "the longest names a player can give, and a parent that is gone, stay inside their row in low windows "
    "of every width (#638)") {
    const auto family = evo::testing::family_and_friends();
    REQUIRE(family.creatures().size() == 4);
    const auto child = family.creatures()[3].id;
    auto orphaned = evo::testing::with_last_days(family, {{0, evo::Cause::aged}});
    evo::testing::run(orphaned, 1);
    REQUIRE(orphaned.creatures().size() == 3);
    int two_columns = 0;
    for (const float width : {320.f, 360.f, 568.f, 667.f, 740.f, 844.f, 1280.f})
        for (const float height : {320.f, 360.f, 375.f, 430.f})
            for (const bool touch : {false, true}) {
                CAPTURE(width);
                CAPTURE(height);
                CAPTURE(touch);
                const auto rows_of = [&](const evo::World &world, std::string_view named) {
                    Window seen(evo::create_session(world, std::make_shared<kinetra_lab::GuideMemory>()),
                                {{width, height}, touch});
                    auto &application = seen.application();
                    application.set_view(evo::View::lab);
                    application.lab_tab = evo::LabTab::goal;
                    for (const auto &creature : world.creatures()) {
                        application.follow(creature.id);
                        application.rename_selected(named);
                    }
                    application.follow(child);
                    seen.frames();
                    auto rows = relations_shown(seen);
                    for (const auto &row : rows)
                        for (const auto &name : row.names) {
                            CAPTURE(name.words);
                            CHECK(inside(name.bounds, row.bounds));
                            CHECK(name.scale >= 1);
                        }
                    return rows;
                };
                const auto named = rows_of(family, std::string(24, 'W'));
                if (named.empty())
                    continue;
                REQUIRE(named.size() == 4);
                two_columns += named[0].bounds.left() < named[3].bounds.left();
                for (const std::size_t row : {0u, 1u}) {
                    CHECK(named[row].names.front().words.starts_with("WWWW"));
                    CHECK(named[row].names.front().id.has_value());
                }
                const auto alone = rows_of(orphaned, "");
                REQUIRE(alone.size() == 4);
                const auto &parent = alone[1].names.front();
                CHECK(parent.words.ends_with("1, GONE"));
                CHECK_FALSE(parent.id.has_value());
                const auto &partner = alone[0].names.front();
                REQUIRE(partner.id.has_value());
                CHECK((partner.words == "GRAZER " + std::to_string(*partner.id) ||
                       partner.words.ends_with(std::to_string(*partner.id) + " OF DOTIO")));
            }
    CHECK(two_columns > 0);
}

TEST_CASE("BONDS stands after DENSITY in a world with bonds, is off at first and draws everybody's, while "
          "the followed creature's own lines need no button (#638)") {
    for (const auto &screen : screens) {
        CAPTURE(screen.viewport.x);
        auto seen = friends_window(screen);
        auto &application = seen.application();
        const auto lines = [&](std::string_view card) {
            const auto entries = seen.session->explained().entries();
            return std::ranges::count_if(
                entries, [&](const auto &entry) { return entry.world && entry.card == card; });
        };
        const auto layers = evo::see_row_layers(application);
        REQUIRE(layers.size() == evo::see_layers.size() + 1);
        CHECK(layers[4] == evo::SeeLayer::density);
        CHECK(layers[5] == evo::SeeLayer::bonds);
        CHECK_FALSE(application.sees(evo::SeeLayer::bonds));
        CHECK(lines("evo.object.bond") == 0);
        CHECK(lines("evo.object.family") == 0);

        application.see_scroll = 1000;
        seen.frames();
        seen.press("evo.lab.see_bonds");
        CHECK(application.sees(evo::SeeLayer::bonds));
        CHECK(lines("evo.object.bond") == 5);
        CHECK(lines("evo.object.family") == 1);
        CHECK(unexplained(*seen.session) == 0);
        seen.press("evo.lab.see_bonds");
        CHECK_FALSE(application.sees(evo::SeeLayer::bonds));
        CHECK(lines("evo.object.bond") == 0);

        application.follow(application.world().creatures()[3].id);
        seen.frames();
        CHECK(lines("evo.object.bond") == 2);
        CHECK(lines("evo.object.family") == 1);
        application.toggle(evo::SeeLayer::family);
        seen.frames();
        CHECK(lines("evo.object.family") == 1);
        application.set_view(evo::View::play);
        seen.frames();
        CHECK(lines("evo.object.bond") == 0);
        CHECK(lines("evo.object.family") == 0);
    }
}

TEST_CASE("RENAME in LAB's panel takes a name by the keyboard (#1202)") {
    for (const Screen screen : {screens[0], screens[1]}) {
        CAPTURE(screen.viewport.x);
        Window seen(evo::Configuration::meadow, screen);
        auto &application = seen.application();
        seen.open_lab();
        seen.press_creature();
        application.lab_tab = evo::LabTab::goal;
        seen.frames();
        seen.press("evo.lab.rename");
        CHECK(seen.sees("evo.brain.naming"));
        CHECK(unexplained(*seen.session) == 0);
        seen.input.type("Ada");
        seen.frames(1);
        seen.input.tap(kinetra::Key::enter);
        seen.frames(2);
        CHECK(application.selected_name() == "Ada");
        CHECK_FALSE(seen.sees("evo.brain.naming"));
    }
}

namespace {
void hold_and_drag(Window &seen, Vec2 at, Vec2 along) {
    const auto to = at + along;
    if (seen.touch) {
        seen.input.touch_down(seen.finger, at);
        seen.frames(40);
        seen.input.touch_move(seen.finger, to);
        seen.frames();
        seen.input.touch_up(seen.finger++);
    } else {
        seen.input.move_to(at).press_button(kinetra::MouseButton::left);
        seen.frames(40);
        seen.input.move_to(to);
        seen.frames();
        seen.input.release_button(kinetra::MouseButton::left);
    }
    seen.frames();
}
}

TEST_CASE(
    "a press beside the name being typed cancels it and does nothing else, by mouse and by finger: on x, "
    "on PLAY, on LAB, on SETTINGS and on the world, held and dragged too (#1202)") {
    for (const auto &screen : screens)
        for (const bool debug : {false, true}) {
            CAPTURE(screen.viewport.x);
            CAPTURE(screen.touch);
            CAPTURE(debug);
            Window seen(evo::Configuration::meadow, screen);
            auto &application = seen.application();
            seen.open_lab();
            application.lab_tab = evo::LabTab::goal;
            application.debug = debug;
            seen.press_creature();
            const auto id = application.chosen()->id;
            const auto place = seen.camera.position;
            const auto food = application.world().food().size();
            const std::string_view panel = debug ? "evo.brain.panel" : "evo.lab.panel",
                                   rename = debug ? "evo.brain.name" : "evo.lab.rename";
            const auto type = [&] {
                seen.press(rename);
                REQUIRE(seen.sees("evo.brain.naming"));
                if (!seen.touch)
                    seen.input.type("Ada");
                seen.frames(1);
            };
            const auto cancelled = [&] {
                CHECK_FALSE(seen.sees("evo.brain.naming"));
                CHECK(application.selected_name().empty());
                CHECK(application.lab());
                CHECK(seen.sees(panel));
                REQUIRE(application.chosen());
                CHECK(application.chosen()->id == id);
                CHECK(application.camera_locked());
                CHECK(seen.camera.position == place);
                CHECK(application.world().food().size() == food);
                CHECK(application.time().paused());
            };
            for (const std::string_view card :
                 {"evo.lab.close", "evo.lab.play", "evo.lab.lab", "evo.settings.settings_button"}) {
                if (debug && card == "evo.lab.close")
                    continue;
                CAPTURE(card);
                const auto button = rect_of(*seen.session, card);
                REQUIRE(button.has_value());
                type();
                hold_and_drag(seen, button->center(), {});
                cancelled();
            }
            const float top = evo::chrome_bottom(application, screen.viewport);
            const Vec2 world{screen.viewport.x * 0.35f, top + 24};
            CAPTURE(top_at(*seen.session, seen.camera, seen.camera.screen_to_world(world)));
            type();
            seen.press(world);
            cancelled();
            type();
            hold_and_drag(seen, world, {40, 30});
            cancelled();

            type();
            const auto field = rect_of(*seen.session, debug ? "evo.brain.name" : "evo.brain.naming");
            REQUIRE(field.has_value());
            seen.press(field->center());
            CHECK_MESSAGE(seen.sees("evo.brain.naming"), "a press on the field itself keeps the draft");
            if (seen.touch) {
                seen.press(world);
            } else {
                seen.input.tap(kinetra::Key::enter);
                seen.frames();
                CHECK(application.selected_name() == "Ada");
            }
            CHECK_FALSE(seen.sees("evo.brain.naming"));

            if (!debug) {
                seen.press("evo.lab.close");
                CHECK_FALSE_MESSAGE(seen.sees(panel), "the next press on x is its own again");
            }
        }
}

TEST_CASE("LAB's title and a creature's card name the most it can store, which grows with its mass (#1202)") {
    for (const auto &[size, most] : {std::pair{1.f, "5"}, std::pair{0.8f, "3.2"}, std::pair{1.2f, "7.2"}}) {
        CAPTURE(size);
        auto settings = settings_of(evo::Configuration::meadow);
        settings.mutate_founders = false;
        std::mt19937 random(7);
        const evo::Founder founder{
            .brain = evo::Brain::random(random, 0.6f), .tribe = 0, .body = {.size = size}};
        const auto session = evo::create_session(7, {founder}, settings);
        const auto &application = session->application();
        const auto &creature = application.world().creatures().front();
        char energy[32];
        std::snprintf(energy, sizeof energy, "%.1f", static_cast<double>(creature.energy));
        const auto title = evo::lab_panel_title(application, creature, 1000);
        CAPTURE(title);
        CHECK(title.ends_with("ENERGY " + std::string(energy) + " OF " + most));
        const auto card = evo::live_values(application, {.object = creature.id});
        CAPTURE(card);
        CHECK(card.find("energy " + std::string(energy) + " of " + most) != std::string::npos);
    }
}

TEST_CASE("each SEE button turns its own layer on and off, by mouse and by finger (#1202)") {
    const std::array<std::string_view, 5> cards{"evo.lab.see_senses", "evo.lab.see_goals",
                                                "evo.lab.see_trails", "evo.lab.see_family",
                                                "evo.lab.see_density"};
    for (const auto &screen : screens) {
        CAPTURE(screen.viewport.x);
        Window seen(evo::Configuration::meadow, screen);
        auto &application = seen.application();
        seen.open_lab();
        const auto ticks = application.world().ticks();
        for (std::size_t button = 0; button < cards.size(); ++button) {
            CAPTURE(cards[button]);
            application.see_scroll = button > 2 ? 1000.f : 0.f;
            seen.frames();
            std::array<bool, 5> before{};
            for (std::size_t layer = 0; layer < before.size(); ++layer)
                before[layer] = application.sees(evo::see_layers[layer]);
            for (const bool changed : {true, false}) {
                seen.press(cards[button]);
                for (std::size_t layer = 0; layer < before.size(); ++layer)
                    CHECK(application.sees(evo::see_layers[layer]) ==
                          (before[layer] != (changed && layer == button)));
            }
        }
        CHECK(application.chosen() == nullptr);
        CHECK(application.world().ticks() == ticks);
    }
}

TEST_CASE("on a phone the SEE strip scrolls sideways under a finger, shows its last button at the end, and "
          "neither pans the camera nor turns a layer (#1202)") {
    for (const Screen screen : {screens[2], screens[3]}) {
        CAPTURE(screen.viewport.x);
        Window seen(evo::Configuration::meadow, screen);
        auto &application = seen.application();
        seen.open_lab();
        const auto strip = rect_of(*seen.session, "evo.lab.see");
        REQUIRE(strip.has_value());
        const auto last = [&] { return rect_of(*seen.session, "evo.lab.see_density"); };
        const float cut = last() ? last()->size.x : 0;
        CHECK_MESSAGE(evo::see_row(application, screen.viewport, nullptr, evo::theme())->longest_scroll > 0,
                      "the strip is longer than the window");
        const auto start = seen.camera.position;
        const auto swipe = [&](float along) {
            Vec2 at = strip->center();
            seen.input.touch_down(5, at);
            seen.frames(1);
            for (int step = 0; step < 10; ++step) {
                at.x += along / 10;
                seen.input.touch_move(5, at);
                seen.frames(1);
            }
            seen.input.touch_up(5);
            seen.frames();
        };
        swipe(-160);
        swipe(-160);
        REQUIRE(last().has_value());
        CHECK(last()->right() < screen.viewport.x);
        CHECK(last()->size.x > cut);
        CHECK_FALSE(application.sees(evo::SeeLayer::density));
        CHECK(application.sees(evo::SeeLayer::senses));
        CHECK(application.sees(evo::SeeLayer::goals));
        CHECK_FALSE(application.sees(evo::SeeLayer::trails));
        seen.press("evo.lab.see_density");
        CHECK(application.sees(evo::SeeLayer::density));
        swipe(160);
        swipe(160);
        CHECK(application.see_scroll == 0);
        CHECK(seen.camera.position == start);
        CHECK(application.chosen() == nullptr);
    }
}

namespace {
bool known_to_overlap(const Screen &screen, std::string_view one, std::string_view two, bool statistics) {
    if (one == "evo.hud.frame_times" || two == "evo.hud.frame_times") {
        const auto other = one == "evo.hud.frame_times" ? two : one;
        return (screen.touch || screen.viewport.y <= 600) &&
               (other == "evo.lab.panel" || other == "evo.lab.rule_panel" || other == "evo.hud.map");
    }
    if (!statistics)
        return false;
    const auto pair = [&](std::string_view a, std::string_view b) {
        return (one == a && two == b) || (one == b && two == a);
    };
    if (pair("evo.hud.statistics", "evo.hud.rate"))
        return true;
    if (screen.viewport.y == 600 && pair("evo.hud.statistics", "evo.hud.map"))
        return true;
    return screen.viewport.x == 640 && pair("evo.hud.statistics", "evo.hud.map");
}

constexpr std::string_view chrome[]{
    "evo.hud.help",        "evo.hud.stats",  "evo.lab.play",       "evo.lab.lab",
    "evo.lab.see",         "evo.lab.rules",  "evo.lab.rule_panel", "evo.lab.panel",
    "evo.hud.statistics",  "evo.hud.rate",   "evo.hud.map",        "evo.hud.night_clock",
    "evo.hud.frame_times", "evo.line.child", "evo.line.field",     "evo.habitat.open_world"};

void check_chrome(Window &seen, const Screen &screen) {
    auto &application = seen.application();
    const bool lab = application.lab(), statistics = application.statistics;
    CAPTURE(screen.viewport.x);
    CAPTURE(screen.viewport.y);
    CAPTURE(lab);
    CAPTURE(statistics);
    for (const bool timed : {false, true}) {
        CAPTURE(timed);
        application.frame_times = timed;
        seen.frames();
        CHECK(unexplained(*seen.session) == 0);
        CHECK(seen.sees("evo.hud.frame_times") == timed);
        CHECK(seen.sees("evo.hud.night_clock") == application.one_line());
        const kinetra::ui::Rect whole{{}, screen.viewport};
        for (std::size_t one = 0; one < std::size(chrome); ++one) {
            const auto a = rect_of(*seen.session, chrome[one]);
            if (!a)
                continue;
            CAPTURE(chrome[one]);
            CHECK(inside(*a, whole));
            for (std::size_t two = one + 1; two < std::size(chrome); ++two) {
                const auto b = rect_of(*seen.session, chrome[two]);
                if (!b || known_to_overlap(screen, chrome[one], chrome[two], statistics))
                    continue;
                CAPTURE(chrome[two]);
                CHECK_FALSE(overlap(*a, *b));
            }
        }
    }
    application.frame_times = false;
    seen.frames();
}
}

TEST_CASE(
    "in PLAY and LAB nothing lies over anything else and nothing lacks a card, with STATS and FRAME "
    "TIMES open and closed, a creature chosen or not, except where STATS reaches the smallest window's map "
    "(#1200) and FRAME TIMES has no free place on a phone or in a low window (#1202)") {
    for (const auto &screen : screens)
        for (const auto configuration : {evo::Configuration::one_line, evo::Configuration::open_world})
            for (const bool lab : {false, true})
                for (const bool statistics : {false, true})
                    for (const bool chosen : {false, true}) {
                        CAPTURE(evo::configuration_label(configuration));
                        CAPTURE(chosen);
                        Window seen(configuration, screen);
                        auto &application = seen.application();
                        application.set_view(lab ? evo::View::lab : evo::View::play);
                        application.statistics = statistics;
                        if (chosen)
                            application.follow(application.world().creatures().front().id);
                        check_chrome(seen, screen);
                    }
}

namespace {
std::unique_ptr<evo::Session> on_ground(evo::Configuration configuration, evo::GroundMode mode) {
    return session_of(configuration, std::make_shared<kinetra_lab::GuideMemory>(), mode);
}
}

TEST_CASE(
    "a world whose food follows the ground has one more SEE button, GROUND, that by mouse and by finger "
    "turns on its own layer, legend and cards, and a world whose food does not has the usual five (#632)") {
    for (const auto &screen : screens) {
        CAPTURE(screen.viewport.x);
        for (const auto mode : evo::ground_modes) {
            CAPTURE(evo::ground_mode_name(mode));
            Window seen(on_ground(evo::Configuration::meadow_with_camps, mode), screen);
            auto &application = seen.application();
            seen.open_lab();
            application.see_scroll = 1000;
            seen.frames();
            const bool on = mode == evo::GroundMode::on;
            const auto see = [&] {
                return evo::see_row(application, screen.viewport, nullptr, evo::theme());
            };
            CHECK(see()->buttons.size() == (on ? 6u : 5u));
            CHECK(evo::see_row_layers(application).size() == (on ? 6u : 5u));
            CHECK(seen.sees("evo.lab.see_ground") == on);
            CHECK_FALSE(seen.sees("evo.overlay.ground"));
            if (!on)
                continue;
            std::array<bool, evo::see_layers.size()> before{};
            for (std::size_t layer = 0; layer < before.size(); ++layer)
                before[layer] = application.sees(evo::see_layers[layer]);
            const auto ticks = application.world().ticks();
            for (const bool lit : {true, false}) {
                seen.press("evo.lab.see_ground");
                CHECK(application.sees(evo::SeeLayer::ground) == lit);
                CHECK(see()->ground.has_value() == lit);
                CHECK(seen.sees("evo.overlay.ground") == lit);
                CHECK(shows(*seen.session, "evo.overlay.ground", true) == lit);
                CHECK(unexplained(*seen.session) == 0);
                for (std::size_t layer = 0; layer < before.size(); ++layer)
                    CHECK(application.sees(evo::see_layers[layer]) == before[layer]);
                if (lit) {
                    const auto row = *see();
                    CHECK(row.ground->marks.size() == evo::ground_look::marks.size());
                    CHECK(inside(row.ground->bounds, row.bounds));
                    for (const auto &button : row.buttons)
                        CHECK_FALSE(overlap(button, row.ground->bounds));
                }
            }
            CHECK(application.world().ticks() == ticks);
        }
    }
}

TEST_CASE("with GROUND on nothing in LAB lies over anything else and nothing lacks a card (#632)") {
    for (const auto &screen : screens)
        for (const auto configuration : {evo::Configuration::one_line, evo::Configuration::open_world})
            for (const bool statistics : {false, true}) {
                CAPTURE(evo::configuration_label(configuration));
                Window seen(on_ground(configuration, evo::GroundMode::on), screen);
                auto &application = seen.application();
                application.set_view(evo::View::lab);
                application.toggle(evo::SeeLayer::ground);
                application.statistics = statistics;
                check_chrome(seen, screen);
            }
}

TEST_CASE("a tap or a click on GROUND's legend turns no layer on or off (#632)") {
    for (const auto &screen : screens) {
        CAPTURE(screen.viewport.x);
        Window seen(on_ground(evo::Configuration::meadow_with_camps, evo::GroundMode::on), screen);
        auto &application = seen.application();
        seen.open_lab();
        application.toggle(evo::SeeLayer::ground);
        seen.frames();
        const auto lit = [&] {
            std::vector<bool> layers;
            for (const auto layer : evo::see_row_layers(application))
                layers.push_back(application.sees(layer));
            return layers;
        };
        const auto before = lit();
        const auto row = evo::see_row(application, screen.viewport, nullptr, evo::theme());
        REQUIRE(row);
        REQUIRE(row->ground);
        const auto corner =
            rect_of(*seen.session, "evo.lab.see")->corner - row->bounds.corner + row->ground->bounds.corner;
        for (std::size_t mark = 0; mark < row->ground->marks.size(); ++mark) {
            CAPTURE(evo::ground_look::marks[mark].name);
            seen.press(corner + row->ground->marks[mark] + Vec2{4, 4});
            const bool same = lit() == before;
            CHECK(same);
            seen.press(corner + row->ground->marks[mark] + Vec2{4, 0.5f});
            const bool same_at_the_top = lit() == before;
            CHECK(same_at_the_top);
        }
    }
}

TEST_CASE("no point of GROUND's legend belongs to a button's touch target, however dense the screen (#632)") {
    for (const auto &screen : screens)
        for (const float density : {1.f, 2.f}) {
            CAPTURE(screen.viewport.x);
            CAPTURE(density);
            Window seen(on_ground(evo::Configuration::meadow_with_camps, evo::GroundMode::on), screen);
            auto &application = seen.application();
            application.set_view(evo::View::lab);
            application.toggle(evo::SeeLayer::ground);
            const auto row = evo::see_row(application, screen.viewport, nullptr, evo::theme());
            REQUIRE(row);
            REQUIRE(row->ground);
            const auto press = [&](Vec2 at) {
                return evo::press_lab(application, at,
                                      kinetra::ui::touch_minimum(kinetra::Device::touch, density),
                                      screen.viewport, nullptr, evo::theme());
            };
            const auto &legend = row->ground->bounds;
            int switches = 0, let_through = 0;
            for (float y = legend.top() + 0.5f; y < legend.bottom(); ++y)
                for (float x = legend.left() + 0.5f; x < legend.right(); x += 3) {
                    const auto pressed = press({x, y});
                    switches += pressed.see.has_value();
                    let_through += !pressed.taken;
                }
            CHECK(switches == 0);
            CHECK(let_through == 0);
            for (const auto &button : row->buttons)
                if (button.left() >= row->bounds.left() && button.right() <= row->bounds.right())
                    CHECK(press(button.center()).see.has_value());
        }
}

namespace {
evo::World opened_rift_with_ground() {
    auto settings = settings_of(evo::Configuration::rift);
    settings.ground.mode = evo::GroundMode::on;
    settings.rocks = settings.food_at_start = settings.rescue_below = 0;
    settings.founders = 96;
    settings.mutate_founders = false;
    settings.food_per_second = settings.rest_cost = settings.speed_cost = 0;
    evo::Genome genome{};
    genome[(evo::senses::count + 1) * evo::hidden_count + evo::hidden_count] = 4;
    evo::World world(settings, 7, std::vector<evo::Founder>{{evo::Brain(genome), 0}});
    for (int tick = 0; tick < 60 * 60 && !world.beyond_rift(); ++tick)
        world.tick();
    REQUIRE(world.beyond_rift());
    return world;
}

evo::World patches_with_ground() {
    auto settings = evo::with_patches(settings_of(evo::Configuration::meadow));
    settings.ground.mode = evo::GroundMode::on;
    std::mt19937 random(7);
    return {settings, 7, std::vector<evo::Founder>{{evo::Brain::random(random, 0.6f), 0}}};
}

evo::World open_world_with_ground() {
    auto settings = settings_of(evo::Configuration::open_world);
    settings.ground.mode = evo::GroundMode::on;
    return evo::stored_open_world(settings);
}
}

namespace {
void check_ground_names_only_the_bare_world(std::string_view card, const evo::World &world, Vec2 at) {
    for (const auto &[view_name, view] : kinetra_lab::testing::scene_views) {
        CAPTURE(view_name);
        const auto guide = std::make_shared<kinetra_lab::GuideMemory>();
        guide->view = view;
        Window seen(evo::create_session(evo::World(world), guide), {{1280, 800}, false});
        auto &application = seen.application();
        application.set_view(evo::View::lab);
        seen.camera.position = at;
        seen.camera.pixels_per_unit = 24;
        const auto names = [&] {
            seen.frames();
            std::vector<std::string> cards;
            const kinetra::SceneCamera eye{seen.camera, view};
            for (float y = 70; y < 690; y += 20)
                for (float x = 360; x < 1260; x += 20) {
                    const auto *top = kinetra::ui::explained_at(seen.session->explained(), {x, y}, eye);
                    cards.emplace_back(top ? top->card : std::string_view{});
                }
            return cards;
        };
        const auto bare = names();
        application.toggle(evo::SeeLayer::ground);
        REQUIRE(application.sees(evo::SeeLayer::ground));
        const auto layered = names();
        CHECK(std::ranges::count(bare, card) >= 10);
        CHECK(std::ranges::count(layered, "evo.overlay.ground") >= 10);
        int wrong = 0;
        for (std::size_t point = 0; point < bare.size(); ++point)
            wrong += layered[point] != (bare[point] == evo::world_card(world.settings())
                                            ? std::string("evo.overlay.ground")
                                            : bare[point]);
        CHECK(wrong == 0);
    }
}
}

TEST_CASE("with GROUND on, help names food patches as before in every view, and GROUND only where the bare "
          "world was (#632)") {
    const auto world = patches_with_ground();
    check_ground_names_only_the_bare_world("evo.object.patch", world, world.patches().front().center);
}

TEST_CASE(
    "with GROUND on, help names squares of the open world as before in every view, and GROUND only where "
    "the bare world was (#632)") {
    check_ground_names_only_the_bare_world("evo.object.square", open_world_with_ground(), {});
}

TEST_CASE(
    "with GROUND on, help names the ground beyond the rift as before in every view, and GROUND only where "
    "the bare world was (#632)") {
    const auto world = opened_rift_with_ground();
    check_ground_names_only_the_bare_world("evo.object.rift_beyond", world,
                                           {world.beyond_rift()->min.x, world.beyond_rift()->center().y});
}

namespace {
void expect_room_for_ground(bool touch) {
    for (const bool chosen : {false, true}) {
        CAPTURE(touch);
        CAPTURE(chosen);
        const Screen start{{1280, 800}, touch};
        Window without(on_ground(evo::Configuration::open_world, evo::GroundMode::off), start),
            with(on_ground(evo::Configuration::open_world, evo::GroundMode::on), start);
        for (auto *seen : {&without, &with}) {
            seen->application().set_view(evo::View::lab);
            if (chosen)
                seen->application().follow(seen->application().world().creatures().front().id);
        }
        with.application().toggle(evo::SeeLayer::ground);
        for (const float height : {390.f, 480.f, 600.f, 844.f, 1080.f})
            for (float width = 360; width <= 1920; width += 60) {
                const Vec2 viewport{width, height};
                CAPTURE(width);
                CAPTURE(height);
                for (auto *seen : {&without, &with}) {
                    seen->camera.viewport = viewport;
                    seen->frames(2);
                }
                const auto see = rect_of(*with.session, "evo.lab.see");
                REQUIRE(see);
                CHECK(inside(*see, {{}, viewport}));
                const auto row = evo::see_row(with.application(), viewport, nullptr, evo::theme());
                REQUIRE(row);
                REQUIRE(row->ground);
                CHECK(inside(row->ground->bounds, row->bounds));
                for (const auto &button : row->buttons) {
                    CHECK(button.top() >= row->bounds.top());
                    CHECK(button.bottom() <= row->bounds.bottom());
                }
                const auto &last = row->buttons.back();
                CHECK(last.right() - row->longest_scroll <= row->bounds.right());
                for (std::size_t one = 0; one < std::size(chrome); ++one)
                    for (std::size_t two = one + 1; two < std::size(chrome); ++two) {
                        const auto a = rect_of(*with.session, chrome[one]),
                                   b = rect_of(*with.session, chrome[two]);
                        if (!a || !b || !overlap(*a, *b))
                            continue;
                        const auto plain_a = rect_of(*without.session, chrome[one]),
                                   plain_b = rect_of(*without.session, chrome[two]);
                        if (plain_a && plain_b && overlap(*plain_a, *plain_b))
                            continue;
                        CAPTURE(chrome[one]);
                        CAPTURE(chrome[two]);
                        CHECK_FALSE(overlap(*a, *b));
                    }
            }
    }
}
}

TEST_CASE("in a window of any size the sixth SEE button and GROUND's legend push nothing over anything else, "
          "and every button stays within reach, with a pointer (#632)") {
    expect_room_for_ground(false);
}

TEST_CASE("in a window of any size the sixth SEE button and GROUND's legend push nothing over anything else, "
          "and every button stays within reach, by touch (#632)") {
    expect_room_for_ground(true);
}

TEST_CASE(
    "the soil is drawn in few parts in every view and at every zoom: by a cell's size on screen, and none "
    "outside the window (#632)") {
    const std::array<float, 4> steepest{0, evo::ground_look::strength, evo::ground_look::strength, 0};
    const Vec2 size{1280, 800};
    const float one_part = evo::ground_look::blend_pixels * evo::ground_look::blend_pixels;
    const float whole_window = size.x * size.y / one_part;
    for (const auto &[view_name, view] : kinetra_lab::testing::scene_views)
        for (const float zoom : {5.f, 8.5f, 14.f, 24.f, 40.f, 64.f}) {
            CAPTURE(view_name);
            CAPTURE(zoom);
            kinetra::Camera2D camera = window(size);
            camera.pixels_per_unit = zoom;
            const kinetra::SceneCamera eye{camera, view};
            const auto floor = kinetra::floor_in_view(eye);
            int drawn = 0, outside = 0;
            for (float y = 8 * std::floor(floor.min.y / 8); y < floor.max.y; y += 8)
                for (float x = 8 * std::floor(floor.min.x / 8); x < floor.max.x; x += 8) {
                    const kinetra::Aabb cell{{x, y}, {x + 8, y + 8}};
                    const auto parts = evo::soil_parts(eye, cell, steepest);
                    drawn += parts.across * parts.up;
                    const auto shown = kinetra::screen_bounds(eye, cell, 0, 0);
                    if (!shown || shown->left() > size.x + 1 || shown->right() < -1)
                        outside += parts.across * parts.up;
                }
            CHECK(drawn > 0);
            CHECK(float(drawn) < 2.5f * whole_window);
            CHECK(outside == 0);
        }
}

TEST_CASE("a ground's number has the color of ordinary soil exactly where it reads 100 (#632)") {
    namespace look = evo::ground_look;
    for (int thousandth = 0; thousandth <= 1500; ++thousandth) {
        const float richness = static_cast<float>(thousandth) / 1000;
        const auto number = look::percent(richness);
        const int read = std::stoi(number);
        const auto wanted = read < 100    ? look::worn_number
                            : read == 100 ? look::ordinary_number
                                          : look::rich_number;
        const auto color = look::number_color(richness);
        CAPTURE(richness);
        CAPTURE(number);
        CHECK(color.r == wanted.r);
        CHECK(std::abs(static_cast<float>(read) - richness * 100) <= 0.5001f);
    }
}

TEST_CASE("the ground's look: soil pales from ordinary to worn out, and a number is a rounded percentage in "
          "the color of worn, ordinary or rich soil (#632)") {
    namespace look = evo::ground_look;
    CHECK(look::pallor(1.5f) == 0);
    CHECK(look::pallor(1) == 0);
    CHECK(look::pallor(0) == look::strength);
    CHECK(look::pallor(0.25f) > look::pallor(0.75f));
    CHECK(look::percent(0) == "0");
    CHECK(look::percent(0.334f) == "33");
    CHECK(look::percent(0.996f) == "100");
    CHECK(look::percent(1.5f) == "150");
    CHECK(look::number_color(0.99f).r == look::worn_number.r);
    CHECK(look::number_color(1).r == look::ordinary_number.r);
    CHECK(look::number_color(1.01f).r == look::rich_number.r);
    std::vector<std::string> marks;
    for (const auto &mark : look::marks)
        marks.push_back(look::percent(mark.richness));
    CHECK(marks == std::vector<std::string>{"0", "33", "67", "100", "150"});
}

TEST_CASE(
    "the hand holds three tools in PLAY and eight in LAB, in debug mode too: each line of the menu does its "
    "work by mouse and by finger (#694, #1202)") {
    for (const auto &screen : screens)
        for (const bool debug : {false, true}) {
            CAPTURE(screen.viewport.x);
            CAPTURE(debug);
            Window seen(evo::Configuration::open_world, screen);
            auto &application = seen.application();
            application.debug = debug;
            application.map_folded = true;
            application.rules_open = false;
            seen.frames();
            const auto &world = application.world();
            const auto cold = std::ranges::find_if(
                world.camps(), [](const evo::Camp &camp) { return camp.hearth && !camp.fire; });
            REQUIRE(cold != world.camps().end());
            const Vec2 camp = cold->center, spot{screen.viewport.x * 0.5f, screen.viewport.y * 0.45f};
            const auto open_at = [&](Vec2 place) {
                application.clear_selection();
                seen.camera.position += place - seen.camera.screen_to_world(spot);
                open_hand(*seen.session, seen.input, seen.camera, spot);
                REQUIRE(hand_open(*seen.session));
            };
            const auto used = [&](evo::HandTool tool) {
                const auto touched = application.touched();
                return std::ranges::any_of(touched, [&](const auto &use) { return use.first == tool; });
            };
            const auto use = [&](std::string_view card, evo::HandTool tool) {
                CAPTURE(card);
                CHECK_FALSE(used(tool));
                press_line(*seen.session, seen.input, seen.camera, card);
                if (screen.touch && tool != evo::HandTool::food) {
                    CHECK_FALSE_MESSAGE(used(tool), "a finger's first tap only shows the line");
                    press_line(*seen.session, seen.input, seen.camera, card);
                }
                CHECK(used(tool));
                CHECK(hand_open(*seen.session) == evo::play_tool(tool));
            };
            open_at(camp);
            CHECK_FALSE(seen.sees("evo.hand.fire"));
            use("evo.hand.food", evo::HandTool::food);
            use("evo.hand.wood", evo::HandTool::wood);
            use("evo.hand.stone", evo::HandTool::stone);
            application.set_view(evo::View::lab);
            open_at(camp);
            use("evo.hand.fire", evo::HandTool::fire);
            const Vec2 ground = world.bounds().max - Vec2{6, 6};
            open_at(ground);
            CHECK_FALSE(seen.sees("evo.hand.wood"));
            use("evo.hand.drought", evo::HandTool::drought);
            open_at(ground);
            use("evo.hand.hunters", evo::HandTool::hunters);
            open_at(ground - Vec2{0, 12});
            use("evo.hand.flood", evo::HandTool::flood);
            const Vec2 stands = world.creatures().front().position;
            open_at(stands);
            press_line(*seen.session, seen.input, seen.camera, "evo.hand.move");
            if (screen.touch)
                press_line(*seen.session, seen.input, seen.camera, "evo.hand.move");
            CHECK_FALSE(used(evo::HandTool::move));
            const Vec2 beside = spot + Vec2{0, screen.viewport.y * 0.25f};
            seen.input.move_to(beside).click();
            seen.frames();
            CHECK(used(evo::HandTool::move));
            CHECK(application.chosen() == nullptr);
            CHECK(application.touched().size() == evo::hand_tools.size());
        }
}

TEST_CASE("Evo's frame graph has its card on the graph's whole backdrop at the right edge (#1275)") {
    for (const Screen screen : {screens[0], screens[2]}) {
        CAPTURE(screen.viewport.x);
        Window seen(evo::Configuration::meadow, screen);
        CHECK_FALSE(seen.sees("evo.hud.frame_times"));
        seen.application().frame_times = true;
        seen.frames();
        const auto graph = rect_of(*seen.session, "evo.hud.frame_times");
        REQUIRE(graph.has_value());
        CHECK(graph->size == Vec2{248, 92});
        CHECK(graph->right() == doctest::Approx(screen.viewport.x - 8));
        if (screen.touch)
            CHECK(graph->top() > 4);
        else
            CHECK(graph->top() == doctest::Approx(4));
    }
}

TEST_CASE("the panel needs the room STATS takes on a phone: a tap on a creature in LAB closes the sheet and "
          "opens the panel, in PLAY it leaves the sheet open (#1202)") {
    for (const Screen screen : {screens[2], screens[3], screens[4]}) {
        CAPTURE(screen.viewport.x);
        for (const bool lab : {false, true}) {
            CAPTURE(lab);
            Window seen(evo::Configuration::meadow, screen);
            auto &application = seen.application();
            application.set_view(lab ? evo::View::lab : evo::View::play);
            application.statistics = true;
            seen.frames();
            const auto &creature = application.world().creatures().front();
            const float top = evo::chrome_bottom(application, screen.viewport) + (lab ? 36.f : 0.f);
            const float bottom = rect_of(*seen.session, "evo.hud.statistics")->top();
            const Vec2 spot{screen.viewport.x * 0.4f, (top + bottom) / 2};
            seen.camera.position += creature.position - seen.camera.screen_to_world(spot);
            seen.press(seen.camera.world_to_screen(creature.position));
            REQUIRE(application.chosen());
            CHECK(application.chosen()->id == creature.id);
            CHECK(application.statistics == !lab);
            CHECK(seen.sees("evo.lab.panel") == lab);
        }
    }
}

namespace {
void show_paused(evo::Session &session, SyntheticInput &input, kinetra::Camera2D &camera) {
    session.application().time().set_paused(true);
    input.move_to(camera.viewport / 2);
    run(session, input, camera);
    session.application().clear_selection();
    run(session, input, camera, 1);
}
}

TEST_CASE(
    "the hand's menu shields the world beneath it: a click on its title, its sentence or between two lines "
    "uses no tool, chooses no creature and closes nothing, and a right click there opens nothing anew "
    "(#694, #1229)") {
    for (const auto &screen : screens) {
        CAPTURE(screen.viewport.x);
        Window seen(evo::Configuration::meadow, screen);
        auto &application = seen.application();
        seen.open_lab();
        application.rules_open = false;
        const Vec2 spot{screen.viewport.x * 0.3f, screen.viewport.y * 0.5f};
        seen.camera.position +=
            application.world().bounds().max - Vec2{4, 4} - seen.camera.screen_to_world(spot);
        open_hand(*seen.session, seen.input, seen.camera, spot);
        const auto menu = rect_of(*seen.session, "evo.hand.menu"),
                   food = rect_of(*seen.session, "evo.hand.food"),
                   flood = rect_of(*seen.session, "evo.hand.flood");
        REQUIRE(menu.has_value());
        REQUIRE(food.has_value());
        REQUIRE(flood.has_value());
        const Vec2 between{menu->center().x, (food->bottom() + flood->top()) / 2};
        REQUIRE_FALSE(food->contains(between));
        REQUIRE_FALSE(flood->contains(between));
        for (const Vec2 at : {menu->corner + Vec2{4, 4}, between, Vec2{menu->center().x, menu->bottom() - 4},
                              Vec2{menu->right() - 2, food->top()}}) {
            CAPTURE(at.y);
            seen.press(at);
            CHECK(rect_of(*seen.session, "evo.hand.menu") == menu);
            open_hand(*seen.session, seen.input, seen.camera, at);
            CHECK(rect_of(*seen.session, "evo.hand.menu") == menu);
            CHECK(application.chosen() == nullptr);
            CHECK(application.touched().empty());
        }
    }
}

namespace {
bool on_screen_ui(const Window &seen, Vec2 at) {
    return at.y <= evo::chrome_bottom(seen.session->application(), seen.camera.viewport) ||
           std::ranges::any_of(seen.session->explained().entries(),
                               [&](const auto &entry) { return !entry.world && entry.rect.contains(at); });
}

std::vector<Vec2> free_places(const Window &seen) {
    std::vector<Vec2> places;
    for (float row = 0; row < 7; ++row)
        for (float column = 0; column < 7; ++column) {
            const Vec2 at{seen.camera.viewport.x * (0.05f + 0.15f * column),
                          seen.camera.viewport.y * (0.05f + 0.15f * row)};
            if (!on_screen_ui(seen, at))
                places.push_back(at);
        }
    return places;
}

std::vector<kinetra::ui::Rect> open_panels(const Window &seen) {
    constexpr std::array<std::string_view, 11> cards{
        "evo.hud.statistics", "evo.hud.map",        "evo.lab.panel", "evo.lab.rule_panel",
        "evo.brain.panel",    "evo.lab.see",        "evo.hud.stats", "evo.hud.night_clock",
        "evo.overlay.legend", "evo.hud.next_group", "evo.menu.panel"};
    std::vector<kinetra::ui::Rect> panels;
    for (const auto &entry : seen.session->explained().entries())
        if (!entry.world && std::ranges::find(cards, entry.card) != cards.end())
            panels.push_back(entry.rect);
    return panels;
}

bool room_left(const Window &seen, Vec2 size, const std::vector<kinetra::ui::Rect> &panels) {
    constexpr float margin = 6, step = 8;
    const auto viewport = seen.camera.viewport;
    const Vec2 whole = size + Vec2{margin, margin} * 2;
    for (float y = evo::clock_bottom(seen.session->application(), viewport); y + whole.y <= viewport.y;
         y += step)
        for (float x = 0; x + whole.x <= viewport.x; x += step)
            if (std::ranges::none_of(panels,
                                     [&](const auto &panel) { return overlap({{x, y}, whole}, panel); }))
                return true;
    return false;
}

void let_camera_go(Window &seen) {
    if (!seen.application().camera_locked())
        return;
    evo::Commands unlock;
    unlock.toggle_camera_lock = true;
    seen.application().advance(0, unlock, seen.camera);
}

void open_hand_in_few_frames(Window &seen, Vec2 at) {
    if (!seen.touch) {
        open_hand(*seen.session, seen.input, seen.camera, at);
        return;
    }
    seen.input.touch_down(seen.finger, at);
    seen.frames(1);
    seen.session->advance(0.5, seen.input.next_frame(), seen.camera);
    seen.input.touch_up(seen.finger++);
    seen.frames(1);
}

void check_menu_beside_panels(const Screen &screen, bool lab, bool statistics) {
    CAPTURE(screen.viewport.x);
    CAPTURE(screen.viewport.y);
    CAPTURE(lab);
    CAPTURE(statistics);
    const bool low = screen.viewport.y <= 600;
    Window seen(evo::Configuration::open_world, screen);
    auto &application = seen.application();
    application.set_view(lab ? evo::View::lab : evo::View::play);
    for (const bool chosen : {false, true})
        for (const bool brain : {false, true})
            for (const bool folded : {false, true}) {
                if (brain && !chosen)
                    continue;
                CAPTURE(chosen);
                CAPTURE(brain);
                CAPTURE(folded);
                application.clear_selection();
                if (chosen)
                    application.follow(application.world().creatures().front().id);
                let_camera_go(seen);
                application.debug = brain;
                application.statistics = statistics;
                application.map_folded = folded;
                seen.frames(2);
                const bool crowded =
                    brain ? lab || statistics : lab && low && (statistics || (chosen && !folded));
                auto places = free_places(seen);
                REQUIRE_FALSE(places.empty());
                if (places.size() > 3)
                    places = {places.front(), places[places.size() / 2], places.back()};
                for (const Vec2 at : places) {
                    CAPTURE(at.x);
                    CAPTURE(at.y);
                    const auto levels = rect_of(*seen.session, "evo.zoom.bar");
                    open_hand_in_few_frames(seen, at);
                    const auto menu = rect_of(*seen.session, "evo.hand.menu");
                    REQUIRE(menu.has_value());
                    CHECK(inside(*menu, {{}, screen.viewport}));
                    auto panels = open_panels(seen);
                    if (std::ranges::any_of(panels,
                                            [&](const auto &panel) { return overlap(*menu, panel); })) {
                        CHECK(crowded);
                        CHECK_FALSE_MESSAGE(room_left(seen, menu->size, panels),
                                            "it lies over a panel only where no place is left");
                    }
                    if (const auto bar = rect_of(*seen.session, "evo.zoom.bar"))
                        CHECK_FALSE(overlap(*menu, *bar));
                    else if (levels) {
                        panels.push_back(*levels);
                        CHECK_FALSE_MESSAGE(room_left(seen, menu->size, panels),
                                            "the levels give way only where no place is left");
                    }
                    close_hand(*seen.session, seen.input, seen.camera);
                }
            }
}

constexpr std::array low_windows{Screen{{640, 480}, false}, Screen{{800, 600}, false}};
constexpr std::array high_windows{Screen{{1280, 800}, false}, Screen{{1920, 1080}, false}};
}

TEST_CASE("the hand's menu opens at the free places tried, over no panel where one leaves it room, in PLAY "
          "in a low window (#694, #1229)") {
    for (const auto &screen : low_windows)
        check_menu_beside_panels(screen, false, false);
}

TEST_CASE("the hand's menu opens at the free places tried, over no panel where one leaves it room, in PLAY "
          "in a low window with STATS open (#694, #1229)") {
    for (const auto &screen : low_windows)
        check_menu_beside_panels(screen, false, true);
}

TEST_CASE("the hand's menu opens at the free places tried, over no panel where one leaves it room, in PLAY "
          "on a desktop (#694, #1229)") {
    for (const auto &screen : high_windows)
        check_menu_beside_panels(screen, false, false);
}

TEST_CASE("the hand's menu opens at the free places tried, over no panel where one leaves it room, in PLAY "
          "on a desktop with STATS open (#694, #1229)") {
    for (const auto &screen : high_windows)
        check_menu_beside_panels(screen, false, true);
}

TEST_CASE("the hand's menu opens at the free places tried, over no panel where one leaves it room, in PLAY "
          "on a phone (#694, #1229)") {
    check_menu_beside_panels({{390, 844}, true}, false, false);
}

TEST_CASE("the hand's menu opens at the free places tried, over no panel where one leaves it room, in PLAY "
          "on a phone with STATS open (#694, #1229)") {
    check_menu_beside_panels({{390, 844}, true}, false, true);
}

TEST_CASE("the hand's menu opens at the free places tried, over no panel where one leaves it room, in PLAY "
          "on a phone on its side (#694, #1229)") {
    check_menu_beside_panels({{844, 390}, true}, false, false);
}

TEST_CASE("the hand's menu opens at the free places tried, over no panel where one leaves it room, in PLAY "
          "on a phone on its side with STATS open (#694, #1229)") {
    check_menu_beside_panels({{844, 390}, true}, false, true);
}

TEST_CASE("the hand's menu opens at the free places tried, over no panel where one leaves it room, in LAB in "
          "a low window (#694, #1229)") {
    for (const auto &screen : low_windows)
        check_menu_beside_panels(screen, true, false);
}

TEST_CASE("the hand's menu opens at the free places tried, over no panel where one leaves it room, in LAB in "
          "a window of 640 by 480 with STATS open (#694, #1229)") {
    check_menu_beside_panels(low_windows[0], true, true);
}

TEST_CASE("the hand's menu opens at the free places tried, over no panel where one leaves it room, in LAB in "
          "a window of 800 by 600 with STATS open (#694, #1229)") {
    check_menu_beside_panels(low_windows[1], true, true);
}

TEST_CASE("the hand's menu opens at the free places tried, over no panel where one leaves it room, in LAB on "
          "a desktop (#694, #1229)") {
    for (const auto &screen : high_windows)
        check_menu_beside_panels(screen, true, false);
}

TEST_CASE("the hand's menu opens at the free places tried, over no panel where one leaves it room, in LAB in "
          "a window of 1280 by 800 with STATS open (#694, #1229)") {
    check_menu_beside_panels(high_windows[0], true, true);
}

TEST_CASE("the hand's menu opens at the free places tried, over no panel where one leaves it room, in LAB in "
          "a window of 1920 by 1080 with STATS open (#694, #1229)") {
    check_menu_beside_panels(high_windows[1], true, true);
}

TEST_CASE("the hand's menu opens at the free places tried, over no panel where one leaves it room, in LAB on "
          "a phone (#694, #1229)") {
    check_menu_beside_panels({{390, 844}, true}, true, false);
}

TEST_CASE("the hand's menu opens at the free places tried, over no panel where one leaves it room, in LAB on "
          "a phone with STATS open (#694, #1229)") {
    check_menu_beside_panels({{390, 844}, true}, true, true);
}

TEST_CASE("the hand's menu opens at the free places tried, over no panel where one leaves it room, in LAB on "
          "a phone on its side (#694, #1229)") {
    check_menu_beside_panels({{844, 390}, true}, true, false);
}

TEST_CASE("the hand's menu opens at the free places tried, over no panel where one leaves it room, in LAB on "
          "a phone on its side with STATS open (#694, #1229)") {
    check_menu_beside_panels({{844, 390}, true}, true, true);
}

TEST_CASE("the hand's menu keeps clear of a chosen mind's attention panel, which lies under its brain panel "
          "(#694, #1229)") {
    auto settings = settings_of(evo::Configuration::meadow);
    settings.brain_kind = evo::BrainKind::mind;
    for (const Vec2 viewport : {Vec2{1280, 720}, Vec2{1280, 800}, Vec2{1366, 768}, Vec2{1920, 1080}}) {
        CAPTURE(viewport.x);
        CAPTURE(viewport.y);
        std::mt19937 random(7);
        std::vector<evo::Founder> founders{{evo::Brain::random(random, 0.6f, evo::BrainKind::mind), 0}};
        auto session = evo::create_session(7, std::move(founders), settings,
                                           std::make_shared<kinetra_lab::GuideMemory>());
        auto &application = session->application();
        auto camera = window(viewport);
        SyntheticInput input;
        show_paused(*session, input, camera);
        application.debug = true;
        application.follow(application.world().creatures().front().id);
        for (const bool lab : {false, true}) {
            CAPTURE(lab);
            application.set_view(lab ? evo::View::lab : evo::View::play);
            run(*session, input, camera, 1);
            const auto attention = rect_of(*session, "evo.brain.attention");
            REQUIRE(attention.has_value());
            open_hand(*session, input, camera, {attention->left() - 20, attention->center().y});
            const auto menu = rect_of(*session, "evo.hand.menu");
            REQUIRE(menu.has_value());
            CHECK_FALSE(overlap(*menu, *attention));
        }
    }
}

namespace {
void check_lines_beside_legend(bool flows) {
    auto flowing = settings_of(evo::Configuration::meadow);
    flowing.ecology = evo::Ecology::flow;
    for (const Vec2 viewport : {Vec2{640, 480}, Vec2{800, 600}, Vec2{1024, 768}, Vec2{1280, 800}})
        for (const bool chosen : {false, true}) {
            CAPTURE(viewport.x);
            CAPTURE(flows);
            CAPTURE(chosen);
            std::mt19937 random(7);
            std::vector<evo::Founder> founders{{evo::Brain::random(random, 0.6f), 0},
                                               {evo::Brain::random(random, 0.6f), 1}};
            auto session = flows ? evo::create_session(7, std::move(founders), flowing,
                                                       std::make_shared<kinetra_lab::GuideMemory>())
                                 : session_of(evo::Configuration::meadow_with_camps,
                                              std::make_shared<kinetra_lab::GuideMemory>());
            auto &application = session->application();
            auto camera = window(viewport);
            SyntheticInput input;
            show_paused(*session, input, camera);
            application.debug = application.statistics = true;
            application.set_view(evo::View::lab);
            application.overlays = {true, true, true, true, true, true};
            const auto id = application.world().creatures().front().id;
            application.rules_open = false;
            if (chosen)
                application.follow(id);
            run(*session, input, camera, 1);
            REQUIRE(shows(*session, "evo.overlay.legend"));
            const auto ground = [&] {
                for (float y = 40; y < viewport.y; y += 30)
                    for (float x = 20; x < viewport.x; x += 40) {
                        if (!application.world().hand_reaches(camera.screen_to_world({x, y})))
                            continue;
                        open_hand(*session, input, camera, {x, y});
                        if (rect_of(*session, "evo.hand.drought"))
                            return true;
                    }
                return false;
            };
            REQUIRE(ground());
            press_line(*session, input, camera, "evo.hand.food");
            press_line(*session, input, camera, "evo.hand.drought");
            CHECK(application.world().tally().scattered > 0);
            CHECK(application.world().tally().droughts == 1);
            CHECK(application.statistics);
            REQUIRE((application.chosen() != nullptr) == chosen);
            if (chosen)
                CHECK(application.chosen()->id == id);
        }
}
}

TEST_CASE("every line of the menu works while the overlays' legend shows, with the statistics open and a "
          "creature chosen or not (#694, #1229)") {
    check_lines_beside_legend(false);
}

TEST_CASE("every line of the menu works while the overlays' legend shows in a world with energy flows (#694, "
          "#1229)") {
    check_lines_beside_legend(true);
}

TEST_CASE(
    "the hand's menu has a place, whole and in the window, in the lowest window it fits in (#694, #1229)") {
    auto camera = window({500, 150});
    SyntheticInput input;
    auto session = desktop_session(evo::Configuration::meadow, camera, input);
    camera.position = session->application().world().bounds().center();
    open_hand(*session, input, camera, {250, 75});
    const auto menu = rect_of(*session, "evo.hand.menu");
    REQUIRE(menu.has_value());
    CHECK(inside(*menu, {{}, camera.viewport}));
    press_line(*session, input, camera, "evo.hand.food");
    CHECK(session->application().world().tally().scattered > 0);
}

TEST_CASE(
    "the menu closes by a click on the ground beside it, which then does nothing else, by a second click "
    "on its own place, and when its place leaves the view, and another place's click moves it there (#694)") {
    for (const auto &screen : screens) {
        CAPTURE(screen.viewport.x);
        Window seen(evo::Configuration::open_world, screen);
        auto &application = seen.application();
        application.map_folded = true;
        const auto &world = application.world();
        REQUIRE_FALSE(world.camps().empty());
        const Vec2 spot{screen.viewport.x * 0.5f, screen.viewport.y * 0.45f};
        const auto bring = [&](Vec2 place) {
            seen.camera.position += place - seen.camera.screen_to_world(spot);
            seen.frames(1);
        };
        const Vec2 corner = world.bounds().max - Vec2{6, 6}, camp = world.camps().front().center;
        const auto id = world.creatures().front().id;

        bring(corner);
        seen.press(spot);
        REQUIRE(hand_open(*seen.session));
        CHECK_FALSE(seen.sees("evo.hand.wood"));
        const auto start = seen.camera.position;
        evo::Commands follow;
        follow.choose = evo::Choice{id};
        follow.toggle_camera_lock = true;
        application.advance(0, follow, seen.camera);
        REQUIRE(application.chosen());
        REQUIRE_FALSE(application.camera_locked());
        seen.camera.position = start;
        const Vec2 beside = spot - Vec2{20, 60};
        REQUIRE_FALSE(on_screen_ui(seen, beside));
        seen.press(beside);
        CHECK_FALSE_MESSAGE(hand_open(*seen.session), "a click on the ground beside it closes it");
        REQUIRE_MESSAGE(application.chosen(), "and lets go of nobody");
        CHECK(application.world().tally().scattered == 0);
        CHECK(seen.camera.position == start);

        open_hand(*seen.session, seen.input, seen.camera, spot);
        REQUIRE(hand_open(*seen.session));
        seen.press(spot);
        CHECK_FALSE_MESSAGE(hand_open(*seen.session), "a second click on its own place closes it");
        CHECK(application.chosen());

        seen.press(spot);
        REQUIRE(hand_open(*seen.session));
        CHECK_MESSAGE(application.chosen() == nullptr, "a click on the ground lets go, as before");
        application.time().set_paused(true);
        bring(corner - Vec2{1000, 1000});
        CHECK_MESSAGE(!hand_open(*seen.session), "its place left the view");
        bring(camp);

        seen.press(spot);
        const bool of_camp = seen.sees("evo.hand.wood");
        REQUIRE(hand_open(*seen.session));
        const auto &creature = *std::ranges::find(world.creatures(), id, &evo::Creature::id);
        seen.camera.position = creature.position;
        seen.frames(1);
        application.clear_selection();
        seen.press(seen.camera.world_to_screen(application.drawn(creature).position));
        REQUIRE(application.chosen());
        CHECK(application.chosen()->id == id);
        CHECK(application.camera_locked());
        REQUIRE(hand_open(*seen.session));
        CHECK_FALSE(seen.sees("evo.hand.wood"));
        CHECK(of_camp);
    }
}

namespace {
bool hits_camp(const Window &seen, Vec2 at) {
    const auto &application = seen.session->application();
    const kinetra::SceneCamera eye{seen.camera, {}};
    evo::TerrainLook look;
    const auto named = evo::pressed_name(application, eye, at, seen.touch ? kinetra::min_touch_target : 0.f);
    return !on_screen_ui(seen, at) &&
           evo::thing_at(application, look, eye, at, named).target == evo::HandTarget::camp;
}

struct EdgeOfCamp {
    Vec2 center, clicked;
};

std::optional<EdgeOfCamp> bring_edge_of_camp(Window &seen, Vec2 pixel) {
    const auto &world = seen.application().world();
    const float reach = 0.95f * world.settings().camp_radius;
    for (const auto &camp : world.camps())
        for (const Vec2 way : {Vec2{0, 1}, Vec2{0, -1}, Vec2{1, 0}, Vec2{-1, 0}}) {
            const Vec2 clicked = camp.center + way * reach;
            seen.camera.position += clicked - seen.camera.screen_to_world(pixel);
            seen.frames(1);
            if (hits_camp(seen, pixel) && !kinetra::ui::Rect{{}, seen.camera.viewport}.contains(
                                              seen.camera.world_to_screen(camp.center)))
                return EdgeOfCamp{camp.center, clicked};
        }
    return std::nullopt;
}

void look_close(Window &seen, const evo::Creature &creature) {
    auto &application = seen.application();
    application.follow(creature.id);
    let_camera_go(seen);
    seen.camera.pixels_per_unit =
        evo::creature_zoom(application.world().settings(), creature, seen.camera.viewport);
    seen.frames(1);
}
}

TEST_CASE("close by, a click, a right click, a tap and a hold on the edge of a camp open its menu though its "
          "center lies outside the window, also at the window's own edge (#694)") {
    for (const auto &screen : {screens[0], screens[2]}) {
        CAPTURE(screen.viewport.x);
        Window seen(evo::Configuration::open_world, screen);
        auto &application = seen.application();
        application.map_folded = true;
        const auto &world = application.world();
        look_close(seen, world.creatures().front());
        const auto chosen = world.creatures().front().id;
        for (const float across : {0.5f, 0.f})
            for (const bool selects : {false, true}) {
                CAPTURE(across);
                CAPTURE(selects);
                const Vec2 pixel{screen.viewport.x * across, screen.viewport.y * 0.5f};
                const auto edge = bring_edge_of_camp(seen, pixel);
                REQUIRE(edge.has_value());
                application.follow(chosen);
                let_camera_go(seen);
                const auto stands = seen.camera.position;
                if (selects)
                    seen.press(pixel);
                else
                    open_hand(*seen.session, seen.input, seen.camera, pixel);
                REQUIRE(hand_open(*seen.session));
                CHECK(seen.sees("evo.hand.wood"));
                CHECK((application.chosen() == nullptr) == selects);
                CHECK(seen.camera.position == stands);
                close_hand(*seen.session, seen.input, seen.camera);
            }
    }
}

namespace {
struct Standing {
    Vec2 place, facing;
};

evo::World with_carts(const std::vector<Standing> &all) {
    const evo::World world{evo::testing::bare(static_cast<int>(all.size()), 0), 3,
                           std::vector<evo::Founder>{{evo::testing::steady(0, 0), 0}}};
    return evo::testing::with_creature_words(
        world, [&](std::size_t creature, std::vector<std::string> &words) {
            const auto &[place, facing] = all[creature];
            words[12] = "1";
            for (std::size_t word = 0; const float value : {place.x, place.y, 0.f, 0.f, facing.x, facing.y})
                words[15 + word++] = evo::testing::stores::hex(value);
        });
}

struct BesideTheWindow {
    Window seen;
    std::string used{};

    explicit BesideTheWindow(const Screen &screen)
        : seen(evo::create_session(with_carts({{{0, 0}, {0, 1}}}),
                                   std::make_shared<kinetra_lab::GuideMemory>()),
               screen) {
        seen.application().map_folded = true;
        seen.application().executed = [this](std::string_view command) { used = command; };
        look_close(seen, creature());
        seen.application().clear_selection();
    }
    BesideTheWindow(const BesideTheWindow &) = delete;
    BesideTheWindow &operator=(const BesideTheWindow &) = delete;

    const evo::Creature &creature() { return seen.application().world().creatures().front(); }
    float radius() {
        return evo::body_radius(creature(), seen.application().world().settings()) *
               seen.camera.pixels_per_unit;
    }
    float middle() const { return seen.camera.viewport.y / 2; }
    void put_it_at(float x) {
        seen.camera.position += creature().position - seen.camera.screen_to_world({x, middle()});
        seen.frames(1);
    }
    void click(Vec2 at, bool selects) {
        REQUIRE_FALSE(on_screen_ui(seen, at));
        if (selects)
            seen.press(at);
        else
            open_hand(*seen.session, seen.input, seen.camera, at);
    }
    std::string food_from_the_menu() {
        press_line(*seen.session, seen.input, seen.camera, "evo.hand.food");
        return std::exchange(used, {});
    }
};
}

TEST_CASE("close by, a click, a right click, a tap and a hold near a creature that stands outside the window "
          "open the menu of the ground there, and follow nobody (#694)") {
    for (const auto &screen : {screens[0], screens[2]})
        for (const bool selects : {false, true}) {
            CAPTURE(screen.viewport.x);
            CAPTURE(selects);
            BesideTheWindow play(screen);
            auto &seen = play.seen;
            play.put_it_at(-play.radius() - 20);
            const Vec2 pixel{20, play.middle()};
            const Vec2 clicked = seen.camera.screen_to_world(pixel);
            REQUIRE(seen.application().creature_near(clicked) == play.creature().id);
            const auto stands = seen.camera.position;
            play.click(pixel, selects);
            REQUIRE(hand_open(*seen.session));
            CHECK(seen.application().chosen() == nullptr);
            CHECK(seen.camera.position == stands);
            CHECK(play.food_from_the_menu() == evo::hand_command(evo::HandTool::food, clicked));
        }
}

TEST_CASE("close by, a click, a right click, a tap and a hold on a body whose center lies outside the window "
          "open that creature's menu, which stays while any of the body shows (#694)") {
    for (const auto &screen : {screens[0], screens[2]})
        for (const bool selects : {false, true}) {
            CAPTURE(screen.viewport.x);
            CAPTURE(selects);
            BesideTheWindow play(screen);
            auto &seen = play.seen;
            play.put_it_at(-0.6f * play.radius());
            const auto stands = seen.camera.position;
            play.click({4, play.middle()}, selects);
            REQUIRE(hand_open(*seen.session));
            CHECK((seen.application().chosen() == &play.creature()) == selects);
            CHECK((seen.camera.position == stands) != selects);
            seen.frames(20);
            REQUIRE(hand_open(*seen.session));
            CHECK(play.food_from_the_menu() ==
                  evo::hand_command(evo::HandTool::food, play.creature().position));
            let_camera_go(seen);
            for (const float side : {0.f, seen.camera.viewport.x}) {
                const float outward = side == 0 ? -1.f : 1.f;
                play.put_it_at(side + 0.9f * outward * play.radius());
                REQUIRE(hand_open(*seen.session));
            }
            play.put_it_at(-1.5f * play.radius());
            CHECK_FALSE_MESSAGE(hand_open(*seen.session), "nothing of the body is left in the window");
        }
}

namespace {
std::vector<Standing> crowd_at_the_edge(const kinetra::SceneCamera &eye) {
    const Vec2 window = eye.camera().viewport, middle = window / 2;
    std::vector<Standing> crowd;
    for (const Vec2 way : {Vec2{-1, 0}, Vec2{1, 0}, Vec2{0, -1}, Vec2{0, 1}, Vec2{-1, -1}, Vec2{1, 1}})
        for (const float beyond : {-40.f, 60.f, 150.f}) {
            const Vec2 aside = Vec2{way.y, -way.x} * (beyond * 1.6f);
            const Vec2 place =
                eye.ground(middle + Vec2{way.x * middle.x, way.y * middle.y} + way * beyond + aside);
            crowd.push_back({place, kinetra::normalized(place - eye.camera().position)});
        }
    return crowd;
}

kinetra::Camera2D close_to(Vec2 viewport) {
    auto camera = window(viewport);
    camera.position = {0, 0};
    camera.pixels_per_unit = 200;
    return camera;
}
}

TEST_CASE("a creature that is only near the click counts when its center is in the window: one farther away "
          "goes before a nearer one outside, and without it the click means the ground (#694)") {
    for (const auto &[view_name, view] : kinetra_lab::testing::scene_views) {
        CAPTURE(view_name);
        auto camera = close_to({1280, 800});
        camera.pixels_per_unit = 100;
        const kinetra::SceneCamera eye{camera, view};
        const Standing outside{eye.ground({-30, 400}), {0, 1}}, inside{eye.ground({170, 400}), {0, 1}};
        const Vec2 pixel{50, 400};
        evo::TerrainLook look;
        const evo::Application alone(with_carts({outside})), both(with_carts({outside, inside}));
        const auto id = both.world().creatures().front().id;
        for (const auto *application : {&alone, &both}) {
            REQUIRE(application->creature_near(eye.ground(pixel)) == id);
            REQUIRE_MESSAGE(evo::spot_in_window(*application, eye, id), "a part of its body shows");
        }
        CHECK(evo::thing_at(alone, look, eye, pixel).target == evo::HandTarget::ground);
        CHECK(evo::thing_at(both, look, eye, pixel).creature == both.world().creatures().back().id);
    }
}

TEST_CASE(
    "a click on the cart behind a creature means the ground while nothing of its body shows in the window "
    "(#694)") {
    for (const auto &[view_name, view] : kinetra_lab::testing::scene_views) {
        CAPTURE(view_name);
        const kinetra::SceneCamera eye{close_to({1280, 800}), view};
        const evo::Application application(with_carts({{eye.ground({-170, 400}), {-1, 0}}}));
        const auto &creature = application.world().creatures().front();
        const auto parts =
            evo::belongings(creature, evo::creature_shape(application, creature), evo::CampLook::standing);
        const auto cart = std::ranges::find(parts, evo::PartKind::cart_bed, &evo::CampPart::kind);
        REQUIRE(cart != parts.end());
        const auto pixel = eye.screen(
            kinetra::at_height(cart->center + Vec2{0.8f * cart->half_extents.x, 0}, cart->rise.top()));
        REQUIRE(pixel.has_value());
        REQUIRE(kinetra::ui::Rect{{}, {1280, 800}}.contains(*pixel));
        REQUIRE_FALSE(evo::spot_in_window(application, eye, creature.id));
        evo::TerrainLook look;
        if (view.mode != kinetra::ViewMode::flat)
            REQUIRE(evo::creature_at(application, look, eye, *pixel) == creature.id);
        CHECK(evo::thing_at(application, look, eye, *pixel).target == evo::HandTarget::ground);
    }
}

TEST_CASE(
    "over a crowd at the window's edge every pixel names a thing whose menu has a place, in every view, "
    "with a name on it or not (#694)") {
    for (const auto &[view_name, view] : kinetra_lab::testing::scene_views) {
        CAPTURE(view_name);
        const kinetra::SceneCamera eye{close_to({1280, 800}), view};
        const evo::Application application(with_carts(crowd_at_the_edge(eye)));
        const auto controls = evo::touch_controls();
        evo::TerrainLook look;
        std::array<int, 3> things{};
        const auto &creatures = application.world().creatures();
        std::size_t pixels = 0;
        for (float y = 1; y < 800; y += 41)
            for (float x = 1; x < 1280; x += 43) {
                CAPTURE(x);
                CAPTURE(y);
                const auto name = ++pixels % 2 == 0
                                      ? std::optional{creatures[pixels / 2 % creatures.size()].id}
                                      : std::nullopt;
                const auto thing = evo::thing_at(application, look, eye, {x, y}, name);
                evo::HandMenu menu(application, thing, eye.ground({x, y}));
                REQUIRE(
                    evo::place_hand_menu(application, eye, controls, evo::theme(), 1, std::nullopt, menu));
                ++things[static_cast<std::size_t>(thing.target)];
            }
        CHECK(things[static_cast<std::size_t>(evo::HandTarget::ground)] > 0);
        CHECK(things[static_cast<std::size_t>(evo::HandTarget::creature)] > 0);
    }
}

TEST_CASE("over a crowd at the window's edge a click and a right click open a menu wherever they fall, and a "
          "click follows nobody without one (#694)") {
    const auto camera = close_to({1280, 800});
    Window seen(evo::create_session(with_carts(crowd_at_the_edge(kinetra::SceneCamera{camera})),
                                    std::make_shared<kinetra_lab::GuideMemory>()),
                screens[0]);
    auto &application = seen.application();
    application.map_folded = true;
    int followed = 0;
    for (float y = 3; y < 800; y += 113)
        for (float x = 3; x < 1280; x += 127)
            for (const bool selects : {false, true}) {
                CAPTURE(x);
                CAPTURE(y);
                CAPTURE(selects);
                application.clear_selection();
                close_hand(*seen.session, seen.input, seen.camera);
                seen.camera = camera;
                seen.frames(1);
                if (on_screen_ui(seen, {x, y}))
                    continue;
                if (selects)
                    seen.press({x, y});
                else
                    open_hand(*seen.session, seen.input, seen.camera, {x, y});
                REQUIRE(hand_open(*seen.session));
                followed += application.chosen() != nullptr;
            }
    CHECK(followed > 0);
}

TEST_CASE("the menu of a camp works at the camp's own center wherever its ring was clicked, a second click "
          "elsewhere in the ring closes it, and so does the view when the clicked place leaves it (#694)") {
    for (const auto &screen : {screens[0], screens[2]}) {
        CAPTURE(screen.viewport.x);
        Window seen(evo::Configuration::open_world, screen);
        auto &application = seen.application();
        application.map_folded = true;
        const auto &world = application.world();
        look_close(seen, world.creatures().front());
        const Vec2 pixel = screen.viewport * 0.5f;
        const auto edge = bring_edge_of_camp(seen, pixel);
        REQUIRE(edge.has_value());
        const auto wood = [&] {
            return std::ranges::find(world.camps(), edge->center, &evo::Camp::center)->stock;
        };
        const auto before = wood();
        open_hand(*seen.session, seen.input, seen.camera, pixel);
        REQUIRE(hand_open(*seen.session));
        press_line(*seen.session, seen.input, seen.camera, "evo.hand.wood");
        if (screen.touch)
            press_line(*seen.session, seen.input, seen.camera, "evo.hand.wood");
        CHECK_FALSE(wood() == before);

        const auto menu = rect_of(*seen.session, "evo.hand.menu");
        REQUIRE(menu.has_value());
        std::optional<Vec2> elsewhere;
        for (float turn = 0; turn < 24 && !elsewhere; ++turn) {
            const Vec2 at = pixel + kinetra::rotated(Vec2{90, 0}, turn / 4);
            if (hits_camp(seen, at))
                elsewhere = at;
        }
        REQUIRE(elsewhere.has_value());
        seen.press(*elsewhere);
        CHECK_FALSE(hand_open(*seen.session));

        open_hand(*seen.session, seen.input, seen.camera, pixel);
        REQUIRE(hand_open(*seen.session));
        seen.camera.position = edge->center;
        seen.frames(1);
        REQUIRE_FALSE(
            kinetra::ui::Rect{{}, screen.viewport}.contains(seen.camera.world_to_screen(edge->clicked)));
        CHECK_MESSAGE(!hand_open(*seen.session), "the camp's center in view does not keep it open");
    }
}

TEST_CASE("a click on another camp while one's menu is open opens that one's, and its lines work there "
          "(#694)") {
    for (const auto &screen : {screens[0], screens[2]}) {
        CAPTURE(screen.viewport.x);
        Window seen(evo::Configuration::open_world, screen);
        auto &application = seen.application();
        application.map_folded = true;
        const auto &camps = application.world().camps();
        const evo::Camp *one = nullptr, *other = nullptr;
        for (const auto &first : camps)
            for (const auto &second : camps)
                if (&first != &second && (!one || kinetra::distance(first.center, second.center) <
                                                      kinetra::distance(one->center, other->center))) {
                    one = &first;
                    other = &second;
                }
        REQUIRE(one != nullptr);
        const float apart = kinetra::distance(one->center, other->center);
        seen.camera.pixels_per_unit = 0.7f * std::min(screen.viewport.x, screen.viewport.y) / apart;
        seen.camera.position = (one->center + other->center) / 2;
        seen.frames(1);
        const Vec2 there = seen.camera.world_to_screen(one->center),
                   here = seen.camera.world_to_screen(other->center);
        REQUIRE(hits_camp(seen, there));
        REQUIRE(hits_camp(seen, here));
        const auto wood_of_one = one->stock, wood_of_other = other->stock;
        seen.press(there);
        const auto first = rect_of(*seen.session, "evo.hand.menu");
        REQUIRE(first.has_value());
        REQUIRE_FALSE(first->contains(here));
        seen.press(here);
        const auto second = rect_of(*seen.session, "evo.hand.menu");
        REQUIRE(second.has_value());
        CHECK_FALSE(*second == *first);
        press_line(*seen.session, seen.input, seen.camera, "evo.hand.wood");
        if (screen.touch)
            press_line(*seen.session, seen.input, seen.camera, "evo.hand.wood");
        CHECK(one->stock == wood_of_one);
        CHECK_FALSE(other->stock == wood_of_other);
    }
}

TEST_CASE("the menu of a camp stays while the camp stands and closes when its last inhabitant is gone "
          "(#694)") {
    auto settings = evo::testing::bare(2, 0);
    settings.settling = true;
    settings.material_per_second = 4;
    settings.sense.radii = 64;
    settings.rest_cost = settings.speed_cost = 0;
    settings.lifespan = 60;
    evo::World world(settings, 2, std::vector<evo::Founder>{{evo::testing::chaser(), 2}});
    while (world.camps().empty() && world.seconds() < 50)
        world.tick();
    REQUIRE_FALSE(world.camps().empty());
    while (world.seconds() < 55)
        world.tick();
    Window seen(evo::create_session(std::move(world), std::make_shared<kinetra_lab::GuideMemory>()),
                screens[0]);
    auto &application = seen.application();
    REQUIRE_FALSE(application.world().camps().empty());
    const Vec2 center = application.world().camps().front().center;
    seen.camera.position = center;
    seen.frames(1);
    open_hand(*seen.session, seen.input, seen.camera, screens[0].viewport * 0.5f);
    REQUIRE(seen.sees("evo.hand.wood"));
    const auto stands = [&] {
        return std::ranges::count(application.world().camps(), center, &evo::Camp::center) == 1;
    };
    application.time().set_paused(false);
    for (int frame = 0; frame < 60 * 20 && stands(); ++frame) {
        CAPTURE(frame);
        REQUIRE(hand_open(*seen.session));
        seen.frames(1);
    }
    REQUIRE_FALSE(stands());
    REQUIRE_FALSE(application.ended());
    CHECK_FALSE(hand_open(*seen.session));
}

TEST_CASE("the menu closes when a creature's name is typed, and stays closed after it (#694)") {
    Window seen(evo::Configuration::meadow, screens[0]);
    seen.application().set_view(evo::View::lab);
    seen.application().rules_open = false;
    seen.press_creature();
    REQUIRE(hand_open(*seen.session));
    seen.press("evo.lab.rename");
    REQUIRE(seen.sees("evo.brain.naming"));
    CHECK_FALSE(hand_open(*seen.session));
    seen.input.press(kinetra::Key::escape);
    seen.frames();
    REQUIRE_FALSE(seen.sees("evo.brain.naming"));
    CHECK_FALSE(hand_open(*seen.session));
}

TEST_CASE("on a phone every line of the menu is as high as a finger needs, at any density of the screen "
          "(#694)") {
    for (const float density : {1.f, 2.f, 3.f})
        for (const Vec2 points : {Vec2{390, 844}, Vec2{844, 390}}) {
            CAPTURE(density);
            CAPTURE(points.x);
            auto session =
                session_of(evo::Configuration::open_world, std::make_shared<kinetra_lab::GuideMemory>());
            auto &application = session->application();
            application.time().set_paused(true);
            application.set_view(evo::View::lab);
            application.rules_open = false;
            application.map_folded = true;
            auto camera = window(points * density);
            SyntheticInput input;
            const auto frames = [&](int count, double seconds) {
                for (int frame = 0; frame < count; ++frame) {
                    auto shown = input.next_frame();
                    shown.density = density;
                    session->advance(seconds, shown, camera);
                }
            };
            frames(1, 0.1);
            const Vec2 at = camera.viewport * 0.5f;
            camera.position += application.world().camps().front().center - camera.screen_to_world(at);
            input.touch_down(1, at);
            frames(6, 0.1);
            input.touch_up(1);
            frames(1, 0.1);
            const auto menu = rect_of(*session, "evo.hand.menu");
            REQUIRE(menu.has_value());
            CHECK(inside(*menu, {{}, camera.viewport}));
            for (const auto card : {"evo.hand.food", "evo.hand.wood", "evo.hand.stone", "evo.hand.fire"}) {
                CAPTURE(card);
                const auto line = rect_of(*session, card);
                REQUIRE(line.has_value());
                CHECK(line->size.y >= kinetra::min_touch_target * density);
                CHECK(inside(*line, *menu));
            }
        }
}

TEST_CASE("in explain mode a finger on a line of the menu lights it and uses nothing, and a click still uses "
          "it (#694, #1203)") {
    for (const auto &screen : {screens[0], screens[2]}) {
        CAPTURE(screen.viewport.x);
        Window seen(evo::Configuration::open_world, screen);
        auto &application = seen.application();
        application.map_folded = true;
        const Vec2 spot = screen.viewport * 0.4f;
        seen.camera.position +=
            application.world().camps().front().center - seen.camera.screen_to_world(spot);
        open_hand(*seen.session, seen.input, seen.camera, spot);
        REQUIRE(seen.sees("evo.hand.wood"));
        seen.press(help_button);
        REQUIRE(seen.session->explaining());
        REQUIRE(hand_open(*seen.session));
        if (!screen.touch) {
            press_line(*seen.session, seen.input, seen.camera, "evo.hand.food");
            CHECK(application.touched().size() == 1);
            continue;
        }
        for (int tap = 0; tap < 2; ++tap)
            for (const auto card : {"evo.hand.food", "evo.hand.wood"})
                for (int again = 0; again < 2; ++again) {
                    CAPTURE(card);
                    press_line(*seen.session, seen.input, seen.camera, card);
                    CHECK(application.touched().empty());
                    REQUIRE(hand_open(*seen.session));
                }
        seen.press(help_button);
        REQUIRE_FALSE(seen.session->explaining());
        press_line(*seen.session, seen.input, seen.camera, "evo.hand.wood");
        REQUIRE_MESSAGE(application.touched().size() == 1, "the finger had lit the line");
        CHECK(application.touched().begin()->first == evo::HandTool::wood);
    }
}

namespace {
struct OverPanel {
    Vec2 at;
    evo::HandTool tool{};
};

using Rects = std::vector<kinetra::ui::Rect>;

std::vector<OverPanel> lines_over(const Window &seen, const Rects &targets) {
    std::vector<OverPanel> found;
    for (const auto tool : evo::hand_tools)
        for (const auto &target : targets) {
            const auto line = rect_of(*seen.session, evo::hand_tool_card(tool, true));
            if (!line)
                continue;
            const Vec2 low{std::max(line->left(), target.left()), std::max(line->top(), target.top())};
            const Vec2 high{std::min(line->right(), target.right()),
                            std::min(line->bottom(), target.bottom())};
            if (high.x - low.x > 2 && high.y - low.y > 2)
                found.push_back({(low + high) / 2, tool});
        }
    return found;
}

struct Panels {
    std::vector<float> rules;
    bool statistics{}, folded{}, locked{};
    std::optional<bool> open;
    std::optional<std::uint32_t> chosen;
    evo::LabTab tab{};
    Vec2 camera;
    bool operator==(const Panels &) const = default;
};

Panels panels_of(const Window &seen) {
    const auto &application = seen.session->application();
    Panels panels{{},
                  application.statistics,
                  application.map_folded,
                  application.camera_locked(),
                  application.rules_open,
                  std::nullopt,
                  application.lab_tab,
                  seen.camera.position};
    if (application.chosen())
        panels.chosen = application.chosen()->id;
    for (const auto rule : evo::live_rules)
        panels.rules.push_back(application.rule(rule));
    return panels;
}

std::size_t press_lines_over(Window &seen, const std::vector<Vec2> &things, bool chosen,
                             const std::function<Rects()> &targets) {
    auto &application = seen.application();
    const auto &world = application.world();
    const auto uses = [&](evo::HandTool tool) {
        std::uint64_t used = 0;
        for (const auto &[each, count] : application.touched())
            used += each == tool ? count : 0;
        return used;
    };
    std::set<evo::HandTool> pressed;
    const auto places = free_places(seen);
    for (const Vec2 thing : things)
        for (const Vec2 at : places) {
            application.clear_selection();
            if (chosen)
                application.follow(world.creatures().front().id);
            let_camera_go(seen);
            close_hand(*seen.session, seen.input, seen.camera);
            seen.camera.position += thing - seen.camera.screen_to_world(at);
            seen.frames(1);
            open_hand(*seen.session, seen.input, seen.camera, at);
            const auto lines = lines_over(seen, targets());
            for (const auto &[line, tool] : lines) {
                if (pressed.contains(tool) || !hand_open(*seen.session))
                    continue;
                CAPTURE(evo::hand_tool_label(tool));
                CAPTURE(line.x);
                CAPTURE(line.y);
                const auto before = panels_of(seen);
                CHECK(uses(tool) == 0);
                seen.press(line);
                if (seen.touch && uses(tool) == 0)
                    seen.press(line);
                CHECK(uses(tool) > 0);
                CHECK(panels_of(seen) == before);
                pressed.insert(tool);
            }
            if (!lines.empty())
                break;
        }
    return pressed.size();
}

struct Beneath {
    std::string_view card;
    Screen screen;
    bool lab{}, statistics{}, chosen{}, brain{}, folded{}, camp_only{};
};

void check_lines_over(const Beneath &beneath) {
    CAPTURE(beneath.card);
    CAPTURE(beneath.screen.viewport.x);
    CAPTURE(beneath.screen.touch);
    Window seen(evo::Configuration::open_world, beneath.screen);
    auto &application = seen.application();
    application.set_view(beneath.lab ? evo::View::lab : evo::View::play);
    application.statistics = beneath.statistics;
    application.debug = beneath.brain;
    application.map_folded = beneath.folded;
    application.rules_open = true;
    if (beneath.chosen)
        application.follow(application.world().creatures().front().id);
    seen.camera.pixels_per_unit = 60;
    seen.frames();
    const auto &world = application.world();
    const auto cold =
        std::ranges::find_if(world.camps(), [](const evo::Camp &camp) { return camp.hearth && !camp.fire; });
    REQUIRE(cold != world.camps().end());
    std::vector<Vec2> things{cold->center};
    if (!beneath.camp_only)
        things.push_back(world.bounds().max - Vec2{6, 6});
    const auto pressed = press_lines_over(seen, things, beneath.chosen, [&] {
        Rects targets;
        for (const auto &entry : seen.session->explained().entries())
            if (!entry.world && entry.card == beneath.card)
                targets.push_back(entry.rect);
        return targets;
    });
    CHECK(pressed > 0);
}
}

TEST_CASE(
    "a line of the menu that lies over the statistics sheet works by mouse and by finger, and the sheet "
    "gets nothing (#694)") {
    check_lines_over({"evo.hud.statistics", {{844, 390}, true}, true, true, false, false, true});
    check_lines_over({"evo.hud.statistics", {{844, 390}, false}, true, true, true, true, true});
}

TEST_CASE(
    "a line of the menu that lies over a slider of the rules works by mouse and by finger, and moves no "
    "slider (#694)") {
    check_lines_over({"evo.lab.rule_food", {{800, 600}, false}, true, false, true, false, false});
    check_lines_over({"evo.lab.rule_food", {{640, 480}, true}, true, false, false, false, true});
}

TEST_CASE("a line of the menu that lies over the map works by finger and by mouse, and the map gets nothing "
          "(#694)") {
    check_lines_over({"evo.hud.map", {{844, 390}, true}, true, false, true, true, false});
    check_lines_over({"evo.hud.map", {{800, 600}, false}, true, true, true, false, false});
}

TEST_CASE("a line of the menu that lies over a creature's panel works by mouse and by finger, and the panel "
          "gets nothing (#694)") {
    check_lines_over({"evo.lab.panel", {{800, 600}, false}, true, true, true, false, true});
    check_lines_over({"evo.lab.panel", {{640, 480}, true}, true, false, true, false, true});
}

TEST_CASE("a line of the menu that lies over a creature's whole brain works, and the brain gets nothing "
          "(#694)") {
    check_lines_over({"evo.brain.panel", {{800, 600}, false}, true, false, true, true, false});
    check_lines_over({"evo.brain.panel", {{390, 844}, true}, false, false, true, true, true});
}

TEST_CASE("a line of the menu works by finger while a thumb rests on the phone's round button (#694)") {
    Window seen(evo::Configuration::open_world, {{390, 844}, true});
    seen.frames();
    const auto map = rect_of(*seen.session, "evo.hud.map");
    REQUIRE(map);
    std::optional<kinetra::ui::Rect> button;
    for (const auto &entry : seen.session->explained().entries())
        if (!entry.world && entry.card == "evo.hud.next_group" && !overlap(entry.rect, *map))
            button = entry.rect;
    REQUIRE(button);
    seen.input.touch_down(5, button->center());
    seen.frames(2);
    seen.application().clear_selection();
    let_camera_go(seen);
    open_hand(*seen.session, seen.input, seen.camera, {260, 420});
    REQUIRE(hand_open(*seen.session));
    const auto line = rect_of(*seen.session, "evo.hand.food");
    REQUIRE(line);
    seen.press(line->center());
    CHECK(seen.application().touched().size() == 1);
    seen.input.touch_up(5);
    seen.frames(1);
}

TEST_CASE("a line of the menu that lies over a phone's round button works, and the button gets nothing "
          "(#694)") {
    check_lines_over({"evo.hud.next_group", {{640, 480}, true}, true, true, true, true, true, true});
}

TEST_CASE(
    "the menu keeps clear of the open debug menu, steps aside when that opens over it, and lies over it "
    "only where no place is left (#694)") {
    for (const Screen screen : {Screen{{1280, 800}, false}, Screen{{800, 600}, false},
                                Screen{{640, 480}, false}, Screen{{390, 844}, true}}) {
        CAPTURE(screen.viewport.x);
        Window seen(evo::Configuration::open_world, screen);
        auto &application = seen.application();
        application.debug = true;
        application.map_folded = true;
        seen.frames();
        const auto check = [&] {
            const auto menu = rect_of(*seen.session, "evo.hand.menu"),
                       debug = rect_of(*seen.session, "evo.menu.panel");
            REQUIRE(menu.has_value());
            REQUIRE(debug.has_value());
            if (overlap(*menu, *debug))
                CHECK_FALSE(room_left(seen, menu->size, open_panels(seen)));
            else
                CHECK(inside(*menu, {{}, screen.viewport}));
            return !overlap(*menu, *debug);
        };
        seen.press("evo.settings.debug_button");
        REQUIRE(seen.sees("evo.menu.panel"));
        const auto places = free_places(seen);
        REQUIRE_FALSE(places.empty());
        const auto debug = rect_of(*seen.session, "evo.menu.panel");
        int clear = 0;
        for (const Vec2 at : {places.front(), places[places.size() / 2], places.back()}) {
            CAPTURE(at.x);
            CAPTURE(at.y);
            close_hand(*seen.session, seen.input, seen.camera);
            open_hand(*seen.session, seen.input, seen.camera, at);
            clear += check();
        }
        if (screen.viewport.x > 1000)
            CHECK(clear == 3);
        seen.press("evo.settings.debug_button");
        REQUIRE_FALSE(seen.sees("evo.menu.panel"));
        close_hand(*seen.session, seen.input, seen.camera);
        const Vec2 beside{debug->right() + 20, debug->center().y};
        if (on_screen_ui(seen, beside) || beside.x > screen.viewport.x)
            continue;
        open_hand(*seen.session, seen.input, seen.camera, beside);
        REQUIRE(hand_open(*seen.session));
        seen.press("evo.settings.debug_button");
        REQUIRE(seen.sees("evo.menu.panel"));
        check();
    }
}

TEST_CASE("with one charge left the menu closes after the use (#694)") {
    Window seen(evo::Configuration::meadow, screens[0]);
    auto &application = seen.application();
    seen.press_creature();
    REQUIRE(hand_open(*seen.session));
    const auto fed = application.chosen()->id;
    for (int use = 0; use < evo::HandCharges::full; ++use) {
        CAPTURE(use);
        REQUIRE(hand_open(*seen.session));
        press_line(*seen.session, seen.input, seen.camera, "evo.hand.food");
        REQUIRE(application.chosen());
        CHECK(application.chosen()->id == fed);
    }
    CHECK(application.charges().left(evo::HandTool::food) == 0);
    CHECK_FALSE(hand_open(*seen.session));
}

TEST_CASE("the menu of a creature stays while it lives and closes when it dies (#694)") {
    auto settings = settings_of(evo::Configuration::meadow);
    settings.lifespan = 2;
    settings.rest_cost = settings.speed_cost = 0;
    std::mt19937 random(7);
    Window seen(evo::create_session(7, {{evo::Brain::random(random, 0.6f), 0}}, settings,
                                    std::make_shared<kinetra_lab::GuideMemory>()),
                screens[0]);
    auto &application = seen.application();
    const auto id = seen.press_creature().id;
    REQUIRE(hand_open(*seen.session));
    const auto lives = [&] {
        return std::ranges::count(application.world().creatures(), id, &evo::Creature::id) == 1;
    };
    application.time().set_paused(false);
    for (int frame = 0; frame < 60 * 10 && lives(); ++frame) {
        CAPTURE(frame);
        REQUIRE(hand_open(*seen.session));
        seen.frames(1);
    }
    REQUIRE_FALSE(lives());
    REQUIRE_FALSE(application.ended());
    CHECK_FALSE(hand_open(*seen.session));
}

TEST_CASE("a restart closes the menu of a creature of the old world, also where the new world has one of the "
          "same number (#694)") {
    Window seen(evo::Configuration::meadow, screens[0]);
    auto &application = seen.application();
    const auto id = seen.press_creature().id;
    REQUIRE(hand_open(*seen.session));
    application.restart();
    const auto &creatures = application.world().creatures();
    const auto same = std::ranges::find(creatures, id, &evo::Creature::id);
    REQUIRE(same != creatures.end());
    seen.camera.position = same->position;
    seen.frames(1);
    CHECK(application.chosen() == nullptr);
    CHECK_FALSE(hand_open(*seen.session));
}

TEST_CASE("a right click or a resting finger opens another creature's menu and leaves the chosen one chosen, "
          "and a click on that creature then closes its menu and chooses it (#694)") {
    for (const auto &screen : {screens[0], screens[2]}) {
        CAPTURE(screen.viewport.x);
        Window seen(evo::Configuration::meadow, screen);
        auto &application = seen.application();
        application.map_folded = true;
        const auto chosen = seen.press_creature().id;
        const auto &creatures = application.world().creatures();
        const auto &other = creatures.back();
        REQUIRE(other.id != chosen);
        application.follow(chosen);
        if (application.camera_locked()) {
            evo::Commands unlock;
            unlock.toggle_camera_lock = true;
            application.advance(0, unlock, seen.camera);
        }
        const Vec2 spot = screen.viewport * 0.5f;
        seen.camera.position += application.drawn(other).position - seen.camera.screen_to_world(spot);
        seen.frames(1);
        open_hand(*seen.session, seen.input, seen.camera, spot);
        REQUIRE(hand_open(*seen.session));
        REQUIRE(application.chosen());
        CHECK(application.chosen()->id == chosen);
        seen.press(seen.camera.world_to_screen(application.drawn(other).position));
        CHECK_FALSE(hand_open(*seen.session));
        REQUIRE(application.chosen());
        CHECK(application.chosen()->id == other.id);
        CHECK(application.world().tally().scattered == 0);
    }
}

TEST_CASE("a line that cannot work now stays in the menu, and pressing it uses nothing and closes nothing "
          "(#694)") {
    for (const auto &screen : {screens[0], screens[2]}) {
        CAPTURE(screen.viewport.x);
        Window seen(evo::Configuration::open_world, screen);
        auto &application = seen.application();
        application.map_folded = true;
        application.set_view(evo::View::lab);
        application.rules_open = false;
        const Vec2 spot{screen.viewport.x * 0.5f, screen.viewport.y * 0.45f};
        seen.camera.position +=
            application.world().bounds().max - Vec2{6, 6} - seen.camera.screen_to_world(spot);
        seen.frames(1);
        application.touch(evo::HandTool::drought, {});
        REQUIRE(application.world().tally().droughts == 1);
        const auto left = application.world().drought_ticks();
        open_hand(*seen.session, seen.input, seen.camera, spot);
        for (int press = 0; press < 3; ++press) {
            CAPTURE(press);
            press_line(*seen.session, seen.input, seen.camera, "evo.hand.drought");
            CHECK(hand_open(*seen.session));
        }
        CHECK(application.world().tally().droughts == 1);
        CHECK(application.world().drought_ticks() == left);
        press_line(*seen.session, seen.input, seen.camera, "evo.hand.food");
        if (seen.touch)
            press_line(*seen.session, seen.input, seen.camera, "evo.hand.food");
        CHECK(application.world().tally().scattered > 0);
        CHECK(hand_open(*seen.session));
    }
}

TEST_CASE("the menu's box holds still on the screen while its creature walks and while the camera is dragged "
          "(#694)") {
    Window seen(evo::Configuration::meadow, screens[0]);
    auto &application = seen.application();
    seen.press_creature();
    const auto box = rect_of(*seen.session, "evo.hand.menu");
    REQUIRE(box.has_value());
    const auto still = [&] {
        const auto now = rect_of(*seen.session, "evo.hand.menu");
        REQUIRE(now.has_value());
        CHECK(*now == *box);
    };
    application.time().set_paused(false);
    for (int second = 0; second < 5; ++second) {
        seen.frames(60);
        still();
    }
    application.time().set_paused(true);
    const auto start = seen.camera.position;
    const Vec2 grip{box->center().x, seen.camera.viewport.y - 120};
    REQUIRE_FALSE(box->contains(grip));
    seen.input.move_to(grip).press_button(kinetra::MouseButton::left);
    seen.frames(1);
    for (int step = 1; step <= 6; ++step) {
        seen.input.move_to(grip + Vec2{10, 0} * static_cast<float>(step));
        seen.frames(1);
        still();
    }
    seen.input.release_button(kinetra::MouseButton::left);
    seen.frames();
    CHECK_FALSE(seen.camera.position == start);
    still();
}

TEST_CASE("the window logs a hand's tool and a changed rule as the commands of a controlled run (#1203)") {
    const auto session = session_of(evo::Configuration::settlers, nullptr);
    kinetra::Log log(kinetra::LogLevel::info);
    auto &records = log.add_sink<kinetra::RingLogSink>(256);
    session->attach_log(&log);
    auto &application = session->application();
    application.touch(evo::HandTool::food, {1, -2.5f});
    application.touch(evo::HandTool::food, {900, 0});
    application.change_rule(evo::LiveRule::food, 0.5f);
    std::vector<std::string> commands;
    for (const auto &record : records.records())
        if (record.category == "evo.command")
            commands.push_back(record.message);
    CHECK(commands == std::vector<std::string>{"hand food 1 -2.5", "rule food 0.5"});
}

TEST_CASE("LAB's panel, its SEE row and the rows at the top shield the world beneath them: a press selects "
          "nothing, a right click or a resting finger opens no menu, a drag pans nothing (#1202)") {
    for (const auto &screen : screens)
        for (const std::string_view card : {"evo.lab.title", "evo.lab.see", "evo.line.field"}) {
            CAPTURE(screen.viewport.x);
            CAPTURE(card);
            Window seen(evo::Configuration::one_line, screen);
            auto &application = seen.application();
            seen.open_lab();
            const auto founder = application.world().creatures().front().id;
            application.follow(founder);
            application.lab_tab = evo::LabTab::goal;
            seen.frames();
            seen.press("evo.lab.follow");
            REQUIRE_FALSE(application.camera_locked());
            const auto rect = rect_of(*seen.session, card);
            REQUIRE(rect.has_value());
            const Vec2 at = card == "evo.lab.see" ? rect->corner + Vec2{2, 2} : rect->center();
            const auto still = [&](std::string_view what) {
                CAPTURE(what);
                REQUIRE(application.chosen());
                CHECK(application.chosen()->id == founder);
                CHECK(application.world().tally().scattered == 0);
                CHECK_FALSE(hand_open(*seen.session));
                CHECK(application.lab());
                CHECK(seen.sees("evo.lab.panel"));
            };
            seen.camera.position += Vec2{8, 8};
            seen.press(at);
            still("a press");
            const auto start = seen.camera.position;
            if (seen.touch) {
                seen.input.touch_down(3, at);
                seen.frames(40);
                seen.input.touch_up(3);
                seen.frames();
                still("a resting finger");
                seen.input.touch_down(4, at);
            } else {
                seen.input.move_to(at).click(kinetra::MouseButton::right);
                seen.frames();
                still("a right click");
                seen.input.press_button(kinetra::MouseButton::left);
            }
            seen.frames(1);
            for (int step = 1; step <= 8; ++step) {
                const Vec2 moved = at + Vec2{4, 10} * static_cast<float>(step);
                if (seen.touch)
                    seen.input.touch_move(4, moved);
                else
                    seen.input.move_to(moved);
                seen.frames(1);
            }
            if (seen.touch)
                seen.input.touch_up(4);
            else
                seen.input.release_button(kinetra::MouseButton::left);
            seen.frames();
            still("a drag");
            CHECK(seen.camera.position == start);
        }
}

TEST_CASE("in a narrow window the mouse drags the SEE strip sideways too, from one of its buttons, and turns "
          "no layer, and a finger from the world crosses the strip without scrolling it (#1202)") {
    Window seen(evo::Configuration::meadow, {{390, 844}, false});
    auto &application = seen.application();
    seen.open_lab();
    std::array<bool, 5> before{};
    for (std::size_t layer = 0; layer < before.size(); ++layer)
        before[layer] = application.sees(evo::see_layers[layer]);
    const auto goals = rect_of(*seen.session, "evo.lab.see_goals");
    REQUIRE(goals.has_value());
    const auto start = seen.camera.position;
    const auto drag = [&](Vec2 from, Vec2 along) {
        seen.input.move_to(from).press_button(kinetra::MouseButton::left);
        seen.frames(1);
        for (int step = 1; step <= 10; ++step) {
            seen.input.move_to(from + along * (static_cast<float>(step) / 10));
            seen.frames(1);
        }
        seen.input.release_button(kinetra::MouseButton::left);
        seen.frames();
    };
    drag(goals->center(), {-120, 0});
    CHECK(application.see_scroll > 0);
    CHECK(seen.camera.position == start);
    for (std::size_t layer = 0; layer < before.size(); ++layer)
        CHECK(application.sees(evo::see_layers[layer]) == before[layer]);
    const auto scrolled = application.see_scroll;
    const auto strip = rect_of(*seen.session, "evo.lab.see");
    REQUIRE(strip.has_value());
    drag({200, 400}, {60, strip->center().y - 400});
    CHECK(application.see_scroll == scrolled);
    CHECK(seen.camera.position != start);
}

TEST_CASE(
    "on a phone a finger still on the menu's line when the view turns to PLAY or LAB uses nothing and pans "
    "nothing, also when it moves or lifts (#694, #1202)") {
    for (const Screen screen : {screens[2], screens[3], screens[4]})
        for (const bool from_lab : {true, false}) {
            CAPTURE(screen.viewport.x);
            CAPTURE(from_lab);
            Window seen(evo::Configuration::meadow, screen);
            auto &application = seen.application();
            const auto &tally = application.world().tally();
            if (from_lab)
                seen.open_lab();
            const Vec2 spot{screen.viewport.x * 0.5f, screen.viewport.y * 0.45f};
            seen.camera.position +=
                application.world().bounds().max - Vec2{4, 4} - seen.camera.screen_to_world(spot);
            open_hand(*seen.session, seen.input, seen.camera, spot);
            const auto line = rect_of(*seen.session, from_lab ? "evo.hand.drought" : "evo.hand.food");
            REQUIRE(line.has_value());
            const auto start = seen.camera.position;
            seen.input.touch_down(5, line->center());
            seen.frames(2);
            application.set_view(from_lab ? evo::View::play : evo::View::lab);
            seen.frames(40);
            for (int step = 1; step <= 8; ++step) {
                seen.input.touch_move(5, line->center() + Vec2{-8, -4} * static_cast<float>(step));
                seen.frames(1);
            }
            seen.input.touch_up(5);
            seen.frames();
            CHECK(seen.camera.position == start);
            CHECK(tally.droughts == 0);
            CHECK(tally.scattered == 0);
            CHECK(application.chosen() == nullptr);
        }
}

TEST_CASE("PLAY's and LAB's rows, panel, hand and map keep inside the window and clear of one another in "
          "other windows too: laptops, a wide screen, tablets and larger phones, STATS and FRAME TIMES open "
          "and closed, except where STATS reaches the open world's map in a low window (#1202)") {
    constexpr Screen others[]{{{800, 600}, false},  {{1024, 768}, false}, {{1120, 800}, false},
                              {{1280, 800}, false}, {{1366, 768}, false}, {{1920, 1080}, false},
                              {{768, 1024}, true},  {{1024, 768}, true},  {{412, 915}, true},
                              {{667, 375}, true},   {{932, 430}, true}};
    for (const auto &screen : others)
        for (const auto configuration :
             {evo::Configuration::one_line, evo::Configuration::river, evo::Configuration::open_world}) {
            CAPTURE(evo::configuration_label(configuration));
            Window seen(configuration, screen);
            auto &application = seen.application();
            for (const bool lab : {false, true})
                for (const bool statistics : {false, true}) {
                    application.set_view(lab ? evo::View::lab : evo::View::play);
                    application.statistics = statistics;
                    application.follow(application.world().creatures().front().id);
                    check_chrome(seen, screen);
                    if (lab && !statistics)
                        CHECK_MESSAGE(seen.sees("evo.lab.panel"), "the panel has room");
                }
        }
}

TEST_CASE("the overlays' legend keeps the height of its title and a row where LAB's SEE row reaches into "
          "its column, with every overlay on and the statistics open, and the SEE row above it "
          "still takes a press on each of its buttons (#1229, #1202)") {
    for (const Vec2 viewport : {Vec2{800, 800}, Vec2{1024, 800}, Vec2{1280, 800}, Vec2{1366, 768}}) {
        for (const auto &[lab, chosen] : {std::pair{false, false}, std::pair{false, true},
                                          std::pair{true, false}, std::pair{true, true}}) {
            CAPTURE(viewport.x);
            CAPTURE(lab);
            CAPTURE(chosen);
            auto camera = window(viewport);
            SyntheticInput input;
            auto session = desktop_session(evo::Configuration::open_world, camera, input);
            auto &application = session->application();
            application.set_view(lab ? evo::View::lab : evo::View::play);
            application.debug = application.statistics = true;
            application.overlays = {true, true, true, true, true, true};
            if (chosen)
                application.follow(application.world().creatures().back().id);
            run(*session, input, camera, 1);
            const auto legend = rect_of(*session, "evo.overlay.legend");
            REQUIRE(legend.has_value());
            const kinetra::Input none{};
            kinetra::ui::FrameState state;
            const kinetra::ui::Theme theme = evo::theme();
            const kinetra::ui::Frame frame(none, theme, kinetra::DebugMenu::scale(viewport), state);
            CHECK(legend->size.y >= kinetra::ui::legend_height(frame, 1, {}));
            if (!lab)
                continue;
            const auto see = evo::see_row(application, viewport, nullptr, evo::theme());
            REQUIRE(see.has_value());
            for (std::size_t index = 0; index < evo::see_layers.size(); ++index) {
                CAPTURE(index);
                const bool on = application.sees(evo::see_layers[index]);
                input.move_to(see->buttons[index].center()).click();
                run(*session, input, camera, 1);
                CHECK(application.sees(evo::see_layers[index]) != on);
                CHECK(application.legend_open);
                CHECK(application.overlays.any());
            }
        }
    }
}

namespace {
constexpr Screen rule_screens[]{
    {{1280, 800}, false}, {{1000, 500}, false}, {{800, 600}, false}, {{390, 844}, true}, {{844, 390}, true}};
constexpr std::array<std::string_view, evo::live_rules.size()> rule_cards{
    "evo.lab.rule_food", "evo.lab.rule_mutation", "evo.lab.rule_hunters", "evo.lab.rule_speed"};

struct RuleWindow : Window {
    std::vector<std::string> commands;

    RuleWindow(evo::Configuration configuration, Screen screen) : Window(configuration, screen) {
        application().executed = [this](std::string_view line) { commands.emplace_back(line); };
        open_lab();
        application().clear_selection();
        frames();
        if (touch)
            press("evo.lab.rules");
    }
    Vec2 knob(evo::LiveRule rule, float share) const {
        const auto card = rule_cards.at(static_cast<std::size_t>(rule));
        INFO(card);
        const auto grip = rect_of(*session, card);
        REQUIRE(grip.has_value());
        return {grip->left() + evo::rule_knob + share * (grip->size.x - 2 * evo::rule_knob),
                grip->center().y};
    }
    Vec2 knob(evo::LiveRule rule) { return knob(rule, evo::rule_share(rule, application().rule(rule))); }
    void down(Vec2 at) {
        if (touch)
            input.touch_down(3, at);
        else
            input.move_to(at).press_button(kinetra::MouseButton::left);
        frames(1);
    }
    void drag_to(Vec2 from, Vec2 to, int steps = 20) {
        for (int step = 1; step <= steps; ++step) {
            const auto at = from + (to - from) * (static_cast<float>(step) / static_cast<float>(steps));
            if (touch)
                input.touch_move(3, at);
            else
                input.move_to(at);
            frames(1);
        }
    }
    void lift() {
        if (touch)
            input.touch_up(3);
        else
            input.release_button(kinetra::MouseButton::left);
        frames();
    }
};
}

TEST_CASE("by mouse and by finger a drag on a slider changes its rule while the world runs, keeps its hold "
          "outside the panel, and pans, places and presses nothing below it (#1203)") {
    for (const auto &screen : rule_screens) {
        CAPTURE(screen.viewport.x);
        RuleWindow seen(evo::Configuration::meadow_with_camps, screen);
        auto &application = seen.application();
        application.time().set_paused(false);
        const auto start = seen.camera.position;
        const auto ticks = application.world().ticks();
        const auto from = seen.knob(evo::LiveRule::food);
        const auto end = seen.knob(evo::LiveRule::food, 1);
        seen.down(from);
        CHECK_MESSAGE(application.rule(evo::LiveRule::food) == 1, "a press on the knob moves nothing");
        seen.frames(30);
        seen.drag_to(from, end);
        CHECK(application.rule(evo::LiveRule::food) == evo::most_food_share);
        CHECK(application.world().rules().food_share == evo::most_food_share);
        CHECK(seen.commands.size() >= 10);
        CHECK(seen.commands.size() <= 15);
        CHECK(std::ranges::adjacent_find(seen.commands) == seen.commands.end());
        CHECK(seen.commands.back() == "rule food 2.5");
        const auto told = seen.commands.size();
        seen.frames(20);
        CHECK_MESSAGE(seen.commands.size() == told, "a hold at rest tells nothing");
        const Vec2 outside{screen.viewport.x * 0.6f, screen.viewport.y * 0.45f};
        seen.drag_to(end, outside);
        const auto far = application.rule(evo::LiveRule::food);
        seen.drag_to(outside, {2, screen.viewport.y * 0.45f});
        CHECK(far != 0);
        CHECK(application.rule(evo::LiveRule::food) == 0);
        seen.drag_to({2, screen.viewport.y * 0.45f}, outside);
        CHECK(application.rule(evo::LiveRule::food) == far);
        seen.lift();
        if (!seen.touch)
            seen.input.move_to(screen.viewport / 2);
        seen.frames();
        CHECK(application.rule(evo::LiveRule::food) == far);
        CHECK(application.world().ticks() > ticks);
        CHECK(seen.camera.position == start);
        CHECK(application.world().tally().scattered == 0);
        CHECK(application.chosen() == nullptr);
        CHECK(application.lab());
        CHECK(seen.sees("evo.lab.rule_panel"));
        CHECK(application.rule(evo::LiveRule::mutation) == application.own_rule(evo::LiveRule::mutation));
        CHECK(application.speed() == 1);
    }
}

TEST_CASE("a press on a slider's track jumps there, each of the four has a grip of a finger's height, and "
          "the ends reach the rule's least and most (#1203)") {
    for (const auto &screen : rule_screens) {
        CAPTURE(screen.viewport.x);
        RuleWindow seen(evo::Configuration::one_line, screen);
        auto &application = seen.application();
        for (const auto rule : evo::live_rules) {
            const auto card = rule_cards.at(static_cast<std::size_t>(rule));
            CAPTURE(card);
            const auto grip = rect_of(*seen.session, card);
            REQUIRE(grip.has_value());
            CHECK(grip->size.y >= kinetra::min_touch_target);
            const auto last = evo::rule_steps(rule) - 1;
            seen.press(seen.knob(rule, 1));
            CHECK(application.rule(rule) == evo::rule_at(rule, last));
            seen.press(seen.knob(rule, 0));
            CHECK(application.rule(rule) == evo::rule_at(rule, 0));
            const auto middle = last / 2;
            seen.press(seen.knob(rule, static_cast<float>(middle) / static_cast<float>(last)));
            CHECK(application.rule(rule) == evo::rule_at(rule, middle));
        }
        CHECK(seen.commands.size() == 3 * evo::live_rules.size());
    }
}

TEST_CASE("on a phone two fingers hold two sliders at once, and a finger beside them still pans the world "
          "(#1203)") {
    RuleWindow seen(evo::Configuration::meadow, {{390, 844}, true});
    auto &application = seen.application();
    const auto food = seen.knob(evo::LiveRule::food, 0.8f), speed = seen.knob(evo::LiveRule::speed, 0);
    const Vec2 ground{120, 300};
    seen.input.touch_down(3, food).touch_down(4, speed);
    seen.frames(2);
    CHECK(application.rule(evo::LiveRule::food) == 2);
    CHECK(application.speed() == 0.125);
    const auto start = seen.camera.position;
    seen.input.touch_down(5, ground);
    seen.frames(1);
    for (int step = 1; step <= 8; ++step) {
        seen.input.touch_move(5, ground + Vec2{6, 0} * static_cast<float>(step));
        seen.frames(1);
    }
    CHECK(seen.camera.position != start);
    seen.input.touch_up(3).touch_up(4).touch_up(5);
    seen.frames();
    CHECK(application.rule(evo::LiveRule::food) == 2);
    CHECK(application.speed() == 0.125);
}

TEST_CASE("a slider follows the first of two fingers on it, and the other does nothing, also below (#1203)") {
    RuleWindow seen(evo::Configuration::meadow, {{390, 844}, true});
    auto &application = seen.application();
    const auto first = seen.knob(evo::LiveRule::food, 0.4f), second = seen.knob(evo::LiveRule::food, 0.8f);
    const auto start = seen.camera.position;
    seen.input.touch_down(3, first);
    seen.frames(2);
    REQUIRE(application.rule(evo::LiveRule::food) == 1);
    seen.input.touch_down(4, second);
    seen.frames(20);
    CHECK(application.rule(evo::LiveRule::food) == 1);
    seen.input.touch_move(4, second + Vec2{0, -300});
    seen.frames(10);
    CHECK(seen.commands.empty());
    CHECK(seen.camera.position == start);
    CHECK(application.world().tally().scattered == 0);
    seen.input.touch_move(3, second);
    seen.frames(2);
    CHECK(seen.commands == std::vector<std::string>{"rule food 2"});
    seen.input.touch_up(3);
    seen.frames(2);
    seen.input.touch_move(4, first);
    seen.frames(5);
    CHECK_MESSAGE(application.rule(evo::LiveRule::food) == 2, "the finger that waited takes over nothing");
    seen.input.touch_up(4);
    seen.frames();
    seen.input.touch_down(5, first);
    seen.frames(2);
    seen.input.touch_up(5);
    seen.frames();
    CHECK(seen.commands == std::vector<std::string>{"rule food 2", "rule food 1"});
}

TEST_CASE("the wheel over a slider moves its rule one step a notch and zooms nothing, and over the world it "
          "zooms and changes no rule (#1203)") {
    RuleWindow seen(evo::Configuration::meadow, rule_screens[0]);
    auto &application = seen.application();
    const auto zoom = seen.camera.pixels_per_unit;
    seen.input.move_to(seen.knob(evo::LiveRule::food, 0.9f)).scroll(1);
    seen.frames(20);
    CHECK(application.rule(evo::LiveRule::food) == doctest::Approx(1.1));
    for (int half = 0; half < 4; ++half) {
        seen.input.scroll(-0.5f);
        seen.frames(1);
    }
    CHECK(application.rule(evo::LiveRule::food) == doctest::Approx(0.9));
    CHECK(seen.commands.size() == 3);
    seen.input.move_to(rect_of(*seen.session, "evo.lab.rule_reset")->center()).scroll(3);
    seen.frames(20);
    CHECK(seen.camera.pixels_per_unit == zoom);
    seen.input.move_to({640, 600}).scroll(1);
    seen.frames(20);
    CHECK(seen.camera.pixels_per_unit > zoom);
    CHECK(seen.commands.size() == 3);
}

TEST_CASE("by the keyboard R picks a slider that counts and Q and E move it a step, none of them without "
          "a pick, with the panel closed, or while a name is typed (#1203)") {
    using kinetra::Key;
    RuleWindow seen(evo::Configuration::meadow, rule_screens[0]);
    auto &application = seen.application();
    const auto tap = [&](Key key) {
        seen.input.tap(key);
        seen.frames(1);
    };
    tap(Key::e);
    CHECK(seen.commands.empty());
    tap(Key::tab);
    tap(Key::e);
    CHECK_MESSAGE(seen.commands.empty(), "TAB is the view's key and picks no slider");
    tap(Key::r);
    tap(Key::e);
    tap(Key::e);
    tap(Key::q);
    CHECK(seen.commands == std::vector<std::string>{"rule food 1.1", "rule food 1.2", "rule food 1.1"});
    tap(Key::r);
    tap(Key::q);
    CHECK(seen.commands.back().starts_with("rule mutation "));
    tap(Key::r);
    tap(Key::e);
    CHECK_MESSAGE(seen.commands.back() == "rule speed 2", "HUNTERS is dim and passed over");
    seen.commands.clear();
    tap(Key::r);
    tap(Key::e);
    CHECK_MESSAGE(seen.commands.empty(), "after the last slider none is picked");
    tap(Key::r);
    seen.press("evo.lab.rules");
    REQUIRE_FALSE(seen.sees("evo.lab.rule_panel"));
    tap(Key::e);
    seen.press("evo.lab.rules");
    tap(Key::e);
    CHECK(seen.commands.empty());
    tap(Key::r);
    seen.press_creature();
    seen.press("evo.lab.rename");
    seen.input.type("r");
    tap(Key::r);
    seen.input.type("e");
    tap(Key::e);
    tap(Key::enter);
    CHECK(application.selected_name().ends_with("re"));
    CHECK(seen.commands.empty());
    CHECK(application.lab());
}

TEST_CASE("RESET puts all four rules back in one command and tells nothing while none is changed (#1203)") {
    for (const auto &screen : rule_screens) {
        CAPTURE(screen.viewport.x);
        RuleWindow seen(evo::Configuration::one_line, screen);
        auto &application = seen.application();
        CHECK_FALSE(evo::rules_changed(application));
        seen.press("evo.lab.rule_reset");
        CHECK(seen.commands.empty());
        for (const auto rule : evo::live_rules)
            application.change_rule(rule, evo::rule_at(rule, evo::rule_steps(rule) - 1));
        CHECK(evo::rules_changed(application));
        seen.commands.clear();
        seen.press("evo.lab.rule_reset");
        CHECK(seen.commands == std::vector<std::string>{std::string(evo::reset_rules_command)});
        CHECK_FALSE(evo::rules_changed(application));
        for (const auto rule : evo::live_rules)
            CHECK(application.rule(rule) == application.own_rule(rule));
        CHECK(seen.sees("evo.lab.rule_panel"));
    }
}

TEST_CASE("the mark on each track stays at the value the world began with while the knob moves (#1203)") {
    RuleWindow seen(evo::Configuration::one_line, rule_screens[0]);
    auto &application = seen.application();
    const auto panel = evo::rule_panel(application, seen.camera.viewport, nullptr, evo::theme());
    REQUIRE(panel.has_value());
    const auto mark = [&](evo::LiveRule rule) { return evo::rule_mark(*panel, application, rule).center(); };
    const std::array<float, 4> shares{
        1 / evo::most_food_share, application.own_rule(evo::LiveRule::mutation) / evo::most_mutation_chance,
        0, 0.5f};
    for (const auto rule : evo::live_rules) {
        CAPTURE(evo::rule_name(rule));
        const auto &track = panel->slider(rule).track;
        const float share = shares.at(static_cast<std::size_t>(rule));
        CHECK(mark(rule).x == doctest::Approx(track.left() + share * track.size.x));
        CHECK(mark(rule).y == doctest::Approx(track.center().y));
        const auto before = mark(rule);
        seen.press(seen.knob(rule, 1));
        REQUIRE(application.rule(rule) != application.own_rule(rule));
        CHECK(mark(rule) == before);
    }
}

TEST_CASE("in a world without nights HUNTERS AT NIGHT is dim: its card says why, and no press, drag or wheel "
          "moves it (#1203)") {
    for (const auto &screen : rule_screens) {
        CAPTURE(screen.viewport.x);
        RuleWindow seen(evo::Configuration::meadow_with_camps, screen);
        auto &application = seen.application();
        CHECK_FALSE(seen.sees("evo.lab.rule_hunters"));
        const auto dim = rect_of(*seen.session, "evo.lab.rule_hunters_none");
        REQUIRE(dim.has_value());
        const auto start = seen.camera.position;
        seen.press(dim->center());
        seen.down(dim->center());
        seen.drag_to(dim->center(), dim->center() + Vec2{60, 0});
        seen.lift();
        if (!seen.touch) {
            seen.input.move_to(dim->center()).scroll(2);
            seen.frames();
        }
        CHECK(seen.commands.empty());
        CHECK(application.rule(evo::LiveRule::hunters) == evo::automatic_hunters);
        CHECK(seen.camera.position == start);
        CHECK(seen.sees("evo.lab.rule_panel"));
    }
}

TEST_CASE("on a phone the rules, the statistics and the creature's sheet take one another's place "
          "(#1203)") {
    for (const Screen screen : {rule_screens[3], rule_screens[4]}) {
        CAPTURE(screen.viewport.x);
        Window seen(evo::Configuration::meadow_with_camps, screen);
        auto &application = seen.application();
        seen.open_lab();
        const auto only = [&](std::string_view shown) {
            CAPTURE(shown);
            for (const std::string_view sheet : {"evo.lab.rule_panel", "evo.hud.statistics", "evo.lab.panel"})
                CHECK(seen.sees(sheet) == (sheet == shown));
        };
        only("");
        seen.press("evo.lab.rules");
        only("evo.lab.rule_panel");
        const auto sheet = rect_of(*seen.session, "evo.lab.rule_panel");
        CHECK(sheet->bottom() == doctest::Approx(screen.viewport.y));
        seen.press("evo.hud.stats");
        only("evo.hud.statistics");
        seen.press("evo.lab.rules");
        only("evo.lab.rule_panel");
        seen.press("evo.lab.rule_close");
        only("");
        seen.press("evo.hud.stats");
        seen.press("evo.hud.stats");
        only("");
        seen.press("evo.lab.rules");
        const auto &creature = application.world().creatures().front();
        const Vec2 spot{screen.viewport.x * 0.4f,
                        screen.viewport.y * (screen.viewport.y > 400 ? 0.3f : 0.32f)};
        seen.camera.position += creature.position - seen.camera.screen_to_world(spot);
        seen.press(seen.camera.world_to_screen(creature.position));
        REQUIRE(application.chosen());
        only("evo.lab.panel");
        seen.press("evo.lab.rules");
        only("evo.lab.rule_panel");
        CHECK(application.chosen());
        seen.press("evo.lab.rules");
        only("");
    }
}

TEST_CASE("on the desktop the rules stand open in LAB from the start, RULES and x close them, the choice "
          "outlives PLAY, and they step aside only for a sheet or a panel in their place (#1203)") {
    for (const Screen screen : {rule_screens[0], rule_screens[1], rule_screens[2], {{640, 480}, false}}) {
        CAPTURE(screen.viewport.x);
        Window seen(evo::Configuration::open_world, screen);
        auto &application = seen.application();
        CHECK_FALSE(seen.sees("evo.lab.rules"));
        CHECK_FALSE(seen.sees("evo.lab.rule_panel"));
        seen.open_lab();
        CHECK(seen.sees("evo.lab.rule_panel"));
        seen.press("evo.lab.rules");
        CHECK_FALSE(seen.sees("evo.lab.rule_panel"));
        seen.press("evo.lab.play");
        seen.press("evo.lab.lab");
        CHECK_FALSE(seen.sees("evo.lab.rule_panel"));
        seen.press("evo.lab.rules");
        CHECK(seen.sees("evo.lab.rule_panel"));
        seen.press("evo.lab.rule_close");
        CHECK_FALSE(seen.sees("evo.lab.rule_panel"));
        seen.press("evo.lab.rules");
        application.follow(application.world().creatures().front().id);
        seen.frames();
        CHECK(seen.sees("evo.lab.panel"));
        const bool both = screen.viewport.x > 640;
        CHECK(seen.sees("evo.lab.rule_panel") == both);
        if (both)
            CHECK_MESSAGE(!rect_of(*seen.session, "evo.lab.rule_panel")->contains(screen.viewport / 2),
                          "the followed creature stays in sight");
        else {
            seen.press("evo.lab.rules");
            CHECK(seen.sees("evo.lab.rule_panel"));
            CHECK_FALSE(seen.sees("evo.lab.panel"));
            CHECK(application.chosen());
        }
        application.statistics = true;
        seen.frames();
        if (!seen.sees("evo.lab.rule_panel")) {
            seen.press("evo.lab.rules");
            CHECK(seen.sees("evo.lab.rule_panel"));
            CHECK_FALSE(application.statistics);
        }
        seen.press("evo.lab.play");
        CHECK_FALSE(seen.sees("evo.lab.rules"));
        CHECK_FALSE(seen.sees("evo.lab.rule_panel"));
    }
}

TEST_CASE("with the rules open nothing lies over anything else, everything keeps inside the window and has a "
          "card, on every world, with STATS open and closed and a creature chosen or not (#1203)") {
    constexpr std::string_view pieces[]{
        "evo.hud.help",       "evo.hud.stats",  "evo.lab.rules",      "evo.lab.play",
        "evo.lab.lab",        "evo.lab.see",    "evo.lab.rule_panel", "evo.lab.panel",
        "evo.hud.statistics", "evo.hud.rate",   "evo.hud.map",        "evo.hud.night_clock",
        "evo.line.child",     "evo.line.field", "evo.habitat.meadow", "evo.habitat.open_world"};
    for (const auto &screen : rule_screens)
        for (const auto configuration :
             {evo::Configuration::one_line, evo::Configuration::open_world, evo::Configuration::meadow}) {
            Window seen(configuration, screen);
            auto &application = seen.application();
            application.set_view(evo::View::lab);
            for (const bool statistics : {false, true})
                for (const bool chosen : {false, true}) {
                    CAPTURE(screen.viewport.x);
                    CAPTURE(evo::configuration_label(configuration));
                    CAPTURE(statistics);
                    CAPTURE(chosen);
                    application.rules_open = true;
                    application.statistics = statistics;
                    application.clear_selection();
                    if (chosen)
                        application.follow(application.world().creatures().front().id);
                    seen.frames();
                    CHECK(unexplained(*seen.session) == 0);
                    CHECK(seen.sees("evo.lab.rules"));
                    if (!statistics && !chosen) {
                        CHECK(seen.sees("evo.lab.rule_panel"));
                        CHECK(seen.sees("evo.lab.rule_reset"));
                        CHECK(seen.sees("evo.lab.rule_close"));
                        for (const auto rule : evo::live_rules)
                            CHECK(seen.sees(application.rule_counts(rule)
                                                ? rule_cards.at(static_cast<std::size_t>(rule))
                                                : "evo.lab.rule_hunters_none"));
                    }
                    const kinetra::ui::Rect whole{{}, screen.viewport};
                    for (std::size_t one = 0; one < std::size(pieces); ++one) {
                        const auto a = rect_of(*seen.session, pieces[one]);
                        if (!a)
                            continue;
                        CAPTURE(pieces[one]);
                        CHECK(inside(*a, whole));
                        for (std::size_t two = one + 1; two < std::size(pieces); ++two) {
                            const auto b = rect_of(*seen.session, pieces[two]);
                            const bool under_sheet = pieces[one] == "evo.hud.statistics" &&
                                                     pieces[two] == "evo.hud.map" && screen.viewport.y <= 600;
                            const bool on_sheet =
                                pieces[one] == "evo.hud.statistics" && pieces[two] == "evo.hud.rate";
                            if (!b || under_sheet || on_sheet)
                                continue;
                            CAPTURE(pieces[two]);
                            CHECK_FALSE(overlap(*a, *b));
                        }
                    }
                }
        }
}

TEST_CASE("PLAY shows no RULES and no rules, also after LAB opened them, by mouse and by finger, and a press "
          "where the button stood changes nothing (#1203)") {
    for (const auto &screen : rule_screens) {
        CAPTURE(screen.viewport.x);
        Window seen(evo::Configuration::one_line, screen);
        auto &application = seen.application();
        application.rules_open = true;
        seen.open_lab();
        const auto button = rect_of(*seen.session, "evo.lab.rules");
        REQUIRE(button.has_value());
        seen.press("evo.lab.play");
        CHECK_FALSE(seen.sees("evo.lab.rules"));
        CHECK_FALSE(seen.sees("evo.lab.rule_panel"));
        const auto open = application.rules_open;
        seen.press(button->center());
        CHECK(application.rules_open == open);
        CHECK_FALSE(application.statistics);
        CHECK_FALSE(application.lab());
        seen.input.tap(kinetra::Key::tab);
        seen.frames(1);
        seen.input.tap(kinetra::Key::e);
        seen.frames(1);
        CHECK_FALSE(evo::rules_changed(application));
    }
}

TEST_CASE(
    "an open debug menu over the rules takes the press and the wheel, and in explain mode a finger on a "
    "slider reads its card and changes nothing (#1203)") {
    for (const Screen screen : {Screen{{1280, 800}, false}, Screen{{1180, 820}, true}}) {
        CAPTURE(screen.viewport.x);
        Window seen(evo::Configuration::meadow, screen);
        auto &application = seen.application();
        seen.open_lab();
        const auto grip = rect_of(*seen.session, "evo.lab.rule_food");
        REQUIRE(grip.has_value());
        const auto end = grip->corner + Vec2{grip->size.x * 0.6f, grip->size.y / 2};
        application.debug = true;
        seen.input.tap(kinetra::Key::shift).tap(kinetra::Key::control);
        seen.frames();
        REQUIRE(rect_of(*seen.session, "evo.menu.panel")->contains(end));
        seen.press(end);
        CHECK(application.rule(evo::LiveRule::food) == 1);
        if (!seen.touch) {
            seen.input.move_to(end).scroll(-2);
            seen.frames();
            CHECK(application.rule(evo::LiveRule::food) == 1);
        }
    }
    RuleWindow phone(evo::Configuration::meadow, rule_screens[3]);
    phone.press("evo.hud.help");
    REQUIRE(phone.session->explaining());
    phone.down(phone.knob(evo::LiveRule::food, 0.9f));
    phone.frames(40);
    REQUIRE(phone.session->shown_card().has_value());
    CHECK(phone.session->shown_card()->id == "evo.lab.rule_food");
    phone.lift();
    CHECK(phone.application().rule(evo::LiveRule::food) == 1);
}

TEST_CASE("the large world's rows, clock, map, panel and hand keep clear of one another, and its water, "
          "fords, walls and gate have their cards") {
    const auto session = [] {
        std::mt19937 random(7);
        std::vector<evo::Founder> founders{{evo::Brain::random(random, 0.6f), 0}};
        return evo::create_session(7, std::move(founders), evo::regions_settings(),
                                   std::make_shared<kinetra_lab::GuideMemory>(),
                                   evo::stored_open_world_hunter());
    };
    constexpr Screen shown[]{
        {{390, 844}, true}, {{412, 915}, true}, {{1280, 800}, false}, {{1920, 1080}, false}};
    for (const auto &screen : shown)
        for (const bool lab : {false, true})
            for (const bool statistics : {false, true}) {
                Window seen(session(), screen);
                auto &application = seen.application();
                application.set_view(lab ? evo::View::lab : evo::View::play);
                application.statistics = statistics;
                application.follow(application.world().creatures().front().id);
                check_chrome(seen, screen);
                const auto clock = rect_of(*seen.session, "evo.hud.night_clock");
                const auto map = evo::map_layout(application, evo::theme(), screen.viewport);
                REQUIRE(clock.has_value());
                REQUIRE(map.has_value());
                CHECK_FALSE(overlap(*clock, map->bounds));
            }

    Window seen(session(), {{1280, 800}, false});
    seen.application().debug = seen.application().layers.terrain = true;
    const auto maze = evo::region_place(evo::Region::maze).start;
    const auto stands = [&seen](Vec2 at, std::string_view card) {
        seen.camera.position = at;
        seen.frames(1);
        CAPTURE(card);
        CHECK(unexplained(*seen.session) == 0);
        CHECK(shows(*seen.session, card, true));
    };
    const auto river = evo::region_river();
    stands(river.ford_center(evo::Ford::narrow), "evo.object.river");
    stands(river.ford_center(evo::Ford::narrow), "evo.object.narrow_ford");
    stands(river.ford_center(evo::Ford::wide), "evo.object.wide_ford");
    stands(maze, "evo.object.wall");
    CHECK_FALSE(shows(*seen.session, "evo.object.river", true));
    stands(evo::region_rift_gate().center(), "evo.object.rift_gate");
    stands(evo::region_rift_gate().max, "evo.object.wall");
}

namespace {
using evo::testing::told;

bool of_a_body(std::string_view card) {
    return std::ranges::find(evo::testing::deaths_told, card, &evo::testing::DeathTold::card) !=
           evo::testing::deaths_told.end();
}

bool of_the_floor(std::string_view card, const evo::World &world) {
    return card == evo::world_card(world.settings()) || card == "evo.object.square" ||
           card == "evo.layer.senses" || card == "evo.object.grass" || card.starts_with("evo.overlay.") ||
           card == "evo.camp.smoke" || card == "evo.camp.glow" || card == "evo.camp.ground" ||
           card == "evo.camp.shelter" || card == "evo.camp.field";
}

struct NamedPoint {
    Vec2 pixel;
    std::string card;
};

std::string card_at(const Window &seen, const kinetra::SceneCamera &eye, Vec2 pixel) {
    const auto *top = kinetra::ui::explained_at(seen.session->explained(), pixel, eye);
    return top ? top->card : std::string();
}

std::vector<NamedPoint> bodies_named_in_window(const Window &seen, kinetra::SceneView view, float every) {
    const kinetra::SceneCamera eye{seen.camera, view};
    const auto &all = seen.session->explained();
    kinetra::ui::ExplainRegistry bodies;
    for (const auto &entry : all.entries())
        if (entry.world && of_a_body(entry.card))
            bodies.add_world(all.core(entry), entry.radius, entry.card, entry.rise);
    std::vector<NamedPoint> named;
    for (float y = 0; y < seen.camera.viewport.y; y += every)
        for (float x = 0; x < seen.camera.viewport.x; x += every)
            if (kinetra::ui::explained_at(bodies, {x, y}, eye))
                if (const auto card = card_at(seen, eye, {x, y}); of_a_body(card))
                    named.push_back({{x, y}, card});
    return named;
}

void each_body_has_the_card_of_its_cause(evo::Configuration configuration) {
    for (const auto ground : {evo::GroundMode::off, evo::GroundMode::on}) {
        CAPTURE(evo::configuration_label(configuration));
        CAPTURE((ground == evo::GroundMode::on));
        auto settings = settings_of(configuration);
        settings.ground.mode = ground;
        auto begun =
            settings.founders == 1
                ? evo::World(settings, 4, evo::graduate_founders(evo::stored_schools()))
                : session_with(settings, std::make_shared<kinetra_lab::GuideMemory>())->application().world();
        for (int tick = 0; tick < 200 * 60 && begun.creatures().size() < 4; ++tick)
            begun.tick();
        REQUIRE(begun.creatures().size() >= 4);
        begun = evo::testing::with_last_days(begun, {{0, evo::Cause::starved}, {1, evo::Cause::aged}});
        for (const auto &[view_name, view] : kinetra_lab::testing::scene_views)
            for (const bool lab : {false, true}) {
                CAPTURE(view_name);
                CAPTURE(lab);
                const auto guide = std::make_shared<kinetra_lab::GuideMemory>();
                guide->view = view;
                Window lived(evo::create_session(evo::World(begun), guide), screens[0]);
                lived.application().time().set_paused(false);
                for (int frame = 0; frame < 60 && lived.application().bodies().size() < 2; ++frame)
                    lived.frames(1);
                lived.application().time().set_paused(true);
                REQUIRE(lived.application().bodies().size() >= 2);
                Window bare(evo::create_session(evo::World(lived.application().world()), guide), screens[0]);
                REQUIRE(bare.application().bodies().empty());
                const std::vector<evo::Carcass> bodies(lived.application().bodies().begin(),
                                                       lived.application().bodies().end());
                for (const auto &body : bodies) {
                    for (auto *seen : {&lived, &bare}) {
                        auto &application = seen->application();
                        application.set_view(lab ? evo::View::lab : evo::View::play);
                        for (const auto layer : evo::see_row_layers(application))
                            if (application.sees(layer) != lab)
                                application.toggle(layer);
                        application.clear_selection();
                        seen->camera.position = body.position;
                        seen->camera.pixels_per_unit = 60;
                        seen->frames();
                    }
                    CHECK(unexplained(*lived.session) == 0);
                    CHECK(shows(*lived.session, told(body.cause).card, true));
                    const kinetra::SceneCamera eye{bare.camera, view};
                    int named = 0;
                    std::set<std::string> hidden;
                    for (const auto &[pixel, card] : bodies_named_in_window(lived, view, 7)) {
                        named += card == told(body.cause).card;
                        if (const auto below = card_at(bare, eye, pixel); !of_the_floor(below, begun))
                            hidden.insert(below);
                    }
                    CHECK(named > 0);
                    CHECK(hidden == std::set<std::string>{});
                }
            }
    }
}
static_assert(evo::configurations.size() == 11);
}

TEST_CASE("in every view each body has the card of its cause, and it hides no card but the floor's: meadow "
          "(#637)") {
    each_body_has_the_card_of_its_cause(evo::Configuration::meadow);
}

TEST_CASE("in every view each body has the card of its cause, and it hides no card but the floor's: meadow "
          "with hunters "
          "(#637)") {
    each_body_has_the_card_of_its_cause(evo::Configuration::meadow_with_hunters);
}

TEST_CASE("in every view each body has the card of its cause, and it hides no card but the floor's: maze "
          "(#637)") {
    each_body_has_the_card_of_its_cause(evo::Configuration::maze);
}

TEST_CASE("in every view each body has the card of its cause, and it hides no card but the floor's: maze "
          "with hunters "
          "(#637)") {
    each_body_has_the_card_of_its_cause(evo::Configuration::maze_with_hunters);
}

TEST_CASE("in every view each body has the card of its cause, and it hides no card but the floor's: rift "
          "(#637)") {
    each_body_has_the_card_of_its_cause(evo::Configuration::rift);
}

TEST_CASE("in every view each body has the card of its cause, and it hides no card but the floor's: rift "
          "with tools "
          "(#637)") {
    each_body_has_the_card_of_its_cause(evo::Configuration::rift_with_tools);
}

TEST_CASE("in every view each body has the card of its cause, and it hides no card but the floor's: meadow "
          "with camps "
          "(#637)") {
    each_body_has_the_card_of_its_cause(evo::Configuration::meadow_with_camps);
}

TEST_CASE(
    "in every view each body has the card of its cause, and it hides no card but the floor's: open world "
    "(#637)") {
    each_body_has_the_card_of_its_cause(evo::Configuration::open_world);
}

TEST_CASE("in every view each body has the card of its cause, and it hides no card but the floor's: settlers "
          "(#637)") {
    each_body_has_the_card_of_its_cause(evo::Configuration::settlers);
}

TEST_CASE("in every view each body has the card of its cause, and it hides no card but the floor's: one line "
          "(#637)") {
    each_body_has_the_card_of_its_cause(evo::Configuration::one_line);
}

TEST_CASE("in every view each body has the card of its cause, and it hides no card but the floor's: river "
          "(#637)") {
    each_body_has_the_card_of_its_cause(evo::Configuration::river);
}

TEST_CASE(
    "a birth's ring and the line to its parent have cards in every view for as long as each is drawn, and "
    "with FAMILY on LAB's own line stands alone (#637)") {
    for (const auto &[view_name, view] : kinetra_lab::testing::scene_views) {
        CAPTURE(view_name);
        const auto guide = std::make_shared<kinetra_lab::GuideMemory>();
        guide->view = view;
        Window seen(evo::create_session(evo::testing::with_a_birth(), guide), screens[0]);
        auto &application = seen.application();
        CHECK_FALSE(shows(*seen.session, "evo.object.birth_ring", true));
        application.time().set_paused(false);
        for (int frame = 0; frame < 5 && application.world().creatures().size() < 2; ++frame)
            seen.frames(1);
        REQUIRE(application.world().creatures().size() == 2);
        for (int second = 0; second < 20; ++second) {
            CAPTURE(second);
            const auto age = application.world().creatures()[1].age;
            if (std::abs(age - evo::births_deaths_look::ring_seconds) > 0.1f)
                CHECK(shows(*seen.session, "evo.object.birth_ring", true) ==
                      (age < evo::births_deaths_look::ring_seconds));
            if (std::abs(age - 18) > 0.1f)
                CHECK(shows(*seen.session, "evo.object.parent_line", true) == (age < 18));
            CHECK(unexplained(*seen.session) == 0);
            if (second == 1) {
                application.set_view(evo::View::lab);
                if (!application.sees(evo::SeeLayer::family))
                    application.toggle(evo::SeeLayer::family);
                seen.frames(1);
                CHECK_FALSE(shows(*seen.session, "evo.object.parent_line", true));
                application.toggle(evo::SeeLayer::family);
                application.set_view(evo::View::play);
            }
            run(*seen.session, seen.input, seen.camera, 60);
        }
    }
}

TEST_CASE("grass stands only on ground richer than ordinary, denser with more, the same at each look, and "
          "never in a world without the ground (#637)") {
    auto settings = evo::testing::bare(1, 0);
    settings.half_extents = {40, 32};
    const evo::World plain(settings, 3, std::vector<evo::Founder>{{evo::testing::steady(0, 0), 0}});
    const std::vector<std::array<int, 2>> cell{{0, 0}};
    auto camera = window();
    camera.position = {4, 4};
    camera.pixels_per_unit = 30;
    const auto blades = [&](const evo::World &world, float zoom = 30) {
        camera.pixels_per_unit = zoom;
        const kinetra::SceneCamera eye{camera, {}};
        return evo::grass_blades(world, eye, evo::visible_floor(eye, 1));
    };
    CHECK(blades(plain).empty());
    CHECK(blades(evo::testing::with_richness(plain, cell, 1.4f, evo::GroundMode::watch)).empty());
    std::size_t before = 0;
    for (const float richness : {0.f, 0.5f, 1.f, 1.1f, 1.25f, 1.5f}) {
        CAPTURE(richness);
        const auto world = evo::testing::with_richness(plain, cell, richness);
        const auto stored = evo::testing::stored(world);
        const auto seen = blades(world), again = blades(world);
        CHECK((richness > 1 ? seen.size() > before : seen.empty()));
        CHECK(seen.size() <= std::size_t(evo::births_deaths_look::most_blades));
        REQUIRE(seen.size() == again.size());
        for (std::size_t blade = 0; blade < seen.size(); ++blade) {
            CHECK(seen[blade].from == again[blade].from);
            CHECK(seen[blade].to == again[blade].to);
            CHECK(kinetra::Aabb{{0, 0}, {8, 8}}.overlaps({seen[blade].from, seen[blade].from}));
        }
        CHECK(evo::testing::stored(world) == stored);
        CHECK(blades(world, 0.5f).empty());
        before = seen.size();
    }
}

TEST_CASE("in debug mode the census splits its deaths by cause: the three add up, keep inside the panel and "
          "clear of the words (#637)") {
    for (const float scale : {1.f, 1.5f}) {
        Window seen(evo::create_session(evo::testing::with_every_death(),
                                        std::make_shared<kinetra_lab::GuideMemory>()),
                    screens[0]);
        auto &application = seen.application();
        application.time().set_paused(false);
        run(*seen.session, seen.input, seen.camera, 20 * 60);
        const auto &tally = application.world().tally();
        REQUIRE(tally.caught > 0);
        const auto panel = evo::census_panel(application);
        CHECK(panel.ends_per_minute[0] > 0);
        CHECK(panel.ends_per_minute[1] > 0);
        CHECK(panel.ends_per_minute[2] > 0);
        CHECK(panel.ends_per_minute[0] + panel.ends_per_minute[1] + panel.ends_per_minute[2] ==
              doctest::Approx(panel.deaths_per_minute));
        const auto layout = evo::census_layout(panel, evo::theme(), scale, {12, 700});
        for (std::size_t end = 0; end < layout.ends.size(); ++end) {
            CHECK(inside(layout.ends[end], layout.bounds));
            CHECK_FALSE(overlap(layout.ends[end], layout.rates[1]));
            if (end > 0)
                CHECK_FALSE(overlap(layout.ends[end], layout.ends[end - 1]));
        }
    }
}

TEST_CASE("each cause of death has its own cards, end, color and mark, as written out here (#637)") {
    CHECK(evo::testing::deaths_told.size() == evo::census_ends.size());
    std::set<std::string_view> cards;
    for (std::size_t row = 0; row < evo::testing::deaths_told.size(); ++row) {
        const auto &death = evo::testing::deaths_told[row];
        CAPTURE(death.card);
        CHECK(evo::body_card(death.cause) == death.card);
        CHECK(evo::body_card(death.cause, true) == death.empty_card);
        CHECK(evo::life_end(death.cause) == death.end);
        const auto color = evo::life_mark_color(death.end);
        CHECK(color.r == death.color.r);
        CHECK(color.g == death.color.g);
        CHECK(color.b == death.color.b);
        CHECK(evo::census_ends[row] == death.end);
        CHECK(evo::births_deaths_look::cause_glyphs[row] == death.glyph);
        CHECK(evo::evo_cards().contains(death.card));
        CHECK(evo::evo_cards().contains(death.empty_card));
        cards.insert(death.card);
        cards.insert(death.empty_card);
    }
    CHECK(cards.size() == 2 * evo::testing::deaths_told.size());
}

TEST_CASE(
    "each of the census's three numbers counts the deaths of its own cause over the same minute (#637)") {
    using evo::Cause;
    evo::Application application(
        evo::testing::with_last_days(evo::testing::with_every_death(), {{0, Cause::starved},
                                                                        {1, Cause::aged},
                                                                        {2, Cause::starved},
                                                                        {3, Cause::aged},
                                                                        {4, Cause::starved},
                                                                        {5, Cause::starved}}));
    auto camera = window();
    std::vector<evo::Tally> each_second{application.world().tally()};
    for (int second = 1; second <= 75; ++second) {
        for (int tick = 0; tick < 60; ++tick)
            application.advance(1.0 / 60, {}, camera);
        REQUIRE(application.world().ticks() == std::uint64_t(second * 60));
        each_second.push_back(application.world().tally());
        const int minute = std::min(second, 60);
        const auto &now = each_second.back(), &then = each_second[std::size_t(second - minute)];
        const auto per_minute = [&](std::uint64_t evo::Tally::*cause) {
            return doctest::Approx(float(now.*cause - then.*cause) * 60 / float(minute));
        };
        CAPTURE(second);
        const auto shown = evo::census_panel(application).ends_per_minute;
        CHECK(shown[0] == per_minute(&evo::Tally::starved));
        CHECK(shown[1] == per_minute(&evo::Tally::aged));
        CHECK(shown[2] == per_minute(&evo::Tally::caught));
        if (second == 20) {
            CHECK(now.starved != now.aged);
            CHECK(now.starved != now.caught);
            CHECK(now.aged != now.caught);
            CHECK(now.caught > 0);
        }
    }
}

TEST_CASE("the chronicle names a birth and a death of a creature with a name, each with its card, and moves "
          "neither the flows nor the census (#637)") {
    for (const bool flowing : {false, true}) {
        CAPTURE(flowing);
        const auto begun = flowing ? flowing_open_world() : evo::testing::with_every_death();
        const auto show = [&](bool named) {
            auto seen =
                Window(evo::create_session(evo::testing::with_last_days(
                                               begun, {{0, evo::Cause::starved}, {1, evo::Cause::aged}}),
                                           std::make_shared<kinetra_lab::GuideMemory>()),
                       {{1920, 1080}, false});
            auto &application = seen.application();
            if (named) {
                application.follow(application.world().creatures()[0].id);
                application.rename_selected("Tom");
                application.clear_selection();
            }
            application.time().set_paused(false);
            run(*seen.session, seen.input, seen.camera, 6);
            application.time().set_paused(true);
            application.statistics = application.debug = true;
            seen.frames();
            return seen;
        };
        auto named = show(true), nameless = show(false);
        CHECK(shows(*named.session, "evo.chronicle.named_death"));
        CHECK_FALSE(shows(*nameless.session, "evo.chronicle.named_death"));
        CHECK_FALSE(shows(*nameless.session, "evo.chronicle.named_birth"));
        CHECK(unexplained(*named.session) == 0);
        const auto feed = evo::chronicle_feed(named.application(), kinetra::ui::Motion{});
        REQUIRE_FALSE(feed.empty());
        const auto line = std::ranges::find(feed, "evo.chronicle.named_death", &evo::FeedEntry::card);
        REQUIRE(line != feed.end());
        CHECK(line->teller == evo::written_name("Tom"));
        CHECK(line->words.find("starved") != std::string::npos);
        const auto with = sheet_of(named.application(), {1920, 1080}),
                   without = sheet_of(nameless.application(), {1920, 1080});
        REQUIRE(with.census.has_value());
        REQUIRE(without.census.has_value());
        CHECK(with.census->bounds.left() == without.census->bounds.left());
        CHECK(with.census->bounds.top() == without.census->bounds.top());
        CHECK(with.flows.has_value() == flowing);
        CHECK(without.flows.has_value() == flowing);
        CHECK(with.chronicle.has_value());
        if (with.chronicle && with.flows)
            CHECK_FALSE(overlap(with.chronicle->bounds, rect_from(with.flows->bounds)));
    }
}

TEST_CASE("a body lies there with its cause's mark for its whole minute, ever fainter, also when others have "
          "eaten it empty (#637)") {
    auto settings = evo::testing::calm(2, 2);
    settings.carcasses.on = true;
    const evo::World idle(settings, 3, std::vector<evo::Founder>{{evo::testing::steady(0, 0), 0}});
    const auto fallen = idle.creatures()[0].position;
    for (const bool eaten : {false, true}) {
        CAPTURE(eaten);
        auto dead = evo::testing::with_last_days(idle, {{0, evo::Cause::starved}});
        dead.tick();
        REQUIRE(dead.creatures().size() == 1);
        dead = evo::testing::with_energy(dead, 0, eaten ? 0.1f : settings.birth_energy + 1);
        evo::Application application(evo::testing::with_creature_at(dead, 0, fallen + Vec2{0.3f, 0}));
        auto camera = window();
        camera.position = fallen;
        camera.pixels_per_unit = 60;
        const kinetra::SceneCamera eye{camera, {}};
        float before = 1;
        for (int second = 0; second < 59; ++second) {
            CAPTURE(second);
            for (int tick = 0; tick < 60; ++tick)
                application.advance(1.0 / 60, {}, camera);
            REQUIRE(application.bodies().size() == 1);
            const auto bodies =
                evo::fallen_bodies(application, eye, {fallen - Vec2{5, 5}, fallen + Vec2{5, 5}});
            REQUIRE(bodies.size() == 1);
            CHECK(bodies[0].mark.has_value());
            CHECK(bodies[0].strength > 0);
            CHECK(bodies[0].strength <= before);
            before = bodies[0].strength;
        }
        CHECK(before < 1);
        CHECK((application.bodies()[0].left == 0) == eaten);
    }
}

TEST_CASE("each child is tied to its own parent, and to nobody once that parent is dead (#637)") {
    auto settings = evo::testing::calm(2, 4);
    const evo::World idle(settings, 3, std::vector<evo::Founder>{{evo::testing::steady(0, 0), 0}});
    const float enough = settings.breed_energy * 1.1f;
    auto world = evo::testing::with_energy(evo::testing::with_energy(idle, 0, enough), 1, enough);
    world.tick();
    REQUIRE(world.creatures().size() == 4);
    const kinetra::Aabb everywhere{{-1000, -1000}, {1000, 1000}};
    const evo::Application both(world);
    const auto tied = evo::young_children(both, everywhere);
    REQUIRE(tied.size() == 2);
    for (std::size_t child = 0; child < 2; ++child) {
        REQUIRE(tied[child].parents.size() == 1);
        CHECK(tied[child].parents[0].from == world.creatures()[child].position);
        REQUIRE(tied[child].ring.has_value());
        CHECK(*tied[child].ring > 0.95f);
    }
    CHECK(evo::young_children(both, {{900, 900}, {901, 901}}).empty());
    evo::Application followed(world);
    followed.set_view(evo::View::lab);
    followed.follow(world.creatures()[3].id);
    const auto shown = evo::young_children(followed, everywhere);
    REQUIRE(shown.size() == 2);
    for (std::size_t child = 0; child < 2; ++child) {
        CHECK_FALSE(tied[child].parents[0].linked);
        REQUIRE(shown[child].parents.size() == 1);
        CHECK(shown[child].parents[0].linked == (child == 1));
        CHECK(shown[child].parents[0].from == tied[child].parents[0].from);
    }
    auto orphaned = evo::testing::with_last_days(world, {{0, evo::Cause::aged}});
    orphaned.tick();
    REQUIRE(orphaned.creatures().size() == 3);
    const evo::Application one(orphaned);
    const auto left = evo::young_children(one, everywhere);
    REQUIRE(left.size() == 2);
    CHECK(left[0].parents.empty());
    CHECK(left[0].ring.has_value());
    REQUIRE(left[1].parents.size() == 1);
    CHECK(left[1].parents[0].from == orphaned.creatures()[0].position);
}

TEST_CASE(
    "the census's deaths by cause stand clear of the words on their row, also with many deaths (#637)") {
    const auto &theme = evo::theme();
    for (const float scale : {1.f, 1.5f, 2.f})
        for (const float deaths : {0.f, 9.f, 83.f, 122.f, 999.f}) {
            CAPTURE(scale);
            CAPTURE(deaths);
            evo::CensusPanel panel;
            panel.deaths_per_minute = deaths;
            panel.ends_per_minute = {deaths / 3, deaths / 3, deaths / 3};
            const auto layout = evo::census_layout(panel, theme, scale, {12, 700});
            const auto words = evo::census_rates_text(panel)[2];
            const float end =
                layout.rates[2].left() +
                (theme.metrics.padding + kinetra::ui::text_width(theme, kinetra::ui::TextRole::body, words)) *
                    scale;
            CHECK(end <= layout.ends[0].left());
        }
}

TEST_CASE("the chronicle's feed sorts named births and deaths between the world's own events, newest first, "
          "and keeps the last five (#637)") {
    evo::WorldSettings settings;
    settings.settling = true;
    evo::Application application(11, evo::graduate_founders(evo::stored_schools()), settings);
    auto camera = window();
    for (const auto &creature :
         std::vector(application.world().creatures().begin(), application.world().creatures().end())) {
        application.follow(creature.id);
        application.rename_selected("Tom");
    }
    application.clear_selection();
    const std::set<std::string_view> named{"evo.chronicle.named_birth", "evo.chronicle.named_death"};
    int named_above = 0, world_above = 0;
    for (int second = 0; second < 120; ++second) {
        CAPTURE(second);
        for (int tick = 0; tick < 60; ++tick)
            application.advance(1.0 / 60, {}, camera);
        std::vector<std::uint64_t> ticks;
        for (const auto &event : application.world().chronicle())
            ticks.push_back(event.tick);
        for (const auto &event : application.births_deaths().told())
            ticks.push_back(event.tick);
        std::ranges::sort(ticks, std::greater{});
        ticks.resize(std::min(ticks.size(), evo::feed_length));
        const auto feed = evo::chronicle_feed(application, kinetra::ui::Motion{});
        REQUIRE(feed.size() == ticks.size());
        for (std::size_t entry = 0; entry < feed.size(); ++entry)
            CHECK(feed[entry].seconds == doctest::Approx(double(ticks[entry]) / 60));
        for (std::size_t entry = 1; entry < feed.size(); ++entry) {
            const bool above = named.contains(feed[entry - 1].card), below = named.contains(feed[entry].card);
            named_above += above && !below;
            world_above += below && !above;
        }
    }
    REQUIRE(named_above > 0);
    REQUIRE(world_above > 0);
}

TEST_CASE("a body that others have eaten empty has a card that says so beside its cause, in every view, and "
          "one that still holds something keeps its own (#637)") {
    auto settings = evo::testing::calm(3, 3);
    settings.carcasses.on = true;
    const evo::World idle(settings, 3, std::vector<evo::Founder>{{evo::testing::steady(0, 0), 0}});
    const std::array<Vec2, 2> places{Vec2{-6, 0}, Vec2{6, 0}};
    auto world =
        evo::testing::with_creature_at(evo::testing::with_creature_at(idle, 0, places[0]), 1, places[1]);
    world = evo::testing::with_last_days(evo::testing::with_energy(world, 1, 0.1f),
                                         {{0, evo::Cause::starved}, {1, evo::Cause::aged}});
    world.tick();
    REQUIRE(world.creatures().size() == 1);
    for (const std::size_t eaten : {0u, 1u}) {
        const auto cause = eaten == 0 ? evo::Cause::starved : evo::Cause::aged;
        CAPTURE(told(cause).empty_card);
        const auto beside = evo::testing::with_energy(
            evo::testing::with_creature_at(world, 0, places[eaten] + Vec2{0.6f, 0}), 0, 0.1f);
        for (const auto &[view_name, view] : kinetra_lab::testing::scene_views) {
            CAPTURE(view_name);
            const auto guide = std::make_shared<kinetra_lab::GuideMemory>();
            guide->view = view;
            Window seen(evo::create_session(evo::World(beside), guide), screens[0]);
            seen.application().time().set_paused(false);
            run(*seen.session, seen.input, seen.camera, 10 * 60);
            seen.application().time().set_paused(true);
            REQUIRE(seen.application().bodies().size() == 2);
            for (std::size_t body = 0; body < places.size(); ++body) {
                const auto &lying = seen.application().bodies()[body];
                REQUIRE((lying.left == 0) == (body == eaten));
                seen.application().clear_selection();
                seen.camera.position = lying.position;
                seen.camera.pixels_per_unit = 60;
                seen.frames();
                CHECK(unexplained(*seen.session) == 0);
                const auto full = told(lying.cause).card, empty = told(lying.cause).empty_card;
                CHECK(shows(*seen.session, body == eaten ? empty : full, true));
                CHECK_FALSE(shows(*seen.session, body == eaten ? full : empty, true));
            }
        }
    }
}

namespace {
struct Pointed {
    Window seen;
    kinetra::SceneView view;
    Pointed(evo::World world, kinetra::SceneView by)
        : seen(evo::create_session(std::move(world),
                                   [&] {
                                       auto guide = std::make_shared<kinetra_lab::GuideMemory>();
                                       guide->view = by;
                                       return guide;
                                   }()),
               screens[0]),
          view(by) {}
    evo::Application &application() { return seen.application(); }
    void look_at(Vec2 place, float zoom) {
        application().clear_selection();
        seen.camera.position = place;
        seen.camera.pixels_per_unit = zoom;
        seen.frames();
    }
    kinetra::SceneCamera eye() const { return kinetra::SceneCamera{seen.camera, view}; }
    void live(int frames) {
        application().time().set_paused(false);
        seen.frames(frames);
        application().time().set_paused(true);
    }
    std::string card_on_floor(Vec2 place) const {
        const auto pixel = eye().screen(kinetra::at_height(place, 0));
        REQUIRE(pixel.has_value());
        return card_at(seen, eye(), *pixel);
    }
};

evo::World by_the_river(evo::Habitat habitat, int grazers, int most) {
    auto settings = habitat == evo::Habitat::regions ? evo::regions_settings(evo::Region::river)
                                                     : evo::testing::calm(grazers, most);
    settings.habitat = habitat;
    settings.founders = grazers;
    settings.population_limit = most;
    settings.food_at_start = 0;
    settings.food_per_second = 0;
    settings.rest_cost = 1e-4f;
    settings.speed_cost = settings.call_cost = 0;
    settings.night.on = false;
    if (habitat == evo::Habitat::river)
        settings.half_extents = {40, 32};
    return {settings, 3, std::vector<evo::Founder>{{evo::testing::steady(0, 0), 0}}};
}
evo::River river_in(const evo::World &world) {
    REQUIRE(world.river() != nullptr);
    return *world.river();
}
constexpr std::array river_worlds{evo::Habitat::river, evo::Habitat::regions};
}

TEST_CASE(
    "a body in a ford, and a mark that reaches over the river's edge, have the card of the body's cause "
    "in every view (#637)") {
    for (const auto habitat : river_worlds)
        for (const auto &[view_name, view] : kinetra_lab::testing::scene_views) {
            CAPTURE((habitat == evo::Habitat::regions));
            CAPTURE(view_name);
            auto world = by_the_river(habitat, 4, 4);
            const auto river = river_in(world);
            const auto wide = std::size_t(evo::Ford::wide);
            const float middle = river.ford_center(evo::Ford::wide).x;
            const std::array places{river.ford_center(evo::Ford::narrow),
                                    Vec2{middle, river.ford_high[wide] - 0.6f},
                                    Vec2{middle, river.ford_low[wide] + 0.6f},
                                    river.ford_beyond(evo::Ford::wide, true) + Vec2{4, 0}};
            for (std::size_t grazer = 0; grazer < places.size(); ++grazer)
                world = evo::testing::with_creature_at(world, grazer, places[grazer]);
            world = evo::testing::with_last_days(
                world, {{0, evo::Cause::starved}, {1, evo::Cause::aged}, {2, evo::Cause::starved}});
            Pointed pointed(std::move(world), view);
            pointed.live(1);
            REQUIRE(pointed.application().bodies().size() == 3);
            int marks = 0, over_water = 0;
            for (std::size_t body = 0; body < 3; ++body) {
                CAPTURE(body);
                const auto lying = pointed.application().bodies()[body];
                REQUIRE(river.ford_at(lying.position).has_value());
                pointed.look_at(lying.position, 60);
                CHECK(pointed.card_on_floor(lying.position) == told(lying.cause).card);
                for (const auto &fallen : evo::fallen_bodies(pointed.application(), pointed.eye(),
                                                             evo::visible_floor(pointed.eye(), 0))) {
                    if (fallen.carcass.id != lying.id)
                        continue;
                    REQUIRE(fallen.mark.has_value());
                    CHECK(pointed.card_on_floor(fallen.mark->center) == told(lying.cause).card);
                    ++marks;
                    over_water += !river.ford_at(fallen.mark->center);
                }
            }
            CHECK(marks == 3);
            CHECK(over_water >= 1);
        }
}

TEST_CASE("a birth's ring and the line to the parent have their cards in a ford too, in every view (#637)") {
    for (const auto habitat : river_worlds)
        for (const auto &[view_name, view] : kinetra_lab::testing::scene_views) {
            CAPTURE((habitat == evo::Habitat::regions));
            CAPTURE(view_name);
            auto world = by_the_river(habitat, 1, 2);
            const auto river = river_in(world);
            world = evo::testing::with_energy(world, 0, world.settings().breed_energy * 1.1f);
            world.tick();
            REQUIRE(world.creatures().size() == 2);
            const Vec2 child{river.far_x - 0.3f, river.ford_center(evo::Ford::wide).y};
            world = evo::testing::with_creature_at(world, 0, child - Vec2{6, 0});
            world = evo::testing::with_creature_at(world, 1, child);
            Pointed pointed(std::move(world), view);
            pointed.look_at(child, 60);
            const Vec2 on_the_ring = child + Vec2{0, evo::births_deaths_look::ring_radius},
                       on_the_line = child - Vec2{1.4f, 0};
            REQUIRE(river.ford_at(on_the_ring).has_value());
            REQUIRE(river.ford_at(on_the_line).has_value());
            CHECK(pointed.card_on_floor(on_the_ring) == "evo.object.birth_ring");
            CHECK(pointed.card_on_floor(on_the_line) == "evo.object.parent_line");
        }
}

TEST_CASE("a camp's floor on rich ground has the camp's card in every view, and the grass around it its own "
          "(#637)") {
    std::vector<std::array<int, 2>> cells;
    for (int column = -2; column < 2; ++column)
        for (int row = -2; row < 2; ++row)
            cells.push_back({column, row});
    const auto world = evo::testing::with_richness(evo::testing::industry(), cells, 1.5f);
    REQUIRE_FALSE(world.camps().empty());
    const auto &camp = world.camps()[0];
    const auto &rules = world.settings();
    REQUIRE(camp.field.has_value());
    const auto center = camp.center;
    const auto on_its_floor = [&](Vec2 point) {
        return kinetra::distance(point, center) < rules.camp_radius ||
               kinetra::distance(point, camp.field->center) < rules.field_radius ||
               std::ranges::any_of(
                   std::span(camp.huts).first(camp.hut_count),
                   [&](Vec2 hut) { return kinetra::distance(point, hut) < rules.hut_shelter; });
    };
    for (const auto &[view_name, view] : kinetra_lab::testing::scene_views) {
        CAPTURE(view_name);
        Pointed pointed(evo::World(world), view);
        pointed.look_at(center, 40);
        int on_the_floor = 0, of_the_camp = 0, grass = 0;
        for (const auto &blade :
             evo::grass_blades(world, pointed.eye(), evo::visible_floor(pointed.eye(), 0))) {
            const auto middle = (blade.from + blade.to) / 2;
            const auto pixel = pointed.eye().screen(kinetra::at_height(middle, 0));
            if (!pixel || pixel->x < 0 || pixel->y < 0 || pixel->x >= pointed.seen.camera.viewport.x ||
                pixel->y >= pointed.seen.camera.viewport.y)
                continue;
            const auto card = pointed.card_on_floor(middle);
            grass += card == "evo.object.grass";
            if (!on_its_floor(middle))
                continue;
            ++on_the_floor;
            of_the_camp += card.starts_with("evo.camp.");
            CHECK(card != "evo.object.grass");
        }
        CHECK(on_the_floor > 5);
        CHECK(of_the_camp > 0);
        CHECK(grass > 5);
    }
}
