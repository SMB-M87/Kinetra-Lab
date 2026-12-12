// Window-free tests of the bundled launcher's registrations (launcher/include/applications.h)
// through kinetra::LaunchMenu: names and order, each lab's look, Demo's LEARN and PLAY, Dotio's difficulties
// and default, Evo's pages of habitats and schools, hover and keyboard selection, and picking at resized
// viewports, and a restart over one data folder. Only Demo's and Dotio's sessions are created; Evo's, whose
// founders go to school first, start in runtime_tests.cpp.
#include "demo/presentation/scene_file.h"
#include "demo/presentation/session.h"
#include "demo/presentation/theme.h"
#include "demo/world/scene_layout.h"
#include "dotio/presentation/balance_file.h"
#include "dotio/presentation/session.h"
#include "dotio/presentation/settings_file.h"
#include "dotio/presentation/theme.h"
#include "evo/configuration.h"
#include "evo/presentation/theme.h"
#include "i4sim/presentation/theme.h"
#include "kinetra_lab/scene_file.h"
#include "kinetra_lab/storage.h"
#include "launcher/alone.h"
#include "launcher/applications.h"
#include "launcher/my_data.h"
#include "launcher/notice.h"

#include <kinetra/view/color_vision.h>
#include <kinetra/view/synthetic_input.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <filesystem>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace {
using launcher::EvoPage;
using launcher::Variant;

kinetra::LaunchMenu lab_menu(std::size_t dotio_difficulty = dotio::default_difficulty) {
    std::vector<kinetra::LaunchChoice> choices;
    for (const auto &registration : launcher::applications({0, 42, dotio_difficulty}))
        choices.push_back(registration.choice);
    return kinetra::LaunchMenu(choices);
}
/// A click at `point` from `input`: the pointer moves there and the button goes down and up.
kinetra::Input click_at(kinetra::SyntheticInput &input, kinetra::Vec2 point) {
    return input.move_to(point).click().next_frame();
}
constexpr std::size_t dotio_row = static_cast<std::size_t>(Variant::dotio);
constexpr std::size_t demo_row = static_cast<std::size_t>(Variant::demo);
constexpr std::size_t evo_row = static_cast<std::size_t>(Variant::evo);
bool same(kinetra::Color first, kinetra::Color second) {
    return first.r == second.r && first.g == second.g && first.b == second.b && first.a == second.a;
}
} // namespace

TEST_CASE("the registrations follow the variant order") {
    const auto registrations = launcher::applications({0, 42, dotio::default_difficulty});
    REQUIRE(registrations.size() == 5);
    CHECK(registrations[std::size_t(Variant::demo)].choice.name == "DEMO");
    CHECK(registrations[std::size_t(Variant::dotio)].choice.name == "DOTIO");
    CHECK(registrations[std::size_t(Variant::i4sim)].choice.name == "I4SIM");
    CHECK(registrations[std::size_t(Variant::evo)].choice.name == "EVO");
    // After the labs, the row of what the launcher keeps, in the launcher's own look.
    CHECK(registrations[4].choice.name == launcher::my_data_name);
    CHECK_FALSE(registrations[4].theme);
}

TEST_CASE("every lab registers its own look, Calm with an accent of its own") {
    namespace ui = kinetra::ui;
    const std::array<ui::Theme, 4> looks{demo::theme(), dotio::theme(), i4sim::theme(), evo::theme()};
    const auto registrations = launcher::applications({0, 42, dotio::default_difficulty});
    REQUIRE(registrations.size() == looks.size() + 1);
    std::array<kinetra::Color, 4> accents{};
    for (std::size_t lab = 0; lab < looks.size(); ++lab) {
        CAPTURE(registrations[lab].choice.name);
        REQUIRE(registrations[lab].theme);
        CHECK_MESSAGE(same(registrations[lab].theme->colors.accent, looks[lab].colors.accent),
                      "the launcher starts the lab in another look than its own");
        // Calm stays the base: the surface, the text and the legend's colors are Calm's.
        CHECK(same(looks[lab].colors.surface, ui::default_theme().colors.surface));
        CHECK(same(looks[lab].colors.text, ui::default_theme().colors.text));
        for (std::size_t category = 0; category < looks[lab].colors.categories.size(); ++category)
            CHECK(same(looks[lab].colors.categories[category],
                       ui::default_theme().colors.categories[category]));
        accents[lab] = looks[lab].colors.accent;
    }
    CHECK_MESSAGE(!kinetra::find_clash(accents), "two labs' accents merge for a color vision");
    // The extras the user picked on 2026-12-11: Dotio's pixel font, i4sim tight.
    CHECK(demo::theme().font == ui::FontStyle::ui);
    CHECK(dotio::theme().font == ui::FontStyle::pixel);
    CHECK(i4sim::theme().metrics.corner_radius == 0);
    CHECK(i4sim::theme().metrics.row_height < ui::default_theme().metrics.row_height);
}

TEST_CASE("a lab started alone keeps its look") {
    const auto registrations = launcher::alone(Variant::dotio, {0, 42, dotio::default_difficulty},
                                               dotio::create_session(42, dotio::default_difficulty));
    REQUIRE(registrations.size() == 1);
    REQUIRE(registrations[0].theme);
    CHECK(registrations[0].theme->font == kinetra::ui::FontStyle::pixel);
}

TEST_CASE("every bundled application has its own still and description") {
    auto registrations = launcher::applications({0, 42, dotio::default_difficulty});
    // MY DATA describes itself in words only.
    CHECK_FALSE(registrations.back().choice.description.empty());
    CHECK_FALSE(registrations.back().choice.preview);
    registrations.pop_back();
    for (const auto &registration : registrations) {
        const auto &choice = registration.choice;
        CAPTURE(choice.name);
        CHECK_FALSE(choice.description.empty());
        REQUIRE(choice.preview);
        CHECK(choice.preview->width() == 480);
        CHECK(choice.preview->height() == 270);
    }
    for (std::size_t first = 0; first < registrations.size(); ++first)
        for (std::size_t second = first + 1; second < registrations.size(); ++second)
            CHECK_MESSAGE(registrations[first].choice.preview != registrations[second].choice.preview,
                          registrations[first].choice.name << " and " << registrations[second].choice.name
                                                           << " show the same still");
}

TEST_CASE("dotio offers its difficulties with the configured default") {
    const auto registrations = launcher::applications({0, 42, 2});
    const auto &dotio_choice = registrations[dotio_row].choice;
    // The difficulties, then SAVE AS FILE of each (#502); the run's memory store holds no scene.
    CHECK(dotio_choice.configurations == std::vector<std::string>{"EASY", "MEDIUM", "HARD",
                                                                  "SAVE AS FILE EASY", "SAVE AS FILE MEDIUM",
                                                                  "SAVE AS FILE HARD"});
    CHECK(dotio_choice.default_configuration == 2);
    CHECK(launcher::selection(Variant::dotio, {0, 42, 2}).configuration == 2);
    CHECK(launcher::selection(Variant::demo, {0, 42, 2}).configuration == 0);
}

TEST_CASE("Evo offers its habitats in order and starts with the meadow") {
    using launcher::EvoHabitat;
    const launcher::Options options{0, 42, dotio::default_difficulty};
    const auto registrations = launcher::applications(options);
    const auto &choice = registrations[evo_row].choice;
    REQUIRE(choice.configurations == std::vector<std::string>{"MEADOW", "MEADOW WITH HUNTERS", "MAZE",
                                                              "MAZE WITH HUNTERS", "RIFT", "RIFT WITH TOOLS",
                                                              "MEADOW WITH CAMPS", "OPEN WORLD", "SETTLERS"});
    CHECK(choice.configurations[std::size_t(EvoHabitat::meadow)] == "MEADOW");
    CHECK(choice.configurations[std::size_t(EvoHabitat::meadow_with_hunters)] == "MEADOW WITH HUNTERS");
    CHECK(choice.configurations[std::size_t(EvoHabitat::maze)] == "MAZE");
    CHECK(choice.configurations[std::size_t(EvoHabitat::maze_with_hunters)] == "MAZE WITH HUNTERS");
    CHECK(choice.configurations[std::size_t(EvoHabitat::rift)] == "RIFT");
    CHECK(choice.configurations[std::size_t(EvoHabitat::rift_with_tools)] == "RIFT WITH TOOLS");
    CHECK(choice.configurations[std::size_t(EvoHabitat::meadow_with_camps)] == "MEADOW WITH CAMPS");
    CHECK(choice.configurations[std::size_t(EvoHabitat::open_world)] == "OPEN WORLD");
    CHECK(choice.configurations[std::size_t(EvoHabitat::settlers)] == "SETTLERS");
    CHECK(choice.default_configuration == std::size_t(EvoHabitat::meadow));
    const auto selection = launcher::selection(Variant::evo, options);
    CHECK(selection.application == evo_row);
    CHECK(selection.configuration == std::size_t(EvoHabitat::meadow));
}

TEST_CASE("Evo's page opens LEARN with its schools and PLAY with its worlds") {
    const kinetra::Vec2 viewport{1280, 800};
    auto menu = lab_menu();
    menu.show_configurations({evo_row, std::size_t(launcher::EvoHabitat::open_world)});
    REQUIRE(menu.depth() == 2);
    CHECK(menu.page_title() == "PLAY");
    REQUIRE(menu.row_count() == launcher::evo_habitat_count);
    CHECK(menu.row_name(menu.selected()) == "OPEN WORLD");

    INFO("PLAY has the open world and the camps first, MEADOW WITH CAMPS on the first page");
    for (std::size_t row = 0; row < launcher::evo_play_rows.size(); ++row)
        CHECK(launcher::evo_play_row(launcher::evo_play_rows[row]) == row);
    CHECK(menu.row_name(0) == "OPEN WORLD");
    CHECK(menu.row_name(1) == "SETTLERS");
    CHECK(menu.row_name(2) == "MEADOW WITH CAMPS");
    CHECK(launcher::evo_play_row(launcher::EvoHabitat::meadow_with_camps) < kinetra::MenuLayout::page_size);
    menu.show_configurations({evo_row, std::size_t(launcher::EvoHabitat::maze_with_hunters)});
    CHECK(menu.row_name(menu.selected()) == "MAZE WITH HUNTERS");

    INFO("the configuration page has LEARN and PLAY");
    kinetra::SyntheticInput keys;
    menu.update(keys.tap(kinetra::Key::m).next_frame(), viewport);
    REQUIRE(menu.depth() == 1);
    REQUIRE(menu.row_count() == launcher::evo_page_rows);
    CHECK(menu.row_name(std::size_t(EvoPage::learn)) == "LEARN");
    CHECK(menu.row_name(std::size_t(EvoPage::play)) == "PLAY");

    INFO("LEARN shows a report beside its rows and starts nothing");
    menu.update(keys.tap(kinetra::Key::up).next_frame(), viewport);
    CHECK_FALSE(menu.update(keys.tap(kinetra::Key::enter).next_frame(), viewport));
    REQUIRE(menu.page_title() == "LEARN");
    CHECK(menu.row_count() == launcher::evo_school_rows);
    CHECK(menu.layout(viewport).preview_origin);
    for (std::size_t school = 0; school < launcher::evo_school_rows; ++school) {
        CAPTURE(menu.row_name(menu.selected()));
        CHECK_FALSE(menu.row_text(menu.selected()).empty());
        CHECK_FALSE(menu.update(keys.tap(kinetra::Key::enter).next_frame(), viewport));
        CHECK(menu.depth() == 2);
        menu.update(keys.tap(kinetra::Key::down).next_frame(), viewport);
    }
}

TEST_CASE("each of Evo's worlds shows its explain card on its row, and the settlers the film's run") {
    const auto registrations = launcher::applications({0, 42, dotio::default_difficulty});
    const auto &sections = registrations[evo_row].choice.sections;
    REQUIRE(sections.size() == launcher::evo_page_rows);
    const auto &play = sections[std::size_t(EvoPage::play)].entries;
    REQUIRE(play.size() == launcher::evo_habitat_count);
    for (std::size_t row = 0; row < play.size(); ++row) {
        const auto habitat = launcher::evo_play_rows[row];
        CAPTURE(row);
        REQUIRE(play[row].configuration == std::size_t(habitat));
        const auto card = evo::configuration_explain_card(static_cast<evo::Configuration>(habitat));
        CHECK(play[row].text.find(card.what) != std::string::npos);
        CHECK(play[row].text.find(card.try_this) != std::string::npos);
    }
    const auto &settlers = play[launcher::evo_play_row(launcher::EvoHabitat::settlers)].text;
    CHECK(settlers.find("Seed 1") != std::string::npos);
    CHECK(settlers.find("first fire") != std::string::npos);
}

TEST_CASE("every row of Demo's, Dotio's and Evo's pages says in a line where it leads") {
    const auto registrations = launcher::applications({0, 42, dotio::default_difficulty});
    const auto has_text = [](const kinetra::LaunchEntry &entry, const auto &self) -> void {
        CAPTURE(entry.name);
        CHECK_FALSE(entry.text.empty());
        for (const auto &row : entry.entries)
            self(row, self);
    };
    for (const auto app : {demo_row, evo_row})
        for (const auto &section : registrations[app].choice.sections) {
            CAPTURE(kinetra::section_name(section.kind));
            CHECK_FALSE(section.text.empty());
            for (const auto &row : section.entries)
                has_text(row, has_text);
        }
    const auto &dotio_rows = registrations[dotio_row].choice.entries;
    REQUIRE(dotio_rows.size() == launcher::dotio_page_rows);
    for (std::size_t row = 0; row < dotio_rows.size(); ++row) {
        if (row < dotio::difficulty_names().size())
            CHECK(dotio_rows[row].configuration == row);
        has_text(dotio_rows[row], has_text);
    }
    CHECK(dotio_rows[dotio_rows.size() - 2].name == launcher::my_scenes_row);
    CHECK(dotio_rows.back().name == launcher::save_as_file_row);
    CHECK_MESSAGE(dotio_rows[0].text != dotio_rows[2].text, "EASY and HARD say the same");
}

TEST_CASE("difficulty names parse and unknown names are rejected") {
    CHECK(dotio::difficulty_index("easy") == 0);
    CHECK(dotio::difficulty_index("medium") == dotio::default_difficulty);
    CHECK(dotio::difficulty_index("hard") == 2);
    CHECK_THROWS_AS(dotio::difficulty_index("impossible"), std::invalid_argument);
}

TEST_CASE("Demo offers its twelve scenarios and starts the selected scene") {
    const launcher::Options options{0, 42, 0, 2};
    const auto registrations = launcher::applications(options);
    const auto &registration = registrations[demo_row];
    const auto builtins = demo::scenario_labels().size();
    REQUIRE(registration.choice.configurations.size() > builtins);
    CHECK(std::vector<std::string>(registration.choice.configurations.begin(),
                                   registration.choice.configurations.begin() +
                                       static_cast<std::ptrdiff_t>(builtins)) ==
          std::vector<std::string>{"TERRAIN", "GRAVITY", "MAZE", "DOORWAY", "CORRIDOR", "CROSSING", "CIRCLE",
                                   "BOTTLENECK", "CHAOS", "FLEET", "SWARM", "RALLY"});
    CHECK(registration.choice.default_configuration == 2);
    const auto selection = launcher::selection(Variant::demo, options);
    CHECK(selection.configuration == 2);
    kinetra::Camera2D camera;
    for (std::size_t index = 0; index < builtins; ++index) {
        auto session = registration.create(camera, index);
        kinetra::SyntheticInput input;
        session->advance(0, input.next_frame(), camera);
        const auto name = registration.choice.configurations[index];
        CHECK(session->title() == (index == 0 ? "Demo" : "Demo - " + name));
    }
    CHECK(demo::parse_scenario("terrain") == demo::Scenario::terrain);
    CHECK(demo::parse_scenario("doorway") == demo::Scenario::doorway);
    CHECK_THROWS_AS(demo::parse_scenario("impossible"), std::invalid_argument);
}

TEST_CASE("Demo's page has LEARN with the scenes and PLAY with Terrain") {
    const auto registrations = launcher::applications({0, 42, 0, 0});
    const auto &choice = registrations[demo_row].choice;
    REQUIRE(choice.sections.size() == launcher::demo_page_rows);
    CHECK(choice.sections[0].kind == kinetra::LaunchSectionKind::learn);
    CHECK(choice.sections[1].kind == kinetra::LaunchSectionKind::play);
    CHECK(choice.sections[2].kind == kinetra::LaunchSectionKind::build);

    const kinetra::Vec2 viewport{1280, 800};
    auto menu = lab_menu();
    kinetra::SyntheticInput keys;
    const auto press = [&](kinetra::Key key) { return menu.update(keys.tap(key).next_frame(), viewport); };
    menu.show_configurations({demo_row, 0});
    REQUIRE(menu.depth() == 2);
    CHECK(menu.page_title() == "PLAY");
    REQUIRE(menu.row_count() == 1);
    CHECK(menu.row_name(0) == "TERRAIN");
    const auto terrain = press(kinetra::Key::enter);
    REQUIRE(terrain);
    CHECK((terrain->application == demo_row && terrain->configuration == 0));

    menu.show_configurations({demo_row, 2});
    REQUIRE(menu.page_title() == "LEARN");
    std::vector<std::string> scenes;
    for (std::size_t row = 0; row < menu.row_count(); ++row)
        scenes.emplace_back(menu.row_name(row));
    CHECK(scenes == std::vector<std::string>{"GRAVITY", "MAZE", "DOORWAY", "CORRIDOR", "CROSSING", "CIRCLE",
                                             "BOTTLENECK", "CHAOS", "FLEET", "SWARM", "RALLY"});
    CHECK(menu.row_name(menu.selected()) == "MAZE");
    CHECK_FALSE(press(kinetra::Key::m));
    REQUIRE(menu.depth() == 1);
    CHECK((menu.row_count() == launcher::demo_page_rows && menu.row_name(0) == "LEARN" &&
           menu.row_name(1) == "PLAY"));

    // demo_scene_row() names the rows the menu shows, for the capture tool's clips and tour.
    const auto terrain_row = launcher::demo_scene_row(0);
    CHECK((terrain_row.section == launcher::DemoPage::play && terrain_row.row == 0 && terrain_row.rows == 1));
    const auto rally = launcher::demo_scene_row(scenes.size());
    CHECK((rally.section == launcher::DemoPage::learn && rally.row == scenes.size() - 1 &&
           rally.rows == scenes.size()));
    CHECK_THROWS_AS(launcher::demo_scene_row(scenes.size() + 1), std::out_of_range);
}

TEST_CASE("hover preselects and keyboard selection survives a resting pointer") {
    auto menu = lab_menu();
    const kinetra::Vec2 viewport{1280, 800};
    kinetra::SyntheticInput input;
    input.move_to(menu.layout(viewport).row_center(dotio_row));
    CHECK_MESSAGE(
        (!menu.update(input.next_frame(), viewport) && menu.selected() == dotio_row && !menu.configuring()),
        "hover must preselect Dotio without launching");
    CHECK_MESSAGE((!menu.update(input.tap(kinetra::Key::up).next_frame(), viewport) && menu.selected() == 0),
                  "keyboard navigation must override a resting pointer");
    CHECK_MESSAGE((!menu.update(input.next_frame(), viewport) && menu.selected() == 0),
                  "a resting pointer must preserve the keyboard selection");
    menu.update(input.move_to(menu.layout(viewport).row_center(0)).next_frame(), viewport);
    CHECK_MESSAGE(
        (!menu.update(input.move_to(menu.layout(viewport).row_center(dotio_row)).next_frame(), viewport) &&
         menu.selected() == dotio_row),
        "moving back over Dotio must restore the hover selection");
}

TEST_CASE("dotio opens its difficulty screen at the default and confirms a choice") {
    auto menu = lab_menu();
    const kinetra::Vec2 viewport{1280, 800};
    kinetra::SyntheticInput input;
    menu.update(input.tap(kinetra::Key::down).next_frame(), viewport);
    REQUIRE(menu.selected() == dotio_row);
    CHECK(!menu.update(input.tap(kinetra::Key::enter).next_frame(), viewport));
    CHECK_MESSAGE((menu.configuring() && menu.configuration() == dotio::default_difficulty),
                  "Dotio did not open its Medium-default difficulty screen");
    menu.update(input.tap(kinetra::Key::down).next_frame(), viewport);
    CHECK(menu.configuration() == 2);
    const auto confirmed = menu.update(input.tap(kinetra::Key::enter).next_frame(), viewport);
    REQUIRE(confirmed);
    CHECK(confirmed->application == dotio_row);
    CHECK(confirmed->configuration == 2);
    CHECK_FALSE(menu.configuring());
}

TEST_CASE("cancel leaves the difficulty screen") {
    auto menu = lab_menu();
    const kinetra::Vec2 viewport{1280, 800};
    kinetra::SyntheticInput input;
    menu.update(input.tap(kinetra::Key::down).next_frame(), viewport);
    menu.update(input.tap(kinetra::Key::enter).next_frame(), viewport);
    REQUIRE(menu.configuring());
    CHECK(!menu.update(input.tap(kinetra::Key::m).next_frame(), viewport));
    CHECK_FALSE(menu.configuring());
}

TEST_CASE("picking works at resized viewports") {
    for (const auto viewport : {kinetra::Vec2{1280, 800}, kinetra::Vec2{200, 150}, kinetra::Vec2{360, 620}}) {
        CAPTURE(viewport.x);
        for (std::size_t scenario = 0; scenario < demo::scenario_labels().size(); ++scenario) {
            CAPTURE(scenario);
            auto menu = lab_menu();
            kinetra::SyntheticInput input;
            CHECK((!menu.update(click_at(input, menu.layout(viewport).row_center(demo_row)), viewport) &&
                   menu.configuring()));
            // Terrain is PLAY's one row; the other scenes are LEARN's rows, on pages that NEXT turns.
            const bool terrain = demo::scenario_at(scenario) == demo::Scenario::terrain;
            CHECK_FALSE(
                menu.update(click_at(input, menu.layout(viewport).row_center(terrain ? 1 : 0)), viewport));
            REQUIRE(menu.depth() == 2);
            const auto row = terrain ? 0 : scenario - 1;
            const auto page_size = kinetra::MenuLayout::page_size;
            if (row >= page_size)
                CHECK_FALSE(menu.update(click_at(input, menu.layout(viewport).footer_center(
                                                            *menu.footer_x(kinetra::FooterButton::next))),
                                        viewport));
            const auto picked =
                menu.update(click_at(input, menu.layout(viewport).row_center(row % page_size)), viewport);
            CHECK((picked && picked->application == demo_row && picked->configuration == scenario));
        }
        {
            auto menu = lab_menu();
            kinetra::SyntheticInput input;
            const auto picked = menu.update(
                click_at(input, menu.layout(viewport).row_center(std::size_t(Variant::i4sim))), viewport);
            CHECK((picked && picked->application == std::size_t(Variant::i4sim)));
        }
        for (std::size_t habitat = 0; habitat < launcher::evo_habitat_count; ++habitat) {
            CAPTURE(habitat);
            auto menu = lab_menu();
            kinetra::SyntheticInput input;
            CHECK_MESSAGE(
                (!menu.update(click_at(input, menu.layout(viewport).row_center(evo_row)), viewport) &&
                 menu.configuring()),
                "a click on Evo skipped its configuration page");
            // Every world is a row of PLAY, in evo_play_rows' order.
            CHECK_MESSAGE(
                (!menu.update(click_at(input, menu.layout(viewport).row_center(std::size_t(EvoPage::play))),
                              viewport) &&
                 menu.depth() == 2),
                "PLAY did not open its page");
            const auto row = launcher::evo_play_row(static_cast<launcher::EvoHabitat>(habitat));
            // NEXT goes to the remaining habitats.
            const auto page_size = kinetra::MenuLayout::page_size;
            if (row >= page_size)
                CHECK_FALSE(menu.update(click_at(input, menu.layout(viewport).footer_center(
                                                            *menu.footer_x(kinetra::FooterButton::next))),
                                        viewport));
            const auto picked =
                menu.update(click_at(input, menu.layout(viewport).row_center(row % page_size)), viewport);
            CHECK_MESSAGE((picked && picked->application == evo_row && picked->configuration == habitat),
                          "resized habitat picking missed");
        }
        for (std::size_t difficulty = 0; difficulty < 3; ++difficulty) {
            CAPTURE(difficulty);
            auto menu = lab_menu();
            kinetra::SyntheticInput input;
            CHECK_MESSAGE(
                (!menu.update(click_at(input, menu.layout(viewport).row_center(dotio_row)), viewport) &&
                 menu.configuring()),
                "Dotio click skipped difficulty");
            const auto picked =
                menu.update(click_at(input, menu.layout(viewport).row_center(difficulty)), viewport);
            CHECK_MESSAGE((picked && picked->application == dotio_row && picked->configuration == difficulty),
                          "resized difficulty picking missed");
        }
    }
}

TEST_CASE("a restart keeps CALM MODE, SOUND and Dotio's last difficulty") {
    // Two runs of the launcher over one data folder, as `kinetra --data DIR` twice.
    namespace fs = std::filesystem;
    const fs::path folder =
        fs::temp_directory_path() /
        ("kinetra-restart-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::remove_all(folder);
    kinetra::Camera2D camera;
    {
        launcher::Options first{0, 42, 0};
        first.store = std::make_shared<kinetra_lab::FolderStore>(folder);
        first.settings = std::make_shared<kinetra_lab::RunSettings>(first.store);
        const auto registrations = launcher::applications(first);
        auto session = registrations[demo_row].create(camera, 0);
        // The person turns CALM MODE on and SOUND off in Demo's settings panel.
        first.settings->accessibility()->calm = true;
        first.settings->sound()->on = false;
        kinetra::SyntheticInput input;
        session->advance(0, input.next_frame(), camera);
        session = registrations[dotio_row].create(camera, 2);
        session->advance(0, input.next_frame(), camera);
    }
    {
        launcher::Options second{0, 42, 0};
        second.store = std::make_shared<kinetra_lab::FolderStore>(folder);
        const kinetra_lab::RunSettings settings(second.store);
        CHECK(settings.status() == kinetra_lab::Document::Read::read);
        CHECK(settings.accessibility()->calm);
        CHECK_FALSE(settings.sound()->on);
        CHECK(dotio::saved_difficulty(*second.store) == 2);
    }
    std::error_code ignored;
    fs::remove_all(folder, ignored);
}

namespace {
/// A Demo scene file with more problems than a preview card lists: eight unknown names.
constexpr const char *broken_demo =
    R"({"format": "demo.scene", "version": 1, "name": "Broken", "data": {"a": 1, "b": 1, "c": 1, "d": 1,)"
    R"( "e": 1, "f": 1, "g": 1, "h": 1}})";
/// A Dotio balance file with a value out of range and an unknown name.
constexpr const char *broken_dotio =
    R"({"format": "dotio.balance", "version": 1, "name": "Broken", "data": {"settings": {"enemyHits": -1},)"
    R"( "nope": 1}})";

/// The row named `name` of `rows`, or none.
const kinetra::LaunchEntry *row_named(const std::vector<kinetra::LaunchEntry> &rows,
                                      const std::string &name) {
    const auto row =
        std::find_if(rows.begin(), rows.end(), [&](const auto &entry) { return entry.name == name; });
    return row == rows.end() ? nullptr : &*row;
}
/// Demo's BUILD rows (MY SCENES, SAVE AS FILE) and Dotio's rows in `registrations`.
const std::vector<kinetra::LaunchEntry> &
demo_build(const std::vector<kinetra::ApplicationRegistration> &registrations) {
    return registrations[demo_row]
        .choice.sections.at(static_cast<std::size_t>(launcher::DemoPage::build))
        .entries;
}
const std::vector<kinetra::LaunchEntry> &
dotio_page(const std::vector<kinetra::ApplicationRegistration> &registrations) {
    return registrations[dotio_row].choice.entries;
}
/// The notice that confirming configuration `index` of `registration` shows, or null for another session.
std::unique_ptr<kinetra::Session> start(const kinetra::ApplicationRegistration &registration,
                                        std::size_t index) {
    kinetra::Camera2D camera;
    auto session = registration.create(camera, index);
    kinetra::SyntheticInput input;
    session->advance(0, input.next_frame(), camera);
    return session;
}
const launcher::Notice *notice(const std::unique_ptr<kinetra::Session> &session) {
    return dynamic_cast<const launcher::Notice *>(session.get());
}
} // namespace

TEST_CASE("MY SCENES lists a person's scenes of Demo and Dotio, a broken one with its problems") {
    launcher::Options options{0, 42, 0};
    auto store = std::make_shared<kinetra_lab::MemoryStore>();
    options.store = store;
    (void)store->write(
        "demo/scenes/corridor.json",
        demo::scene_json(demo::builtin_layout(demo::Scenario::corridor), "My corridor", "Narrower."));
    (void)store->write("demo/scenes/broken.json", broken_demo);
    (void)store->write("dotio/scenes/hard.json",
                       dotio::balance_file(dotio::Balance(dotio::Difficulty::hard), "My hard"));
    (void)store->write("dotio/scenes/broken.json", broken_dotio);
    const auto registrations = launcher::applications(options);

    for (const auto *rows : {&demo_build(registrations), &dotio_page(registrations)}) {
        const auto *mine = row_named(*rows, launcher::my_scenes_row);
        REQUIRE(mine);
        CHECK(mine->text.find("2, 1 with problems") != std::string::npos);
        REQUIRE(mine->entries.size() == 2);
        // Sorted by name: the broken one informs, the good one starts.
        const auto &broken = mine->entries[0];
        CHECK(broken.name == "BROKEN");
        CHECK_FALSE(broken.configuration);
        CHECK(broken.text.find("Cannot start") == 0);
        const auto &good = mine->entries[1];
        REQUIRE(good.configuration);
        CHECK(good.name.empty());
    }
    const auto &demo_mine = row_named(demo_build(registrations), launcher::my_scenes_row)->entries;
    CHECK(demo_mine[0].text.find("is not a known field") != std::string::npos);
    CHECK(demo_mine[0].text.find(" more") != std::string::npos);
    CHECK(demo_mine[1].text.find("Narrower.\nFile: demo/scenes/corridor.json") == 0);
    const auto &dotio_mine = row_named(dotio_page(registrations), launcher::my_scenes_row)->entries;
    CHECK(dotio_mine[0].text.find("/data/settings/enemyHits") != std::string::npos);
    CHECK(dotio_mine[0].text.find("/data/nope") != std::string::npos);

    // The good ones start their lab from the file, named after it.
    const auto demo_index = *demo_mine[1].configuration;
    CHECK(registrations[demo_row].choice.configurations.at(demo_index) == "MY CORRIDOR");
    const auto demo_session = start(registrations[demo_row], demo_index);
    CHECK_FALSE(notice(demo_session));
    CHECK(demo_session->title().find("My corridor") != std::string::npos);
    const auto dotio_index = *dotio_mine[1].configuration;
    CHECK(registrations[dotio_row].choice.configurations.at(dotio_index) == "MY HARD");
    const auto dotio_session = start(registrations[dotio_row], dotio_index);
    REQUIRE_FALSE(notice(dotio_session));
    // A person's balance counts for no record (#502, O3).
    CHECK(dynamic_cast<dotio::Session &>(*dotio_session).own_scene());

    // A file removed after the launcher listed it says so instead of starting.
    store->remove("dotio/scenes/hard.json");
    const auto gone = start(registrations[dotio_row], dotio_index);
    REQUIRE(notice(gone));
    CHECK(notice(gone)->text().find("no longer exists") != std::string::npos);
    // A file broken after the launcher listed it says so instead of starting.
    (void)store->write("demo/scenes/corridor.json", broken_demo);
    const auto changed = start(registrations[demo_row], demo_index);
    REQUIRE(notice(changed));
    CHECK(notice(changed)->heading() == "CANNOT START");
    CHECK(notice(changed)->text().find(" more") != std::string::npos);
}

TEST_CASE("SAVE AS FILE writes a built-in into the store and never over a file") {
    launcher::Options options{0, 42, 0};
    auto store = std::make_shared<kinetra_lab::MemoryStore>();
    options.store = store;
    // A person's own file already holds CORRIDOR's entry.
    (void)store->write("demo/scenes/corridor.json", "my own text");
    const auto registrations = launcher::applications(options);
    const auto *save = row_named(demo_build(registrations), launcher::save_as_file_row);
    REQUIRE(save);
    // Every authored scene, Terrain having no fixed layout.
    CHECK(save->entries.size() == demo::scenario_labels().size() - 1);
    const auto *corridor = row_named(save->entries, "CORRIDOR");
    REQUIRE((corridor && corridor->configuration));
    const auto first = start(registrations[demo_row], *corridor->configuration);
    REQUIRE(notice(first));
    CHECK(notice(first)->heading() == "SAVED AS FILE");
    CHECK(notice(first)->text().find("demo/scenes/corridor-2.json") != std::string::npos);
    CHECK(store->read("demo/scenes/corridor.json") == "my own text");
    const auto saved = demo::read_scene(store->read("demo/scenes/corridor-2.json").value_or(""));
    CHECK(saved.playable());
    CHECK(saved.name == "CORRIDOR 2");
    // Once more: the next free number.
    (void)start(registrations[demo_row], *corridor->configuration);
    CHECK(store->read("demo/scenes/corridor-3.json"));

    const auto *hard =
        row_named(row_named(dotio_page(registrations), launcher::save_as_file_row)->entries, "HARD");
    REQUIRE((hard && hard->configuration));
    (void)start(registrations[dotio_row], *hard->configuration);
    const auto balance = dotio::read_balance(store->read("dotio/scenes/hard.json").value_or(""));
    REQUIRE(balance.playable());
    const dotio::Balance preset(dotio::Difficulty::hard);
    CHECK(balance.balance.difficulty == preset.difficulty);
    CHECK(balance.balance.settings == preset.settings);
    CHECK(balance.balance.tuning == preset.tuning);
    // Each start of SAVE AS FILE ends in its notice, which a key leaves for the lab's page.
    auto back = start(registrations[dotio_row], *hard->configuration);
    CHECK(back->request() == kinetra::SessionRequest::none);
    kinetra::SyntheticInput input;
    kinetra::Camera2D camera;
    back->advance(0, input.tap(kinetra::Key::enter).next_frame(), camera);
    CHECK(back->request() == kinetra::SessionRequest::configurations);
    CHECK(store->read("dotio/scenes/hard-2.json"));
}

TEST_CASE("names that share a slug never share a file") {
    kinetra_lab::MemoryStore store;
    CHECK(launcher::free_scene_entry(store, "demo", "Maze #1") ==
          std::pair<std::string, std::string>{"Maze #1", "demo/scenes/maze-1.json"});
    (void)store.write("demo/scenes/maze-1.json", "{}");
    CHECK(launcher::free_scene_entry(store, "demo", "Maze 1") ==
          std::pair<std::string, std::string>{"Maze 1 2", "demo/scenes/maze-1-2.json"});
    CHECK(launcher::scene_place(store, "demo/scenes/maze-1.json").find("in this run's memory") !=
          std::string::npos);
}

TEST_CASE("a data folder outside ASCII shows as UTF-8 in MY DATA and MY SCENES") {
    // A user name outside the code page: path::string() throws on it on Windows with libc++ (#920).
    const kinetra_lab::FolderStore store(std::filesystem::path(u8"Zo\u00eb \u6771\u4eac") / "Kinetra-Lab");
    CHECK(launcher::data_place(store).find("Zo\u00eb \u6771\u4eac") != std::string::npos);
    CHECK(launcher::scene_place(store, "demo/scenes/maze-1.json").find("Zo\u00eb \u6771\u4eac") !=
          std::string::npos);
}

TEST_CASE("a run on a memory store, as a capture's, lists no scene of a person") {
    const auto registrations = launcher::applications({0, 42, 0});
    for (const auto *rows : {&demo_build(registrations), &dotio_page(registrations)}) {
        const auto *mine = row_named(*rows, launcher::my_scenes_row);
        REQUIRE(mine);
        CHECK(mine->entries.empty());
        CHECK_FALSE(mine->configuration);
        CHECK(mine->text.find("No scene files yet") == 0);
    }
}

TEST_CASE("a scene file given to the launcher starts its lab") {
    launcher::Options options{0, 42, 0};
    CHECK_THROWS_AS(launcher::scene_selection(options, launcher::applications(options)),
                    std::invalid_argument);
    options.demo_file =
        demo::read_scene(demo::scene_json(demo::builtin_layout(demo::Scenario::maze), "Mine", ""));
    REQUIRE(options.demo_file->playable());
    auto registrations = launcher::applications(options);
    auto selection = launcher::scene_selection(options, registrations);
    CHECK(selection.application == demo_row);
    CHECK(registrations[demo_row].choice.configurations.at(selection.configuration) == "MINE");
    CHECK(start(registrations[demo_row], selection.configuration)->title().find("Mine") != std::string::npos);

    options.demo_file.reset();
    options.dotio_file =
        dotio::read_balance(dotio::balance_file(dotio::Balance(dotio::Difficulty::easy), "Calm"));
    registrations = launcher::applications(options);
    selection = launcher::scene_selection(options, registrations);
    CHECK(selection.application == dotio_row);
    const auto session = start(registrations[dotio_row], selection.configuration);
    CHECK(dynamic_cast<dotio::Session &>(*session).own_scene());
}

TEST_CASE("a scene saved in one run is listed in the next") {
    // Two runs of the launcher over one data folder, as `kinetra --data DIR` twice.
    namespace fs = std::filesystem;
    const fs::path folder =
        fs::temp_directory_path() /
        ("kinetra-scenes-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::remove_all(folder);
    {
        launcher::Options first{0, 42, 0};
        first.store = std::make_shared<kinetra_lab::FolderStore>(folder);
        const auto registrations = launcher::applications(first);
        const auto *corridor =
            row_named(row_named(demo_build(registrations), launcher::save_as_file_row)->entries, "CORRIDOR");
        REQUIRE(corridor);
        const auto saved = start(registrations[demo_row], *corridor->configuration);
        REQUIRE(notice(saved));
        // The notice names the file in the data folder.
        CHECK(notice(saved)->text().find(
                  (folder / "demo" / "scenes" / "corridor.json").make_preferred().string()) !=
              std::string::npos);
    }
    {
        launcher::Options second{0, 42, 0};
        second.store = std::make_shared<kinetra_lab::FolderStore>(folder);
        const auto registrations = launcher::applications(second);
        const auto *mine = row_named(demo_build(registrations), launcher::my_scenes_row);
        REQUIRE((mine && mine->entries.size() == 1));
        REQUIRE(mine->entries[0].configuration);
        CHECK(registrations[demo_row].choice.configurations.at(*mine->entries[0].configuration) ==
              "CORRIDOR");
        CHECK_FALSE(notice(start(registrations[demo_row], *mine->entries[0].configuration)));
    }
    std::error_code ignored;
    fs::remove_all(folder, ignored);
}

namespace {
/// A data folder that cannot be listed, read or written, as a read-only or vanished one: each
/// of its operations throws, as a FolderStore's does, once its switch is on.
class FailingStore final : public kinetra_lab::Store {
  public:
    kinetra_lab::MemoryStore kept;
    bool fail_list{}, fail_read{}, fail_write{};

  private:
    std::optional<std::string> load(const std::string &name) const override {
        if (fail_read)
            throw std::runtime_error("Cannot read " + name);
        return kept.read(name);
    }
    bool save(const std::string &name, std::string_view text) override {
        if (fail_write)
            throw std::runtime_error("Cannot write " + name);
        return kept.write(name, text);
    }
    void erase(const std::string &name) override { kept.remove(name); }
    std::vector<kinetra_lab::StoreEntry> list() const override {
        if (fail_list)
            throw std::runtime_error("Cannot list the folder");
        return kept.entries();
    }
};
} // namespace

TEST_CASE("a data folder that fails gives a notice or a row that informs, never an ended launcher") {
    auto store = std::make_shared<FailingStore>();
    (void)store->kept.write("demo/scenes/corridor.json",
                            demo::scene_json(demo::builtin_layout(demo::Scenario::corridor), "Mine", ""));
    launcher::Options options{0, 42, 0};
    options.store = store;

    store->fail_list = true;
    const auto unlisted = launcher::applications(options);
    const auto *mine = row_named(demo_build(unlisted), launcher::my_scenes_row);
    REQUIRE(mine);
    CHECK(mine->entries.empty());
    CHECK(mine->text.find("Cannot list your scene files") == 0);
    CHECK(mine->text.find("Cannot list the folder") != std::string::npos);
    store->fail_list = false;

    const auto registrations = launcher::applications(options);
    const auto &listed = row_named(demo_build(registrations), launcher::my_scenes_row)->entries;
    REQUIRE((listed.size() == 1 && listed[0].configuration));
    store->fail_read = true;
    const auto unread = start(registrations[demo_row], *listed[0].configuration);
    REQUIRE(notice(unread));
    CHECK(notice(unread)->heading() == "CANNOT START");
    CHECK(notice(unread)->text().find("Cannot read demo/scenes/corridor.json") != std::string::npos);
    store->fail_read = false;

    store->fail_write = true;
    const auto *hard =
        row_named(row_named(dotio_page(registrations), launcher::save_as_file_row)->entries, "HARD");
    REQUIRE((hard && hard->configuration));
    const auto unsaved = start(registrations[dotio_row], *hard->configuration);
    REQUIRE(notice(unsaved));
    CHECK(notice(unsaved)->heading() == "NOT SAVED");
    CHECK(notice(unsaved)->text().find("Cannot write dotio/scenes/hard.json") != std::string::npos);
}

TEST_CASE("without scene files, as on the web, Demo and Dotio have no BUILD rows") {
    launcher::Options options{0, 42, 0};
    options.scene_files = false;
    const auto registrations = launcher::applications(options);
    CHECK(registrations[demo_row].choice.sections.size() == launcher::demo_page_rows - 1);
    CHECK(registrations[demo_row].choice.configurations.size() == demo::scenario_labels().size());
    CHECK(dotio_page(registrations).size() == dotio::difficulty_names().size());
    CHECK(registrations[dotio_row].choice.configurations == dotio::difficulty_names());
}

TEST_CASE("a label whose slug is already the longest still finds a free entry") {
    kinetra_lab::MemoryStore store;
    const std::string label(60, 'a');
    const auto longest = std::string(kinetra_lab::scene_slug_longest, 'a');
    (void)store.write("demo/scenes/" + longest + ".json", "{}");
    const auto [name, entry] = launcher::free_scene_entry(store, "demo", label);
    CHECK(name == label + " 2");
    CHECK(entry == "demo/scenes/" + longest.substr(0, kinetra_lab::scene_slug_longest - 2) + "-2.json");
}

namespace {
namespace fs = std::filesystem;

/// The page's files as a test sees them: what was downloaded, and a picker that hands over
/// `file` (or is cancelled) once `pick` is set.
struct FakeFiles final : kinetra_lab::PageFiles {
    std::vector<std::pair<std::string, std::string>> downloads;
    bool refuse_download{false};
    int chosen_count{0}, restarts{0};
    Choice pick{Choice::waiting};
    std::string file;

    bool download(std::string_view name, std::string_view text) override {
        if (refuse_download)
            return false;
        downloads.emplace_back(name, text);
        return true;
    }
    void choose() override {
        ++chosen_count;
        pick = Choice::waiting;
    }
    Choice chosen(std::string &text) override {
        if (pick == Choice::chosen)
            text = file;
        return pick;
    }
    void restart() override { ++restarts; }
};

/// MY DATA's registration over `store`, with `files` as the page's (the web build) or none. The
/// registrations read the run's settings file, so the tests keep entries they never read.
kinetra::ApplicationRegistration data_row(std::shared_ptr<kinetra_lab::Store> store,
                                          std::shared_ptr<FakeFiles> files = nullptr) {
    launcher::Options options{0, 42, 0};
    options.store = std::move(store);
    options.page_files = std::move(files);
    auto registrations = launcher::applications(options);
    REQUIRE(registrations.back().choice.name == launcher::my_data_name);
    return std::move(registrations.back());
}

/// One frame of `session` with `input`.
void step(kinetra::Session &session, const kinetra::Input &input) {
    kinetra::Camera2D camera;
    session.advance(1.0 / 60, input, camera);
}
} // namespace

TEST_CASE("MY DATA on the desktop has one row that names the data folder") {
    const auto folder = fs::temp_directory_path() / "kinetra_lab_my_data";
    const auto registration = data_row(std::make_shared<kinetra_lab::FolderStore>(folder));
    const auto &choice = registration.choice;
    REQUIRE(choice.entries.size() == 1);
    const auto &row = choice.entries[0];
    CHECK(row.name == "DATA FOLDER");
    // A row that only informs: it starts nothing.
    CHECK_FALSE(row.configuration);
    CHECK(row.text.find(folder.lexically_normal().make_preferred().string()) != std::string::npos);
    CHECK(row.text.find("copy that folder") != std::string::npos);
    CHECK_FALSE(fs::exists(folder));

    // A run that keeps nothing says so.
    const auto memory = data_row(std::make_shared<kinetra_lab::MemoryStore>());
    CHECK(memory.choice.entries[0].text.find("memory only") != std::string::npos);
}

TEST_CASE("MY DATA's EXPORT downloads every entry as one bundle, which IMPORT brings back elsewhere") {
    auto store = std::make_shared<kinetra_lab::MemoryStore>();
    (void)store->write("test/one.txt", "{\"calm\": true}");
    (void)store->write("test/two.txt", "{\"record\": 1}");
    auto files = std::make_shared<FakeFiles>();
    auto registration = data_row(store, files);
    const auto &choice = registration.choice;
    REQUIRE(choice.entries.size() == 2);
    CHECK(choice.entries[0].configuration == launcher::my_data_export);
    CHECK(choice.entries[1].configuration == launcher::my_data_import);
    CHECK(choice.configurations == std::vector<std::string>{"EXPORT", "IMPORT"});

    kinetra::Camera2D camera;
    const auto exported = registration.create(camera, launcher::my_data_export);
    REQUIRE(notice(exported));
    CHECK(notice(exported)->heading() == "EXPORTED");
    CHECK(notice(exported)->text().find("Downloaded kinetra-lab-data.json: 2 entries, ") == 0);
    REQUIRE(files->downloads.size() == 1);
    CHECK(files->downloads[0].first == "kinetra-lab-data.json");

    // Another browser: IMPORT opens the picker in the frame of the click, then waits.
    auto other = std::make_shared<kinetra_lab::MemoryStore>();
    (void)other->write("test/one.txt", "{\"calm\": false}");
    auto other_files = std::make_shared<FakeFiles>();
    auto other_registration = data_row(other, other_files);
    auto session = other_registration.create(camera, launcher::my_data_import);
    CHECK(other_files->chosen_count == 1);
    auto *wait = dynamic_cast<launcher::ImportWait *>(session.get());
    REQUIRE(wait);
    kinetra::SyntheticInput input;
    step(*wait, input.next_frame());
    CHECK(wait->heading() == "IMPORT");
    CHECK(wait->request() == kinetra::SessionRequest::none);

    other_files->file = files->downloads[0].second;
    other_files->pick = kinetra_lab::PageFiles::Choice::chosen;
    step(*wait, input.next_frame());
    CHECK(wait->heading() == "IMPORTED");
    CHECK(wait->text() == "Imported 2 entries: 1 replaced, 1 new.\nThe page starts again to use it.");
    CHECK(other->entries() == store->entries());
    CHECK(other->read("test/one.txt") == "{\"calm\": true}");
    CHECK(other_files->restarts == 0);
    // Leaving starts the page again, so every lab reads its settings anew.
    step(*wait, input.tap(kinetra::Key::enter).next_frame());
    CHECK(other_files->restarts == 1);
    CHECK(wait->request() == kinetra::SessionRequest::configurations);
}

TEST_CASE("MY DATA's IMPORT refuses a newer bundle and goes back without starting the page again") {
    auto store = std::make_shared<kinetra_lab::MemoryStore>();
    (void)store->write("test/one.txt", "mine");
    auto files = std::make_shared<FakeFiles>();
    auto registration = data_row(store, files);
    kinetra::Camera2D camera;
    auto session = registration.create(camera, launcher::my_data_import);
    auto &wait = dynamic_cast<launcher::ImportWait &>(*session);
    files->file =
        R"({"format": "kinetra-lab.export", "version": 2, "data": {"entries": {"test/one.txt": "x"}}})";
    files->pick = kinetra_lab::PageFiles::Choice::chosen;
    kinetra::SyntheticInput input;
    step(wait, input.next_frame());
    CHECK(wait.heading() == "NOT IMPORTED");
    CHECK(wait.text() ==
          "This export is from a newer Kinetra-Lab: update this one to import it. Nothing was imported.");
    CHECK(store->read("test/one.txt") == "mine");
    step(wait, input.tap(kinetra::Key::escape).next_frame());
    CHECK(files->restarts == 0);
    CHECK(wait.request() == kinetra::SessionRequest::configurations);
}

TEST_CASE("MY DATA's IMPORT goes back when the picker closes without a file, or on Escape") {
    auto files = std::make_shared<FakeFiles>();
    auto registration = data_row(std::make_shared<kinetra_lab::MemoryStore>(), files);
    kinetra::Camera2D camera;
    kinetra::SyntheticInput input;
    auto cancelled = registration.create(camera, launcher::my_data_import);
    files->pick = kinetra_lab::PageFiles::Choice::cancelled;
    step(*cancelled, input.next_frame());
    CHECK(cancelled->request() == kinetra::SessionRequest::configurations);

    auto escaped = registration.create(camera, launcher::my_data_import);
    step(*escaped, input.next_frame());
    CHECK(escaped->request() == kinetra::SessionRequest::none);
    step(*escaped, input.tap(kinetra::Key::escape).next_frame());
    CHECK(escaped->request() == kinetra::SessionRequest::configurations);
    CHECK(files->restarts == 0);
}

TEST_CASE("MY DATA's EXPORT says when there is nothing to export or the browser refuses") {
    auto store = std::make_shared<kinetra_lab::MemoryStore>();
    auto files = std::make_shared<FakeFiles>();
    auto registration = data_row(store, files);
    kinetra::Camera2D camera;
    CHECK(notice(registration.create(camera, launcher::my_data_export))->heading() == "NOTHING TO EXPORT");
    CHECK(files->downloads.empty());
    (void)store->write("test/one.txt", "{}");
    files->refuse_download = true;
    CHECK(notice(registration.create(camera, launcher::my_data_export))->heading() == "NOT EXPORTED");
}
