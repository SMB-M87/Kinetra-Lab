#include "demo/application.h"
#include "demo/presentation/scene_file.h"
#include "demo/presentation/session.h"
#include "demo/presentation/theme.h"
#include "demo/world/scene_layout.h"
#include "dotio/application.h"
#include "dotio/presentation/session.h"
#include "dotio/presentation/settings_file.h"
#include "dotio/presentation/theme.h"
#include "evo/application.h"
#include "evo/configuration.h"
#include "evo/open_world.h"
#include "evo/presentation/lab_view.h"
#include "evo/presentation/presentation.h"
#include "evo/presentation/session.h"
#include "evo/presentation/theme.h"
#include "evo/saves.h"
#include "i4sim/blueprint/blueprint.h"
#include "i4sim/blueprint/floor_edit.h"
#include "i4sim/presentation/floor_files.h"
#include "i4sim/presentation/theme.h"
#include "kinetra_lab/scene_file.h"
#include "kinetra_lab/session.h"
#include "kinetra_lab/settings.h"
#include "kinetra_lab/storage.h"
#include "kinetra_lab/testing/explain_session.h"
#include "kinetra_lab/testing/page_storage.h"
#include "kinetra_lab/testing/temporary_path.h"
#include "launcher/alone.h"
#include "launcher/applications.h"
#include "launcher/my_data.h"
#include "launcher/notice.h"
#include "launcher/png_reader.h"
#include "launcher/stills.h"
#include "reversi/opponents.h"
#include "reversi/presentation/ladder_file.h"
#include "reversi/presentation/layout.h"
#include "reversi/presentation/session.h"
#include "reversi/presentation/theme.h"
#include "skatepark/presentation/session.h"
#include "skatepark/presentation/theme.h"

#include <kinetra/runtime/settings_view.h>
#include <kinetra/simulation/log.h>
#include <kinetra/testing/failure_artifacts.h>
#include <kinetra/view/color_vision.h>
#include <kinetra/view/synthetic_input.h>
#include <kinetra/view/view_mode.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <memory>
#include <optional>
#include <set>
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
kinetra::Input click_at(kinetra::SyntheticInput &input, kinetra::Vec2 point) {
    return input.move_to(point).click().next_frame();
}
constexpr std::size_t dotio_row = static_cast<std::size_t>(Variant::dotio);
constexpr std::size_t demo_row = static_cast<std::size_t>(Variant::demo);
constexpr std::size_t evo_row = static_cast<std::size_t>(Variant::evo);
constexpr std::size_t reversi_row = static_cast<std::size_t>(Variant::reversi);
constexpr std::size_t skatepark_row = static_cast<std::size_t>(Variant::skatepark);
constexpr std::size_t i4sim_row = static_cast<std::size_t>(Variant::i4sim);
kinetra::Vec2 card_point(const kinetra::LaunchMenu &menu, kinetra::Vec2 viewport, std::size_t slot) {
    return menu.layout(viewport).card(slot).center();
}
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
}

TEST_CASE("the registrations follow the variant order") {
    const auto registrations = launcher::applications({0, 42, dotio::default_difficulty});
    REQUIRE(registrations.size() == 6);
    CHECK(registrations[std::size_t(Variant::demo)].choice.name == "DEMO");
    CHECK(registrations[std::size_t(Variant::dotio)].choice.name == "DOTIO");
    CHECK(registrations[std::size_t(Variant::i4sim)].choice.name == "I4SIM");
    CHECK(registrations[std::size_t(Variant::evo)].choice.name == "EVO");
    CHECK(registrations[std::size_t(Variant::reversi)].choice.name == "REVERSI");
    CHECK(registrations[std::size_t(Variant::skatepark)].choice.name == "SKATEPARK");
}

TEST_CASE("every lab registers its own look, Calm with an accent of its own") {
    namespace ui = kinetra::ui;
    const std::array looks{demo::theme(), dotio::theme(),   i4sim::theme(),
                           evo::theme(),  reversi::theme(), skatepark::theme()};
    const auto registrations = launcher::applications({0, 42, dotio::default_difficulty});
    REQUIRE(registrations.size() == looks.size());
    std::array<kinetra::Color, looks.size()> accents{};
    for (std::size_t lab = 0; lab < looks.size(); ++lab) {
        CAPTURE(registrations[lab].choice.name);
        REQUIRE(registrations[lab].theme);
        CHECK_MESSAGE(same(registrations[lab].theme->colors.accent, looks[lab].colors.accent),
                      "the launcher starts the lab in another look than its own");
        CHECK(same(looks[lab].colors.surface, ui::default_theme().colors.surface));
        CHECK(same(looks[lab].colors.text, ui::default_theme().colors.text));
        for (std::size_t category = 0; category < looks[lab].colors.categories.size(); ++category)
            CHECK(same(looks[lab].colors.categories[category],
                       ui::default_theme().colors.categories[category]));
        accents[lab] = looks[lab].colors.accent;
    }
    CHECK_MESSAGE(!kinetra::find_clash(accents), "two labs' accents merge for a color vision");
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

TEST_CASE("the launcher's bindings hold the run's calm, the guide's when it is set") {
    launcher::Options options;
    CHECK_FALSE(launcher::launcher_bindings(options).accessibility);
    options.settings = std::make_shared<kinetra_lab::RunSettings>(options.store);
    auto bound = launcher::launcher_bindings(options);
    CHECK(bound.accessibility == options.settings->accessibility());
    CHECK(bound.menu_action == launcher::bindings.menu_action);
    CHECK(bound.escape_closes_menu == launcher::bindings.escape_closes_menu);
    CHECK(bound.exits == launcher::bindings.exits);
    options.settings->accessibility()->calm = true;
    CHECK(bound.accessibility->calm);
    options.guide = std::make_shared<kinetra_lab::GuideMemory>();
    CHECK(launcher::launcher_bindings(options).accessibility == options.guide->accessibility);
}

namespace {
std::vector<std::uint8_t> committed_still(std::string_view name) {
    std::ifstream file(std::filesystem::path(KINETRA_LAB_PREVIEWS) / (std::string(name) + ".png"),
                       std::ios::binary);
    REQUIRE(file);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}
}

TEST_CASE("the launcher reads a committed still") {
    const auto png = launcher::read_png(committed_still("demo-doorway"));
    REQUIRE(png.width == 480);
    REQUIRE(png.height == 270);
    REQUIRE(png.rgba.size() == std::size_t{480} * 270 * 4);
    const auto pixel = [&png](std::size_t x, std::size_t y) {
        const auto *at = png.rgba.data() + (((y * 480) + x) * 4);
        return std::array<int, 4>{at[0], at[1], at[2], at[3]};
    };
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
        bytes[18] ^= 1;
    }
    SUBCASE("the image data") {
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
    CHECK(launcher::still_name("i4sim", "1680x960 +") == "i4sim-1680x960-plus");
    CHECK(launcher::still_name("i4sim", "a - ") == "i4sim-a-minus");
    CHECK(launcher::still_name("demo", " Two  groups! ") == "demo-two-groups");
}

namespace {
void check_card_stills(const kinetra::LaunchChoice &choice, std::string_view lab,
                       const std::vector<kinetra::LaunchEntry> &entries, std::vector<std::string> &names) {
    for (const auto &entry : entries) {
        if (entry.configuration) {
            const auto name = launcher::still_name(lab, choice.configurations.at(*entry.configuration));
            CAPTURE(name);
            REQUIRE(entry.preview);
            if (entry.name == "NEW FLOOR" || entry.name == "OPEN A FILE") {
                CHECK_MESSAGE(!launcher::still(name), "i4sim paints this card itself");
                continue;
            }
            CHECK(entry.preview == launcher::still(name));
            CHECK(entry.preview->width() == 480);
            CHECK(entry.preview->height() == 270);
            names.push_back(name);
        }
        check_card_stills(choice, lab, entry.entries, names);
    }
}
}

TEST_CASE("every card of a lab's pages shows its own still, and every still has a card") {
    const auto registrations = launcher::applications({0, 42, dotio::default_difficulty});
    constexpr std::array<std::string_view, 6> labs{"demo", "dotio", "i4sim", "evo", "reversi", "skatepark"};
    std::vector<std::string> names;
    for (std::size_t lab = 0; lab < labs.size(); ++lab) {
        const auto &choice = registrations.at(lab).choice;
        CAPTURE(choice.name);
        const auto before = names.size();
        check_card_stills(choice, labs[lab], choice.entries, names);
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
    CHECK(dotio_choice.configurations == std::vector<std::string>{"EASY", "MEDIUM", "HARD", "LEGENDARY"});
    CHECK(dotio_choice.default_configuration == 2);
    CHECK(launcher::selection(Variant::dotio, {0, 42, 2}).configuration == 2);
    CHECK(launcher::selection(Variant::demo, {0, 42, 2}).configuration == 0);
}

TEST_CASE("Dotio's last card plays LEGENDARY in one pick and saves it as the last difficulty" *
          doctest::test_suite("long")) {
    launcher::Options options{0, 42, dotio::default_difficulty};
    options.store = std::make_shared<kinetra_lab::MemoryStore>();
    options.settings = std::make_shared<kinetra_lab::RunSettings>(options.store);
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

TEST_CASE(
    "Evo offers one large world at four places, then the open world, and starts with one line in the meadow "
    "(#1204, #615)") {
    using launcher::EvoHabitat;
    const launcher::Options options{0, 42, dotio::default_difficulty};
    const auto registrations = launcher::applications(options);
    const auto &choice = registrations[evo_row].choice;
    REQUIRE(choice.configurations ==
            std::vector<std::string>{"ONE LINE", "MAZE", "RIFT", "RIVER", "OPEN WORLD"});
    CHECK(choice.configurations[std::size_t(EvoHabitat::one_line)] == "ONE LINE");
    CHECK(choice.configurations[std::size_t(EvoHabitat::maze)] == "MAZE");
    CHECK(choice.configurations[std::size_t(EvoHabitat::rift)] == "RIFT");
    CHECK(choice.configurations[std::size_t(EvoHabitat::river)] == "RIVER");
    CHECK(choice.configurations[std::size_t(EvoHabitat::open_world)] == "OPEN WORLD");
    CHECK(choice.default_configuration == std::size_t(EvoHabitat::one_line));
    const auto selection = launcher::selection(Variant::evo, options);
    CHECK(selection.application == evo_row);
    CHECK(selection.configuration == std::size_t(EvoHabitat::one_line));
}

TEST_CASE("REVERSI is on the menu's second page, and its page starts a game against Random") {
    const launcher::Options options{0, 42, dotio::default_difficulty};
    const auto registrations = launcher::applications(options);
    const kinetra::Vec2 viewport{1280, 800};
    kinetra::LaunchMenu menu(kinetra::SessionHost(launcher::applications(options)).choices());
    kinetra::SyntheticInput input;
    CHECK(menu.layout(viewport).pages == 2);
    CHECK_FALSE(pick(menu, input, viewport, reversi_row));
    CHECK(menu.page_title() == "REVERSI");
    const auto picked = pick(menu, input, viewport, std::size_t(reversi::Opponent::random));
    REQUIRE(picked);
    CHECK(picked->application == reversi_row);
    CHECK(picked->configuration == std::size_t(reversi::Opponent::random));
    CHECK(launcher::selection(Variant::reversi, options).application == reversi_row);
    kinetra::Camera2D camera;
    const auto session = registrations[reversi_row].create(camera, picked->configuration);
    REQUIRE(session);
    CHECK(session->title() == "Reversi");
}

TEST_CASE("SKATEPARK is on the menu's second page, and its card starts the ride") {
    const launcher::Options options{0, 42, dotio::default_difficulty};
    const auto registrations = launcher::applications(options);
    const kinetra::Vec2 viewport{1280, 800};
    kinetra::LaunchMenu menu(kinetra::SessionHost(launcher::applications(options)).choices());
    kinetra::SyntheticInput input;
    CHECK_FALSE(pick(menu, input, viewport, skatepark_row));
    CHECK(menu.page_title() == "SKATEPARK");
    const auto picked = pick(menu, input, viewport, 0);
    REQUIRE(picked);
    CHECK(picked->application == skatepark_row);
    CHECK(launcher::selection(Variant::skatepark, options).application == skatepark_row);
    kinetra::Camera2D camera;
    camera.viewport = viewport;
    const auto session = registrations[skatepark_row].create(camera, picked->configuration);
    const auto *ride = dynamic_cast<const skatepark::RideSession *>(session.get());
    REQUIRE(ride);
    CHECK(ride->view() == skatepark::RideView::behind);
}

TEST_CASE("REVERSI plays the seed the launcher was given, with Black for you, at every start") {
    const auto registrations = launcher::applications({0, 1234, dotio::default_difficulty});
    for (int start = 0; start < 2; ++start) {
        CAPTURE(start);
        kinetra::Camera2D camera;
        const auto session = registrations[reversi_row].create(camera, 0);
        const auto *game = dynamic_cast<const reversi::Session *>(session.get());
        REQUIRE(game);
        CHECK(game->table().match().settings() ==
              reversi::MatchSettings{
                  .seed = 1234, .opponent = reversi::Opponent::random, .human = reversi::Side::black});
        CHECK(game->table().match().moves().empty());
    }
}

TEST_CASE("REVERSI starts the opponent and color it was given, and the color you chose last after that") {
    launcher::Options options{0, 42, dotio::default_difficulty};
    options.reversi_opponent = reversi::Opponent::strategist;
    options.reversi_color = reversi::Side::white;
    CHECK(launcher::selection(Variant::reversi, options).configuration ==
          std::size_t(reversi::Opponent::strategist));
    const auto registrations = launcher::applications(options);
    CHECK(registrations[reversi_row].choice.default_configuration ==
          std::size_t(reversi::Opponent::strategist));
    const auto human = [&] {
        kinetra::Camera2D camera;
        const auto session = registrations[reversi_row].create(camera, 0);
        const auto *game = dynamic_cast<const reversi::Session *>(session.get());
        REQUIRE(game);
        return game->table().match().settings().human;
    };
    CHECK(human() == reversi::Side::white);
    CHECK(human() == reversi::Side::white);
    CHECK(reversi::save_color(*options.store, reversi::Side::black));
    CHECK(human() == reversi::Side::black);
}

TEST_CASE("each opponent's card tells your games against it, and the menu reads them again") {
    const launcher::Options options{0, 42, dotio::default_difficulty};
    const auto registrations = launcher::applications(options);
    const auto &reversi_lab = registrations[reversi_row];
    for (std::size_t card = 0; card < reversi::opponent_count; ++card)
        CHECK(reversi_lab.choice.entries.at(card).text == reversi::opponent_cards.at(card).idea);
    REQUIRE(reversi::keep_result(*options.store, reversi::Opponent::greedy, reversi::Result::won));
    REQUIRE(reversi::keep_result(*options.store, reversi::Opponent::greedy, reversi::Result::lost));
    REQUIRE(reversi_lab.refresh);
    const auto again = reversi_lab.refresh();
    REQUIRE(again.entries.size() == reversi::opponent_count);
    CHECK(again.entries.at(1).text.starts_with("1 won, 0 drawn, 1 lost. "));
    CHECK(again.entries.at(1).text.ends_with(reversi::opponent_cards.at(1).idea));
    CHECK(again.entries.at(0).text == reversi::opponent_cards.at(0).idea);
}

TEST_CASE("a game of REVERSI from the menu is on its opponent's card, and on the ladder of the next game") {
    const launcher::Options options{0, 42, dotio::default_difficulty};
    const auto registrations = launcher::applications(options);
    const auto &reversi_lab = registrations[reversi_row];
    const auto greedy = std::size_t(reversi::Opponent::greedy);
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    const auto layout = reversi::layout_for(camera.viewport);
    {
        const auto session = reversi_lab.create(camera, greedy);
        const auto *game = dynamic_cast<const reversi::Session *>(session.get());
        REQUIRE(game);
        kinetra::SyntheticInput input;
        session->advance(1.0 / 60, input.next_frame(), camera);
        const auto first = static_cast<reversi::Square>(std::countr_zero(game->table().match().choices()));
        for (const kinetra::Vec2 point : {layout.square(first).center(), layout.give_up.center()}) {
            input.move_to(point).click();
            session->advance(1.0 / 60, input.next_frame(), camera);
        }
        REQUIRE(game->table().match().given_up());
    }
    REQUIRE(reversi_lab.refresh);
    const auto again = reversi_lab.refresh();
    CHECK(again.entries.at(greedy).text.starts_with("0 won, 0 drawn, 1 lost. "));
    CHECK(again.entries.at(greedy + 1).text == reversi::opponent_cards.at(greedy + 1).idea);
    const auto next = reversi_lab.create(camera, std::size_t(reversi::Opponent::solver));
    const auto *game = dynamic_cast<const reversi::Session *>(next.get());
    REQUIRE(game);
    CHECK(game->ladder().tally(reversi::Opponent::greedy) == reversi::Tally{.lost = 1});
    CHECK(game->ladder().tally(reversi::Opponent::solver) == reversi::Tally{});
}

TEST_CASE("--habitat and --start name the four starts, and every name an earlier launcher used has one") {
    using launcher::EvoHabitat;
    CHECK(launcher::evo_habitat_name(EvoHabitat::one_line) == "one-line");
    CHECK(launcher::evo_habitat_name(EvoHabitat::maze) == "maze");
    CHECK(launcher::evo_habitat_name(EvoHabitat::rift) == "rift");
    CHECK(launcher::evo_habitat_name(EvoHabitat::river) == "river");
    CHECK(launcher::evo_habitat_name(EvoHabitat::open_world) == "release-world");
    for (std::size_t index = 0; index < launcher::evo_habitat_count; ++index) {
        const auto habitat = static_cast<EvoHabitat>(index);
        CHECK(launcher::evo_habitat_named(launcher::evo_habitat_name(habitat)) == habitat);
    }
    const std::array<std::pair<std::string_view, EvoHabitat>, 10> earlier{
        {{"ada-s-line", EvoHabitat::one_line},
         {"open-world", EvoHabitat::one_line},
         {"meadow", EvoHabitat::one_line},
         {"meadow-with-hunters", EvoHabitat::one_line},
         {"meadow-with-camps", EvoHabitat::one_line},
         {"settlers", EvoHabitat::one_line},
         {"maze", EvoHabitat::maze},
         {"maze-with-hunters", EvoHabitat::maze},
         {"rift", EvoHabitat::rift},
         {"rift-with-tools", EvoHabitat::rift}}};
    for (const auto &[name, habitat] : earlier) {
        CAPTURE(name);
        CHECK(launcher::evo_habitat_named(name) == habitat);
    }
    for (const auto start : evo::all_regions) {
        CAPTURE(evo::region_name(start));
        CHECK(launcher::evo_habitat_at(start) == launcher::evo_habitat_named(evo::region_name(start)));
    }
    CHECK_THROWS_AS(launcher::evo_habitat_named("lake"), std::invalid_argument);
    CHECK_THROWS_AS(launcher::evo_habitat_named("RIVER"), std::invalid_argument);
    launcher::Options options{0, 42, dotio::default_difficulty};
    options.evo_habitat = EvoHabitat::river;
    const auto selection = launcher::selection(Variant::evo, options);
    CHECK(selection.application == evo_row);
    CHECK(selection.configuration == std::size_t(EvoHabitat::river));
}

TEST_CASE("Evo's page is a card per place, the four on one page and the open world on the second (#615)") {
    const kinetra::Vec2 viewport{1280, 800};
    auto menu = lab_menu();
    menu.show_configurations({evo_row, std::size_t(launcher::EvoHabitat::maze)});
    REQUIRE(menu.depth() == 1);
    CHECK(menu.page_title() == "EVO");
    REQUIRE(menu.row_count() == launcher::evo_habitat_count);
    CHECK(menu.row_name(menu.selected()) == "MAZE");
    for (std::size_t card = 0; card < launcher::evo_cards.size(); ++card)
        CHECK(launcher::evo_card(launcher::evo_cards[card]) == card);
    CHECK(menu.row_name(0) == "ONE LINE");
    CHECK(menu.row_name(1) == "MAZE");
    CHECK(menu.row_name(2) == "RIFT");
    CHECK(menu.row_name(3) == "RIVER");
    CHECK(menu.row_name(4) == "OPEN WORLD");
    for (const kinetra::Vec2 screen :
         {kinetra::Vec2{390, 844}, kinetra::Vec2{844, 390}, kinetra::Vec2{1920, 1080}}) {
        CAPTURE(screen.x);
        const auto layout = menu.layout(screen);
        CHECK(layout.pages == 2);
        const auto box = [](const kinetra::ui::Rect &rect) {
            return kinetra::Aabb{rect.corner, rect.corner + rect.size};
        };
        for (std::size_t one = 0; one < evo::region_count; ++one) {
            const auto card = layout.card(one);
            CHECK(card.left() >= 0);
            CHECK(card.right() <= screen.x);
            CHECK(card.top() >= layout.top_bar.bottom());
            CHECK(card.bottom() <= screen.y);
            CHECK_FALSE(box(card).overlaps(box(layout.launcher_button)));
            for (std::size_t other = one + 1; other < evo::region_count; ++other)
                CHECK_FALSE(box(card).overlaps(box(layout.card(other))));
        }
    }
    menu.show_configurations({evo_row, std::size_t(launcher::EvoHabitat::river)});
    CHECK(menu.row_name(menu.selected()) == "RIVER");
    CHECK(menu.page() == 0);
    menu.show_configurations({evo_row, std::size_t(launcher::EvoHabitat::open_world)});
    CHECK(menu.row_name(menu.selected()) == "OPEN WORLD");
    CHECK(menu.page() == 1);
    kinetra::SyntheticInput keys;
    menu.update(keys.tap(kinetra::Key::m).next_frame(), viewport);
    CHECK_MESSAGE(menu.depth() == 0, "M did not return to the list: Evo's page has none below it");
}

TEST_CASE("the EVO tile on the first page shows the still of the card Evo's page opens on") {
    const auto registrations = launcher::applications({0, 42, dotio::default_difficulty});
    const auto &choice = registrations[evo_row].choice;
    REQUIRE(choice.preview);
    const auto opened = choice.configurations.at(choice.default_configuration);
    CHECK(opened == "ONE LINE");
    CHECK(choice.preview == launcher::still(launcher::still_name("evo", opened)));
}

TEST_CASE("each of Evo's starts shows its explain card on its card") {
    const auto registrations = launcher::applications({0, 42, dotio::default_difficulty});
    const auto &cards = registrations[evo_row].choice.entries;
    REQUIRE(cards.size() == launcher::evo_habitat_count);
    for (std::size_t card = 0; card < cards.size(); ++card) {
        const auto habitat = launcher::evo_cards[card];
        CAPTURE(card);
        REQUIRE(cards[card].configuration == std::size_t(habitat));
        CHECK(cards[card].entries.empty());
        evo::WorldSettings open;
        open.habitat = evo::Habitat::open;
        const auto explain = evo::world_explain_card(
            card < evo::region_count ? evo::regions_settings(evo::all_regions.at(card)) : open);
        CHECK(cards[card].text.find(explain.what) != std::string::npos);
        CHECK(cards[card].text.find(explain.try_this) != std::string::npos);
    }
}

TEST_CASE("the place that is filled on the map from the start is the one its card names") {
    const auto registrations = launcher::applications({0, 42, dotio::default_difficulty});
    const auto &evo_lab = registrations[evo_row];
    for (const kinetra::Vec2 viewport : {kinetra::Vec2{390, 844}, kinetra::Vec2{1280, 800}})
        for (std::size_t card = 0; card < evo::region_count; ++card) {
            kinetra::LaunchMenu menu(kinetra::SessionHost(launcher::applications({0, 42})).choices());
            kinetra::SyntheticInput input;
            REQUIRE_FALSE(pick(menu, input, viewport, evo_row));
            const std::string label(menu.row_name(card));
            CAPTURE(label);
            const auto picked = pick(menu, input, viewport, card);
            REQUIRE(picked);
            REQUIRE(picked->application == evo_row);
            kinetra::Camera2D camera;
            camera.viewport = viewport;
            const auto session = evo_lab.create(camera, picked->configuration);
            session->advance(0, input.next_frame(), camera);
            const auto &application = dynamic_cast<evo::Session &>(*session).application();
            const auto content = evo::map_content(application, evo::theme(), evo::camera_view(camera));
            std::vector<std::string> filled;
            for (const auto &place : content.places)
                if (place.reached)
                    filled.emplace_back(place.name);
            CHECK(filled == std::vector<std::string>{label == "ONE LINE" ? "HOME" : label});
        }
}

TEST_CASE("the OPEN WORLD card goes on with the release's stored world by a press on its page (#615)") {
    std::vector<std::string> places;
    launcher::Options options{0, 42, dotio::default_difficulty};
    options.evo_started = [&](evo::Region start) { places.emplace_back(evo::region_name(start)); };
    const auto registrations = launcher::applications(options);
    for (const kinetra::Vec2 viewport : {kinetra::Vec2{390, 844}, kinetra::Vec2{1280, 800}}) {
        CAPTURE(viewport.x);
        auto menu = lab_menu();
        kinetra::SyntheticInput input;
        REQUIRE_FALSE(pick(menu, input, viewport, evo_row));
        const auto picked = pick(menu, input, viewport, launcher::evo_card(launcher::EvoHabitat::open_world));
        REQUIRE(picked);
        CHECK(picked->configuration == std::size_t(launcher::EvoHabitat::open_world));
        kinetra::Camera2D camera;
        camera.viewport = viewport;
        camera.position = {40, -7};
        const auto session = registrations[evo_row].create(camera, picked->configuration);
        const auto &application = dynamic_cast<evo::Session &>(*session).application();
        CHECK(application.world().fingerprint() == evo::stored_open_world().fingerprint());
        CHECK_FALSE(application.one_line());
        CHECK(application.newcomers().empty());
        CHECK(application.hunter_founder());
        CHECK(camera.position == kinetra::Vec2{});
        const auto ticks = application.world().ticks();
        for (int frame = 0; frame < 30; ++frame)
            session->advance(1.0 / 60, input.next_frame(), camera);
        CHECK(application.world().ticks() > ticks);
    }
    CHECK_MESSAGE(places.empty(), "the open world has no start to tell");
    options.evo_habitat = launcher::EvoHabitat::open_world;
    options.evo_after = 1;
    kinetra::Camera2D camera;
    const auto later = launcher::applications(options)[evo_row].create(
        camera, launcher::selection(Variant::evo, options).configuration);
    const auto &world = dynamic_cast<evo::Session &>(*later).application().world();
    CHECK(world.ticks() == evo::stored_open_world().ticks() +
                               static_cast<std::uint64_t>(evo::ticks_per_second(world.settings())));
}

TEST_CASE(
    "the four places of the large world have carcasses, and the OPEN WORLD card has none (#615, #637)") {
    const auto registrations = launcher::applications({0, 42, dotio::default_difficulty});
    for (const auto habitat : launcher::evo_cards) {
        CAPTURE(launcher::evo_habitat_name(habitat));
        kinetra::Camera2D camera;
        camera.viewport = {1280, 800};
        const auto session = registrations[evo_row].create(camera, static_cast<std::size_t>(habitat));
        const auto &world = dynamic_cast<evo::Session &>(*session).application().world();
        const bool open = habitat == launcher::EvoHabitat::open_world;
        CHECK((world.settings().habitat == evo::Habitat::open) == open);
        CHECK(world.settings().carcasses.on == !open);
        CHECK((world.carcasses() != nullptr) == !open);
        CHECK_FALSE(world.settings().growth.on);
    }
}

TEST_CASE("with a stored open world of your own SEND goes there, and the card still opens the release's "
          "(#615)") {
    launcher::Options options{0, 42, dotio::default_difficulty};
    auto own = evo::stored_open_world();
    for (int tick = 0; tick < 7; ++tick)
        own.tick();
    REQUIRE_FALSE(evo::saves::save_world(*options.store, own, "20261225-120000").empty());
    const auto registrations = launcher::applications(options);
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    const auto card =
        registrations[evo_row].create(camera, static_cast<std::size_t>(launcher::EvoHabitat::open_world));
    CHECK(dynamic_cast<evo::Session &>(*card).application().world().fingerprint() ==
          evo::stored_open_world().fingerprint());

    const auto session =
        registrations[evo_row].create(camera, static_cast<std::size_t>(launcher::EvoHabitat::one_line));
    auto &lab = dynamic_cast<evo::Session &>(*session);
    auto &application = lab.application();
    kinetra::SyntheticInput input;
    const auto frames = [&](int count) {
        for (int frame = 0; frame < count; ++frame)
            session->advance(1.0 / 60, input.next_frame(), camera);
    };
    frames(1);
    application.set_view(evo::View::lab);
    application.touch(evo::HandTool::hunters,
                      application.world().creatures().front().position + kinetra::Vec2{2, 0});
    application.set_view(evo::View::play);
    application.ups = 1200;
    for (int frame = 0; frame < 3000 && !lab.end_screen(); ++frame)
        frames(1);
    REQUIRE_MESSAGE(lab.end_screen(), "the pack did not end the line");
    application.ups = evo::Application::real_time_ups;
    frames(60);
    const auto &entries = lab.explained().entries();
    const auto send =
        std::ranges::find_if(entries, [](const auto &entry) { return entry.card == "evo.end.send"; });
    REQUIRE(send != entries.end());
    input.move_to(send->rect.center()).click();
    frames(1);
    REQUIRE(application.world().arrivals()[0]);
    CHECK_MESSAGE(application.world().arrivals()[0]->tick == own.ticks(), "the line is in your own world");
}

TEST_CASE("SEND at the end of a run from an Evo card arrives in the open world with the line in it (#615)") {
    launcher::Options options{0, 42, dotio::default_difficulty};
    options.my_data = true;
    const auto registrations = launcher::applications(options);
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    const auto session =
        registrations[evo_row].create(camera, static_cast<std::size_t>(launcher::EvoHabitat::one_line));
    auto *with = dynamic_cast<launcher::WithMyData *>(session.get());
    REQUIRE(with);
    auto &lab = dynamic_cast<evo::Session &>(with->lab());
    auto &application = lab.application();
    kinetra::SyntheticInput input;
    const auto frames = [&](int count) {
        for (int frame = 0; frame < count; ++frame)
            session->advance(1.0 / 60, input.next_frame(), camera);
    };
    frames(1);
    application.set_view(evo::View::lab);
    REQUIRE(application.tool_available(evo::HandTool::hunters));
    application.touch(evo::HandTool::hunters,
                      application.world().creatures().front().position + kinetra::Vec2{2, 0});
    application.set_view(evo::View::play);
    application.ups = 1200;
    for (int frame = 0; frame < 3000 && !lab.end_screen(); ++frame)
        frames(1);
    REQUIRE_MESSAGE(lab.end_screen(), "the pack did not end the line");
    application.ups = evo::Application::real_time_ups;
    frames(60);
    const std::string name(application.line_name());
    std::optional<kinetra::ui::Rect> send;
    for (const auto &entry : lab.explained().entries())
        if (entry.card == "evo.end.send")
            send = entry.rect;
    REQUIRE(send);
    CHECK(application.world().carcasses() != nullptr);
    CHECK_FALSE(application.bodies().empty());
    input.move_to(send->center()).click();
    frames(1);
    CHECK_MESSAGE(application.world().carcasses() == nullptr, "the open world took the run's carcasses");
    CHECK_MESSAGE(application.bodies().empty(), "a body of the run lies in the open world");
    CHECK(session->request() == kinetra::SessionRequest::none);
    CHECK_FALSE(lab.end_screen());
    const auto &world = application.world();
    CHECK(world.settings().habitat == evo::Habitat::open);
    REQUIRE(world.arrivals()[0]);
    CHECK(world.arrivals()[0]->name == name);
    REQUIRE(application.newcomers().size() == 1);
    CHECK(application.newcomers().front().living == evo::newcomer_count);
    REQUIRE(application.selected());
    CHECK(application.selected_name() == name);
    const auto ticks = world.ticks();
    frames(120);
    CHECK(world.ticks() > ticks + 100);
    input.tap(kinetra::Key::control);
    frames(2);
    CHECK_MESSAGE(
        std::ranges::any_of(lab.explained().entries(),
                            [](const auto &entry) { return entry.card == "evo.settings.let_one_in"; }),
        "the settings of the open world let another creature in");
    const auto again =
        registrations[evo_row].create(camera, static_cast<std::size_t>(launcher::EvoHabitat::open_world));
    auto &fresh = dynamic_cast<evo::Session &>(dynamic_cast<launcher::WithMyData &>(*again).lab());
    CHECK_MESSAGE(fresh.application().world().fingerprint() == evo::stored_open_world().fingerprint(),
                  "the card kept the line of an earlier window");
}

TEST_CASE("every card of a lab's page starts a configuration and says what") {
    const auto registrations = launcher::applications({0, 42, dotio::default_difficulty});
    for (const auto app : {demo_row, dotio_row, i4sim_row, evo_row, reversi_row, skatepark_row}) {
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

TEST_CASE("i4sim's page is NEW FLOOR and OPEN A FILE, then a card per showcase scene, then per blueprint") {
    const auto registrations = launcher::applications({0, 42, dotio::default_difficulty});
    const auto &choice = registrations[i4sim_row].choice;
    const auto catalog = i4sim::catalog_cards(i4sim::default_blueprint_directory());
    REQUIRE(catalog.size() == 11);
    CHECK(std::count_if(catalog.begin(), catalog.end(), [](const auto &card) { return card.showcase; }) == 6);
    CHECK(catalog.front().showcase);
    REQUIRE(choice.configurations.size() == catalog.size() + 3);
    REQUIRE(choice.entries.size() == catalog.size() + 2);
    CHECK(choice.entries[0].name == "NEW FLOOR");
    CHECK(choice.entries[0].configuration == catalog.size() + 1);
    CHECK(choice.entries[1].name == "OPEN A FILE");
    CHECK(choice.entries[1].configuration == catalog.size() + 2);
    for (std::size_t card = 0; card < catalog.size(); ++card) {
        CAPTURE(card);
        CHECK(choice.entries[card + 2].configuration == card + 1);
        CHECK(choice.configurations[card + 1] == catalog[card].name);
    }
    INFO("configuration 0, on no card, opens the blueprint screen, as `kinetra --i4sim` does");
    CHECK(launcher::selection(Variant::i4sim, {0, 42, 0}).configuration == 0);
}

TEST_CASE("i4sim's page lists your floors after NEW FLOOR, and again after each visit") {
    launcher::Options options{0, 42, dotio::default_difficulty};
    options.store = std::make_shared<kinetra_lab::MemoryStore>();
    i4sim::FloorFiles files(options.store);
    const auto keep = [&files] {
        auto file = files.fresh(i4sim::starting_floor("ANY"));
        const auto floor = *file.floor;
        REQUIRE(files.save(file, floor));
        return file;
    };
    const auto first = keep();
    REQUIRE(options.store->write("i4sim/floors/broken.json", "{ broken"));
    const auto registrations = launcher::applications(options);
    const auto &registration = registrations[i4sim_row];
    REQUIRE(registration.refresh);
    const auto names = [](const kinetra::LaunchChoice &choice) {
        std::vector<std::string> result;
        for (std::size_t card = 0; card < 5; ++card)
            result.push_back(choice.entries.at(card).name);
        return result;
    };
    CHECK(names(registration.choice) ==
          std::vector<std::string>{"NEW FLOOR", "OPEN A FILE", "MY FLOOR 1", "broken.json", ""});
    CHECK_FALSE(registration.choice.entries[3].configuration);
    CHECK(registration.choice.entries[2].preview);
    const auto mine = registration.choice.entries[2].configuration.value();
    CHECK(registration.choice.configurations.at(mine) == "MY FLOOR 1");
    kinetra::Camera2D camera;
    const auto status = [](const std::unique_ptr<kinetra::Session> &session) {
        return dynamic_cast<kinetra_lab::Session &>(*session).status();
    };
    CHECK(status(registration.create(camera, registration.choice.entries[0].configuration.value())) ==
          "Editing | MY FLOOR 2");
    CHECK(status(registration.create(camera, mine)) == "Loadscreen");
    CHECK(status(registration.preview(camera, mine)) == "MY FLOOR 1 | RUNNING");
    CHECK_FALSE(registration.preview(camera, registration.choice.entries[0].configuration.value()));

    keep();
    auto now = registration.refresh();
    CHECK(std::ranges::count(names(now), "MY FLOOR 2") == 1);
    CHECK(std::ranges::find(now.entries, "MY FLOOR 1", &kinetra::LaunchEntry::name)->configuration == mine);
    auto visit = registration.create(camera, mine);
    auto &session = dynamic_cast<kinetra_lab::Session &>(*visit);
    kinetra::SyntheticInput input;
    camera.viewport = {1280, 720};
    kinetra_lab::testing::run(session, input, camera, 2);
    for (const auto *row : {"i4sim.floor.delete", "i4sim.floor.delete_it"}) {
        const auto place = kinetra_lab::testing::rect_of(session, row);
        REQUIRE(place.has_value());
        input.move_to(place->center()).click();
        kinetra_lab::testing::run(session, input, camera, 3);
    }
    CHECK_FALSE(options.store->read(first.entry));
    now = registration.refresh();
    CHECK(names(now) ==
          std::vector<std::string>{"NEW FLOOR", "OPEN A FILE", "MY FLOOR 2", "broken.json", ""});
    CHECK(status(registration.create(camera, mine)).starts_with("Loadscreen | This floor is gone"));
    CHECK_FALSE(registration.preview(camera, mine));
}

TEST_CASE("difficulty names parse and unknown names are rejected") {
    CHECK(dotio::difficulty_index("easy") == 0);
    CHECK(dotio::difficulty_index("medium") == dotio::default_difficulty);
    CHECK(dotio::difficulty_index("hard") == 2);
    CHECK(dotio::difficulty_index("legendary") == 3);
    CHECK_THROWS_AS(dotio::difficulty_index("impossible"), std::invalid_argument);
}

TEST_CASE("Demo offers its thirteen scenarios and starts the selected scene" * doctest::test_suite("long")) {
    const launcher::Options options{0, 42, 0, 2};
    const auto registrations = launcher::applications(options);
    const auto &registration = registrations[demo_row];
    const auto builtins = demo::scenario_labels().size();
    REQUIRE(registration.choice.configurations.size() == builtins);
    CHECK(std::vector<std::string>(registration.choice.configurations.begin(),
                                   registration.choice.configurations.begin() +
                                       static_cast<std::ptrdiff_t>(builtins)) ==
          std::vector<std::string>{"TERRAIN", "GRAVITY", "MAZE", "DOORWAY", "CORRIDOR", "CROSSING", "CIRCLE",
                                   "BOTTLENECK", "CHAOS", "FLEET", "SWARM", "RALLY", "RUSH HOUR"});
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
                                             "BOTTLENECK", "CHAOS", "FLEET", "SWARM", "RALLY", "RUSH HOUR",
                                             "TERRAIN"});
    CHECK(menu.row_name(menu.selected()) == "MAZE");
    CHECK(menu.layout(viewport).pages == 4);
    CHECK_FALSE(press(kinetra::Key::m));
    CHECK(menu.depth() == 0);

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
    namespace fs = std::filesystem;
    const fs::path folder = kinetra_lab::testing::unique_temporary_path("kinetra-restart");
    fs::remove_all(folder);
    kinetra::Camera2D camera;
    {
        launcher::Options first{0, 42, 0};
        first.store = std::make_shared<kinetra_lab::FolderStore>(folder);
        first.settings = std::make_shared<kinetra_lab::RunSettings>(first.store);
        const auto registrations = launcher::applications(first);
        auto session = registrations[demo_row].create(camera, 0);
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
constexpr const char *broken_demo =
    R"({"format": "demo.scene", "version": 1, "name": "Broken", "data": {"a": 1, "b": 1, "c": 1, "d": 1,)"
    R"( "e": 1, "f": 1, "g": 1, "h": 1}})";

const kinetra::LaunchEntry *row_named(const std::vector<kinetra::LaunchEntry> &rows,
                                      const std::string &name) {
    const auto row =
        std::find_if(rows.begin(), rows.end(), [&](const auto &entry) { return entry.name == name; });
    return row == rows.end() ? nullptr : &*row;
}
const std::vector<kinetra::LaunchEntry> &
demo_build(const std::vector<kinetra::ApplicationRegistration> &registrations) {
    return registrations[demo_row].choice.entries;
}
const std::vector<kinetra::LaunchEntry> &
dotio_page(const std::vector<kinetra::ApplicationRegistration> &registrations) {
    return registrations[dotio_row].choice.entries;
}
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
}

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

    const auto demo_index = *demo_mine[1].configuration;
    CHECK(registrations[demo_row].choice.configurations.at(demo_index) == "MY CORRIDOR");
    const auto demo_session = start(registrations[demo_row], demo_index);
    CHECK_FALSE(notice(demo_session));
    CHECK(demo_session->title().find("My corridor") != std::string::npos);
    (void)store->write("demo/scenes/corridor.json", broken_demo);
    const auto changed = start(registrations[demo_row], demo_index);
    REQUIRE(notice(changed));
    CHECK(notice(changed)->heading() == "CANNOT START");
    CHECK(notice(changed)->text().find(" more") != std::string::npos);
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
    (void)store->write("demo/scenes/corridor.json", "my own text");
    const auto registrations = launcher::applications(options);
    const auto *save = row_named(demo_build(registrations), launcher::save_as_file_row);
    REQUIRE(save);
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

TEST_CASE("MY SCENES starts a version 1 scene and one with waves, and says when a file is newer (#911)") {
    launcher::Options options{0, 42, 0};
    options.scene_files = true;
    auto store = std::make_shared<kinetra_lab::MemoryStore>();
    options.store = store;
    const auto file = [](int version, std::string_view name, const nlohmann::json &rules) {
        return kinetra_lab::encode_scene(demo::scene_format, version, name, "",
                                         {{"agents", {{-8, 0}}}, {"rules", rules}});
    };
    const nlohmann::json wave{
        {"enter", {{"agents", 3}, {"area", {{-21, -6}, {-17, 0}}}, {"stops", {{19, -2}}}}}};
    (void)store->write(
        "demo/scenes/a.json",
        R"({"format": "demo.scene", "version": 1, "name": "A", "data": {"agents": [[-8, 0]]}})");
    (void)store->write("demo/scenes/b.json", file(2, "B", nlohmann::json::array({wave})));
    (void)store->write("demo/scenes/c.json", file(3, "C", nlohmann::json::array()));
    (void)store->write("demo/scenes/d.json", file(2, "D", nlohmann::json::array({{{"at", 2}}})));
    const auto registrations = launcher::applications(options);
    const auto *mine = row_named(demo_build(registrations), launcher::my_scenes_row);
    REQUIRE(mine);
    REQUIRE(mine->entries.size() == 4);
    for (std::size_t scene = 0; scene < 2; ++scene) {
        CAPTURE(mine->entries[scene].text);
        REQUIRE(mine->entries[scene].configuration);
        CHECK_FALSE(notice(start(registrations[demo_row], *mine->entries[scene].configuration)));
    }
    CHECK_FALSE(mine->entries[2].configuration);
    CHECK(mine->entries[2].text.find("3 is newer than this build reads (2)") != std::string::npos);
    CHECK_FALSE(mine->entries[3].configuration);
    CHECK(mine->entries[3].text.find("/data/rules/0: needs an action") != std::string::npos);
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
    options.scene_files = true;
    const auto listing = launcher::applications(options);
    const auto listed = launcher::scene_selection(options, listing);
    CHECK(listed.configuration == demo::scenario_labels().size());
    CHECK(listing[demo_row].choice.configurations.at(listed.configuration) == "MINE");
}

TEST_CASE("a scene saved in one run is listed in the next") {
    namespace fs = std::filesystem;
    const fs::path folder = kinetra_lab::testing::unique_temporary_path("kinetra-scenes");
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
std::optional<std::size_t> my_scene(const kinetra::LaunchChoice &demo, const std::string &name) {
    const auto *mine = row_named(demo.entries, launcher::my_scenes_row);
    if (!mine)
        return std::nullopt;
    for (const auto &card : mine->entries)
        if (card.configuration && demo.configurations.at(*card.configuration) == name)
            return card.configuration;
    return std::nullopt;
}
}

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

    kinetra::Camera2D camera;
    kinetra::SyntheticInput input;
    host.start({demo_row, *corridor->configuration}, camera);
    CHECK(host.step(0, input.next_frame(), camera, menu) == kinetra::SessionStep::running);
    CHECK(host.step(0, input.tap(kinetra::Key::enter).next_frame(), camera, menu) ==
          kinetra::SessionStep::menu);
    CHECK(menu.application() == demo_row);
    CHECK(menu.configuration() == *corridor->configuration);
    const auto after = host.choices()[demo_row];
    const auto saved = my_scene(after, "CORRIDOR");
    REQUIRE(saved);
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

    (void)store->write("demo/scenes/broken.json", good("Fixed"));
    store->remove("demo/scenes/middle.json");
    const auto third = demo.refresh();
    const auto fixed = my_scene(third, "FIXED");
    REQUIRE(fixed);
    CHECK(*fixed > *added);
    CHECK_FALSE(my_scene(third, "RENAMED"));
    CHECK(third.configurations.size() == second.configurations.size());
    CHECK(my_scene(third, "ADDED") == added);
    const auto &third_cards = row_named(third.entries, launcher::my_scenes_row)->entries;
    REQUIRE(third_cards.size() == 3);
    CHECK(third_cards[0].name == "RENAMED");
    CHECK_FALSE(third_cards[0].configuration);
    CHECK(third_cards[0].text.find("no longer exists") != std::string::npos);
    const auto gone = start(demo, *middle);
    REQUIRE(notice(gone));
    CHECK(notice(gone)->text().find("no longer exists") != std::string::npos);
    CHECK(start(demo, *fixed)->title().find("Fixed") != std::string::npos);
    CHECK(third.preview == first.preview);
    CHECK(third.entries.size() == first.entries.size());

    CHECK_FALSE(launcher::applications({0, 42, 0})[demo_row].refresh);
}

namespace {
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
}

TEST_CASE("a data folder that cannot be read costs REVERSI its counts, not its cards or its games") {
    auto store = std::make_shared<FailingStore>();
    REQUIRE(reversi::keep_result(store->kept, reversi::Opponent::random, reversi::Result::won));
    launcher::Options options{0, 42, dotio::default_difficulty};
    options.store = store;
    const auto registrations = launcher::applications(options);
    const auto &reversi_lab = registrations[reversi_row];
    store->fail_read = true;
    CHECK(reversi_lab.refresh().entries.at(0).text == reversi::opponent_cards.at(0).idea);
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    CHECK(reversi_lab.create(camera, 0));
    store->fail_read = false;
    CHECK(reversi_lab.refresh().entries.at(0).text.starts_with("1 won, 0 drawn, 0 lost. "));
}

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
    options.scene_files = true;
    const auto with_files = launcher::applications(options);
    CHECK(row_named(demo_build(with_files), launcher::my_scenes_row));
    CHECK(registrations[dotio_row].choice.configurations == dotio::difficulty_names());
    REQUIRE(dotio_page(with_files).size() == dotio::difficulty_names().size());
    for (std::size_t card = 0; card < dotio_page(with_files).size(); ++card)
        CHECK(dotio_page(with_files)[card].configuration == card);
}

namespace {
std::string demo_scene(const std::string &name) {
    return demo::scene_json(demo::builtin_layout(demo::Scenario::maze), name, "");
}
launcher::Options listing(std::shared_ptr<kinetra_lab::Store> store) {
    launcher::Options options{0, 42, 0};
    options.scene_files = true;
    options.store = std::move(store);
    return options;
}
}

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
    host.return_to_menu();
    host.refresh(demo_row, menu);
    CHECK(menu.configuration() == *b);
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
    menu.show_configurations({demo_row, *zebra});
    kinetra::SyntheticInput input;
    const kinetra::Vec2 viewport{1280, 720};
    const auto played = menu.update(input.tap(kinetra::Key::enter).next_frame(), viewport);
    REQUIRE(played);
    REQUIRE(played->configuration == *zebra);
    kinetra::Camera2D camera;
    host.start(*played, camera);

    (void)store->write("demo/scenes/aardvark.json", demo_scene("Aardvark"));
    host.return_to_menu();
    host.refresh(demo_row, menu);
    REQUIRE(my_scene(host.choices()[demo_row], "AARDVARK"));
    CHECK(menu.application() == demo_row);
    CHECK(menu.configuration() == *zebra);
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

struct FakeFiles final : kinetra_lab::PageFiles {
    std::vector<std::pair<std::string, std::string>> downloads;
    std::vector<std::string> media_types;
    bool refuse_download{false};
    int chosen_count{0}, restarts{0};
    kinetra_lab::FileWanted wanted;
    kinetra_lab::TakenIn pick;

    void choose_text(std::string text) {
        pick = {kinetra_lab::TakenIn::State::chosen, "chosen.json", std::move(text)};
    }

    bool download(std::string_view name, std::string_view bytes, std::string_view media_type) override {
        if (refuse_download)
            return false;
        downloads.emplace_back(name, bytes);
        media_types.emplace_back(media_type);
        return true;
    }
    void choose(const kinetra_lab::FileWanted &asked) override {
        ++chosen_count;
        wanted = asked;
        pick = {};
    }
    kinetra_lab::TakenIn chosen() override { return pick; }
    void restart() override { ++restarts; }
};

struct DataRows {
    std::shared_ptr<launcher::MyData> data;
    std::vector<kinetra::ActionRow> rows;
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

void step(kinetra::Session &session, const kinetra::Input &input) {
    kinetra::Camera2D camera;
    session.advance(1.0 / 60, input, camera);
}
}

TEST_CASE("a floor of i4sim opened from the launcher downloads its file through the page") {
    launcher::Options options{0, 42, dotio::default_difficulty};
    options.store = std::make_shared<kinetra_lab::MemoryStore>();
    const auto page = std::make_shared<FakeFiles>();
    options.page_files = page;
    i4sim::FloorFiles files(options.store);
    auto file = files.fresh(i4sim::starting_floor("ANY"));
    REQUIRE(files.save(file, i4sim::starting_floor("ANY")));
    const auto registrations = launcher::applications(options);
    const auto &registration = registrations[i4sim_row];
    kinetra::Camera2D camera;
    camera.viewport = {1280, 720};
    const auto visit = registration.create(camera, registration.choice.entries[2].configuration.value());
    auto &session = dynamic_cast<kinetra_lab::Session &>(*visit);
    kinetra::SyntheticInput input;
    kinetra_lab::testing::run(session, input, camera, 2);
    const auto row = kinetra_lab::testing::rect_of(session, "i4sim.floor.save_file");
    REQUIRE(row.has_value());
    input.move_to(row->center()).click();
    kinetra_lab::testing::run(session, input, camera, 3);
    REQUIRE(page->downloads.size() == 1);
    CHECK(page->downloads[0].first == "i4sim-my-floor-1.json");
    CHECK(i4sim::parse_blueprint(page->downloads[0].second, "page") == *file.floor);
}

TEST_CASE("OPEN A FILE on i4sim's page asks the page for a file, and the opened floor is listed") {
    launcher::Options options{0, 42, dotio::default_difficulty};
    options.store = std::make_shared<kinetra_lab::MemoryStore>();
    const auto page = std::make_shared<FakeFiles>();
    options.page_files = page;
    const auto registrations = launcher::applications(options);
    const auto &registration = registrations[i4sim_row];
    const auto card = registration.choice.entries[1].configuration.value();
    kinetra::Camera2D camera;
    camera.viewport = {1280, 720};
    CHECK_FALSE(registration.preview(camera, card));
    CHECK(page->chosen_count == 0);
    const auto visit = registration.create(camera, card);
    kinetra::SyntheticInput input;
    auto &session = dynamic_cast<kinetra_lab::Session &>(*visit);
    kinetra_lab::testing::run(session, input, camera, 2);
    CHECK(page->chosen_count == 1);
    page->choose_text(i4sim::format_blueprint(i4sim::starting_floor("FRIEND")));
    kinetra_lab::testing::run(session, input, camera, 2);
    CHECK(kinetra_lab::testing::rect_of(session, "i4sim.floor.panel").has_value());
    CHECK(registration.refresh().entries.at(2).name == "FRIEND");
}

TEST_CASE("MY DATA on the desktop has one row that names the data folder") {
    const auto folder = fs::temp_directory_path() / "kinetra_lab_my_data";
    const auto data = data_row(std::make_shared<kinetra_lab::FolderStore>(folder));
    REQUIRE(data.rows.size() == 1);
    const auto &row = data.rows[0];
    CHECK(row.label == "DATA FOLDER");
    const auto path = folder.lexically_normal().make_preferred().string();
    CHECK(row.info == path);
    kinetra::Camera2D camera;
    const auto shown = data.create(camera, 0);
    REQUIRE(notice(shown));
    CHECK(notice(shown)->heading() == "DATA FOLDER");
    CHECK(notice(shown)->text().find(path) != std::string::npos);
    CHECK(notice(shown)->text().find("copy that folder") != std::string::npos);
    CHECK_FALSE(data.data->take());
    CHECK_FALSE(fs::exists(folder));

    const auto memory = data_row(std::make_shared<kinetra_lab::MemoryStore>());
    CHECK(memory.rows[0].info == "NOT KEPT");
    CHECK(notice(memory.create(camera, 0))->text().find("memory only") != std::string::npos);
}

namespace {
class FileListener final : public kinetra::Session {
  public:
    explicit FileListener(std::vector<std::string> &heard) : heard_(heard) {}
    void advance(double, const kinetra::Input &input, kinetra::Camera2D &) override {
        if (input.file)
            heard_.push_back(input.file->path);
    }
    void render(kinetra::Runtime &) override {}
    std::string title() override { return "listener"; }

  private:
    std::vector<std::string> &heard_;
};
}

TEST_CASE("a file chosen while MY DATA's notice is open reaches the lab once, after the notice (#475)") {
    auto data = data_row(std::make_shared<kinetra_lab::MemoryStore>());
    std::vector<std::string> heard;
    launcher::WithMyData with(std::make_unique<FileListener>(heard), data.data);
    kinetra::SyntheticInput input;
    data.rows[0].on_press();
    step(with, input.next_frame());
    REQUIRE(with.notice());

    step(with, input.choose_file("held.txt").next_frame());
    step(with, input.next_frame());
    CHECK(with.notice());
    CHECK(heard.empty());
    step(with, input.tap(kinetra::Key::pad_a).next_frame());
    REQUIRE_FALSE(with.notice());

    SUBCASE("in the lab's first frame") {
        step(with, input.next_frame());
        step(with, input.next_frame());
        CHECK(heard == std::vector<std::string>{"held.txt"});
    }
    SUBCASE("a newer answer in that frame goes first") {
        step(with, input.choose_file("newer.txt").next_frame());
        step(with, input.next_frame());
        CHECK(heard == std::vector<std::string>{"newer.txt"});
    }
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
    REQUIRE(registration.rows.size() == 3);
    CHECK(registration.rows[launcher::my_data_export].label == "EXPORT");
    CHECK(registration.rows[launcher::my_data_import].label == "IMPORT");
    CHECK(registration.rows[launcher::my_data_browser].label == "THIS BROWSER");

    kinetra::Camera2D camera;
    const auto exported = registration.create(camera, launcher::my_data_export);
    REQUIRE(notice(exported));
    CHECK(notice(exported)->heading() == "EXPORTED");
    CHECK(notice(exported)->text().find("Downloaded kinetra-lab-data.json: 2 entries, ") == 0);
    REQUIRE(files->downloads.size() == 1);
    CHECK(files->downloads[0].first == "kinetra-lab-data.json");
    CHECK(files->media_types == std::vector<std::string>{"application/json"});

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

    other_files->choose_text(files->downloads[0].second);
    step(*wait, input.next_frame());
    CHECK(wait->heading() == "IMPORTED");
    CHECK(wait->text() == "Imported 2 entries: 1 replaced, 1 new.\nThe page starts again to use it.");
    CHECK(other->entries() == store->entries());
    CHECK(other->read("test/one.txt") == "{\"calm\": true}");
    CHECK(other_files->restarts == 0);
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
    files->choose_text(
        R"({"format": "kinetra-lab.export", "version": 2, "data": {"entries": {"test/one.txt": "x"}}})");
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
class FullStore final : public kinetra_lab::Store {
  private:
    std::optional<std::string> load(const std::string &) const override { return std::nullopt; }
    bool save(const std::string &, std::string_view) override { return false; }
    void erase(const std::string &) override {}
    std::vector<kinetra_lab::StoreEntry> list() const override { return {}; }
};
}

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
    const auto again = launcher::import_file(store, demo_text);
    CHECK(again.added == std::vector<std::string>{"demo/scenes/big-maze-2-2.json"});
    CHECK(store.read("demo/scenes/big-maze-2.json") == demo_text);

    const auto demo_scenes = kinetra_lab::user_scenes(store, "demo", demo::scene_format,
                                                      demo::scene_migrations(), demo::read_scene_data);
    REQUIRE(demo_scenes.size() == 2);
    CHECK(demo_scenes[0].problems.empty());

    const auto broken = launcher::import_file(store, R"({"format": "demo.scene", "version": 1, "data": {}})");
    CHECK(broken.added == std::vector<std::string>{"demo/scenes/scene.json"});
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
    CHECK(*friends == demo::scenario_labels().size());
    CHECK(start(demo, *friends)->title().find("Friend's") != std::string::npos);
}

TEST_CASE("MY DATA's IMPORT refuses a file of another format, and says when the browser is full") {
    kinetra_lab::MemoryStore store;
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
    files->choose_text(demo::scene_json(demo::builtin_layout(demo::Scenario::corridor), "Hard", ""));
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
    const auto climbing = launcher::import_file(store, scene(R"("../../settings")"));
    CHECK(climbing.added == std::vector<std::string>{"demo/scenes/settings.json"});
    CHECK(store.read("demo/settings.json") == "mine");
    const auto shared = launcher::import_file(store, scene(R"("Big Maze #2")"));
    CHECK(shared.added == std::vector<std::string>{"demo/scenes/big-maze-2-2.json"});
    CHECK(store.read("demo/scenes/big-maze-2.json") == "my own Big Maze 2");
    for (const auto *name : {R"("")", "42", "null", R"(["Maze"])"}) {
        CAPTURE(name);
        kinetra_lab::MemoryStore fresh;
        const auto nameless = launcher::import_file(fresh, scene(name));
        CHECK(nameless.status == kinetra_lab::ImportResult::Status::imported);
        CHECK(nameless.added == std::vector<std::string>{"demo/scenes/scene.json"});
        CHECK(nameless.message == "Imported Demo's scene Scene as demo/scenes/scene.json. It is kept in this "
                                  "browser; the launcher lists your own scenes in a later version.");
    }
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
    files->choose_text(text);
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
        files->choose_text(file);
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
    files->pick = {kinetra_lab::TakenIn::State::cancelled};
    step(*cancelled, input.next_frame());
    CHECK(cancelled->request() == kinetra::SessionRequest::configurations);

    auto escaped = registration.create(camera, launcher::my_data_import);
    step(*escaped, input.next_frame());
    CHECK(escaped->request() == kinetra::SessionRequest::none);
    step(*escaped, input.tap(kinetra::Key::escape).next_frame());
    CHECK(escaped->request() == kinetra::SessionRequest::configurations);
    CHECK(files->restarts == 0);
}

TEST_CASE("MY DATA's IMPORT asks for JSON of at most 64 MB, and says why it took no file (#475)") {
    auto store = std::make_shared<kinetra_lab::MemoryStore>();
    (void)store->write("test/one.txt", "mine");
    auto files = std::make_shared<FakeFiles>();
    auto registration = data_row(store, files);
    kinetra::Camera2D camera;
    kinetra::SyntheticInput input;
    for (const auto &refused :
         {kinetra_lab::taken_too_large("film.json", 64 * kinetra_lab::budgets::megabyte),
          kinetra_lab::taken_unread("film.json")}) {
        CAPTURE(refused.refusal);
        auto session = registration.create(camera, launcher::my_data_import);
        CHECK(files->wanted.limit == 64 * kinetra_lab::budgets::megabyte);
        CHECK(kinetra_lab::accepted_files(files->wanted) == ".json,application/json");
        auto &wait = dynamic_cast<launcher::ImportWait &>(*session);
        files->pick = refused;
        step(wait, input.next_frame());
        CHECK(wait.heading() == "NOT IMPORTED");
        CHECK(wait.text() == refused.refusal + " Nothing was imported.");
        step(wait, input.tap(kinetra::Key::enter).next_frame());
        CHECK(files->restarts == 0);
        CHECK(wait.request() == kinetra::SessionRequest::configurations);
    }
    CHECK(store->entries().size() == 1);
    CHECK(store->read("test/one.txt") == "mine");
}

TEST_CASE("MY DATA's IMPORT takes a file that starts with a byte-order mark (#475)") {
    const std::string mark = "\xEF\xBB\xBF";
    kinetra_lab::MemoryStore store;
    const auto scene = demo::scene_json(demo::builtin_layout(demo::Scenario::corridor), "Marked", "");
    CHECK(launcher::import_file(store, mark + scene).added ==
          std::vector<std::string>{"demo/scenes/marked.json"});
    const auto scenes = kinetra_lab::user_scenes(store, "demo", demo::scene_format, demo::scene_migrations(),
                                                 demo::read_scene_data);
    REQUIRE(scenes.size() == 1);
    CHECK(scenes[0].problems.empty());

    kinetra_lab::MemoryStore elsewhere;
    CHECK(launcher::import_file(elsewhere, mark + kinetra_lab::export_bundle(store).text).status ==
          kinetra_lab::ImportResult::Status::imported);
    CHECK(elsewhere.entries().size() == 1);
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

TEST_CASE("MY DATA's EXPORT names the file a browser refused, keeps the data and works on the next press "
          "(#475)") {
    auto store = std::make_shared<kinetra_lab::MemoryStore>();
    auto files = std::make_shared<FakeFiles>();
    auto registration = data_row(store, files);
    kinetra::Camera2D camera;
    (void)store->write("test/one.txt", "{}");
    files->refuse_download = true;
    const auto refused = registration.create(camera, launcher::my_data_export);
    CHECK(notice(refused)->text() == "This browser refused the download of kinetra-lab-data.json.");
    CHECK(store->read("test/one.txt") == "{}");
    files->refuse_download = false;
    const auto exported = registration.create(camera, launcher::my_data_export);
    CHECK(notice(exported)->heading() == "EXPORTED");
    REQUIRE(files->downloads.size() == 1);
    CHECK(files->downloads[0].second == kinetra_lab::export_bundle(*store).text);
}

TEST_CASE("a preview plays each lab's built-ins on a memory that writes nothing, and Evo, Reversi "
          "and Skatepark keep their stills" *
          doctest::test_suite("long")) {
    launcher::Options options{0, 42, 0};
    options.scene_files = true;
    options.settings = std::make_shared<kinetra_lab::RunSettings>(options.store);
    (void)options.store->write(
        kinetra_lab::scene_entry("demo", "mine"),
        demo::scene_json(demo::builtin_layout(demo::Scenario::gravity), "Mine", "A person's scene"));
    const auto before = options.store->entries();
    const auto registrations = launcher::applications(options);
    REQUIRE(registrations.size() == skatepark_row + 1);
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
            const bool plays =
                (application == demo_row && index < demo::scenario_labels().size()) ||
                application == dotio_row ||
                (application == i4sim_row && index > 0 && configurations[index] != "NEW FLOOR" &&
                 configurations[index] != "OPEN A FILE");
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
    CHECK(preview->accessibility == run->accessibility);
    CHECK(preview->sound != run->sound);
    CHECK(preview->sound->volume == run->sound->volume);
}

namespace {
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
}

TEST_CASE("previews that play for seconds in the menu leave the run's store and settings alone" *
          doctest::test_suite("long")) {
    launcher::Options options{0, 42, 0};
    options.scene_files = true;
    options.settings = std::make_shared<kinetra_lab::RunSettings>(options.store);
    const auto before = options.store->entries();
    const auto played = play_every_preview(launcher::applications(options), 240);
    CHECK(played == demo::scenario_labels().size() + dotio::difficulty_names().size() +
                        launcher::applications(options)[i4sim_row].choice.configurations.size() - 3);
    CHECK(options.store->entries() == before);
    CHECK(options.settings->writes() == 0);
}

TEST_CASE("a scene file given to the launcher keeps its still in the overlay") {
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

TEST_CASE("an i4sim blueprint still starts after its card played in the overlay" *
          doctest::test_suite("long")) {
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
    REQUIRE(registrations.size() == 6);
    const std::vector<std::pair<std::size_t, std::size_t>> starts{{std::size_t(Variant::demo), 0},
                                                                  {std::size_t(Variant::dotio), 0},
                                                                  {std::size_t(Variant::i4sim), 1},
                                                                  {std::size_t(Variant::evo), 0},
                                                                  {std::size_t(Variant::reversi), 0}};
    for (const auto &[lab, configuration] : starts) {
        CAPTURE(registrations[lab].choice.name);
        CAPTURE(configuration);
        kinetra::Camera2D camera;
        camera.viewport = {1280, 800};
        auto session = registrations[lab].create(camera, configuration);
        auto *with = dynamic_cast<launcher::WithMyData *>(session.get());
        REQUIRE(with);
        CHECK(session->title() == with->lab().title());
        const auto frame = [&](const kinetra::Input &input) { session->advance(1.0 / 60, input, camera); };
        kinetra::SyntheticInput input;
        frame(input.tap(kinetra::Key::control).next_frame());
        frame(input.next_frame());
        const auto *shown_lab = dynamic_cast<const kinetra_lab::Session *>(&with->lab());
        REQUIRE(shown_lab);
        const auto entries = shown_lab->explained().entries();
        const auto data = std::ranges::find_if(entries, [](const kinetra::ui::ExplainEntry &entry) {
            return !entry.world && std::string_view(entry.card).ends_with(".settings.data_folder");
        });
        REQUIRE(data != entries.end());
        CHECK_FALSE(with->notice());
        const float scale = data->rect.size.x / kinetra::SettingsOverlay::panel_width;
        const kinetra::Vec2 button{data->rect.left() + (kinetra::SettingsOverlay::action_left + 4) * scale,
                                   data->rect.center().y};
        frame(input.move_to(button).click().next_frame());
        REQUIRE(with->notice());
        const auto *shown = dynamic_cast<const launcher::Notice *>(with->notice());
        REQUIRE(shown);
        CHECK(shown->heading() == "DATA FOLDER");
        CHECK_FALSE(session->close_on_escape());
        CHECK(session->request() == kinetra::SessionRequest::none);
        frame(input.next_frame());
        frame(input.tap(kinetra::Key::pad_a).next_frame());
        CHECK_FALSE(with->notice());
        CHECK(session->request() == kinetra::SessionRequest::none);
    }
}

namespace {
kinetra_lab::Session *lab_session(kinetra::Session &session) {
    kinetra::Session *lab = &session;
    if (auto *with = dynamic_cast<launcher::WithMyData *>(lab))
        lab = &with->lab();
    return dynamic_cast<kinetra_lab::Session *>(lab);
}

bool has_views(std::string_view lab) {
    return lab == "demo" || lab == "dotio" || lab == "i4sim" || lab == "evo";
}

const std::vector<std::tuple<std::size_t, std::size_t, std::string>> lab_starts{
    {demo_row, 0, "demo"}, {dotio_row, 0, "dotio"},     {i4sim_row, 1, "i4sim"},
    {evo_row, 0, "evo"},   {reversi_row, 0, "reversi"}, {skatepark_row, 0, "skatepark"}};
}

TEST_CASE("every lab has an explain card for each row of its settings panel, VOLUME included (#355)") {
    launcher::Options options{0, 42, 0};
    const auto registrations = launcher::applications(options);
    for (const auto &[row, configuration, lab] : lab_starts) {
        CAPTURE(lab);
        kinetra::Camera2D camera;
        camera.viewport = {1280, 800};
        auto session = registrations[row].create(camera, configuration);
        const auto *own = lab_session(*session);
        REQUIRE(own);
        kinetra::SyntheticInput input;
        session->advance(1.0 / 60, input.tap(kinetra::Key::control).next_frame(), camera);
        session->advance(1.0 / 60, input.next_frame(), camera);
        std::set<std::string> shown;
        for (const auto &entry : own->explained().entries())
            if (std::string_view(entry.card).starts_with(lab + ".settings."))
                shown.insert(std::string(entry.card));
        for (const std::string &card : shown) {
            CAPTURE(card);
            CHECK(own->cards().contains(card));
        }
        for (const auto *label : {"calm_mode", "sound", "volume"}) {
            CAPTURE(label);
            CHECK(shown.contains(lab + ".settings." + label));
        }
        CHECK(shown.contains(lab + ".settings.view") == has_views(lab));
        const auto debug_rows = {"statistics", "debug_mode", "frame_times", "sim_controls", "debug_controls"};
        for (const auto *label : debug_rows) {
            CAPTURE(label);
            const bool has =
                row == skatepark_row ? std::string_view(label) == "frame_times" : row != reversi_row;
            CHECK(shown.contains(lab + ".settings." + label) == has);
        }
    }
}

TEST_CASE("VOLUME set with the keys in a lab's settings panel is the run's, keeps SOUND on and "
          "lasts a restart (#355)") {
    namespace fs = std::filesystem;
    const fs::path folder = kinetra_lab::testing::unique_temporary_path("kinetra-volume");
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
        for (std::size_t row = 0; row <= kinetra_lab::settings_row("VOLUME", 0, true); ++row)
            frame(input.tap(kinetra::Key::down).next_frame());
        frame(input.tap(kinetra::Key::right).next_frame());
        CHECK(first.settings->sound()->volume == doctest::Approx(0.35f));
        for (int notch = 0; notch < 30; ++notch)
            frame(input.tap(kinetra::Key::left).next_frame());
        CHECK(first.settings->sound()->volume == 0.0f);
        CHECK(first.settings->sound()->on);
        for (int notch = 0; notch < 3; ++notch)
            frame(input.tap(kinetra::Key::right).next_frame());
        CHECK(first.settings->sound()->volume == doctest::Approx(0.15f));
        session = registrations[demo_row].create(camera, 0);
        frame(input.tap(kinetra::Key::control).next_frame());
        for (std::size_t row = 0; row <= kinetra_lab::settings_row("VOLUME", 0, true); ++row)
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
    auto refused = web.create(camera, launcher::my_data_import);
    files->choose_text("not a file of EXPORT");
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

namespace {
struct Browser {
    std::shared_ptr<kinetra_lab::testing::FakePageStorage::Keys> keys{
        std::make_shared<kinetra_lab::testing::FakePageStorage::Keys>()};
    std::shared_ptr<kinetra_lab::testing::KeepAnswer> answer{
        std::make_shared<kinetra_lab::testing::KeepAnswer>()};
    std::shared_ptr<kinetra_lab::WebStore> store{std::make_shared<kinetra_lab::WebStore>(
        std::make_unique<kinetra_lab::testing::FakePageStorage>(keys, std::size_t{8} << 20U, answer))};
};
}

TEST_CASE("THIS BROWSER says KEEPS IT only once the browser agreed, and how much it keeps (#475)") {
    using kinetra_lab::Keeping;
    Browser browser;
    const auto files = std::make_shared<FakeFiles>();
    const auto info = [&] {
        const auto web = data_row(browser.store, files);
        REQUIRE(web.rows.size() == 3);
        CHECK(web.rows[launcher::my_data_browser].label == "THIS BROWSER");
        return web.rows[launcher::my_data_browser].info;
    };
    CHECK(info() == "MAY CLEAR WHAT IT KEEPS (0 KB). EXPORT KEEPS A COPY.");
    REQUIRE(browser.store->write("test/one.txt", std::string(std::size_t{14} << 10U, 'x')));
    CHECK(info() == "MAY CLEAR WHAT IT KEEPS (14 KB). EXPORT KEEPS A COPY.");
    browser.answer->keeping = Keeping::may_clear;
    CHECK(info() == "MAY CLEAR WHAT IT KEEPS (14 KB). EXPORT KEEPS A COPY.");
    browser.answer->keeping = Keeping::kept;
    CHECK(info() == "KEEPS IT (14 KB)");
    REQUIRE(browser.store->write("test/two.txt", "x"));
    CHECK(info() == "KEEPS IT (15 KB)");
    REQUIRE(browser.store->write("test/two.txt", std::string(std::size_t{1009} << 10U, 'x')));
    CHECK(info() == "KEEPS IT (1023 KB)");
    REQUIRE(browser.store->write("test/two.txt", std::string((std::size_t{1009} << 10U) + 1, 'x')));
    CHECK(info() == "KEEPS IT (1.0 MB)");
    REQUIRE(browser.store->write("test/two.txt", std::string(std::size_t{1} << 20U, 'x')));
    CHECK(info() == "KEEPS IT (1.0 MB)");
    CHECK(browser.answer->asked == 1);
}

TEST_CASE("THIS BROWSER explains in a notice what the browser answered, and a page without storage says so "
          "(#475)") {
    using kinetra_lab::Keeping;
    Browser browser;
    REQUIRE(browser.store->write("test/one.txt", "{}"));
    const auto files = std::make_shared<FakeFiles>();
    const auto web = data_row(browser.store, files);
    kinetra::Camera2D camera;
    const auto text = [&] {
        const auto shown = web.create(camera, launcher::my_data_browser);
        REQUIRE(notice(shown));
        CHECK(notice(shown)->heading() == "THIS BROWSER");
        CHECK(notice(shown)->text().find("EXPORT keeps a copy") != std::string::npos);
        return notice(shown)->text();
    };
    CHECK(text().find("has not said yet") != std::string::npos);
    CHECK(text().find("take 1 KB") != std::string::npos);
    browser.answer->keeping = Keeping::may_clear;
    CHECK(text().find("may clear them when") != std::string::npos);
    browser.answer->keeping = Keeping::kept;
    CHECK(text().find("has agreed to keep them") != std::string::npos);
    CHECK(text().find("may clear") == std::string::npos);
    CHECK(files->chosen_count == 0);
    CHECK(files->downloads.empty());

    const auto blocked = data_row(std::make_shared<kinetra_lab::MemoryStore>(), files);
    CHECK(blocked.rows[launcher::my_data_browser].info == "KEEPS NOTHING. EXPORT KEEPS A COPY.");
    CHECK(notice(blocked.create(camera, launcher::my_data_browser))
              ->text()
              .find("keeps nothing in the browser") != std::string::npos);
}

TEST_CASE("in every lab the browser's answer that comes after the start shows when the panel opens (#475)") {
    Browser browser;
    launcher::Options options{0, 42, 0};
    options.store = browser.store;
    REQUIRE(browser.store->write("test/one.txt", std::string(std::size_t{14} << 10U, 'x')));
    options.page_files = std::make_shared<FakeFiles>();
    options.my_data = true;
    const auto registrations = launcher::applications(options);
    for (const auto &[lab, configuration] : {std::pair{std::size_t(Variant::demo), std::size_t{0}},
                                             std::pair{std::size_t(Variant::dotio), std::size_t{0}},
                                             std::pair{std::size_t(Variant::i4sim), std::size_t{1}},
                                             std::pair{std::size_t(Variant::evo), std::size_t{0}},
                                             std::pair{std::size_t(Variant::reversi), std::size_t{0}}}) {
        CAPTURE(registrations[lab].choice.name);
        browser.answer->keeping = kinetra_lab::Keeping::unknown;
        kinetra::Camera2D camera;
        camera.viewport = {430, 932};
        auto session = registrations[lab].create(camera, configuration);
        auto *with = dynamic_cast<launcher::WithMyData *>(session.get());
        REQUIRE(with);
        const auto *shown = dynamic_cast<const kinetra_lab::Session *>(&with->lab());
        REQUIRE(shown);
        kinetra::SyntheticInput input;
        const auto row = [&] {
            session->advance(1.0 / 60, input.tap(kinetra::Key::control).next_frame(), camera);
            session->advance(1.0 / 60, input.next_frame(), camera);
            const auto entries = shown->explained().entries();
            const auto found = std::ranges::find_if(entries, [](const kinetra::ui::ExplainEntry &entry) {
                return std::string_view(entry.card).ends_with(".settings.this_browser");
            });
            REQUIRE(found != entries.end());
            CHECK(shown->cards().contains(std::string(found->card)));
            return found->rect;
        };
        const float line = 12 * kinetra::SettingsOverlay::scale(camera.viewport);
        const auto before = row();
        browser.answer->keeping = kinetra_lab::Keeping::kept;
        session->advance(1.0 / 60, input.tap(kinetra::Key::control).next_frame(), camera);
        session->advance(1.0 / 60, input.next_frame(), camera);
        const auto after = row();
        CHECK_MESSAGE(before.size.y - after.size.y == doctest::Approx(line).epsilon(0.01),
                      "KEEPS IT takes one line less than MAY CLEAR");
    }
    CHECK(browser.answer->asked == 1);
}

namespace {
struct LabPage {
    Browser browser;
    std::shared_ptr<FakeFiles> files{std::make_shared<FakeFiles>()};
    std::shared_ptr<kinetra_lab::RunSettings> settings;
    std::vector<kinetra::ApplicationRegistration> registrations;
    std::unique_ptr<kinetra::Session> session;
    kinetra::Camera2D camera;
    kinetra::SyntheticInput input;
    std::string lab;
    float density;

    LabPage(const std::tuple<std::size_t, std::size_t, std::string> &start, kinetra::Vec2 viewport,
            float pixels = 1)
        : settings(std::make_shared<kinetra_lab::RunSettings>(browser.store)), lab(std::get<2>(start)),
          density(pixels) {
        REQUIRE(browser.store->write("test/one.txt", std::string(std::size_t{14} << 10U, 'x')));
        launcher::Options options{0, 42, 0};
        options.store = browser.store;
        options.settings = settings;
        options.page_files = files;
        options.my_data = true;
        registrations = launcher::applications(options);
        camera.viewport = viewport;
        session = registrations[std::get<0>(start)].create(camera, std::get<1>(start));
    }

    void frame() {
        auto now = input.next_frame();
        now.density = density;
        session->advance(1.0 / 60, now, camera);
    }
    std::optional<kinetra::ui::Rect> shown(std::string_view name) const {
        const auto entries = lab_session(*session)->explained().entries();
        const auto found = std::ranges::find_if(entries, [&](const kinetra::ui::ExplainEntry &entry) {
            return !entry.world && entry.card == lab + ".settings." + std::string(name);
        });
        return found == entries.end() ? std::nullopt : std::optional(found->rect);
    }
    kinetra::ui::Rect rect(std::string_view name) const {
        const auto found = shown(name);
        CAPTURE(name);
        REQUIRE(found);
        return *found;
    }
    void toggle_with_the_key() {
        input.tap(kinetra::Key::control);
        frame();
        frame();
    }
    void tap(kinetra::Vec2 point) {
        input.touch_down(1, point);
        frame();
        input.touch_up(1);
        frame();
        frame();
    }
    void press(std::string_view name) {
        const auto row = rect(name);
        const float scale = row.size.x / kinetra::SettingsOverlay::panel_width;
        input
            .move_to(
                {row.left() + (kinetra::SettingsOverlay::action_left + 4) * scale, row.top() + 9 * scale})
            .click();
        frame();
        frame();
    }
    const launcher::Notice *open_notice() const {
        const auto *with = dynamic_cast<const launcher::WithMyData *>(session.get());
        return with ? dynamic_cast<const launcher::Notice *>(with->notice()) : nullptr;
    }
};

std::vector<std::string> help_sections(std::string_view lab) {
    if (lab == "reversi" || lab == "skatepark")
        return {"controls"};
    return {"sim_controls", "debug_controls"};
}
}

namespace {
kinetra::Vec2 view_option(const LabPage &page, std::size_t option) {
    kinetra::ViewSettings view;
    const kinetra::SettingsOverlay row({kinetra::view_row(view)});
    const auto shown = page.rect("view");
    const float scale = shown.size.x / kinetra::SettingsOverlay::panel_width;
    return {shown.left() + row.choice_rect(0, option).center().x * scale, shown.center().y};
}

struct RunState {
    std::uint64_t fingerprint{}, ticks{};
    kinetra::Camera2D camera;
    std::vector<kinetra::Vec2> movers;
};

RunState run_state(const LabPage &page) {
    auto *lab = lab_session(*page.session);
    if (const auto *demo = dynamic_cast<const demo::Session *>(lab))
        return {demo->application().simulation().fingerprint(), 0, page.camera, {}};
    if (auto *dotio = dynamic_cast<dotio::Session *>(lab))
        return {dotio->application().fingerprint(), dotio->application().ticks_run(), page.camera, {}};
    if (auto *played = dynamic_cast<evo::Session *>(lab))
        return {played->application().world().fingerprint(),
                played->application().world().ticks(),
                page.camera,
                {}};
    return {0, 0, page.camera, lab->explained().world_points()};
}
}

TEST_CASE("VIEW is the first row of a lab with views, and mouse, finger and keys choose each view" *
          doctest::test_suite("long")) {
    for (const auto &start : lab_starts)
        for (const auto &[viewport, density] :
             {std::pair{kinetra::Vec2{1280, 800}, 1.f}, std::pair{kinetra::Vec2{1170, 2532}, 3.f},
              std::pair{kinetra::Vec2{2532, 1170}, 3.f}}) {
            LabPage page(start, viewport, density);
            CAPTURE(page.lab);
            CAPTURE(viewport.x);
            page.toggle_with_the_key();
            REQUIRE(page.shown("view").has_value() == has_views(page.lab));
            if (!has_views(page.lab))
                continue;
            CHECK(page.rect("view").bottom() <= page.rect("statistics").top() + 0.1f);
            CHECK(page.rect("view").top() >= page.rect("panel").top());
            const auto &chosen = page.settings->view(page.lab);
            REQUIRE(chosen->mode == kinetra::ViewMode::flat);
            for (const std::size_t option : {2U, 1U, 0U}) {
                page.input.move_to(view_option(page, option)).click();
                page.frame();
                page.frame();
                CHECK(chosen->mode == kinetra::view_modes[option]);
            }
            for (const std::size_t option : {1U, 2U, 0U}) {
                page.tap(view_option(page, option));
                CHECK(chosen->mode == kinetra::view_modes[option]);
            }
            const auto key = [&page](kinetra::Key pressed) {
                page.input.tap(pressed);
                page.frame();
            };
            page.toggle_with_the_key();
            REQUIRE_FALSE(page.shown("panel"));
            page.toggle_with_the_key();
            key(kinetra::Key::down);
            key(kinetra::Key::right);
            CHECK(chosen->mode == kinetra::ViewMode::angled);
            key(kinetra::Key::right);
            CHECK(chosen->mode == kinetra::ViewMode::perspective);
            key(kinetra::Key::left);
            CHECK(chosen->mode == kinetra::ViewMode::angled);
            CHECK(page.shown("panel"));
        }
}

TEST_CASE("TAB during play goes to the next view and leaves the run and its place as they were" *
          doctest::test_suite("long")) {
    for (const auto &start : lab_starts) {
        if (!has_views(std::get<2>(start)))
            continue;
        LabPage steady(start, {1280, 800}), switching(start, {1280, 800});
        CAPTURE(steady.lab);
        const auto both = [&](const auto &act) {
            act(steady);
            act(switching);
        };
        both([](LabPage &page) {
            lab_session(*page.session)->run_every_due_tick();
            page.input.move_to(page.camera.viewport / 2).click();
            page.frame();
            page.frame();
        });
        const auto &chosen = switching.settings->view(switching.lab);
        for (const auto wanted :
             {kinetra::ViewMode::angled, kinetra::ViewMode::perspective, kinetra::ViewMode::flat}) {
            switching.input.tap(kinetra::Key::tab);
            both([](LabPage &page) { page.frame(); });
            CHECK(chosen->mode == wanted);
            CHECK_FALSE(switching.shown("panel"));
            both([](LabPage &page) {
                page.input.press(kinetra::Key::d);
                for (int frame = 0; frame < 45; ++frame)
                    page.frame();
                page.input.release(kinetra::Key::d);
            });
            const auto kept = run_state(steady), switched = run_state(switching);
            CHECK(switched.fingerprint == kept.fingerprint);
            CHECK(switched.ticks == kept.ticks);
            CHECK(switched.camera.position == kept.camera.position);
            CHECK(switched.camera.pixels_per_unit == kept.camera.pixels_per_unit);
            CHECK(std::ranges::equal(switched.movers, kept.movers));
        }
        CHECK(steady.settings->view(steady.lab)->mode == kinetra::ViewMode::flat);
    }
}

TEST_CASE("TAB in a lab without views, or in another lab, changes no lab's view") {
    for (const auto &start : lab_starts) {
        LabPage page(start, {1280, 800});
        CAPTURE(page.lab);
        page.input.tap(kinetra::Key::tab);
        page.frame();
        for (const std::string other : {"demo", "dotio", "i4sim", "evo", "reversi"}) {
            CAPTURE(other);
            CHECK((page.settings->view(other)->mode == kinetra::ViewMode::flat) ==
                  (other != page.lab || !has_views(page.lab)));
        }
    }
}

TEST_CASE("TAB held down goes one view on, and TAB in the frame the window loses focus goes none" *
          doctest::test_suite("long")) {
    for (const auto &start : lab_starts) {
        if (!has_views(std::get<2>(start)))
            continue;
        LabPage page(start, {1280, 800});
        CAPTURE(page.lab);
        const auto &chosen = page.settings->view(page.lab);
        page.input.press(kinetra::Key::tab);
        for (int frame = 0; frame < 90; ++frame)
            page.frame();
        CHECK(chosen->mode == kinetra::ViewMode::angled);
        page.input.release(kinetra::Key::tab);
        page.frame();
        page.input.tap(kinetra::Key::tab).lose_focus();
        page.frame();
        page.frame();
        CHECK(chosen->mode == kinetra::ViewMode::angled);
    }
}

TEST_CASE("TAB is kept at once for the next start, and leaves every other lab's kept view alone") {
    for (const auto &start : lab_starts) {
        if (!has_views(std::get<2>(start)))
            continue;
        LabPage page(start, {1280, 800});
        CAPTURE(page.lab);
        page.frame();
        CHECK(page.settings->writes() == 0);
        for (const auto &other : lab_starts)
            if (std::get<2>(other) != page.lab)
                page.settings->view(std::get<2>(other))->mode = kinetra::ViewMode::perspective;
        page.settings->accessibility()->calm = true;
        REQUIRE(page.settings->keep());
        page.settings->accessibility()->calm = false;
        page.input.tap(kinetra::Key::tab);
        page.frame();
        kinetra_lab::RunSettings next(page.browser.store);
        CHECK_FALSE(next.accessibility()->calm);
        for (const auto &other : lab_starts) {
            const auto &lab = std::get<2>(other);
            CAPTURE(lab);
            CHECK(next.view(lab)->mode ==
                  (lab == page.lab ? kinetra::ViewMode::angled : kinetra::ViewMode::perspective));
        }
    }
}

TEST_CASE("with the settings panel open a lab's own keys move neither its camera nor its run" *
          doctest::test_suite("long")) {
    for (const auto &start : lab_starts) {
        if (!has_views(std::get<2>(start)))
            continue;
        LabPage page(start, {1280, 800});
        CAPTURE(page.lab);
        lab_session(*page.session)->run_every_due_tick();
        for (int frame = 0; frame < 30; ++frame)
            page.frame();
        page.toggle_with_the_key();
        REQUIRE(page.shown("panel"));
        const auto before = run_state(page);
        const std::uint64_t still_ticks = page.lab == "evo" ? before.ticks : 0;
        using kinetra::Key;
        for (const Key key :
             {Key::left, Key::right, Key::up, Key::down, Key::w, Key::a, Key::s, Key::d, Key::f, Key::g,
              Key::r, Key::q, Key::e, Key::b, Key::u, Key::c, Key::one, Key::six}) {
            CAPTURE(int(key));
            page.input.press(key);
            for (int frame = 0; frame < 5; ++frame)
                page.frame();
            page.input.release(key);
            page.frame();
            const auto now = run_state(page);
            CHECK(page.shown("panel"));
            CHECK(now.fingerprint == before.fingerprint);
            CHECK(now.ticks == still_ticks);
            CHECK(now.camera.position == before.camera.position);
            CHECK(now.camera.pixels_per_unit == before.camera.pixels_per_unit);
            CHECK(std::ranges::equal(now.movers, before.movers));
        }
    }
}

TEST_CASE("switching views again and again during play, also halfway, leaves each lab's run as it was" *
          doctest::test_suite("long")) {
    for (const auto &start : lab_starts) {
        if (!has_views(std::get<2>(start)))
            continue;
        LabPage steady(start, {1280, 800}), switching(start, {1280, 800});
        CAPTURE(steady.lab);
        for (auto *page : {&steady, &switching}) {
            lab_session(*page->session)->run_every_due_tick();
            page->input.move_to(page->camera.viewport / 2).click();
            page->frame();
        }
        int frame = 0;
        for (const auto key : {kinetra::Key::d, kinetra::Key::w, kinetra::Key::a, kinetra::Key::s}) {
            steady.input.press(key);
            switching.input.press(key);
            for (int held = 0; held < 60; ++held, ++frame) {
                if (frame % 11 == 0)
                    switching.input.tap(kinetra::Key::tab);
                steady.frame();
                switching.frame();
                const auto kept = run_state(steady), switched = run_state(switching);
                REQUIRE(switched.fingerprint == kept.fingerprint);
                REQUIRE(switched.ticks == kept.ticks);
                REQUIRE(switched.camera.position == kept.camera.position);
                REQUIRE(switched.camera.pixels_per_unit == kept.camera.pixels_per_unit);
                REQUIRE(std::ranges::equal(switched.movers, kept.movers));
            }
            steady.input.release(key);
            switching.input.release(key);
        }
    }
}

TEST_CASE("a finger on SETTINGS shows the browser's late answer on a phone's page, in every lab (#475)" *
          doctest::test_suite("long")) {
    for (const auto &start : lab_starts) {
        LabPage page(start, {1170, 2532}, 3);
        CAPTURE(page.lab);
        const kinetra::Vec2 button{30, 60};
        page.tap(button);
        const float waiting = page.rect("this_browser").size.y;
        const float scale = page.rect("panel").size.x / kinetra::SettingsOverlay::panel_width;
        page.tap(page.rect("resume").center());
        REQUIRE_FALSE(page.shown("panel"));

        page.browser.answer->keeping = kinetra_lab::Keeping::kept;
        page.tap(button);
        CHECK_MESSAGE(waiting - page.rect("this_browser").size.y == doctest::Approx(12 * scale).epsilon(0.01),
                      "KEEPS IT takes one line less than MAY CLEAR");
        CHECK_FALSE(page.open_notice());
    }
}

TEST_CASE("THIS BROWSER stands under IMPORT in every lab's settings panel (#475)") {
    for (const auto &start : lab_starts) {
        LabPage page(start, {430, 932});
        CAPTURE(page.lab);
        page.toggle_with_the_key();
        CHECK(page.rect("export").bottom() == doctest::Approx(page.rect("import").top()));
        CHECK(page.rect("import").bottom() == doctest::Approx(page.rect("this_browser").top()));
        CHECK(page.rect("this_browser").bottom() <= page.rect(help_sections(page.lab).front()).top() + 0.1f);
        CHECK_FALSE(page.shown("data_folder"));
    }
}

TEST_CASE("after the browser's answer changed the panel, its rows still work in every lab (#475)") {
    for (const auto &start : lab_starts) {
        LabPage page(start, {430, 932});
        CAPTURE(page.lab);
        page.toggle_with_the_key();
        page.toggle_with_the_key();
        REQUIRE_FALSE(page.shown("panel"));
        page.browser.answer->keeping = kinetra_lab::Keeping::kept;
        page.toggle_with_the_key();

        const bool calm = page.settings->accessibility()->calm;
        page.press("calm_mode");
        CHECK(page.settings->accessibility()->calm == !calm);

        page.press("this_browser");
        REQUIRE(page.open_notice());
        CHECK(page.open_notice()->heading() == "THIS BROWSER");
        CHECK(page.open_notice()->text().find("has agreed to keep them") != std::string::npos);
        page.input.tap(kinetra::Key::enter);
        page.frame();
        page.frame();
        REQUIRE_FALSE(page.open_notice());

        CHECK(page.files->downloads.empty());
        page.press("export");
        REQUIRE(page.files->downloads.size() == 1);
        CHECK(page.files->downloads[0].second.find("test/one.txt") != std::string::npos);
    }
}

namespace {
void check_panel_fits(const std::vector<std::size_t> &open) {
    for (const auto &start : lab_starts)
        for (const auto &[viewport, density] :
             {std::pair{kinetra::Vec2{1170, 2532}, 3.f}, std::pair{kinetra::Vec2{2532, 1170}, 3.f},
              std::pair{kinetra::Vec2{1280, 800}, 1.f}}) {
            LabPage page(start, viewport, density);
            CAPTURE(page.lab);
            CAPTURE(viewport.x);
            page.toggle_with_the_key();
            const float folded = page.rect("panel").size.y;
            const auto sections = help_sections(page.lab);
            bool opened = false;
            for (const std::size_t section : open)
                if (section < sections.size()) {
                    page.press(sections[section]);
                    opened = true;
                }
            CHECK((page.rect("panel").size.y > folded) == opened);
            CHECK(page.rect("panel").top() >= 0);
            CHECK(page.rect("resume").bottom() <= viewport.y);
        }
}
}

TEST_CASE("every lab's settings panel stays inside the page with at most one help section open (#475)" *
          doctest::test_suite("long")) {
    check_panel_fits({});
    check_panel_fits({0});
    check_panel_fits({1});
}

TEST_CASE("every lab's settings panel stays inside the page with both help sections open (#475)" *
          doctest::test_suite("long")) {
    check_panel_fits({1, 0});
}

TEST_CASE("the tallest settings panel with MY DATA, measured against the overlay's scale") {
    const std::vector<std::string> sim(5, "WASD / ARROWS  MOVE"), debug(3, "1 - 6  TOGGLE LAYERS");
    const auto long_folder = fs::path("/home/someone/.local/share/kinetra-lab/profiles/default/data");
    struct Measured {
        DataRows data;
        float folded, one_open, both_open;
    };
    for (const auto &[data, folded, one_open, both_open] :
         {Measured{data_row(std::make_shared<kinetra_lab::FolderStore>(long_folder)), 333, 343, 443},
          Measured{data_row(Browser{}.store, std::make_shared<FakeFiles>()), 315, 379, 479}}) {
        CAPTURE(data.rows[0].label);
        bool statistics{}, debug_mode{}, frame_times{};
        kinetra::Accessibility accessibility;
        kinetra::SoundSettings sound;
        kinetra::ViewSettings view;
        kinetra::SettingsOverlay overlay(kinetra_lab::settings_rows(statistics, debug_mode, frame_times,
                                                                    accessibility, sound, sim, debug,
                                                                    data.rows, kinetra::view_row(view)),
                                         &debug_mode);
        kinetra::Camera2D camera;
        camera.viewport = {1280, 800};
        kinetra::SyntheticInput input;
        overlay.update(input.tap(kinetra::Key::control).next_frame(), camera);
        CHECK(2 * overlay.half_extent().x <= 228);
        CHECK(2 * overlay.half_extent().y <= folded);
        for (const auto *label : {"SIM CONTROLS", "DEBUG CONTROLS"}) {
            const auto row = kinetra_lab::settings_row(label, data.rows.size(), true);
            overlay.update(input.move_to(overlay.row_point(camera.viewport, row)).click().next_frame(),
                           camera);
            REQUIRE(overlay.expanded(row));
            if (std::string_view(label) == "SIM CONTROLS")
                CHECK(2 * overlay.half_extent().y <= one_open);
        }
        CHECK(2 * overlay.half_extent().y <= both_open);
    }
}

namespace {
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

std::vector<kinetra::ApplicationRegistration> web_run(std::shared_ptr<kinetra_lab::Store> store,
                                                      std::shared_ptr<FakeFiles> files) {
    launcher::Options options{0, 42, 0};
    options.store = std::move(store);
    options.page_files = std::move(files);
    options.my_data = true;
    return launcher::applications(options);
}
}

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
    step(with, input.next_frame());
    REQUIRE(with.notice());
    CHECK(lab.frames == 2);
    lab.asks = kinetra::SessionRequest::menu;
    CHECK(with.request() == kinetra::SessionRequest::none);
    CHECK_FALSE(with.close_on_escape());
    CHECK(with.title() == "FAKE LAB");
    for (int frame = 0; frame < 5; ++frame)
        step(with, input.next_frame());
    CHECK(lab.frames == 2);
    REQUIRE(with.notice());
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
    for (std::size_t row = 0; row < kinetra_lab::settings_row("VOLUME", 0, true) + 3; ++row)
        frame(input.tap(kinetra::Key::down).next_frame());
    CHECK(files->chosen_count == 0);
    frame(input.tap(kinetra::Key::enter).next_frame());
    CHECK(files->chosen_count == 1);
    REQUIRE(with->notice());
    const auto *wait = dynamic_cast<const launcher::ImportWait *>(with->notice());
    REQUIRE(wait);
    CHECK(wait->heading() == "IMPORT");
    CHECK_FALSE(session->close_on_escape());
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
    for (std::size_t row = 0; row < kinetra_lab::settings_row("VOLUME", 0, true) + 2; ++row)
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
    const std::vector<std::tuple<std::size_t, std::size_t, std::string>> labs{
        {demo_row, 0, "demo"},
        {dotio_row, 0, "dotio"},
        {i4sim_row, 1, "i4sim"},
        {reversi_row, 0, "reversi"},
        {skatepark_row, 0, "skatepark"}};
    for (const auto &[lab, configuration, name] : labs) {
        CAPTURE(name);
        kinetra::Camera2D camera;
        auto session = registrations[lab].create(camera, configuration);
        auto *with = dynamic_cast<launcher::WithMyData *>(session.get());
        REQUIRE(with);
        const auto *own = dynamic_cast<const kinetra_lab::Session *>(&with->lab());
        REQUIRE(own);
        for (const auto *row : {"data_folder", "export", "import", "this_browser"}) {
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
    const std::array<std::tuple<Variant, std::size_t, std::string_view>, 5> starts{
        {{Variant::demo, 2, "demo.session"},
         {Variant::dotio, 1, "dotio.session"},
         {Variant::i4sim, 0, "i4sim.session"},
         {Variant::evo, static_cast<std::size_t>(launcher::EvoHabitat::rift), "evo.session"},
         {Variant::reversi, 0, "reversi.session"}}};
    kinetra::Camera2D camera;
    for (const auto &[variant, configuration, category] : starts) {
        const auto &registration = registrations.at(static_cast<std::size_t>(variant));
        const auto before = ring.records().size();
        const auto session = registration.create(camera, configuration);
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
    const auto quiet = launcher::applications({0, 42, 0});
    CHECK(quiet.at(static_cast<std::size_t>(Variant::dotio)).create(camera, 1) != nullptr);
    CHECK(ring.records().size() == starts.size());
}

TEST_CASE("every lab session the launcher starts sets the run's log time each frame, under MY DATA (#424)") {
    kinetra::Log log(kinetra::LogLevel::trace);
    launcher::Options options{0, 42, 0};
    options.my_data = true;
    options.log = &log;
    const auto registrations = launcher::applications(options);
    const std::array<std::pair<Variant, std::size_t>, 5> starts{{{Variant::demo, 0},
                                                                 {Variant::dotio, 0},
                                                                 {Variant::i4sim, 1},
                                                                 {Variant::evo, 0},
                                                                 {Variant::reversi, 0}}};
    for (const auto &[variant, configuration] : starts) {
        const auto &registration = registrations.at(static_cast<std::size_t>(variant));
        CAPTURE(registration.choice.name);
        kinetra::Camera2D camera;
        camera.viewport = {1280, 800};
        auto session = registration.create(camera, configuration);
        auto *with = dynamic_cast<launcher::WithMyData *>(session.get());
        REQUIRE(with);
        log.set_time({});
        kinetra::SyntheticInput input;
        for (int frame = 0; frame < 3; ++frame)
            session->advance(1.0 / 60, input.next_frame(), camera);
        CHECK(log.time().frame == 2U);
    }
}
