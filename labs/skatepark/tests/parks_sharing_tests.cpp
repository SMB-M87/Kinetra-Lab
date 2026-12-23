#include "parks_player.h"

#include "skatepark/offers.h"
#include "skatepark/presentation/park_model.h"

#include <doctest/doctest.h>

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>

using namespace skatepark::testing;
using Player = skatepark::testing::ParksPlayer;
using skatepark::ParksButton;
using skatepark::ParksPage;
using skatepark::ParksPress;
using State = kinetra_lab::TakenIn::State;

namespace {

namespace fs = std::filesystem;

std::string kept_file() {
    std::ifstream in(std::string(SKATEPARK_TEST_RECORDS) + "/given-line.park.json", std::ios::binary);
    REQUIRE(in);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

std::string text_of(const skatepark::KeptPark &kept) {
    const auto written = skatepark::write_park(kept);
    REQUIRE(written.message == "");
    return written.text;
}

skatepark::KeptPark given_line() {
    using enum skatepark::Size;
    using skatepark::PartKind, skatepark::Surface;
    return {.name = "Zoë's lijn",
            .park = {{.kind = PartKind::ground,
                      .surface = Surface::asphalt,
                      .sizes = {{length, 48}, {width, 30.1f}}},
                     {.kind = PartKind::quarter,
                      .place = {-16.5f, 1.0f / 3},
                      .turn = 4,
                      .sizes = {{radius, 1.9f}, {height, 1.7f}, {width, 5.4f}, {deck, 1.26f}}},
                     {.kind = PartKind::kicker,
                      .surface = Surface::wood,
                      .place = {-2.1f, -6},
                      .turn = 1,
                      .sizes = {{length, 1.8f}, {width, 1.7f}, {height, 0.4f}, {crest, 0.45f}}},
                     {.kind = PartKind::ledge,
                      .surface = Surface::metal,
                      .place = {6.7f, 4.2f},
                      .turn = 6,
                      .sizes = {{length, 3.7f}, {width, 0.6f}, {height, 0.45f}}},
                     {.kind = PartKind::round_rail,
                      .surface = Surface::metal,
                      .place = {12.3f, -7.7f},
                      .turn = 7,
                      .sizes = {{length, 4.7f}, {width, 0.07f}, {height, 0.55f}}}},
            .start = {.place = {-9.9f, 0.1f}, .turn = 5}};
}

struct Folder {
    fs::path path =
        fs::temp_directory_path() /
        ("skatepark-sharing-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Folder() { fs::create_directories(path); }
    ~Folder() {
        std::error_code ignored;
        fs::remove_all(path, ignored);
    }
    Folder(const Folder &) = delete;
    Folder &operator=(const Folder &) = delete;

    std::string file(std::string_view name, std::string_view bytes) const {
        const auto at = path / kinetra_lab::utf8_path(name);
        std::ofstream(at, std::ios::binary) << bytes;
        return kinetra_lab::utf8_text(at.u8string());
    }
};

Player on_a_page(Way way = Way::keys) {
    return Player(way, way == Way::finger ? phone : desktop, std::make_shared<MoodyStore>(),
                  std::make_shared<GivenPage>());
}

void open_file(Player &player, std::string_view bytes, std::string_view name = "given.json") {
    if (!player.parks().visible())
        player.open_parks();
    player.press(ParksButton::open_file);
    player.browser->picks(name, bytes);
    player.touch.frames(3);
}

}

TEST_CASE("A park handed out by one player opens at another as the same park, by every way of operating" *
          doctest::test_suite("long")) {
    for (const auto way : ways) {
        CAPTURE(static_cast<int>(way));
        auto maker = on_a_page(way);
        maker.build_something();
        maker.open_parks();
        maker.press(ParksButton::save);
        maker.name("Big line 2");
        maker.press(ParksButton::hand_out);
        REQUIRE(maker.browser->downloads.size() == 1);
        const auto &given = maker.browser->downloads.front();
        CHECK(given.name == (maker.types() ? "skatepark-big-line-2.json" : "skatepark-park-1.json"));
        CHECK(given.media_type == "application/json");
        CHECK(maker.parks().told() == "Downloaded " + given.name + ".");

        auto friendly = on_a_page(way);
        open_file(friendly, given.bytes, given.name);
        REQUIRE(friendly.browser->asked.size() == 1);
        CHECK(friendly.browser->asked.front().limit == skatepark::park_file_limit);
        CHECK_FALSE(friendly.parks().visible());
        CHECK(friendly.session->build().open());
        CHECK(friendly.session->park() == maker.session->park());
        CHECK(friendly.session->build().start() == maker.session->build().start());
        CHECK(friendly.session->model().triangles() == maker.session->model().triangles());

        friendly.open_parks();
        CHECK_FALSE(friendly.parks().unsaved(friendly.session->park()));
        friendly.press(ParksButton::hand_out);
        REQUIRE(friendly.browser->downloads.size() == 1);
        CHECK(friendly.browser->downloads.front().bytes == given.bytes);
    }
}

TEST_CASE("The park file in this repository opens in a browser, from a dialog and dropped, and is handed out "
          "with the same bytes") {
    const Folder folder;
    const auto bytes = kept_file();
    REQUIRE(bytes.find('\r') == std::string::npos);
    const auto expected = given_line();
    CHECK(text_of(expected) == bytes);
    const auto path = folder.file("Zoë's park.json", bytes);
    enum class From { page, dialog, dropped };
    for (const auto from : {From::page, From::dialog, From::dropped}) {
        CAPTURE(static_cast<int>(from));
        auto player = from == From::page ? on_a_page() : Player();
        if (from == From::page) {
            open_file(player, bytes);
        } else if (from == From::dialog) {
            player.open_parks();
            player.touch.input.choose_file(path);
            player.touch.frames(2);
        } else {
            player.touch.input.drop(path);
            player.touch.frames(2);
        }
        INFO(player.parks().told());
        REQUIRE_FALSE(player.parks().visible());
        CHECK(player.session->build().open());
        CHECK(player.session->park() == expected.park);
        CHECK(player.session->build().start() == expected.start);
        CHECK(player.parks().name() == expected.name);
        CHECK(player.store->read(player.parks().entry()) == bytes);
        CHECK(skatepark::handed_out_name(expected.name) == "skatepark-zo-s-lijn.json");
        if (from != From::page)
            continue;
        player.open_parks();
        player.press(ParksButton::hand_out);
        CHECK(player.browser->downloads.at(0).bytes == bytes);
    }
}

TEST_CASE("A file that is no good is refused with a reason, and nothing the player has changes" *
          doctest::test_suite("long")) {
    skatepark::Park crowd{{.kind = skatepark::PartKind::ground,
                           .surface = skatepark::Surface::asphalt,
                           .sizes = {{skatepark::Size::length, 200}, {skatepark::Size::width, 200}}}};
    auto bowl =
        *std::ranges::find(skatepark::parts_on_offer(), skatepark::PartKind::bowl, &skatepark::Part::kind);
    for (int across = 0; across < 9; ++across)
        for (int along = 0; along < 9; ++along) {
            bowl.place = {static_cast<float>(across - 4) * 20, static_cast<float>(along - 4) * 20};
            crowd.push_back(bowl);
        }
    auto parts = nlohmann::json::parse(text_of(kept_field("Many", 1)));
    auto &list = parts["data"]["parts"];
    while (list.size() <= skatepark::most_parts)
        list.push_back(list.back());
    struct Refused {
        kinetra_lab::TakenIn given;
        std::string_view reason;
    };
    const auto file = [](std::string bytes) {
        return kinetra_lab::TakenIn{State::chosen, "given.json", std::move(bytes)};
    };
    const std::vector<Refused> all{
        {file(""), "not a park"},
        {file("hello"), "not a park"},
        {file(std::string("\0\xff\xfe", 3)), "not a park"},
        {file(kept_file().substr(0, 700)), "not a park"},
        {file(deeply_nested("format")), "not a park"},
        {file(deeply_nested("version")), "not a park"},
        {file(newer_park("Future")), "newer version"},
        {file(parts.dump()), "201 parts"},
        {file(text_of({"Crowd", crowd, {{-99, -99}, 0}})), "more shapes"},
        {file(std::string(skatepark::park_file_limit + 1, ' ')), "too large"},
        {kinetra_lab::taken_too_large("huge.json", skatepark::park_file_limit), "larger than 2 MB"},
        {kinetra_lab::taken_unread("gone.json"), "Could not read"},
    };
    for (const auto way : {Way::keys, Way::finger}) {
        auto player = on_a_page(way);
        player.store->write("skatepark/scenes/mine.json", text_of(kept_field("Mine", 2)));
        player.build_something();
        const auto built = player.session->park();
        const auto before = player.store->entries();
        for (const auto &[given, reason] : all) {
            CAPTURE(std::string(reason));
            if (!player.parks().visible())
                player.open_parks();
            player.press(ParksButton::open_file);
            player.browser->pick = given;
            player.touch.frames(3);
            CHECK(player.parks().visible());
            CHECK(player.parks().page() == ParksPage::list);
            CHECK_MESSAGE(player.parks().told().find(reason) != std::string::npos, player.parks().told());
            CHECK(std::ranges::any_of(player.picture().words, &skatepark::ParksWords::refused));
            CHECK(player.session->park() == built);
            CHECK(player.parks().unsaved(built));
            CHECK(player.store->entries() == before);
        }
        player.press(ParksButton::back);
        player.tap(Key::u);
        CHECK(player.session->park() == field());
    }
}

TEST_CASE("Opening a file asks first when the park in the builder is not saved, and the file is kept") {
    for (const auto way : ways) {
        CAPTURE(static_cast<int>(way));
        auto player = on_a_page(way);
        player.build_something();
        const auto built = player.session->park();
        open_file(player, text_of(kept_field("Given", 3)));
        REQUIRE(player.parks().page() == ParksPage::question);
        CHECK(player.parks().told().find("not saved") != std::string::npos);
        CHECK(player.session->park() == built);
        player.press(ParksButton::no);
        CHECK(player.parks().page() == ParksPage::list);
        CHECK(player.session->park() == built);
        CHECK(player.parks().unsaved(built));
        REQUIRE(player.parks().shelf().parks().size() == 1);
        CHECK(player.parks().shelf().parks().front().name == "Given");
        CHECK(player.parks().selected() == "skatepark/scenes/given.json");

        player.press(ParksButton::open);
        player.press(ParksButton::yes);
        player.name("Mine");
        CHECK_FALSE(player.parks().visible());
        CHECK(player.session->park() == field(3));
        const std::string mine =
            player.types() ? "skatepark/scenes/mine.json" : "skatepark/scenes/park-1.json";
        CHECK(skatepark::load_park(*player.store, mine).kept.park == built);
    }
}

TEST_CASE("A park from a file never takes the place of another, and the same park is not kept twice") {
    auto player = on_a_page();
    const std::string mine = "skatepark/scenes/line.json";
    player.store->write(mine, text_of(kept_field("Line", 1)));
    const auto text = player.store->read(mine);
    open_file(player, text_of(kept_field("Line", 2)));
    CHECK(player.session->park() == field(2));
    CHECK(player.parks().name() == "Line 2");
    CHECK(player.store->read(mine) == text);
    CHECK(player.store->entries().size() == 2);

    open_file(player, *text);
    CHECK(player.session->park() == field(1));
    CHECK(player.parks().entry() == mine);
    CHECK(player.store->entries().size() == 2);

    auto turned = kept_field("Line", 1);
    turned.start.turn = 2;
    open_file(player, text_of(turned));
    CHECK(player.parks().name() == "Line 3");
    CHECK(player.session->build().start() == turned.start);
    CHECK(player.store->read(mine) == text);

    open_file(player, text_of(kept_field(std::string(skatepark::standard_name) + "\n", 4)));
    CHECK(player.parks().name() == "Standard park copy");
    CHECK(player.session->park() == field(4));
    CHECK(player.store->entries().size() == 4);
}

TEST_CASE("A button that can do nothing here says why") {
    Player player;
    player.store->write("skatepark/scenes/mine.json", text_of(kept_field("Mine", 1)));
    player.open_parks();
    CHECK_FALSE(player.cell({ParksButton::open_file}).usable);
    player.press(ParksButton::open_file);
    CHECK(player.parks().told().find("Drop a park file") != std::string::npos);

    CHECK_FALSE(player.cell({ParksButton::hand_out}).usable);
    player.press(ParksButton::hand_out);
    CHECK(player.parks().told().find("Everybody has this park") != std::string::npos);

    player.choose("skatepark/scenes/mine.json");
    CHECK(player.cell({ParksButton::hand_out}).usable);
    player.press(ParksButton::open);
    player.build_something();
    player.open_parks();
    CHECK_FALSE(player.cell({ParksButton::hand_out}).usable);
    player.press(ParksButton::hand_out);
    CHECK(player.parks().told().find("SAVE it first") != std::string::npos);
    player.press(ParksButton::save);
    CHECK(player.cell({ParksButton::hand_out}).usable);

    auto web = on_a_page();
    web.store->write("skatepark/scenes/mine.json", text_of(kept_field("Mine", 1)));
    web.open_parks();
    CHECK(web.cell({ParksButton::open_file}).usable);
    web.choose("skatepark/scenes/mine.json");
    web.browser->refuses = true;
    web.press(ParksButton::hand_out);
    CHECK(web.parks().told() == "This browser refused the download.");
    CHECK(std::ranges::any_of(web.picture().words, &skatepark::ParksWords::refused));
}

TEST_CASE("A file that comes while something else is on the screen waits, and a cancelled choice does "
          "nothing") {
    const Folder folder;
    const auto path = folder.file("given.json", text_of(kept_field("Given", 3)));
    Player player;
    player.build_something();
    player.open_parks();
    player.press(ParksButton::save);
    REQUIRE(player.parks().page() == ParksPage::name);
    player.touch.input.drop(path);
    player.touch.frames(3);
    CHECK(player.parks().page() == ParksPage::name);
    CHECK(player.store->entries().empty());
    player.name("Mine");
    player.touch.frames(3);
    CHECK(player.session->park() == field(3));
    CHECK(player.store->entries().size() == 2);

    player.touch.tap_help();
    REQUIRE(player.session->explaining());
    player.touch.input.drop(folder.file("other.json", text_of(kept_field("Other", 2))));
    player.touch.frames(3);
    CHECK(player.session->park() == field(3));
    player.touch.tap_help();
    player.touch.frames(3);
    CHECK(player.session->park() == field(2));

    auto web = on_a_page();
    web.open_parks();
    web.press(ParksButton::open_file);
    web.touch.frames(5);
    CHECK(web.parks().visible());
    web.browser->pick = {State::cancelled};
    web.touch.frames(3);
    CHECK(web.parks().page() == ParksPage::list);
    CHECK(std::ranges::none_of(web.picture().words, &skatepark::ParksWords::refused));
    CHECK(web.session->park() == field());
    CHECK(web.store->entries().empty());
}

TEST_CASE("A file dropped during the ride opens in the builder, and several at once are refused together") {
    const Folder folder;
    const auto path = folder.file("given.json", text_of(kept_field("Given", 3)));
    Player player;
    player.tap(Key::b);
    REQUIRE_FALSE(player.session->build().open());
    player.touch.input.drop(path).drop(path);
    player.touch.frames(2);
    CHECK(player.parks().visible());
    CHECK(player.parks().told() == "Drop one park at a time.");
    CHECK(player.store->entries().empty());
    player.press(ParksButton::back);
    CHECK_FALSE(player.session->build().open());
    player.touch.input.drop(path);
    player.touch.frames(2);
    CHECK_FALSE(player.parks().visible());
    CHECK(player.session->build().open());
    CHECK(player.session->park() == field(3));
}

TEST_CASE("A file that cannot be kept is not opened either, and says so") {
    for (const auto mood :
         {MoodyStore::Mood::full, MoodyStore::Mood::refuses_writing, MoodyStore::Mood::refuses_listing}) {
        auto player = on_a_page();
        player.open_parks();
        player.store->feels(mood);
        open_file(player, text_of(kept_field("Given", 3)));
        CHECK(player.parks().page() == ParksPage::list);
        CHECK(player.parks().told().size() > 20);
        CHECK(std::ranges::any_of(player.picture().words, &skatepark::ParksWords::refused));
        CHECK(player.session->park() == field());
        player.store->feels(MoodyStore::Mood::fine);
        CHECK(player.store->entries().empty());
    }
}

#ifndef _WIN32
TEST_CASE("On a computer a park is handed out in the Downloads folder, and a second one beside it") {
    const Folder folder;
    struct Downloads {
        std::optional<std::string> before;
        explicit Downloads(const fs::path &path) {
            if (const char *old = std::getenv("XDG_DOWNLOAD_DIR"))
                before = old;
            ::setenv("XDG_DOWNLOAD_DIR", path.c_str(), 1);
        }
        ~Downloads() {
            before ? ::setenv("XDG_DOWNLOAD_DIR", before->c_str(), 1) : ::unsetenv("XDG_DOWNLOAD_DIR");
        }
        Downloads(const Downloads &) = delete;
        Downloads &operator=(const Downloads &) = delete;
    } const downloads(folder.path);
    Player player;
    const auto text = text_of(kept_field("Mine", 1));
    player.store->write("skatepark/scenes/mine.json", text);
    player.open_parks();
    player.choose("skatepark/scenes/mine.json");
    for (const auto *name : {"skatepark-mine.json", "skatepark-mine-2.json"}) {
        player.press(ParksButton::hand_out);
        CHECK(player.parks().told() == "Saved to " + (folder.path / name).string() + ".");
        std::ifstream in(folder.path / name, std::ios::binary);
        CHECK(std::string(std::istreambuf_iterator<char>(in), {}) == text);
    }
}
#endif
