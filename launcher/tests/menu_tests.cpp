// Window-free tests of the bundled launcher's registrations (launcher/include/applications.h)
// through kinetra::LaunchMenu: names and order, each lab's look, a card per scene, difficulty, blueprint and
// world on the labs' pages, Dotio's default, hover and keyboard selection, a newcomer's clicks at resized
// viewports, and a restart over one data folder. Only Demo's and Dotio's sessions are created; Evo's, whose
// founders go to school first, start in runtime_tests.cpp.
#include "demo/presentation/scene_file.h"
#include "demo/presentation/session.h"
#include "demo/presentation/theme.h"
#include "demo/world/scene_layout.h"
#include "dotio/application.h"
#include "dotio/presentation/session.h"
#include "dotio/presentation/settings_file.h"
#include "dotio/presentation/theme.h"
#include "evo/configuration.h"
#include "evo/presentation/theme.h"
#include "i4sim/blueprint/blueprint.h"
#include "i4sim/presentation/theme.h"
#include "kinetra_lab/scene_file.h"
#include "kinetra_lab/session.h"
#include "kinetra_lab/settings.h"
#include "kinetra_lab/storage.h"
#include "launcher/alone.h"
#include "launcher/applications.h"
#include "launcher/my_data.h"
#include "launcher/notice.h"
#include "launcher/png_reader.h"
#include "launcher/school_wait.h"
#include "launcher/stills.h"

#include <kinetra/simulation/log.h>
#include <kinetra/testing/failure_artifacts.h>
#include <kinetra/view/color_vision.h>
#include <kinetra/view/synthetic_input.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <tuple>
#include <utility>
#include <variant>
#include <vector>

namespace {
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
constexpr std::size_t i4sim_row = static_cast<std::size_t>(Variant::i4sim);
/// The center of card `slot` of the menu's page in `viewport`.
kinetra::Vec2 card_point(const kinetra::LaunchMenu &menu, kinetra::Vec2 viewport, std::size_t slot) {
    return menu.layout(viewport).card(slot).center();
}
/// Clicks card `card` of the menu's page list, as a newcomer does: first `>` or `<` until its
/// page shows, then the card.
std::optional<kinetra::LaunchSelection> pick(kinetra::LaunchMenu &menu, kinetra::SyntheticInput &input,
                                             kinetra::Vec2 viewport, std::size_t card) {
    const auto page = card / kinetra::MenuLayout::page_size;
    for (int turns = 0; menu.page() != page && turns < 8; ++turns) {
        const auto layout = menu.layout(viewport);
        menu.update(click_at(input, (menu.page() < page ? layout.next_page : layout.previous_page).center()),
                    viewport);
    }
    return menu.update(click_at(input, card_point(menu, viewport, card % kinetra::MenuLayout::page_size)),
                       viewport);
}
bool same(kinetra::Color first, kinetra::Color second) {
    return first.r == second.r && first.g == second.g && first.b == second.b && first.a == second.a;
}
} // namespace

TEST_CASE("the registrations follow the variant order") {
    const auto registrations = launcher::applications({0, 42, dotio::default_difficulty});
    // Only the labs: MY DATA is in every lab's settings panel (#937).
    REQUIRE(registrations.size() == 4);
    CHECK(registrations[std::size_t(Variant::demo)].choice.name == "DEMO");
    CHECK(registrations[std::size_t(Variant::dotio)].choice.name == "DOTIO");
    CHECK(registrations[std::size_t(Variant::i4sim)].choice.name == "I4SIM");
    CHECK(registrations[std::size_t(Variant::evo)].choice.name == "EVO");
}

TEST_CASE("every lab registers its own look, Calm with an accent of its own") {
    namespace ui = kinetra::ui;
    const std::array<ui::Theme, 4> looks{demo::theme(), dotio::theme(), i4sim::theme(), evo::theme()};
    const auto registrations = launcher::applications({0, 42, dotio::default_difficulty});
    REQUIRE(registrations.size() == looks.size());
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

namespace {
/// The bytes of the committed still `name` (launcher/previews).
std::vector<std::uint8_t> committed_still(std::string_view name) {
    std::ifstream file(std::filesystem::path(KINETRA_LAB_PREVIEWS) / (std::string(name) + ".png"),
                       std::ios::binary);
    REQUIRE(file);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}
} // namespace

TEST_CASE("the launcher reads a committed still") {
    const auto png = launcher::read_png(committed_still("demo-doorway"));
    REQUIRE(png.width == 480);
    REQUIRE(png.height == 270);
    REQUIRE(png.rgba.size() == std::size_t{480} * 270 * 4);
    const auto pixel = [&png](std::size_t x, std::size_t y) {
        const auto *at = png.rgba.data() + (((y * 480) + x) * 4);
        return std::array<int, 4>{at[0], at[1], at[2], at[3]};
    };
    // Demo's background, the arena's outer wall left of the middle and its middle wall above
    // the doorway; an RGB still is opaque.
    CHECK(pixel(0, 0) == std::array{9, 11, 18, 255});
    CHECK(pixel(44, 135) == std::array{43, 52, 67, 255});
    CHECK(pixel(240, 10) == std::array{76, 92, 115, 255});
}

TEST_CASE("the launcher refuses a broken still") {
    auto bytes = committed_still("demo-doorway");
    SUBCASE("no signature") {
        bytes[1] = 'Q';
    }
    SUBCASE("a chunk's CRC") {
        // A byte of IHDR's width.
        bytes[18] ^= 1;
    }
    SUBCASE("the image data") {
        // A byte in the middle of the file, inside IDAT.
        bytes[bytes.size() / 2] ^= 0x10;
    }
    SUBCASE("cut short") {
        bytes.resize(bytes.size() / 2);
    }
    CHECK_THROWS_AS(launcher::read_png(bytes), std::invalid_argument);
}

TEST_CASE("a still's name is the lab and the card's words") {
    CHECK(launcher::still_name("evo", "MEADOW WITH HUNTERS") == "evo-meadow-with-hunters");
    CHECK(launcher::still_name("i4sim", "corridor-passing") == "i4sim-corridor-passing");
    CHECK(launcher::still_name("i4sim", "1680x960+") == "i4sim-1680x960-plus");
    CHECK(launcher::still_name("i4sim", "1680x960-") == "i4sim-1680x960-minus");
    // A space before the closing sign, or after it, keeps the sign a word.
    CHECK(launcher::still_name("i4sim", "1680x960 +") == "i4sim-1680x960-plus");
    CHECK(launcher::still_name("i4sim", "a - ") == "i4sim-a-minus");
    CHECK(launcher::still_name("demo", " Two  groups! ") == "demo-two-groups");
}

namespace {
/// Adds the still names of the cards of `entries` that start a configuration of `choice`,
/// pages' cards included, and checks that each shows its still at the still's size.
void check_card_stills(const kinetra::LaunchChoice &choice, std::string_view lab,
                       const std::vector<kinetra::LaunchEntry> &entries, std::vector<std::string> &names) {
    for (const auto &entry : entries) {
        if (entry.configuration) {
            const auto name = launcher::still_name(lab, choice.configurations.at(*entry.configuration));
            CAPTURE(name);
            REQUIRE(entry.preview);
            CHECK(entry.preview == launcher::still(name));
            CHECK(entry.preview->width() == 480);
            CHECK(entry.preview->height() == 270);
            names.push_back(name);
        }
        check_card_stills(choice, lab, entry.entries, names);
    }
}
} // namespace

TEST_CASE("every card of a lab's pages shows its own still, and every still has a card") {
    const auto registrations = launcher::applications({0, 42, dotio::default_difficulty});
    constexpr std::array<std::string_view, 4> labs{"demo", "dotio", "i4sim", "evo"};
    std::vector<std::string> names;
    for (std::size_t lab = 0; lab < labs.size(); ++lab) {
        const auto &choice = registrations.at(lab).choice;
        CAPTURE(choice.name);
        const auto before = names.size();
        check_card_stills(choice, labs[lab], choice.entries, names);
        // i4sim's catalog is bundled beside the test.
        CHECK(names.size() > before);
    }
    std::sort(names.begin(), names.end());
    CHECK(std::adjacent_find(names.begin(), names.end()) == names.end());
    const auto embedded = launcher::still_names();
    CHECK(std::vector<std::string>(embedded.begin(), embedded.end()) == names);
}

TEST_CASE("every bundled application has its own still and description") {
    const auto registrations = launcher::applications({0, 42, dotio::default_difficulty});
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
    // The difficulties alone, LEGENDARY the fourth (#941).
    CHECK(dotio_choice.configurations == std::vector<std::string>{"EASY", "MEDIUM", "HARD", "LEGENDARY"});
    CHECK(dotio_choice.default_configuration == 2);
    CHECK(launcher::selection(Variant::dotio, {0, 42, 2}).configuration == 2);
    CHECK(launcher::selection(Variant::demo, {0, 42, 2}).configuration == 0);
}

TEST_CASE("Dotio's last card plays LEGENDARY in one pick and saves it as the last difficulty") {
    launcher::Options options{0, 42, dotio::default_difficulty};
    options.store = std::make_shared<kinetra_lab::MemoryStore>();
    options.settings = std::make_shared<kinetra_lab::RunSettings>(options.store);
    // Without a person's scenes and with them, the page is the four difficulties alone.
    for (const bool scene_files : {false, true}) {
        options.scene_files = scene_files;
        const auto registrations = launcher::applications(options);
        const auto &cards = registrations[dotio_row].choice.entries;
        REQUIRE(cards.size() == 4);
        for (const auto &card : cards) {
            CHECK(card.entries.empty());
            CHECK(card.name != launcher::my_scenes_row);
            CHECK(card.name != launcher::save_as_file_row);
        }
        REQUIRE(cards.back().configuration);
        CHECK(registrations[dotio_row].choice.configurations.at(*cards.back().configuration) == "LEGENDARY");
        kinetra::Camera2D camera;
        auto session = registrations[dotio_row].create(camera, *cards.back().configuration);
        kinetra::Session *lab = session.get();
        if (const auto *with = dynamic_cast<launcher::WithMyData *>(lab))
            lab = &with->lab();
        auto *dotio_session = dynamic_cast<dotio::Session *>(lab);
        REQUIRE(dotio_session);
        CHECK(dotio_session->application().simulation().difficulty_settings().name == "LEGENDARY");
        kinetra::SyntheticInput input;
        session->advance(0, input.next_frame(), camera);
        CHECK(dotio::saved_difficulty(*options.store) == 3);
    }
}

TEST_CASE("Evo offers its habitats in order and starts with one line") {
    using launcher::EvoHabitat;
    const launcher::Options options{0, 42, dotio::default_difficulty};
    const auto registrations = launcher::applications(options);
    const auto &choice = registrations[evo_row].choice;
    REQUIRE(choice.configurations == std::vector<std::string>{"MEADOW", "MEADOW WITH HUNTERS", "MAZE",
                                                              "MAZE WITH HUNTERS", "RIFT", "RIFT WITH TOOLS",
                                                              "MEADOW WITH CAMPS", "OPEN WORLD", "SETTLERS",
                                                              "ONE LINE"});
    CHECK(choice.configurations[std::size_t(EvoHabitat::meadow)] == "MEADOW");
    CHECK(choice.configurations[std::size_t(EvoHabitat::meadow_with_hunters)] == "MEADOW WITH HUNTERS");
    CHECK(choice.configurations[std::size_t(EvoHabitat::maze)] == "MAZE");
    CHECK(choice.configurations[std::size_t(EvoHabitat::maze_with_hunters)] == "MAZE WITH HUNTERS");
    CHECK(choice.configurations[std::size_t(EvoHabitat::rift)] == "RIFT");
    CHECK(choice.configurations[std::size_t(EvoHabitat::rift_with_tools)] == "RIFT WITH TOOLS");
    CHECK(choice.configurations[std::size_t(EvoHabitat::meadow_with_camps)] == "MEADOW WITH CAMPS");
    CHECK(choice.configurations[std::size_t(EvoHabitat::open_world)] == "OPEN WORLD");
    CHECK(choice.configurations[std::size_t(EvoHabitat::settlers)] == "SETTLERS");
    CHECK(choice.configurations[std::size_t(EvoHabitat::one_line)] == "ONE LINE");
    CHECK(choice.default_configuration == std::size_t(EvoHabitat::one_line));
    const auto selection = launcher::selection(Variant::evo, options);
    CHECK(selection.application == evo_row);
    CHECK(selection.configuration == std::size_t(EvoHabitat::one_line));
}

TEST_CASE("--habitat names each of Evo's worlds by its label in lower case, and starts the one named") {
    using launcher::EvoHabitat;
    CHECK(launcher::evo_habitat_name(EvoHabitat::meadow) == "meadow");
    CHECK(launcher::evo_habitat_name(EvoHabitat::meadow_with_hunters) == "meadow-with-hunters");
    CHECK(launcher::evo_habitat_name(EvoHabitat::open_world) == "open-world");
    CHECK(launcher::evo_habitat_name(EvoHabitat::one_line) == "one-line");
    // Its name before the seed named its founder (#1050) still starts it.
    CHECK(launcher::evo_habitat_named("ada-s-line") == EvoHabitat::one_line);
    for (std::size_t index = 0; index < launcher::evo_habitat_count; ++index) {
        const auto habitat = static_cast<EvoHabitat>(index);
        CHECK(launcher::evo_habitat_named(launcher::evo_habitat_name(habitat)) == habitat);
    }
    CHECK_THROWS_AS(launcher::evo_habitat_named("lake"), std::invalid_argument);
    CHECK_THROWS_AS(launcher::evo_habitat_named("MEADOW"), std::invalid_argument);
    launcher::Options options{0, 42, dotio::default_difficulty};
    options.evo_habitat = EvoHabitat::meadow;
    const auto selection = launcher::selection(Variant::evo, options);
    CHECK(selection.application == evo_row);
    CHECK(selection.configuration == std::size_t(EvoHabitat::meadow));
}

TEST_CASE("Evo's page is a card per world, one line, the open world and the camps first") {
    const kinetra::Vec2 viewport{1280, 800};
    auto menu = lab_menu();
    menu.show_configurations({evo_row, std::size_t(launcher::EvoHabitat::open_world)});
    REQUIRE(menu.depth() == 1);
    CHECK(menu.page_title() == "EVO");
    REQUIRE(menu.row_count() == launcher::evo_habitat_count);
    CHECK(menu.row_name(menu.selected()) == "OPEN WORLD");
    for (std::size_t card = 0; card < launcher::evo_cards.size(); ++card)
        CHECK(launcher::evo_card(launcher::evo_cards[card]) == card);
    CHECK(menu.row_name(0) == "ONE LINE");
    CHECK(menu.row_name(1) == "OPEN WORLD");
    CHECK(menu.row_name(2) == "SETTLERS");
    CHECK(menu.row_name(3) == "MEADOW WITH CAMPS");
    CHECK(launcher::evo_card(launcher::EvoHabitat::one_line) == 0);
    CHECK(launcher::evo_card(launcher::EvoHabitat::meadow_with_camps) < kinetra::MenuLayout::page_size);
    menu.show_configurations({evo_row, std::size_t(launcher::EvoHabitat::maze_with_hunters)});
    CHECK(menu.row_name(menu.selected()) == "MAZE WITH HUNTERS");
    kinetra::SyntheticInput keys;
    menu.update(keys.tap(kinetra::Key::m).next_frame(), viewport);
    CHECK_MESSAGE(menu.depth() == 0, "M did not return to the list: Evo's page has none below it");
}

TEST_CASE("each of Evo's worlds shows its explain card on its card, and the settlers the film's run") {
    const auto registrations = launcher::applications({0, 42, dotio::default_difficulty});
    const auto &cards = registrations[evo_row].choice.entries;
    REQUIRE(cards.size() == launcher::evo_habitat_count);
    for (std::size_t card = 0; card < cards.size(); ++card) {
        const auto habitat = launcher::evo_cards[card];
        CAPTURE(card);
        REQUIRE(cards[card].configuration == std::size_t(habitat));
        CHECK(cards[card].entries.empty());
        const auto explain = evo::configuration_explain_card(static_cast<evo::Configuration>(habitat));
        CHECK(cards[card].text.find(explain.what) != std::string::npos);
        CHECK(cards[card].text.find(explain.try_this) != std::string::npos);
    }
    const auto &settlers = cards[launcher::evo_card(launcher::EvoHabitat::settlers)].text;
    CHECK(settlers.find("Seed 1") != std::string::npos);
    CHECK(settlers.find("first fire") != std::string::npos);
}

TEST_CASE("every card of Demo's, Dotio's, i4sim's and Evo's pages starts a configuration and says what") {
    const auto registrations = launcher::applications({0, 42, dotio::default_difficulty});
    for (const auto app : {demo_row, dotio_row, i4sim_row, evo_row}) {
        const auto &choice = registrations[app].choice;
        CAPTURE(choice.name);
        REQUIRE_FALSE(choice.entries.empty());
        for (const auto &card : choice.entries) {
            CAPTURE(card.name);
            CHECK_FALSE(card.text.empty());
            CHECK(card.entries.empty());
            REQUIRE(card.configuration);
            CHECK(*card.configuration < choice.configurations.size());
        }
    }
    const auto &dotio_cards = registrations[dotio_row].choice.entries;
    REQUIRE(dotio_cards.size() == dotio::difficulty_names().size());
    for (std::size_t card = 0; card < dotio_cards.size(); ++card)
        CHECK(dotio_cards[card].configuration == card);
    CHECK_MESSAGE(dotio_cards[0].text != dotio_cards[2].text, "EASY and HARD say the same");
}

TEST_CASE("i4sim's page is a card per showcase scene, then per blueprint, the screen's own cards") {
    const auto registrations = launcher::applications({0, 42, dotio::default_difficulty});
    const auto &choice = registrations[i4sim_row].choice;
    const auto catalog = i4sim::catalog_cards(i4sim::default_blueprint_directory());
    REQUIRE(catalog.size() == 11);
    CHECK(std::count_if(catalog.begin(), catalog.end(), [](const auto &card) { return card.showcase; }) == 6);
    CHECK(catalog.front().showcase);
    REQUIRE(choice.configurations.size() == catalog.size() + 1);
    REQUIRE(choice.entries.size() == catalog.size());
    for (std::size_t card = 0; card < catalog.size(); ++card) {
        CAPTURE(card);
        CHECK(choice.entries[card].configuration == card + 1);
        CHECK(choice.configurations[card + 1] == catalog[card].name);
    }
    INFO("configuration 0, on no card, opens the blueprint screen, as `kinetra --i4sim` does");
    CHECK(launcher::selection(Variant::i4sim, {0, 42, 0}).configuration == 0);
}

TEST_CASE("difficulty names parse and unknown names are rejected") {
    CHECK(dotio::difficulty_index("easy") == 0);
    CHECK(dotio::difficulty_index("medium") == dotio::default_difficulty);
    CHECK(dotio::difficulty_index("hard") == 2);
    CHECK(dotio::difficulty_index("legendary") == 3);
    CHECK_THROWS_AS(dotio::difficulty_index("impossible"), std::invalid_argument);
}

TEST_CASE("Demo offers its twelve scenarios and starts the selected scene") {
    const launcher::Options options{0, 42, 0, 2};
    const auto registrations = launcher::applications(options);
    const auto &registration = registrations[demo_row];
    const auto builtins = demo::scenario_labels().size();
    REQUIRE(registration.choice.configurations.size() == builtins);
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

TEST_CASE("Demo's page is a card per scene, from Gravity on, Terrain last") {
    const kinetra::Vec2 viewport{1280, 800};
    auto menu = lab_menu();
    kinetra::SyntheticInput keys;
    const auto press = [&](kinetra::Key key) { return menu.update(keys.tap(key).next_frame(), viewport); };
    menu.show_configurations({demo_row, 2});
    REQUIRE(menu.depth() == 1);
    CHECK(menu.page_title() == "DEMO");
    std::vector<std::string> scenes;
    for (std::size_t row = 0; row < menu.row_count(); ++row)
        scenes.emplace_back(menu.row_name(row));
    CHECK(scenes == std::vector<std::string>{"GRAVITY", "MAZE", "DOORWAY", "CORRIDOR", "CROSSING", "CIRCLE",
                                             "BOTTLENECK", "CHAOS", "FLEET", "SWARM", "RALLY", "TERRAIN"});
    CHECK(menu.row_name(menu.selected()) == "MAZE");
    CHECK(menu.layout(viewport).pages == 3);
    CHECK_FALSE(press(kinetra::Key::m));
    CHECK(menu.depth() == 0);

    // demo_card() names the cards the menu shows, for the capture tool's clips and tour.
    CHECK(launcher::demo_card(demo::Scenario::terrain) == scenes.size() - 1);
    CHECK(launcher::demo_card(demo::Scenario::gravity) == 0);
    CHECK(launcher::demo_card(scenes.size() - 1) == scenes.size() - 2);
    CHECK_THROWS_AS(launcher::demo_card(scenes.size()), std::out_of_range);
}

TEST_CASE("hover preselects and keyboard selection survives a resting pointer") {
    auto menu = lab_menu();
    const kinetra::Vec2 viewport{1280, 800};
    kinetra::SyntheticInput input;
    input.move_to(card_point(menu, viewport, dotio_row));
    CHECK_MESSAGE(
        (!menu.update(input.next_frame(), viewport) && menu.selected() == dotio_row && !menu.configuring()),
        "hover must preselect Dotio without launching");
    CHECK_MESSAGE(
        (!menu.update(input.tap(kinetra::Key::left).next_frame(), viewport) && menu.selected() == 0),
        "keyboard navigation must override a resting pointer");
    CHECK_MESSAGE((!menu.update(input.next_frame(), viewport) && menu.selected() == 0),
                  "a resting pointer must preserve the keyboard selection");
    menu.update(input.move_to(card_point(menu, viewport, 0)).next_frame(), viewport);
    CHECK_MESSAGE(
        (!menu.update(input.move_to(card_point(menu, viewport, dotio_row)).next_frame(), viewport) &&
         menu.selected() == dotio_row),
        "moving back over Dotio must restore the hover selection");
}

TEST_CASE("dotio opens its difficulty page at the default and confirms a choice") {
    auto menu = lab_menu();
    const kinetra::Vec2 viewport{1280, 800};
    kinetra::SyntheticInput input;
    menu.update(input.tap(kinetra::Key::right).next_frame(), viewport);
    REQUIRE(menu.selected() == dotio_row);
    CHECK(!menu.update(input.tap(kinetra::Key::enter).next_frame(), viewport));
    CHECK_MESSAGE((menu.configuring() && menu.configuration() == dotio::default_difficulty),
                  "Dotio did not open its Medium-default difficulty page");
    menu.update(input.tap(kinetra::Key::right).next_frame(), viewport);
    CHECK(menu.configuration() == 2);
    const auto confirmed = menu.update(input.tap(kinetra::Key::enter).next_frame(), viewport);
    REQUIRE(confirmed);
    CHECK(confirmed->application == dotio_row);
    CHECK(confirmed->configuration == 2);
    CHECK_FALSE(menu.configuring());
}

TEST_CASE("M leaves the difficulty page") {
    auto menu = lab_menu();
    const kinetra::Vec2 viewport{1280, 800};
    kinetra::SyntheticInput input;
    menu.update(input.tap(kinetra::Key::right).next_frame(), viewport);
    menu.update(input.tap(kinetra::Key::enter).next_frame(), viewport);
    REQUIRE(menu.configuring());
    CHECK(!menu.update(input.tap(kinetra::Key::m).next_frame(), viewport));
    CHECK_FALSE(menu.configuring());
}

TEST_CASE("a newcomer picks every card with the mouse, at resized viewports") {
    for (const auto viewport : {kinetra::Vec2{1280, 800}, kinetra::Vec2{200, 150}, kinetra::Vec2{360, 620}}) {
        CAPTURE(viewport.x);
        CAPTURE(viewport.y);
        const auto registrations = launcher::applications({0, 42, dotio::default_difficulty});
        for (const auto app : {demo_row, dotio_row, i4sim_row, evo_row}) {
            const auto &cards = registrations[app].choice.entries;
            for (std::size_t card = 0; card < cards.size(); ++card) {
                CAPTURE(app);
                CAPTURE(card);
                auto menu = lab_menu();
                kinetra::SyntheticInput input;
                CHECK_MESSAGE((!pick(menu, input, viewport, app) && menu.configuring()),
                              "a click on a lab skipped its page");
                const auto picked = pick(menu, input, viewport, card);
                CHECK_MESSAGE((picked && picked->application == app &&
                               picked->configuration == cards[card].configuration),
                              "the click missed the card");
            }
        }
        auto menu = lab_menu();
        kinetra::SyntheticInput input;
        pick(menu, input, viewport, evo_row);
        REQUIRE(menu.configuring());
        menu.update(click_at(input, menu.layout(viewport).launcher_button.center()), viewport);
        CHECK_MESSAGE(!menu.configuring(), "LAUNCHER did not return to the list");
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

/// The row named `name` of `rows`, or none.
const kinetra::LaunchEntry *row_named(const std::vector<kinetra::LaunchEntry> &rows,
                                      const std::string &name) {
    const auto row =
        std::find_if(rows.begin(), rows.end(), [&](const auto &entry) { return entry.name == name; });
    return row == rows.end() ? nullptr : &*row;
}
/// Demo's cards in `registrations`, which end with MY SCENES and SAVE AS FILE when the options list
/// scene files.
const std::vector<kinetra::LaunchEntry> &
demo_build(const std::vector<kinetra::ApplicationRegistration> &registrations) {
    return registrations[demo_row].choice.entries;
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

TEST_CASE("MY SCENES lists a person's scenes of Demo, a broken one with its problems") {
    launcher::Options options{0, 42, 0};
    options.scene_files = true;
    auto store = std::make_shared<kinetra_lab::MemoryStore>();
    options.store = store;
    (void)store->write(
        "demo/scenes/corridor.json",
        demo::scene_json(demo::builtin_layout(demo::Scenario::corridor), "My corridor", "Narrower."));
    (void)store->write("demo/scenes/broken.json", broken_demo);
    const auto registrations = launcher::applications(options);

    const auto *mine = row_named(demo_build(registrations), launcher::my_scenes_row);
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
    const auto &demo_mine = row_named(demo_build(registrations), launcher::my_scenes_row)->entries;
    CHECK(demo_mine[0].text.find("is not a known field") != std::string::npos);
    CHECK(demo_mine[0].text.find(" more") != std::string::npos);
    CHECK(demo_mine[1].text.find("Narrower.\nFile: demo/scenes/corridor.json") == 0);

    // The good ones start their lab from the file, named after it.
    const auto demo_index = *demo_mine[1].configuration;
    CHECK(registrations[demo_row].choice.configurations.at(demo_index) == "MY CORRIDOR");
    const auto demo_session = start(registrations[demo_row], demo_index);
    CHECK_FALSE(notice(demo_session));
    CHECK(demo_session->title().find("My corridor") != std::string::npos);
    // A file broken after the launcher listed it says so instead of starting.
    (void)store->write("demo/scenes/corridor.json", broken_demo);
    const auto changed = start(registrations[demo_row], demo_index);
    REQUIRE(notice(changed));
    CHECK(notice(changed)->heading() == "CANNOT START");
    CHECK(notice(changed)->text().find(" more") != std::string::npos);
    // A file removed after the launcher listed it says so instead of starting.
    store->remove("demo/scenes/corridor.json");
    const auto gone = start(registrations[demo_row], demo_index);
    REQUIRE(notice(gone));
    CHECK(notice(gone)->text().find("no longer exists") != std::string::npos);
}

TEST_CASE("SAVE AS FILE writes a built-in into the store and never over a file") {
    launcher::Options options{0, 42, 0};
    options.scene_files = true;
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
    // Once more: the next free number. Each start of SAVE AS FILE ends in its notice, which a key
    // leaves for the lab's page.
    auto back = start(registrations[demo_row], *corridor->configuration);
    CHECK(store->read("demo/scenes/corridor-3.json"));
    CHECK(back->request() == kinetra::SessionRequest::none);
    kinetra::SyntheticInput input;
    kinetra::Camera2D camera;
    back->advance(0, input.tap(kinetra::Key::enter).next_frame(), camera);
    CHECK(back->request() == kinetra::SessionRequest::configurations);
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
    launcher::Options options{0, 42, 0};
    options.scene_files = true;
    const auto registrations = launcher::applications(options);
    const auto *mine = row_named(demo_build(registrations), launcher::my_scenes_row);
    REQUIRE(mine);
    CHECK(mine->entries.empty());
    CHECK_FALSE(mine->configuration);
    CHECK(mine->text.find("No scene files yet") == 0);
}

TEST_CASE("a scene file given to the launcher starts its lab") {
    launcher::Options options{0, 42, 0};
    CHECK_THROWS_AS(launcher::scene_selection(options, launcher::applications(options)),
                    std::invalid_argument);
    options.demo_file =
        demo::read_scene(demo::scene_json(demo::builtin_layout(demo::Scenario::maze), "Mine", ""));
    REQUIRE(options.demo_file->playable());
    const auto registrations = launcher::applications(options);
    const auto selection = launcher::scene_selection(options, registrations);
    CHECK(selection.application == demo_row);
    CHECK(registrations[demo_row].choice.configurations.at(selection.configuration) == "MINE");
    CHECK(start(registrations[demo_row], selection.configuration)->title().find("Mine") != std::string::npos);
    // With a person's scenes, whose configurations follow it, too (#919).
    options.scene_files = true;
    const auto listing = launcher::applications(options);
    const auto listed = launcher::scene_selection(options, listing);
    CHECK(listed.configuration == demo::scenario_labels().size());
    CHECK(listing[demo_row].choice.configurations.at(listed.configuration) == "MINE");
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
        first.scene_files = true;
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
        second.scene_files = true;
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
/// The configuration of the card under MY SCENES in `demo` whose configuration is named `name`,
/// or std::nullopt when no such card starts one.
std::optional<std::size_t> my_scene(const kinetra::LaunchChoice &demo, const std::string &name) {
    const auto *mine = row_named(demo.entries, launcher::my_scenes_row);
    if (!mine)
        return std::nullopt;
    for (const auto &card : mine->entries)
        if (card.configuration && demo.configurations.at(*card.configuration) == name)
            return card.configuration;
    return std::nullopt;
}
} // namespace

TEST_CASE("SAVE AS FILE, then Demo's page: the saved scene is listed at once and runs (#919)") {
    launcher::Options options{0, 42, 0};
    options.scene_files = true;
    auto store = std::make_shared<kinetra_lab::MemoryStore>();
    options.store = store;
    (void)store->write("demo/scenes/zebra.json",
                       demo::scene_json(demo::builtin_layout(demo::Scenario::maze), "Zebra", ""));
    kinetra::SessionHost host(launcher::applications(options));
    kinetra::LaunchMenu menu(host.choices());
    const auto before = host.choices()[demo_row];
    const auto zebra = my_scene(before, "ZEBRA");
    REQUIRE(zebra);
    const auto *corridor =
        row_named(row_named(before.entries, launcher::save_as_file_row)->entries, "CORRIDOR");
    REQUIRE((corridor && corridor->configuration));
    CHECK_FALSE(my_scene(before, "CORRIDOR"));

    // SAVE AS FILE's notice, left by Enter, asks for Demo's page: the host lists the scenes anew.
    kinetra::Camera2D camera;
    kinetra::SyntheticInput input;
    host.start({demo_row, *corridor->configuration}, camera);
    CHECK(host.step(0, input.next_frame(), camera, menu) == kinetra::SessionStep::running);
    CHECK(host.step(0, input.tap(kinetra::Key::enter).next_frame(), camera, menu) ==
          kinetra::SessionStep::menu);
    // The page opens on the SAVE AS FILE card that ran: its configuration did not move.
    CHECK(menu.application() == demo_row);
    CHECK(menu.configuration() == *corridor->configuration);
    const auto after = host.choices()[demo_row];
    const auto saved = my_scene(after, "CORRIDOR");
    REQUIRE(saved);
    // A scene listed earlier keeps its configuration; the new one comes after it, although its
    // card sorts first.
    CHECK(my_scene(after, "ZEBRA") == zebra);
    CHECK(*saved > *zebra);
    CHECK(row_named(after.entries, launcher::my_scenes_row)->entries.size() == 2);
    host.start({demo_row, *saved}, camera);
    REQUIRE(host.session());
    CHECK(host.session()->title().find("CORRIDOR") != std::string::npos);
    CHECK_FALSE(dynamic_cast<const launcher::Notice *>(host.session()));
}

TEST_CASE("Demo's page lists the scene files as they are when it opens, each on its configuration") {
    launcher::Options options{0, 42, 0};
    options.scene_files = true;
    auto store = std::make_shared<kinetra_lab::MemoryStore>();
    options.store = store;
    const auto good = [](const std::string &name) {
        return demo::scene_json(demo::builtin_layout(demo::Scenario::maze), name, "");
    };
    (void)store->write("demo/scenes/middle.json", good("Middle"));
    const auto registrations = launcher::applications(options);
    const auto &demo = registrations[demo_row];
    REQUIRE(demo.refresh);
    const auto first = demo.refresh();
    const auto middle = my_scene(first, "MIDDLE");
    REQUIRE(middle);

    // A file added in the data folder, and one broken there, show on the next opening; a file
    // changed there shows its new name on its old configuration.
    (void)store->write("demo/scenes/added.json", good("Added"));
    (void)store->write("demo/scenes/broken.json", broken_demo);
    (void)store->write("demo/scenes/middle.json", good("Renamed"));
    const auto second = demo.refresh();
    CHECK(my_scene(second, "RENAMED") == middle);
    const auto added = my_scene(second, "ADDED");
    REQUIRE(added);
    CHECK(*added > *middle);
    const auto *mine = row_named(second.entries, launcher::my_scenes_row);
    CHECK(mine->text.find("3, 1 with problems") != std::string::npos);
    const auto *broken = row_named(mine->entries, "BROKEN");
    REQUIRE(broken);
    CHECK_FALSE(broken->configuration);
    CHECK(broken->text.find("Cannot start: fix the file, then open MY SCENES again.") == 0);
    CHECK(broken->text.find("is not a known field") != std::string::npos);

    // Fixed, it starts; removed, its card goes, while its configuration stays and says so.
    (void)store->write("demo/scenes/broken.json", good("Fixed"));
    store->remove("demo/scenes/middle.json");
    const auto third = demo.refresh();
    const auto fixed = my_scene(third, "FIXED");
    REQUIRE(fixed);
    CHECK(*fixed > *added);
    CHECK_FALSE(my_scene(third, "RENAMED"));
    CHECK(third.configurations.size() == second.configurations.size());
    CHECK(my_scene(third, "ADDED") == added);
    // The removed scene's card keeps its place and says the file is gone.
    const auto &third_cards = row_named(third.entries, launcher::my_scenes_row)->entries;
    REQUIRE(third_cards.size() == 3);
    CHECK(third_cards[0].name == "RENAMED");
    CHECK_FALSE(third_cards[0].configuration);
    CHECK(third_cards[0].text.find("no longer exists") != std::string::npos);
    const auto gone = start(demo, *middle);
    REQUIRE(notice(gone));
    CHECK(notice(gone)->text().find("no longer exists") != std::string::npos);
    CHECK(start(demo, *fixed)->title().find("Fixed") != std::string::npos);
    // Every opening keeps the stills and the cards of the built-ins.
    CHECK(third.preview == first.preview);
    CHECK(third.entries.size() == first.entries.size());

    // Without scene files Demo's page never changes during a run.
    CHECK_FALSE(launcher::applications({0, 42, 0})[demo_row].refresh);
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
    options.scene_files = true;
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
    const auto *gravity =
        row_named(row_named(demo_build(registrations), launcher::save_as_file_row)->entries, "GRAVITY");
    REQUIRE((gravity && gravity->configuration));
    const auto unsaved = start(registrations[demo_row], *gravity->configuration);
    REQUIRE(notice(unsaved));
    CHECK(notice(unsaved)->heading() == "NOT SAVED");
    CHECK(notice(unsaved)->text().find("Cannot write demo/scenes/gravity.json") != std::string::npos);
}

TEST_CASE("without scene files, the launcher's default, Demo and Dotio list their built-ins alone") {
    launcher::Options options{0, 42, 0};
    CHECK_FALSE(options.scene_files);
    const auto registrations = launcher::applications(options);
    CHECK(demo_build(registrations).size() == demo::scenario_labels().size());
    CHECK(registrations[demo_row].choice.configurations.size() == demo::scenario_labels().size());
    CHECK(dotio_page(registrations).size() == dotio::difficulty_names().size());
    CHECK(registrations[dotio_row].choice.configurations == dotio::difficulty_names());
    // Dotio has no scenes at all (#941): with scene files, its page still holds the difficulties
    // alone, a card each that plays.
    options.scene_files = true;
    const auto with_files = launcher::applications(options);
    CHECK(row_named(demo_build(with_files), launcher::my_scenes_row));
    CHECK(registrations[dotio_row].choice.configurations == dotio::difficulty_names());
    REQUIRE(dotio_page(with_files).size() == dotio::difficulty_names().size());
    for (std::size_t card = 0; card < dotio_page(with_files).size(); ++card)
        CHECK(dotio_page(with_files)[card].configuration == card);
}

namespace {
/// A playable Demo scene file named `name`.
std::string demo_scene(const std::string &name) {
    return demo::scene_json(demo::builtin_layout(demo::Scenario::maze), name, "");
}
/// Options that list the person's scenes of `store`.
launcher::Options listing(std::shared_ptr<kinetra_lab::Store> store) {
    launcher::Options options{0, 42, 0};
    options.scene_files = true;
    options.store = std::move(store);
    return options;
}
} // namespace

TEST_CASE("a scene removed while a later one runs leaves the menu's focus on the one that ran") {
    auto store = std::make_shared<kinetra_lab::MemoryStore>();
    for (const auto *name : {"A", "B", "C"})
        (void)store->write("demo/scenes/" + std::string(1, static_cast<char>(name[0] - 'A' + 'a')) + ".json",
                           demo_scene(name));
    kinetra::SessionHost host(launcher::applications(listing(store)));
    kinetra::LaunchMenu menu(host.choices());
    const auto b = my_scene(host.choices()[demo_row], "B");
    REQUIRE(b);
    kinetra::Camera2D camera;
    kinetra::SyntheticInput input;
    menu.show_configurations({demo_row, *b});
    host.start({demo_row, *b}, camera);
    store->remove("demo/scenes/a.json");
    // As the menu key does: back to the menu, which lists the scenes anew.
    host.return_to_menu();
    host.refresh(demo_row, menu);
    CHECK(menu.configuration() == *b);
    // host.choices() returns copies: keep the one the card points into.
    const auto demo = host.choices()[demo_row];
    const auto *mine = row_named(demo.entries, launcher::my_scenes_row);
    REQUIRE((mine && mine->entries.size() == 3));
    CHECK(mine->entries[1].configuration == b);
}

TEST_CASE("Demo started alone keeps the refresh that lists a person's scenes") {
    auto store = std::make_shared<kinetra_lab::MemoryStore>();
    const auto options = listing(store);
    auto registrations = launcher::alone(launcher::Variant::demo, options,
                                         std::make_unique<launcher::Notice>("FIRST", "", "Demo"));
    REQUIRE(registrations.size() == 1);
    REQUIRE(registrations[0].refresh);
    (void)store->write("demo/scenes/late.json", demo_scene("Late"));
    CHECK(my_scene(registrations[0].refresh(), "LATE"));
}

TEST_CASE("Demo's page opened again without a change lists the same scenes on the same configurations") {
    auto store = std::make_shared<kinetra_lab::MemoryStore>();
    (void)store->write("demo/scenes/one.json", demo_scene("One"));
    (void)store->write("demo/scenes/two.json", demo_scene("Two"));
    const auto registrations = launcher::applications(listing(store));
    const auto &demo = registrations[demo_row];
    REQUIRE(demo.refresh);
    const auto save_rows = row_named(demo.choice.entries, launcher::save_as_file_row)->entries.size();
    // The built-ins, a configuration per SAVE AS FILE row, and one per scene: never one more.
    const auto expected = demo::scenario_labels().size() + save_rows + 2;
    CHECK(demo.choice.configurations.size() == expected);
    for (int opening = 0; opening < 3; ++opening) {
        const auto again = demo.refresh();
        CHECK(again.configurations == demo.choice.configurations);
        CHECK(row_named(again.entries, launcher::my_scenes_row)->entries.size() == 2);
        CHECK(my_scene(again, "ONE") == my_scene(demo.choice, "ONE"));
        CHECK(my_scene(again, "TWO") == my_scene(demo.choice, "TWO"));
    }
}

TEST_CASE("a scene file removed and put back returns to its own configuration") {
    auto store = std::make_shared<kinetra_lab::MemoryStore>();
    (void)store->write("demo/scenes/kept.json", demo_scene("Kept"));
    (void)store->write("demo/scenes/away.json", demo_scene("Away"));
    const auto registrations = launcher::applications(listing(store));
    const auto &demo = registrations[demo_row];
    const auto away = my_scene(demo.choice, "AWAY");
    REQUIRE(away);
    const auto count = demo.choice.configurations.size();

    store->remove("demo/scenes/away.json");
    const auto without = demo.refresh();
    CHECK_FALSE(my_scene(without, "AWAY"));
    CHECK(without.configurations.size() == count);

    // The same file in the data folder again, under another scene name: the run listed it
    // before, so it takes its old configuration and none is added.
    (void)store->write("demo/scenes/away.json", demo_scene("Back"));
    const auto back = demo.refresh();
    CHECK(my_scene(back, "BACK") == away);
    CHECK(back.configurations.size() == count);
    CHECK(start(demo, *away)->title().find("Back") != std::string::npos);
}

TEST_CASE("a scene broken when the run starts has a configuration, which starts it once it is fixed") {
    auto store = std::make_shared<kinetra_lab::MemoryStore>();
    (void)store->write("demo/scenes/later.json", broken_demo);
    const auto registrations = launcher::applications(listing(store));
    const auto &demo = registrations[demo_row];
    const auto count = demo.choice.configurations.size();
    const auto *broken =
        row_named(row_named(demo.choice.entries, launcher::my_scenes_row)->entries, "BROKEN");
    REQUIRE(broken);
    CHECK_FALSE(broken->configuration);

    (void)store->write("demo/scenes/later.json", demo_scene("Later"));
    const auto fixed = demo.refresh();
    const auto later = my_scene(fixed, "LATER");
    REQUIRE(later);
    // Fixing a listed file adds no configuration: it had one from the first listing.
    CHECK(fixed.configurations.size() == count);
    CHECK(*later == count - 1);
    CHECK(start(demo, *later)->title().find("Later") != std::string::npos);
}

TEST_CASE("a data folder that cannot be listed keeps every configuration, and lists them again when it can") {
    auto store = std::make_shared<FailingStore>();
    (void)store->kept.write("demo/scenes/mine.json", demo_scene("Mine"));
    const auto registrations = launcher::applications(listing(store));
    const auto &demo = registrations[demo_row];
    const auto mine = my_scene(demo.choice, "MINE");
    REQUIRE(mine);
    const auto configurations = demo.choice.configurations;

    store->fail_list = true;
    kinetra::LaunchChoice unlisted;
    REQUIRE_NOTHROW(unlisted = demo.refresh());
    const auto *row = row_named(unlisted.entries, launcher::my_scenes_row);
    REQUIRE(row);
    CHECK(row->entries.empty());
    CHECK(row->text.find("Cannot list your scene files") == 0);
    // The menu's focus follows an index: no configuration goes while the folder cannot be listed.
    CHECK(unlisted.configurations.size() == configurations.size());

    store->fail_list = false;
    const auto relisted = demo.refresh();
    CHECK(relisted.configurations == configurations);
    CHECK(my_scene(relisted, "MINE") == mine);
}

TEST_CASE("a scene file given to the launcher keeps its configuration while the person's scenes change") {
    auto store = std::make_shared<kinetra_lab::MemoryStore>();
    (void)store->write("demo/scenes/first.json", demo_scene("First"));
    auto options = listing(store);
    options.demo_file = demo::read_scene(demo_scene("Given"));
    REQUIRE(options.demo_file->playable());
    const auto registrations = launcher::applications(options);
    const auto &demo = registrations[demo_row];
    const auto selection = launcher::scene_selection(options, registrations);

    (void)store->write("demo/scenes/aaa.json", demo_scene("Aaa"));
    store->remove("demo/scenes/first.json");
    const auto changed = demo.refresh();
    REQUIRE(my_scene(changed, "AAA"));
    CHECK(changed.configurations.at(selection.configuration) == "GIVEN");
    CHECK(start(demo, selection.configuration)->title().find("Given") != std::string::npos);
}

TEST_CASE("back from a person's scene by the menu key, the page is on that scene although a new file sorts "
          "before it") {
    auto store = std::make_shared<kinetra_lab::MemoryStore>();
    (void)store->write("demo/scenes/zebra.json", demo_scene("Zebra"));
    kinetra::SessionHost host(launcher::applications(listing(store)));
    kinetra::LaunchMenu menu(host.choices());
    const auto zebra = my_scene(host.choices()[demo_row], "ZEBRA");
    REQUIRE(zebra);
    // The person picks ZEBRA under MY SCENES and plays it.
    menu.show_configurations({demo_row, *zebra});
    kinetra::SyntheticInput input;
    const kinetra::Vec2 viewport{1280, 720};
    const auto played = menu.update(input.tap(kinetra::Key::enter).next_frame(), viewport);
    REQUIRE(played);
    REQUIRE(played->configuration == *zebra);
    kinetra::Camera2D camera;
    host.start(*played, camera);

    // While it runs, a file whose card sorts first comes into the data folder. The launcher's
    // menu key ends the scene and refreshes Demo, as run_launcher() does.
    (void)store->write("demo/scenes/aardvark.json", demo_scene("Aardvark"));
    host.return_to_menu();
    host.refresh(demo_row, menu);
    REQUIRE(my_scene(host.choices()[demo_row], "AARDVARK"));
    CHECK(menu.application() == demo_row);
    CHECK(menu.configuration() == *zebra);
    // Enter, through the cards that led to it, starts the scene that ran, not the new one.
    std::optional<kinetra::LaunchSelection> again;
    for (int press = 0; press < 4 && !again; ++press)
        again = menu.update(input.tap(kinetra::Key::enter).next_frame(), viewport);
    REQUIRE(again);
    CHECK(again->configuration == *zebra);
    host.start(*again, camera);
    REQUIRE(host.session());
    CHECK(host.session()->title().find("Zebra") != std::string::npos);
}

TEST_CASE("a scene listed after the run started keeps the card's still in the overlay") {
    auto store = std::make_shared<kinetra_lab::MemoryStore>();
    const auto registrations = launcher::applications(listing(store));
    const auto &demo = registrations[demo_row];
    REQUIRE(demo.preview);
    (void)store->write("demo/scenes/new.json", demo_scene("New"));
    const auto listed = demo.refresh();
    const auto added = my_scene(listed, "NEW");
    REQUIRE(added);
    kinetra::Camera2D camera;
    CHECK_FALSE(demo.preview(camera, *added));
    // A built-in still plays.
    CHECK(demo.preview(camera, 0));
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

/// MY DATA over `store`, with `files` as the page's (the web build) or none, and its rows as a
/// settings panel holds them.
struct DataRows {
    std::shared_ptr<launcher::MyData> data;
    std::vector<kinetra::ActionRow> rows;
    /// Presses row `index`, as the settings panel does, and returns the notice it left.
    std::unique_ptr<kinetra::Session> create(kinetra::Camera2D &, std::size_t index) const {
        rows.at(index).on_press();
        return data->take();
    }
};
DataRows data_row(std::shared_ptr<kinetra_lab::Store> store, std::shared_ptr<FakeFiles> files = nullptr) {
    auto data = std::make_shared<launcher::MyData>(std::move(store), std::move(files));
    auto rows = data->rows();
    return {std::move(data), std::move(rows)};
}

/// One frame of `session` with `input`.
void step(kinetra::Session &session, const kinetra::Input &input) {
    kinetra::Camera2D camera;
    session.advance(1.0 / 60, input, camera);
}
} // namespace

TEST_CASE("MY DATA on the desktop has one row that names the data folder") {
    const auto folder = fs::temp_directory_path() / "kinetra_lab_my_data";
    const auto data = data_row(std::make_shared<kinetra_lab::FolderStore>(folder));
    REQUIRE(data.rows.size() == 1);
    const auto &row = data.rows[0];
    CHECK(row.label == "DATA FOLDER");
    const auto path = folder.lexically_normal().make_preferred().string();
    CHECK(row.info == path);
    // Its press explains how to move the folder, and nothing waits after it.
    kinetra::Camera2D camera;
    const auto shown = data.create(camera, 0);
    REQUIRE(notice(shown));
    CHECK(notice(shown)->heading() == "DATA FOLDER");
    CHECK(notice(shown)->text().find(path) != std::string::npos);
    CHECK(notice(shown)->text().find("copy that folder") != std::string::npos);
    CHECK_FALSE(data.data->take());
    CHECK_FALSE(fs::exists(folder));

    // A run that keeps nothing says so.
    const auto memory = data_row(std::make_shared<kinetra_lab::MemoryStore>());
    CHECK(memory.rows[0].info == "NOT KEPT");
    CHECK(notice(memory.create(camera, 0))->text().find("memory only") != std::string::npos);
}

TEST_CASE("MY DATA's rows do nothing once MY DATA is gone") {
    auto data = data_row(std::make_shared<kinetra_lab::MemoryStore>());
    auto rows = std::move(data.rows);
    data.data.reset();
    rows[0].on_press();
}

TEST_CASE("MY DATA's EXPORT downloads every entry as one bundle, which IMPORT brings back elsewhere") {
    auto store = std::make_shared<kinetra_lab::MemoryStore>();
    (void)store->write("test/one.txt", "{\"calm\": true}");
    (void)store->write("test/two.txt", "{\"record\": 1}");
    auto files = std::make_shared<FakeFiles>();
    auto registration = data_row(store, files);
    REQUIRE(registration.rows.size() == 2);
    CHECK(registration.rows[launcher::my_data_export].label == "EXPORT");
    CHECK(registration.rows[launcher::my_data_import].label == "IMPORT");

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

namespace {
/// A browser's storage that is full: every write is refused for room.
class FullStore final : public kinetra_lab::Store {
  private:
    std::optional<std::string> load(const std::string &) const override { return std::nullopt; }
    bool save(const std::string &, std::string_view) override { return false; }
    void erase(const std::string &) override {}
    std::vector<kinetra_lab::StoreEntry> list() const override { return {}; }
};
} // namespace

TEST_CASE("MY DATA's IMPORT puts a scene file of Demo under its scenes (#502, step 6)") {
    kinetra_lab::MemoryStore store;
    const auto demo_text =
        demo::scene_json(demo::builtin_layout(demo::Scenario::corridor), "Big Maze #2", "");
    auto demo = launcher::import_file(store, demo_text);
    CHECK(demo.status == kinetra_lab::ImportResult::Status::imported);
    CHECK(demo.added == std::vector<std::string>{"demo/scenes/big-maze-2.json"});
    CHECK(demo.message == "Imported Demo's scene Big Maze #2 as demo/scenes/big-maze-2.json. It is kept in "
                          "this browser; the launcher lists your own scenes in a later version.");
    CHECK(store.read("demo/scenes/big-maze-2.json") == demo_text);
    // The same file again never replaces the first: it gets the next free name.
    const auto again = launcher::import_file(store, demo_text);
    CHECK(again.added == std::vector<std::string>{"demo/scenes/big-maze-2-2.json"});
    CHECK(store.read("demo/scenes/big-maze-2.json") == demo_text);

    // Demo lists what came in as one of the person's scenes, playable.
    const auto demo_scenes =
        kinetra_lab::user_scenes(store, "demo", demo::scene_format, {}, demo::read_scene_data);
    REQUIRE(demo_scenes.size() == 2);
    CHECK(demo_scenes[0].problems.empty());

    // A broken scene still lands, so the lab lists it with its problems; a nameless one is "Scene".
    const auto broken = launcher::import_file(store, R"({"format": "demo.scene", "version": 1, "data": {}})");
    CHECK(broken.added == std::vector<std::string>{"demo/scenes/scene.json"});
    // A name of only blanks is no name either.
    const auto blank = launcher::import_file(
        store, R"({"format": "demo.scene", "version": 1, "name": "  \t ", "data": {}})");
    CHECK(blank.added == std::vector<std::string>{"demo/scenes/scene-2.json"});
    CHECK(blank.message == "Imported Demo's scene Scene 2 as demo/scenes/scene-2.json. It is kept in this "
                           "browser; the launcher lists your own scenes in a later version.");
}

TEST_CASE("on the web page, Demo lists an imported scene at once and has no SAVE AS FILE") {
    launcher::Options options{0, 42, 0};
    options.scene_files = true;
    auto store = std::make_shared<kinetra_lab::MemoryStore>();
    options.store = store;
    options.page_files = std::make_shared<FakeFiles>();
    const auto registrations = launcher::applications(options);
    const auto &demo = registrations[demo_row];
    CHECK_FALSE(row_named(demo.choice.entries, launcher::save_as_file_row));
    const auto *mine = row_named(demo.choice.entries, launcher::my_scenes_row);
    REQUIRE(mine);
    CHECK(mine->text.find("IMPORT under MY DATA") != std::string::npos);
    CHECK(mine->text.find("SAVE AS FILE") == std::string::npos);

    (void)launcher::import_file(*store,
                                demo::scene_json(demo::builtin_layout(demo::Scenario::maze), "Friend's", ""));
    REQUIRE(demo.refresh);
    const auto listed = demo.refresh();
    CHECK_FALSE(row_named(listed.entries, launcher::save_as_file_row));
    const auto friends = my_scene(listed, "FRIEND'S");
    REQUIRE(friends);
    // No SAVE AS FILE rows: the scene follows the built-ins.
    CHECK(*friends == demo::scenario_labels().size());
    CHECK(start(demo, *friends)->title().find("Friend's") != std::string::npos);
}

TEST_CASE("MY DATA's IMPORT refuses a file of another format, and says when the browser is full") {
    kinetra_lab::MemoryStore store;
    // Dotio's old balance file too: Dotio has no scenes (#941).
    for (const auto *text : {R"({"format": "i4sim.blueprint", "version": 1, "name": "Line", "data": {}})",
                             R"({"format": "dotio.balance", "version": 1, "name": "Hard", "data": {}})",
                             "not json", "[1, 2]", R"({"format": 3})"}) {
        CAPTURE(text);
        const auto refused = launcher::import_file(store, text);
        CHECK(refused.status == kinetra_lab::ImportResult::Status::unreadable);
        CHECK(refused.message ==
              "This is neither a Kinetra-Lab export nor a scene file of Demo: nothing was imported.");
    }
    CHECK(store.entries().empty());

    FullStore full;
    const auto none = launcher::import_file(
        full, demo::scene_json(demo::builtin_layout(demo::Scenario::corridor), "Calm", ""));
    CHECK(none.status == kinetra_lab::ImportResult::Status::unreadable);
    CHECK(none.added.empty());
    CHECK(none.full == std::vector<std::string>{"demo/scenes/calm.json"});
    CHECK(none.message == "This browser has no room for the scene Calm: nothing was imported.");
}

TEST_CASE("MY DATA's IMPORT of a scene file says what it did and starts the page again") {
    auto store = std::make_shared<kinetra_lab::MemoryStore>();
    auto files = std::make_shared<FakeFiles>();
    auto registration = data_row(store, files);
    kinetra::Camera2D camera;
    auto session = registration.create(camera, launcher::my_data_import);
    auto &wait = dynamic_cast<launcher::ImportWait &>(*session);
    files->file = demo::scene_json(demo::builtin_layout(demo::Scenario::corridor), "Hard", "");
    files->pick = kinetra_lab::PageFiles::Choice::chosen;
    kinetra::SyntheticInput input;
    step(wait, input.next_frame());
    CHECK(wait.heading() == "IMPORTED");
    CHECK(wait.text() ==
          "Imported Demo's scene Hard as demo/scenes/hard.json. It is kept in this browser; the launcher "
          "lists your own scenes in a later version.\nThe page starts again to use it.");
    step(wait, input.tap(kinetra::Key::enter).next_frame());
    CHECK(files->restarts == 1);
}

TEST_CASE("MY DATA's IMPORT keeps a scene inside its lab's scenes, whatever its envelope's name says") {
    kinetra_lab::MemoryStore store;
    (void)store.write("demo/settings.json", "mine");
    (void)store.write("demo/scenes/big-maze-2.json", "my own Big Maze 2");
    const auto scene = [](std::string_view name) {
        return R"({"format": "demo.scene", "version": 1, "name": )" + std::string(name) + R"(, "data": {}})";
    };
    // A name that reads as a path stays a name: the file lands under demo/scenes/, nowhere else.
    const auto climbing = launcher::import_file(store, scene(R"("../../settings")"));
    CHECK(climbing.added == std::vector<std::string>{"demo/scenes/settings.json"});
    CHECK(store.read("demo/settings.json") == "mine");
    // A person's own file whose name shares the slug is never replaced by a friend's.
    const auto shared = launcher::import_file(store, scene(R"("Big Maze #2")"));
    CHECK(shared.added == std::vector<std::string>{"demo/scenes/big-maze-2-2.json"});
    CHECK(store.read("demo/scenes/big-maze-2.json") == "my own Big Maze 2");
    // An empty name, or one that is no text, is "Scene" in the message as in the entry.
    for (const auto *name : {R"("")", "42", "null", R"(["Maze"])"}) {
        CAPTURE(name);
        kinetra_lab::MemoryStore fresh;
        const auto nameless = launcher::import_file(fresh, scene(name));
        CHECK(nameless.status == kinetra_lab::ImportResult::Status::imported);
        CHECK(nameless.added == std::vector<std::string>{"demo/scenes/scene.json"});
        CHECK(nameless.message == "Imported Demo's scene Scene as demo/scenes/scene.json. It is kept in this "
                                  "browser; the launcher lists your own scenes in a later version.");
    }
    // Only the exact format of a lab is taken.
    for (const auto *format : {"Demo.Scene", "demo.scene ", "dotio.scene"}) {
        CAPTURE(format);
        const auto refused = launcher::import_file(store, R"({"format": ")" + std::string(format) +
                                                              R"(", "version": 1, "name": "X", "data": {}})");
        CHECK(refused.added.empty());
    }
    CHECK(store.entries().size() == 4);
}

TEST_CASE("MY DATA's IMPORT passes on a store that cannot be written, and the page says so and stays") {
    FailingStore broken;
    broken.fail_write = true;
    const auto text = demo::scene_json(demo::builtin_layout(demo::Scenario::corridor), "Calm", "");
    CHECK_THROWS_AS(launcher::import_file(broken, text), std::runtime_error);
    CHECK(broken.kept.entries().empty());

    auto store = std::make_shared<FailingStore>();
    store->fail_write = true;
    auto files = std::make_shared<FakeFiles>();
    auto registration = data_row(store, files);
    kinetra::Camera2D camera;
    auto session = registration.create(camera, launcher::my_data_import);
    auto &wait = dynamic_cast<launcher::ImportWait &>(*session);
    files->file = text;
    files->pick = kinetra_lab::PageFiles::Choice::chosen;
    kinetra::SyntheticInput input;
    step(wait, input.next_frame());
    CHECK(wait.heading() == "NOT IMPORTED");
    CHECK(wait.text() == "Could not keep the file in this browser: Cannot write demo/scenes/calm.json");
    step(wait, input.tap(kinetra::Key::enter).next_frame());
    CHECK(files->restarts == 0);
    CHECK(wait.request() == kinetra::SessionRequest::configurations);
}

TEST_CASE("MY DATA's IMPORT of a refused file or into a full browser does not start the page again") {
    const std::array<std::pair<std::shared_ptr<kinetra_lab::Store>, std::string>, 2> cases{{
        {std::make_shared<kinetra_lab::MemoryStore>(),
         R"({"format": "i4sim.blueprint", "version": 1, "name": "Line", "data": {}})"},
        {std::make_shared<FullStore>(),
         demo::scene_json(demo::builtin_layout(demo::Scenario::corridor), "Calm", "")},
    }};
    for (const auto &[store, file] : cases) {
        CAPTURE(file);
        auto files = std::make_shared<FakeFiles>();
        auto registration = data_row(store, files);
        kinetra::Camera2D camera;
        auto session = registration.create(camera, launcher::my_data_import);
        auto &wait = dynamic_cast<launcher::ImportWait &>(*session);
        files->file = file;
        files->pick = kinetra_lab::PageFiles::Choice::chosen;
        kinetra::SyntheticInput input;
        step(wait, input.next_frame());
        CHECK(wait.heading() == "NOT IMPORTED");
        CHECK(wait.text().find("nothing was imported.") != std::string::npos);
        CHECK(wait.text().find("starts again") == std::string::npos);
        step(wait, input.tap(kinetra::Key::enter).next_frame());
        CHECK(files->restarts == 0);
        CHECK(store->entries().empty());
    }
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

TEST_CASE("a preview plays each lab's built-ins on a memory that writes nothing, and Evo keeps its stills") {
    // A run over a store that remembers its settings, as a person's: a preview must neither become
    // Dotio's last difficulty nor write a settings file, a scene file or anything else.
    launcher::Options options{0, 42, 0};
    options.scene_files = true;
    options.settings = std::make_shared<kinetra_lab::RunSettings>(options.store);
    (void)options.store->write(
        kinetra_lab::scene_entry("demo", "mine"),
        demo::scene_json(demo::builtin_layout(demo::Scenario::gravity), "Mine", "A person's scene"));
    const auto before = options.store->entries();
    const auto registrations = launcher::applications(options);
    REQUIRE(registrations.size() == evo_row + 1);
    kinetra::SyntheticInput input;
    for (std::size_t application = 0; application < registrations.size(); ++application) {
        const auto &registration = registrations[application];
        REQUIRE(registration.preview);
        const auto &configurations = registration.choice.configurations;
        for (std::size_t index = 0; index < configurations.size(); ++index) {
            CAPTURE(registration.choice.name);
            CAPTURE(configurations[index]);
            kinetra::Camera2D camera;
            camera.viewport = {640, 360};
            auto preview = registration.preview(camera, index);
            // The built-ins of Demo, Dotio's difficulties and i4sim's blueprints play; a person's scenes,
            // SAVE AS FILE, i4sim's blueprint screen and Evo's worlds keep the still.
            const bool plays = (application == demo_row && index < demo::scenario_labels().size()) ||
                               application == dotio_row || (application == i4sim_row && index > 0);
            REQUIRE(static_cast<bool>(preview) == plays);
            if (!preview)
                continue;
            for (int frame = 0; frame < 3; ++frame)
                preview->advance(1.0 / 60.0, input.next_frame(), camera);
        }
    }
    CHECK(options.store->entries() == before);
    CHECK(options.settings->writes() == 0);
}

TEST_CASE("a preview's memory is silent and shares nothing it could change") {
    const auto run = kinetra_lab::guide_memory(std::make_shared<kinetra_lab::MemoryStore>(), "demo");
    const auto preview = kinetra_lab::preview_memory(run);
    CHECK(preview->silent);
    CHECK(kinetra_lab::silent_of(preview));
    CHECK_FALSE(kinetra_lab::silent_of(run));
    CHECK_FALSE(kinetra_lab::silent_of(nullptr));
    CHECK(preview->settings == nullptr);
    CHECK(preview->store != run->store);
    CHECK(preview->store->entries().empty());
    // CALM MODE is the run's; SOUND is a copy, which the preview cannot switch for the run.
    CHECK(preview->accessibility == run->accessibility);
    CHECK(preview->sound != run->sound);
    CHECK(preview->sound->volume == run->sound->volume);
}

namespace {
/// Every card of `registrations` that plays in the overlay, played through kinetra::SessionHost as
/// the launcher's menu does, for `frames` frames of 1/60 s each.
std::size_t play_every_preview(std::vector<kinetra::ApplicationRegistration> registrations, int frames) {
    std::vector<kinetra::LaunchSelection> cards;
    for (std::size_t application = 0; application < registrations.size(); ++application)
        for (std::size_t index = 0; index < registrations[application].choice.configurations.size(); ++index)
            cards.push_back({application, index});
    kinetra::SessionHost host(std::move(registrations));
    kinetra::Camera2D camera;
    camera.viewport = {1280, 720};
    std::size_t played = 0;
    for (const auto &card : cards) {
        host.preview(card, 1.0 / 60.0, camera);
        if (!host.preview_session())
            continue;
        ++played;
        for (int frame = 0; frame < frames; ++frame)
            host.preview(card, 1.0 / 60.0, camera);
        REQUIRE(host.preview_session());
    }
    host.preview(std::nullopt, 0, camera);
    CHECK_FALSE(host.preview_session());
    return played;
}
} // namespace

TEST_CASE("previews that play for seconds in the menu leave the run's store and settings alone") {
    // Four seconds per card through the host, as a person resting the pointer on one, after the
    // menu went over every card: a few frames of a session made by hand are not that.
    launcher::Options options{0, 42, 0};
    options.scene_files = true;
    options.settings = std::make_shared<kinetra_lab::RunSettings>(options.store);
    const auto before = options.store->entries();
    const auto played = play_every_preview(launcher::applications(options), 240);
    CHECK(played == demo::scenario_labels().size() + dotio::difficulty_names().size() +
                        launcher::applications(options)[i4sim_row].choice.configurations.size() - 1);
    CHECK(options.store->entries() == before);
    CHECK(options.settings->writes() == 0);
}

TEST_CASE("a scene file given to the launcher keeps its still in the overlay") {
    // `kinetra --scene FILE`: a person's own scene, as MY SCENES' are, so it does not play.
    launcher::Options options{0, 42, 0};
    options.demo_file =
        demo::read_scene(demo::scene_json(demo::builtin_layout(demo::Scenario::maze), "Mine", ""));
    const auto registrations = launcher::applications(options);
    const auto selection = launcher::scene_selection(options, registrations);
    kinetra::Camera2D camera;
    CHECK_FALSE(registrations[demo_row].preview(camera, selection.configuration));
}

TEST_CASE("a lab started alone gives its first session the run's log") {
    kinetra::Log log;
    launcher::Options options{0, 42, dotio::default_difficulty};
    options.log = &log;
    auto first = dotio::create_session(42, dotio::default_difficulty);
    const kinetra_lab::Session *lab = first.get();
    REQUIRE(lab->log() == nullptr);
    const auto registrations = launcher::alone(Variant::dotio, options, std::move(first));
    REQUIRE(registrations.size() == 1);
    CHECK(lab->log() == &log);
}

TEST_CASE("a lab started alone previews its cards without handing out its first session or saving") {
    // `kinetra_dotio`: the executable built the first session with the run's memory, which keeps
    // its settings; the menu's overlay must neither take that session nor write the difficulty.
    const auto store = std::make_shared<kinetra_lab::MemoryStore>();
    auto guide = kinetra_lab::guide_memory(store, "dotio");
    launcher::Options options{0, 42, dotio::default_difficulty};
    options.guide = guide;
    auto first = dotio::create_session(42, dotio::default_difficulty, guide);
    const auto *first_address = first.get();
    const auto before = store->entries();
    auto registrations = launcher::alone(Variant::dotio, options, std::move(first));
    REQUIRE(registrations.size() == 1);
    kinetra::SessionHost host(std::move(registrations));
    kinetra::Camera2D camera;
    camera.viewport = {1280, 720};
    const std::size_t other = dotio::default_difficulty == 0 ? 1 : 0;
    for (const std::size_t difficulty : {dotio::default_difficulty, other}) {
        const kinetra::LaunchSelection card{0, difficulty};
        for (int frame = 0; frame < 120; ++frame)
            host.preview(card, 1.0 / 60.0, camera);
        REQUIRE(host.preview_session());
        CHECK(host.preview_session() != first_address);
    }
    CHECK(store->entries() == before);
    CHECK(guide->settings->writes() == 0);
    host.start({0, dotio::default_difficulty}, camera);
    CHECK(host.session() == first_address);
    CHECK_FALSE(host.preview_session());
}

TEST_CASE("an i4sim blueprint still starts after its card played in the overlay") {
    // The preview and the start share the blueprint files: previewing must not use them up.
    auto registrations = launcher::applications({0, 42, 0});
    const auto cards = registrations[i4sim_row].choice.configurations.size();
    REQUIRE(cards > 1);
    kinetra::SessionHost host(std::move(registrations));
    kinetra::Camera2D camera;
    camera.viewport = {1280, 720};
    for (std::size_t index = 1; index < cards; ++index)
        host.preview(kinetra::LaunchSelection{i4sim_row, index}, 1.0 / 60.0, camera);
    host.preview(kinetra::LaunchSelection{i4sim_row, 0}, 1.0 / 60.0, camera);
    CHECK_FALSE(host.preview_session());
    for (std::size_t index = 0; index < cards; ++index) {
        CAPTURE(index);
        host.start({i4sim_row, index}, camera);
        REQUIRE(host.session());
        host.return_to_menu();
    }
}

TEST_CASE("every lab's settings panel has MY DATA, whose notice shows in the lab's place (#937)") {
    launcher::Options options{0, 42, 0};
    options.my_data = true;
    auto registrations = launcher::applications(options);
    REQUIRE(registrations.size() == 4);
    // Demo, Dotio, i4sim's factory (its blueprint screen has no panel) and Evo's first world, whose
    // founders go to school first (SchoolWait), finished here.
    const std::vector<std::pair<std::size_t, std::size_t>> starts{{std::size_t(Variant::demo), 0},
                                                                  {std::size_t(Variant::dotio), 0},
                                                                  {std::size_t(Variant::i4sim), 1},
                                                                  {std::size_t(Variant::evo), 0}};
    for (const auto &[lab, configuration] : starts) {
        CAPTURE(registrations[lab].choice.name);
        CAPTURE(configuration);
        kinetra::Camera2D camera;
        camera.viewport = {1280, 800};
        auto session = registrations[lab].create(camera, configuration);
        auto *with = dynamic_cast<launcher::WithMyData *>(session.get());
        REQUIRE(with);
        if (auto *school = dynamic_cast<launcher::SchoolWait *>(&with->lab()))
            school->finish(camera);
        CHECK(session->title() == with->lab().title());
        const auto frame = [&](const kinetra::Input &input) { session->advance(1.0 / 60, input, camera); };
        kinetra::SyntheticInput input;
        frame(input.tap(kinetra::Key::control).next_frame());
        // DATA FOLDER follows VOLUME, right below SOUND; the focus starts on none.
        for (std::size_t row = 0; row < kinetra_lab::settings_row("VOLUME") + 2; ++row)
            frame(input.tap(kinetra::Key::down).next_frame());
        CHECK_FALSE(with->notice());
        frame(input.tap(kinetra::Key::enter).next_frame());
        REQUIRE(with->notice());
        const auto *shown = dynamic_cast<const launcher::Notice *>(with->notice());
        REQUIRE(shown);
        CHECK(shown->heading() == "DATA FOLDER");
        CHECK_FALSE(session->close_on_escape());
        CHECK(session->request() == kinetra::SessionRequest::none);
        // Leaving the notice, here with the gamepad's A as a player with only a gamepad does, goes
        // back to the lab, not to its page.
        frame(input.next_frame());
        frame(input.tap(kinetra::Key::pad_a).next_frame());
        CHECK_FALSE(with->notice());
        CHECK(session->request() == kinetra::SessionRequest::none);
    }
}

namespace {
/// The lab's own session behind a registration's `session`: past MY DATA and, for Evo, the
/// schools' wait, which `camera` finishes. Null when it is no kinetra_lab::Session.
kinetra_lab::Session *lab_session(kinetra::Session &session, kinetra::Camera2D &camera) {
    kinetra::Session *lab = &session;
    if (auto *with = dynamic_cast<launcher::WithMyData *>(lab))
        lab = &with->lab();
    if (auto *school = dynamic_cast<launcher::SchoolWait *>(lab)) {
        school->finish(camera);
        lab = school->world();
    }
    return dynamic_cast<kinetra_lab::Session *>(lab);
}

/// The labs as their registrations start them, with the name their cards begin with.
const std::vector<std::tuple<std::size_t, std::size_t, std::string>> lab_starts{
    {demo_row, 0, "demo"}, {dotio_row, 0, "dotio"}, {i4sim_row, 1, "i4sim"}, {evo_row, 0, "evo"}};
} // namespace

TEST_CASE("every lab has an explain card for each row of its settings panel, VOLUME included (#355)") {
    launcher::Options options{0, 42, 0};
    const auto registrations = launcher::applications(options);
    bool statistics{}, debug{}, frame_times{};
    kinetra::Accessibility accessibility;
    kinetra::SoundSettings sound;
    for (const auto &[row, configuration, lab] : lab_starts) {
        CAPTURE(lab);
        kinetra::Camera2D camera;
        camera.viewport = {1280, 800};
        auto session = registrations[row].create(camera, configuration);
        const auto *own = lab_session(*session, camera);
        REQUIRE(own);
        const auto rows = kinetra_lab::with_cards(
            kinetra_lab::settings_rows(statistics, debug, frame_times, accessibility, sound, {}, {}), lab);
        CHECK(own->cards().contains(lab + ".settings.volume"));
        for (const auto &each : rows)
            std::visit(
                [&](const auto &labelled) {
                    if constexpr (requires { labelled.card; }) {
                        CAPTURE(labelled.card);
                        CHECK(own->cards().contains(labelled.card));
                    }
                },
                each);
    }
}

TEST_CASE("VOLUME set with the keys in a lab's settings panel is the run's, keeps SOUND on and "
          "lasts a restart (#355)") {
    namespace fs = std::filesystem;
    const fs::path folder =
        fs::temp_directory_path() /
        ("kinetra-volume-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::remove_all(folder);
    {
        launcher::Options first{0, 42, 0};
        first.store = std::make_shared<kinetra_lab::FolderStore>(folder);
        first.settings = std::make_shared<kinetra_lab::RunSettings>(first.store);
        const auto registrations = launcher::applications(first);
        REQUIRE(first.settings->sound()->volume == doctest::Approx(0.3f));
        kinetra::Camera2D camera;
        camera.viewport = {1280, 800};
        auto session = registrations[dotio_row].create(camera, 0);
        const auto frame = [&](const kinetra::Input &input) { session->advance(1.0 / 60, input, camera); };
        kinetra::SyntheticInput input;
        frame(input.tap(kinetra::Key::control).next_frame());
        // The focus starts on none: the first Down focuses the first row.
        for (std::size_t row = 0; row <= kinetra_lab::settings_row("VOLUME"); ++row)
            frame(input.tap(kinetra::Key::down).next_frame());
        frame(input.tap(kinetra::Key::right).next_frame());
        // One notch is 0.05.
        CHECK(first.settings->sound()->volume == doctest::Approx(0.35f));
        // Far past zero, it stops at silent and SOUND stays on.
        for (int notch = 0; notch < 30; ++notch)
            frame(input.tap(kinetra::Key::left).next_frame());
        CHECK(first.settings->sound()->volume == 0.0f);
        CHECK(first.settings->sound()->on);
        for (int notch = 0; notch < 3; ++notch)
            frame(input.tap(kinetra::Key::right).next_frame());
        CHECK(first.settings->sound()->volume == doctest::Approx(0.15f));
        // Another lab's VOLUME row moves the same value: one notch up from 0.15 is 0.2.
        session = registrations[demo_row].create(camera, 0);
        frame(input.tap(kinetra::Key::control).next_frame());
        for (std::size_t row = 0; row <= kinetra_lab::settings_row("VOLUME"); ++row)
            frame(input.tap(kinetra::Key::down).next_frame());
        frame(input.tap(kinetra::Key::right).next_frame());
        CHECK(first.settings->sound()->volume == doctest::Approx(0.2f));
    }
    {
        launcher::Options second{0, 42, 0};
        second.store = std::make_shared<kinetra_lab::FolderStore>(folder);
        const kinetra_lab::RunSettings settings(second.store);
        CHECK(settings.status() == kinetra_lab::Document::Read::read);
        CHECK(settings.sound()->volume == doctest::Approx(0.2f));
        CHECK(settings.sound()->on);
    }
    std::error_code ignored;
    fs::remove_all(folder, ignored);
}

TEST_CASE("the gamepad closes MY DATA's notices: A or B a notice, B the wait for IMPORT's file") {
    kinetra::Camera2D camera;
    kinetra::SyntheticInput input;
    const auto folder = data_row(std::make_shared<kinetra_lab::MemoryStore>());
    for (const auto key : {kinetra::Key::pad_a, kinetra::Key::pad_b}) {
        auto shown = folder.create(camera, 0);
        step(*shown, input.next_frame());
        CHECK(shown->request() == kinetra::SessionRequest::none);
        step(*shown, input.tap(key).next_frame());
        CHECK(shown->request() == kinetra::SessionRequest::configurations);
    }
    auto files = std::make_shared<FakeFiles>();
    const auto web = data_row(std::make_shared<kinetra_lab::MemoryStore>(), files);
    auto waiting = web.create(camera, launcher::my_data_import);
    step(*waiting, input.tap(kinetra::Key::pad_a).next_frame());
    CHECK(waiting->request() == kinetra::SessionRequest::none);
    step(*waiting, input.tap(kinetra::Key::pad_b).next_frame());
    CHECK(waiting->request() == kinetra::SessionRequest::configurations);
    // With a result, A leaves.
    auto refused = web.create(camera, launcher::my_data_import);
    files->file = "not a file of EXPORT";
    files->pick = kinetra_lab::PageFiles::Choice::chosen;
    step(*refused, input.next_frame());
    CHECK(dynamic_cast<launcher::ImportWait &>(*refused).heading() == "NOT IMPORTED");
    step(*refused, input.tap(kinetra::Key::pad_a).next_frame());
    CHECK(refused->request() == kinetra::SessionRequest::configurations);
    CHECK(files->restarts == 0);
}

TEST_CASE("a run without MY DATA, as a capture's, starts the labs' own sessions") {
    auto registrations = launcher::applications({0, 42, 0});
    kinetra::Camera2D camera;
    const auto session = registrations[std::size_t(Variant::demo)].create(camera, 0);
    CHECK(dynamic_cast<launcher::WithMyData *>(session.get()) == nullptr);
}

TEST_CASE("the tallest settings panel with MY DATA, measured against the overlay's scale") {
    // kinetra::SettingsOverlay::scale() sizes the panel for 228 x 440 panel pixels (SMB-M87/Kinetra#411,
    // SMB-M87/Kinetra#468). i4sim's panel is Lab's tallest: five lines of SIM CONTROLS, three of its own
    // and five shared under DEBUG CONTROLS. With both help sections open it was 361 high before MY DATA
    // and VOLUME and is at most 430 with them (DATA FOLDER's path wraps under its button), so it fits
    // 440 in every window. With the sections closed, or SIM CONTROLS alone open, it fits 333.
    const std::vector<std::string> sim(5, "WASD / ARROWS  MOVE"), debug(3, "1 - 6  TOGGLE LAYERS");
    const auto long_folder = fs::path("/home/someone/.local/share/kinetra-lab/profiles/default/data");
    for (const auto &data :
         {data_row(std::make_shared<kinetra_lab::FolderStore>(long_folder)),
          data_row(std::make_shared<kinetra_lab::MemoryStore>(), std::make_shared<FakeFiles>())}) {
        CAPTURE(data.rows[0].label);
        bool statistics{}, debug_mode{}, frame_times{};
        kinetra::Accessibility accessibility;
        kinetra::SoundSettings sound;
        kinetra::SettingsOverlay overlay(kinetra_lab::settings_rows(statistics, debug_mode, frame_times,
                                                                    accessibility, sound, sim, debug,
                                                                    data.rows),
                                         &debug_mode);
        kinetra::Camera2D camera;
        camera.viewport = {1280, 800};
        kinetra::SyntheticInput input;
        overlay.update(input.tap(kinetra::Key::control).next_frame(), camera);
        CHECK(2 * overlay.half_extent().x <= 228);
        CHECK(2 * overlay.half_extent().y <= 333);
        for (const auto *label : {"SIM CONTROLS", "DEBUG CONTROLS"}) {
            const auto row = kinetra_lab::settings_row(label, data.rows.size());
            overlay.update(input.move_to(overlay.row_point(camera.viewport, row)).click().next_frame(),
                           camera);
            REQUIRE(overlay.expanded(row));
            if (std::string_view(label) == "SIM CONTROLS")
                CHECK(2 * overlay.half_extent().y <= 333);
        }
        CHECK(2 * overlay.half_extent().y <= 430);
    }
}

namespace {
/// A lab's session that counts its frames, asks for `asks`, and on frame `press_on` presses
/// `row` of MY DATA, as its settings panel would.
struct FakeLab final : kinetra::Session {
    int frames{0}, press_on{-1};
    std::function<void()> row;
    kinetra::SessionRequest asks{kinetra::SessionRequest::none};
    bool escape_closes{true};

    void advance(double, const kinetra::Input &, kinetra::Camera2D &) override {
        if (++frames == press_on && row)
            row();
    }
    void render(kinetra::Runtime &) override {}
    std::string title() override { return "FAKE LAB"; }
    kinetra::SessionRequest request() const override { return asks; }
    bool close_on_escape() const override { return escape_closes; }
};

/// Registrations of a run a person started on the web page: MY DATA over `store` and `files`.
std::vector<kinetra::ApplicationRegistration> web_run(std::shared_ptr<kinetra_lab::Store> store,
                                                      std::shared_ptr<FakeFiles> files) {
    launcher::Options options{0, 42, 0};
    options.store = std::move(store);
    options.page_files = std::move(files);
    options.my_data = true;
    return launcher::applications(options);
}
} // namespace

TEST_CASE("WithMyData refuses a missing lab or a missing MY DATA") {
    const auto data =
        std::make_shared<launcher::MyData>(std::make_shared<kinetra_lab::MemoryStore>(), nullptr);
    CHECK_THROWS_AS(launcher::WithMyData(nullptr, data), std::invalid_argument);
    CHECK_THROWS_AS(launcher::WithMyData(std::make_unique<FakeLab>(), nullptr), std::invalid_argument);
}

TEST_CASE("WithMyData passes the lab's title, request and Escape through while no notice shows") {
    const auto data =
        std::make_shared<launcher::MyData>(std::make_shared<kinetra_lab::MemoryStore>(), nullptr);
    auto owned = std::make_unique<FakeLab>();
    auto &lab = *owned;
    launcher::WithMyData with(std::move(owned), data);
    kinetra::SyntheticInput input;
    step(with, input.next_frame());
    CHECK(lab.frames == 1);
    CHECK(with.title() == "FAKE LAB");
    CHECK_FALSE(with.notice());
    CHECK(&with.lab() == &lab);
    CHECK(with.close_on_escape());
    lab.escape_closes = false;
    CHECK_FALSE(with.close_on_escape());
    for (const auto request : {kinetra::SessionRequest::menu, kinetra::SessionRequest::configurations,
                               kinetra::SessionRequest::exit}) {
        lab.asks = request;
        CHECK(with.request() == request);
    }
}

TEST_CASE("while a notice of MY DATA shows, the lab stands still and nothing leaves the lab") {
    const auto data =
        std::make_shared<launcher::MyData>(std::make_shared<kinetra_lab::MemoryStore>(), nullptr);
    auto rows = data->rows();
    auto owned = std::make_unique<FakeLab>();
    auto &lab = *owned;
    lab.press_on = 2;
    lab.row = rows.at(0).on_press;
    launcher::WithMyData with(std::move(owned), data);
    kinetra::SyntheticInput input;
    step(with, input.next_frame());
    CHECK_FALSE(with.notice());
    // The frame of the press already ends with the notice in the lab's place.
    step(with, input.next_frame());
    REQUIRE(with.notice());
    CHECK(lab.frames == 2);
    // The lab asking to leave does not end the notice or the run while the notice shows.
    lab.asks = kinetra::SessionRequest::menu;
    CHECK(with.request() == kinetra::SessionRequest::none);
    CHECK_FALSE(with.close_on_escape());
    CHECK(with.title() == "FAKE LAB");
    for (int frame = 0; frame < 5; ++frame)
        step(with, input.next_frame());
    CHECK(lab.frames == 2);
    REQUIRE(with.notice());
    // Escape leaves the notice for the lab, which runs on from where it stood.
    step(with, input.tap(kinetra::Key::escape).next_frame());
    CHECK_FALSE(with.notice());
    CHECK(lab.frames == 2);
    CHECK(with.request() == kinetra::SessionRequest::menu);
    lab.asks = kinetra::SessionRequest::none;
    step(with, input.next_frame());
    CHECK(lab.frames == 3);
    CHECK_FALSE(with.notice());
}

TEST_CASE("a lab's IMPORT on the web page opens the picker in the frame of the press, and Escape goes back "
          "to the lab") {
    auto files = std::make_shared<FakeFiles>();
    auto registrations = web_run(std::make_shared<kinetra_lab::MemoryStore>(), files);
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    auto session = registrations[demo_row].create(camera, 0);
    auto *with = dynamic_cast<launcher::WithMyData *>(session.get());
    REQUIRE(with);
    const auto frame = [&](const kinetra::Input &input) { session->advance(1.0 / 60, input, camera); };
    kinetra::SyntheticInput input;
    frame(input.tap(kinetra::Key::control).next_frame());
    // EXPORT and IMPORT follow VOLUME, right below SOUND; the focus starts on none.
    for (std::size_t row = 0; row < kinetra_lab::settings_row("VOLUME") + 3; ++row)
        frame(input.tap(kinetra::Key::down).next_frame());
    CHECK(files->chosen_count == 0);
    frame(input.tap(kinetra::Key::enter).next_frame());
    CHECK(files->chosen_count == 1);
    REQUIRE(with->notice());
    const auto *wait = dynamic_cast<const launcher::ImportWait *>(with->notice());
    REQUIRE(wait);
    CHECK(wait->heading() == "IMPORT");
    CHECK_FALSE(session->close_on_escape());
    // Escape while the picker is open: back to the lab, not to Demo's page.
    frame(input.next_frame());
    frame(input.tap(kinetra::Key::escape).next_frame());
    CHECK_FALSE(with->notice());
    CHECK(session->request() == kinetra::SessionRequest::none);
    CHECK(files->restarts == 0);
    CHECK(files->downloads.empty());
}

TEST_CASE("a lab's EXPORT on the web page downloads the run's data in the frame of the press") {
    auto store = std::make_shared<kinetra_lab::MemoryStore>();
    REQUIRE(store->write("test/kept.txt", "{\"kept\": true}"));
    auto files = std::make_shared<FakeFiles>();
    auto registrations = web_run(store, files);
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    auto session = registrations[dotio_row].create(camera, 0);
    auto *with = dynamic_cast<launcher::WithMyData *>(session.get());
    REQUIRE(with);
    const auto frame = [&](const kinetra::Input &input) { session->advance(1.0 / 60, input, camera); };
    kinetra::SyntheticInput input;
    frame(input.tap(kinetra::Key::control).next_frame());
    for (std::size_t row = 0; row < kinetra_lab::settings_row("VOLUME") + 2; ++row)
        frame(input.tap(kinetra::Key::down).next_frame());
    frame(input.tap(kinetra::Key::enter).next_frame());
    REQUIRE(files->downloads.size() == 1);
    CHECK(files->downloads[0].first == std::string(kinetra_lab::export_entry));
    CHECK(files->downloads[0].second.find("test/kept.txt") != std::string::npos);
    CHECK(files->chosen_count == 0);
    REQUIRE(with->notice());
    const auto *shown = dynamic_cast<const launcher::Notice *>(with->notice());
    REQUIRE(shown);
    CHECK(shown->heading() == "EXPORTED");
}

TEST_CASE("every lab's cards page explains MY DATA's rows") {
    launcher::Options options{0, 42, 0};
    options.my_data = true;
    auto registrations = launcher::applications(options);
    // Evo's worlds start with their school (SchoolWait), which holds no cards: Evo is in its explain tests.
    const std::vector<std::tuple<std::size_t, std::size_t, std::string>> labs{
        {demo_row, 0, "demo"}, {dotio_row, 0, "dotio"}, {i4sim_row, 1, "i4sim"}};
    for (const auto &[lab, configuration, name] : labs) {
        CAPTURE(name);
        kinetra::Camera2D camera;
        auto session = registrations[lab].create(camera, configuration);
        auto *with = dynamic_cast<launcher::WithMyData *>(session.get());
        REQUIRE(with);
        const auto *own = dynamic_cast<const kinetra_lab::Session *>(&with->lab());
        REQUIRE(own);
        for (const auto *row : {"data_folder", "export", "import"}) {
            CAPTURE(row);
            CHECK(own->cards().contains(name + ".settings." + row));
        }
    }
}

TEST_CASE("every lab's start from the launcher goes into the run's log by its own category (#402)") {
    kinetra::Log log(kinetra::LogLevel::trace);
    const auto &ring = log.add_sink<kinetra::RingLogSink>(100);
    kinetra::testing::FailureArtifacts evidence;
    evidence.seed(42);
    evidence.log(ring);
    launcher::Options options{0, 42, 0};
    options.log = &log;
    const auto registrations = launcher::applications(options);
    // A configuration of each lab that starts at once: Evo's OPEN WORLD needs no school.
    const std::array<std::tuple<Variant, std::size_t, std::string_view>, 4> starts{
        {{Variant::demo, 2, "demo.session"},
         {Variant::dotio, 1, "dotio.session"},
         {Variant::i4sim, 0, "i4sim.session"},
         {Variant::evo, static_cast<std::size_t>(evo::Configuration::open_world), "evo.session"}}};
    kinetra::Camera2D camera;
    for (const auto &[variant, configuration, category] : starts) {
        const auto &registration = registrations.at(static_cast<std::size_t>(variant));
        const auto before = ring.records().size();
        const auto session = registration.create(camera, configuration);
        // The session writes to the run's log too: its time, its swaps and its events.
        const auto *lab = dynamic_cast<const kinetra_lab::Session *>(session.get());
        REQUIRE(lab != nullptr);
        CHECK(lab->log() == &log);
        REQUIRE(ring.records().size() == before + 1);
        const auto &record = ring.records().back();
        CAPTURE(category);
        CHECK(record.category == category);
        CHECK(record.message == "started");
        CHECK(record.level == kinetra::LogLevel::info);
        REQUIRE(record.fields.size() == 3);
        CHECK(record.fields[0] == kinetra::LogField("configuration", configuration));
        CHECK(record.fields[1] ==
              kinetra::LogField("name", registration.choice.configurations.at(configuration)));
        CHECK(record.fields[2] == kinetra::LogField("seed", std::uint32_t{42}));
    }
    // Without a log the registrations write nowhere and start the same.
    const auto quiet = launcher::applications({0, 42, 0});
    CHECK(quiet.at(static_cast<std::size_t>(Variant::dotio)).create(camera, 1) != nullptr);
    CHECK(ring.records().size() == 4);
}

TEST_CASE("every lab session the launcher starts sets the run's log time each frame, under MY DATA and after "
          "Evo's school (#424)") {
    kinetra::Log log(kinetra::LogLevel::trace);
    launcher::Options options{0, 42, 0};
    options.my_data = true;
    options.log = &log;
    const auto registrations = launcher::applications(options);
    // Demo, Dotio, i4sim's factory and Evo's first world, whose founders go to school first.
    const std::array<std::pair<Variant, std::size_t>, 4> starts{
        {{Variant::demo, 0}, {Variant::dotio, 0}, {Variant::i4sim, 1}, {Variant::evo, 0}}};
    for (const auto &[variant, configuration] : starts) {
        const auto &registration = registrations.at(static_cast<std::size_t>(variant));
        CAPTURE(registration.choice.name);
        kinetra::Camera2D camera;
        camera.viewport = {1280, 800};
        auto session = registration.create(camera, configuration);
        auto *with = dynamic_cast<launcher::WithMyData *>(session.get());
        REQUIRE(with);
        auto *school = dynamic_cast<launcher::SchoolWait *>(&with->lab());
        if (school)
            school->finish(camera);
        log.set_time({});
        kinetra::SyntheticInput input;
        for (int frame = 0; frame < 3; ++frame)
            session->advance(1.0 / 60, input.next_frame(), camera);
        // The session's frames count from 0, one per frame, whatever wraps it. finish() builds
        // Evo's world and runs its first frame (SchoolWait::found()), with the log already
        // attached: that is frame 0, so the three frames here are 1 to 3.
        CHECK(log.time().frame == (school ? 3U : 2U));
    }
}
