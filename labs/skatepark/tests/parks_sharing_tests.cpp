#include "parks_player.h"

#include "skatepark/offers.h"
#include "skatepark/presentation/park_model.h"
#include "skatepark/unsaved_park.h"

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
#include <vector>

using namespace skatepark::testing;
using Player = skatepark::testing::ParksPlayer;
using skatepark::ParksButton;
using skatepark::ParksPage;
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
    fs::path path = claimed();
    Folder() = default;
    ~Folder() {
        std::error_code ignored;
        fs::remove_all(path, ignored);
    }
    Folder(const Folder &) = delete;
    Folder &operator=(const Folder &) = delete;

    std::string file(std::string_view name, std::string_view bytes) const {
        const auto at = path / kinetra_lab::utf8_path(name);
        std::ofstream out(at, std::ios::binary);
        out << bytes;
        out.close();
        const auto written = kinetra_lab::utf8_text(at.u8string());
        REQUIRE_MESSAGE(out.good(), "could not write ", written);
        return written;
    }

  private:
    static fs::path claimed() {
        const auto now = std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
        for (int next = 0;; ++next) {
            auto wanted =
                fs::temp_directory_path() / ("skatepark-sharing-" + now + '-' + std::to_string(next));
            if (fs::create_directory(wanted))
                return wanted;
        }
    }
};

std::vector<kinetra_lab::StoreEntry> parks_of(const kinetra_lab::Store &store) {
    auto entries = store.entries();
    std::erase_if(entries, [](const auto &entry) { return entry.name == skatepark::unsaved_entry; });
    return entries;
}

std::shared_ptr<MoodyStore> store_with_a_copy(const std::string &entry = {}) {
    auto store = std::make_shared<MoodyStore>();
    const std::string name = "Mine";
    const auto park = field(2);
    skatepark::UnsavedPark(store, false).follow({park, field_start, name, entry, true}, 0);
    REQUIRE(store->read(skatepark::unsaved_entry));
    return store;
}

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

skatepark::KeptPark hills(int lines, float length) {
    skatepark::KeptPark kept{"Hills", {{.kind = skatepark::PartKind::terrain}}, {}};
    auto &grid = kept.park[0].grid;
    for (int line = 0; line < lines; ++line)
        grid.across.push_back(length * (static_cast<float>(line) / static_cast<float>(lines - 1) - 0.5F));
    grid.along = grid.across;
    grid.heights.assign(grid.across.size() * grid.along.size(), 0);
    return kept;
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
    INFO(player.parks().told());
    player.build_something();
    player.open_parks();
    player.press(ParksButton::save);
    REQUIRE(player.parks().page() == ParksPage::name);
    player.touch.input.drop(path);
    player.touch.frames(3);
    CHECK(player.parks().page() == ParksPage::name);
    CHECK(parks_of(*player.store).empty());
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
    INFO(player.parks().told());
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

TEST_CASE("A file with the name of the park that comes with Skatepark is one park, also opened twice") {
    auto player = on_a_page();
    const auto given = text_of(kept_field(std::string(skatepark::standard_name), 2));
    open_file(player, given);
    REQUIRE(player.session->park() == field(2));
    REQUIRE(player.store->entries().size() == 1);
    open_file(player, given);
    CHECK(player.session->park() == field(2));
    CHECK(player.store->entries().size() == 1);
}

TEST_CASE("Saving first keeps both the changes and the park from the file, also when they were one park") {
    for (const auto way : {Way::keys, Way::finger}) {
        CAPTURE(static_cast<int>(way));
        auto player = on_a_page(way);
        const auto given = text_of(kept_field("Given", 3));
        open_file(player, given);
        REQUIRE(player.session->park() == field(3));
        player.build_something();
        const auto changed = player.session->park();
        open_file(player, given);
        REQUIRE(player.parks().page() == ParksPage::question);
        player.press(ParksButton::yes);
        CHECK_FALSE(player.parks().visible());
        CHECK(player.session->park() == field(3));
        bool changes_kept = false, given_kept = false;
        for (const auto &entry : player.store->entries()) {
            const auto park = skatepark::load_park(*player.store, entry.name).kept.park;
            changes_kept |= park == changed;
            given_kept |= park == field(3);
        }
        CHECK(changes_kept);
        CHECK(given_kept);
    }
}

TEST_CASE("The question over the same file says under which name the changes are kept, and only then") {
    auto player = on_a_page();
    const auto given = text_of(kept_field("Given", 3));
    open_file(player, given);
    player.build_something();
    const auto changed = player.session->park();
    open_file(player, given);
    REQUIRE(player.parks().page() == ParksPage::question);
    CHECK(player.parks().told().find("\"Given 2\"") != std::string::npos);
    player.press(ParksButton::no);
    CHECK(player.session->park() == changed);
    CHECK(parks_of(*player.store).size() == 1);

    open_file(player, given);
    player.press(ParksButton::other);
    CHECK(player.session->park() == field(3));
    CHECK(player.store->entries().size() == 1);

    player.build_something();
    const auto again = player.session->park();
    open_file(player, text_of(kept_field("Other", 2)));
    REQUIRE(player.parks().page() == ParksPage::question);
    CHECK(player.parks().told().find("\"Given 2\"") == std::string::npos);
    player.press(ParksButton::yes);
    CHECK(player.session->park() == field(2));
    CHECK(player.store->entries().size() == 2);
    CHECK(skatepark::load_park(*player.store, "skatepark/scenes/given.json").kept.park == again);
}

TEST_CASE("Of files dropped one after another while a question waits, none disappears without a word") {
    const Folder folder;
    Player player;
    INFO(player.parks().told());
    player.build_something();
    const auto built = player.session->park();
    player.touch.input.drop(folder.file("a.json", text_of(kept_field("First", 1))));
    player.touch.frames(2);
    REQUIRE(player.parks().page() == ParksPage::question);
    player.touch.input.drop(folder.file("b.json", text_of(kept_field("Second", 2))));
    player.touch.frames(2);
    player.touch.input.drop(folder.file("c.json", text_of(kept_field("Third", 3))));
    player.touch.frames(2);
    CHECK(player.parks().page() == ParksPage::question);
    bool refused = false;
    for (int answers = 0; answers < 4; ++answers) {
        if (player.parks().page() == ParksPage::question)
            player.press(ParksButton::no);
        player.touch.frames(2);
        refused |= std::ranges::any_of(player.picture().words, &skatepark::ParksWords::refused);
    }
    CHECK(player.session->park() == built);
    CHECK_FALSE(refused);
    CHECK(parks_of(*player.store).size() == 3);
}

TEST_CASE("Of files that wait, the reason of a refused one stays on the screen after the good ones") {
    const Folder folder;
    const auto good = folder.file("good.json", text_of(kept_field("Good", 2)));
    const auto broken = folder.file("broken.json", "{"), wrong = folder.file("wrong.json", "[]");
    for (const bool two_refused : {false, true}) {
        CAPTURE(two_refused);
        for (const auto way : {ParksButton::no, ParksButton::other}) {
            CAPTURE(static_cast<int>(way));
            Player player;
            INFO(player.parks().told());
            player.build_something();
            const auto built = player.session->park();
            player.leave();
            REQUIRE(player.parks().page() == ParksPage::question);
            for (const auto &file :
                 two_refused ? std::vector{broken, good, wrong} : std::vector{broken, good}) {
                player.touch.input.drop(file);
                player.touch.frames(2);
            }
            player.press(ParksButton::no);
            player.touch.frames(3);
            REQUIRE(player.parks().page() == ParksPage::question);
            CHECK(player.parks().told().find("not saved") != std::string::npos);
            player.press(way);
            player.touch.frames(30);
            CHECK(player.session->park() == (way == ParksButton::no ? built : field(2)));
            REQUIRE(player.parks().visible());
            CHECK(player.parks().page() == ParksPage::list);
            CHECK(player.parks().told() == (two_refused
                                                ? "2 files could not be opened: broken.json, wrong.json."
                                                : "broken.json: This file is not a park, or it is damaged."));
            CHECK(std::ranges::any_of(player.picture().words, &skatepark::ParksWords::refused));
            CHECK(parks_of(*player.store).size() == 1);
        }
    }
}

TEST_CASE("A terrain too large to draw is refused, from a file and from the list, and a large one opens" *
          doctest::test_suite("long")) {
    const Folder folder;
    Player player;
    player.build_something();
    const auto built = player.session->park();
    for (const auto &[lines, length] : {std::pair{2, 300.0F}, {2, 1000.0F}, {256, 255.0F}}) {
        CAPTURE(lines);
        CAPTURE(length);
        const auto text = text_of(hills(lines, length));
        REQUIRE(skatepark::read_park(text).ridable());
        player.touch.input.drop(folder.file("hills.json", text));
        player.touch.frames(2);
        CHECK(player.parks().page() == ParksPage::list);
        CHECK(player.parks().told() ==
              "\"Hills\" has more shapes than a phone can draw, so it cannot be opened.");
        CHECK(parks_of(*player.store).empty());
        CHECK(player.session->park() == built);
    }
    player.store->write("skatepark/scenes/hills.json", text_of(hills(256, 255)));
    player.press(ParksButton::back);
    player.open_parks();
    player.choose("skatepark/scenes/hills.json");
    player.press(ParksButton::open);
    player.press(ParksButton::other);
    CHECK(player.parks().told().find("more shapes than a phone can draw") != std::string::npos);
    CHECK(player.session->park() == built);

    const auto large = hills(200, 199);
    player.touch.input.drop(folder.file("large.json", text_of(large)));
    player.touch.frames(2);
    INFO(player.parks().told());
    REQUIRE(player.parks().page() == ParksPage::question);
    player.press(ParksButton::other);
    CHECK(player.session->park() == large.park);
}

TEST_CASE("SHARE gives the chosen park as its file is now, and changes nothing") {
    auto player = on_a_page();
    const std::string mine = "skatepark/scenes/mine.json", other = "skatepark/scenes/other.json";
    player.store->write(mine, text_of(kept_field("Mine", 1)));
    player.store->write(other, text_of(kept_field("Other", 2)));
    player.open_parks();
    player.choose(mine);
    player.press(ParksButton::open);
    player.build_something();
    const auto built = player.session->park();
    player.open_parks();
    player.choose(other);
    const auto entries = player.store->entries();
    player.press(ParksButton::hand_out);
    REQUIRE(player.browser->downloads.size() == 1);
    CHECK(player.browser->downloads.back().name == "skatepark-other.json");
    CHECK(player.browser->downloads.back().bytes == text_of(kept_field("Other", 2)));
    CHECK(player.store->entries() == entries);
    CHECK(player.session->park() == built);
    CHECK(player.parks().unsaved(built));

    player.press(ParksButton::rename);
    player.name("Third line");
    player.press(ParksButton::hand_out);
    REQUIRE(player.browser->downloads.size() == 2);
    CHECK(player.browser->downloads.back().name == "skatepark-third-line.json");
    CHECK(skatepark::read_park(player.browser->downloads.back().bytes).kept.name == "Third line");

    player.store->remove(other);
    player.press(ParksButton::hand_out);
    CHECK(player.browser->downloads.size() == 2);
    CHECK(player.parks().told() == "This park is no longer there.");
    CHECK(std::ranges::any_of(player.picture().words, &skatepark::ParksWords::refused));
}

TEST_CASE(
    "A dropped file of exactly 2 MB and one of 200 parts open, and one byte or one part more does not") {
    const Folder folder;
    Player player;
    INFO(player.parks().told());
    auto text = text_of(kept_field("Large", 1));
    text.resize(skatepark::park_file_limit, ' ');
    player.touch.input.drop(folder.file("large.json", text));
    player.touch.frames(2);
    CHECK(player.session->park() == field(1));
    player.touch.input.drop(folder.file("larger.json", text + ' '));
    player.touch.frames(2);
    CHECK(player.parks().told() == "larger.json is larger than 2 MB.");

    skatepark::KeptPark full{"Full", {}, {.place = {-59, -31}}};
    full.park.push_back({.kind = skatepark::PartKind::ground,
                         .surface = skatepark::Surface::asphalt,
                         .sizes = {{skatepark::Size::length, 120}, {skatepark::Size::width, 64}}});
    for (std::size_t each = 1; each < skatepark::most_parts; ++each) {
        const std::size_t across = each % 20, along = each / 20;
        full.park.push_back(
            block({static_cast<float>(across) * 6 - 57, static_cast<float>(along) * 6 - 27}, 1));
    }
    auto more = nlohmann::json::parse(text_of(full));
    more["data"]["parts"].push_back(more["data"]["parts"].back());
    player.touch.input.drop(folder.file("more.json", more.dump()));
    player.touch.frames(2);
    CHECK(player.parks().told().find("201 parts") != std::string::npos);
    CHECK(player.session->park() == field(1));
    CHECK(player.store->entries().size() == 1);
    player.touch.input.drop(folder.file("full.json", text_of(full)));
    player.touch.frames(2);
    INFO(player.parks().told());
    CHECK(player.session->park() == full.park);
    CHECK(player.store->entries().size() == 2);
}

TEST_CASE("A file dropped in WATCH goes back to the ride and opens in the builder, or says why not") {
    const Folder folder;
    const auto good = folder.file("given.json", text_of(kept_field("Given", 3)));
    const auto broken = folder.file("broken.json", "{");
    Player player;
    INFO(player.parks().told());
    player.tap(kinetra::Key::b);
    const auto watch = [&] {
        player.tap(kinetra::Key::v);
        REQUIRE(player.session->watch());
    };
    watch();
    player.touch.input.drop(broken);
    player.touch.frames(3);
    CHECK_FALSE(player.session->watch());
    REQUIRE(player.parks().visible());
    CHECK_FALSE(player.parks().told().empty());
    player.press(ParksButton::back);
    CHECK(player.session->park() == field());

    for (const bool explaining : {true, false}) {
        CAPTURE(explaining);
        watch();
        const auto open_or_close = [&] {
            if (explaining)
                player.touch.tap_help();
            else
                player.tap(kinetra::Key::control);
        };
        open_or_close();
        player.touch.input.drop(explaining ? broken : good);
        player.touch.frames(3);
        CHECK(player.session->watch());
        CHECK_FALSE(player.parks().visible());
        open_or_close();
        player.touch.frames(3);
        CHECK_FALSE(player.session->watch());
        if (explaining)
            player.press(ParksButton::back);
    }
    CHECK(player.session->build().open());
    CHECK(player.session->park() == field(3));
    CHECK(player.store->entries().size() == 1);
}

TEST_CASE("A file dropped in WATCH asks first when your own park is not saved") {
    const Folder folder;
    Player player;
    INFO(player.parks().told());
    player.build_something();
    const auto mine = player.session->park();
    player.tap(kinetra::Key::b);
    REQUIRE_FALSE(player.session->build().open());
    player.tap(kinetra::Key::v);
    REQUIRE(player.session->watch());
    player.touch.input.drop(folder.file("given.json", text_of(kept_field("Given", 3))));
    player.touch.frames(3);
    CHECK_FALSE(player.session->watch());
    REQUIRE(player.parks().visible());
    CHECK(player.parks().page() == ParksPage::question);
    CHECK(player.session->park() == mine);
}

TEST_CASE("After a refused file the ride goes on where it was") {
    const Folder folder;
    const auto broken = folder.file("broken.json", "{");
    Player player;
    player.tap(kinetra::Key::b);
    REQUIRE_FALSE(player.session->build().open());
    player.touch.input.press(kinetra::Key::w);
    player.touch.frames(60);
    player.touch.input.release(kinetra::Key::w);
    const auto before = player.session->rider().state();
    REQUIRE(kinetra::distance(kinetra::Vec2{before.board.position.x, before.board.position.y},
                              field_start.place) > 0.1F);
    player.touch.input.drop(broken);
    player.touch.frames(30);
    REQUIRE(player.parks().visible());
    CHECK(player.session->rider().state().ticks == before.ticks);
    player.press(ParksButton::back);
    CHECK_FALSE(player.parks().visible());
    CHECK_FALSE(player.session->build().open());
    player.touch.frames(10);
    CHECK(player.session->rider().state().ticks > before.ticks);
    CHECK(player.session->park() == field());
}

TEST_CASE("A file that was kept but not opened is chosen and in sight in a long list, on every screen" *
          doctest::test_suite("long")) {
    for (const kinetra::Vec2 viewport : screens) {
        CAPTURE(viewport.x);
        Player player(Way::finger, viewport, std::make_shared<MoodyStore>(), std::make_shared<GivenPage>());
        for (int each = 10; each < 40; ++each)
            player.store->write("skatepark/scenes/park-" + std::to_string(each) + ".json",
                                text_of(kept_field("Park " + std::to_string(each))));
        player.build_something();
        open_file(player, text_of(kept_field("Park 25", 3)));
        REQUIRE(player.parks().page() == ParksPage::question);
        player.press(ParksButton::no);
        CHECK(player.parks().selected() == "skatepark/scenes/park-25-2.json");
        const auto seen = std::ranges::find_if(player.picture().cells, [](const auto &cell) {
            return cell.press.button == ParksButton::park && cell.label == "Park 25 2";
        });
        CHECK(seen != player.picture().cells.end());
    }
}

TEST_CASE("A file dropped on the question before leaving is still there when the player stays") {
    const Folder folder;
    Player player;
    INFO(player.parks().told());
    player.build_something();
    const auto built = player.session->park();
    player.leave();
    REQUIRE(player.parks().page() == ParksPage::question);
    player.touch.input.drop(folder.file("given.json", text_of(kept_field("Given", 3))));
    player.touch.frames(2);
    CHECK(player.parks().page() == ParksPage::question);
    CHECK(parks_of(*player.store).empty());
    player.press(ParksButton::no);
    player.touch.frames(2);
    CHECK(parks_of(*player.store).size() == 1);
    CHECK(player.session->park() == built);
    CHECK(player.parks().visible());
    CHECK(player.parks().page() == ParksPage::question);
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

TEST_CASE(
    "A file dropped on the question about the unsaved park opens after the answer, and nothing is lost") {
    const Folder folder;
    const auto file = folder.file("given.json", text_of(kept_field("Given", 3)));
    for (const auto way : ways)
        for (const auto button : {ParksButton::yes, ParksButton::other}) {
            CAPTURE(static_cast<int>(way));
            CAPTURE(static_cast<int>(button));
            auto store = std::make_shared<MoodyStore>();
            skatepark::Park built;
            {
                Player player(Way::keys, desktop, store);
                player.build_something();
                built = player.session->park();
            }
            const auto copy = store->read(skatepark::unsaved_entry);
            REQUIRE(copy);
            Player player(way, desktop, store);
            INFO(player.parks().told());
            REQUIRE(player.parks().page() == ParksPage::question);
            player.touch.input.drop(file);
            player.touch.frames(3);
            CHECK(player.parks().told().find("did not save") != std::string::npos);
            CHECK(store->read(skatepark::unsaved_entry) == copy);
            player.press(button);
            player.touch.frames(3);
            if (button == ParksButton::yes) {
                CHECK(player.session->park() == built);
                CHECK(store->read(skatepark::unsaved_entry) == copy);
                REQUIRE(player.parks().visible());
                REQUIRE(player.parks().page() == ParksPage::question);
                CHECK(player.parks().told().find("not saved") != std::string::npos);
                player.press(ParksButton::other);
                player.touch.frames(3);
            }
            CHECK(player.session->park() == field(3));
            CHECK_FALSE(player.parks().visible());
            CHECK_FALSE(store->read(skatepark::unsaved_entry));
        }
}

TEST_CASE("NOT NOW lets go of a dropped file with a word, and the question does not come back by itself") {
    const Folder folder;
    const auto file = folder.file("given.json", text_of(kept_field("Given", 3)));
    for (const auto way : ways) {
        CAPTURE(static_cast<int>(way));
        auto store = std::make_shared<MoodyStore>();
        {
            Player player(Way::keys, desktop, store);
            player.build_something();
        }
        const auto copy = store->read(skatepark::unsaved_entry);
        Player player(way, small_phone, store);
        INFO(player.parks().told());
        player.press(ParksButton::no);
        REQUIRE_FALSE(player.parks().visible());
        player.touch.input.drop(file);
        player.touch.frames(3);
        REQUIRE(player.parks().visible());
        REQUIRE(player.parks().page() == ParksPage::question);
        player.press(ParksButton::no);
        REQUIRE(player.parks().visible());
        CHECK(player.parks().told().find("was not opened") != std::string::npos);
        player.press(ParksButton::no);
        player.touch.frames(30);
        CHECK_FALSE(player.parks().visible());
        CHECK(player.session->park() == field());
        CHECK(store->entries().size() == 1);
        CHECK(store->read(skatepark::unsaved_entry) == copy);
    }
}

TEST_CASE("CLOSE opens a dropped file when the unsaved park could not be thrown away, as nothing waits" *
          doctest::test_suite("long")) {
    const Folder folder;
    const auto file = folder.file("given.json", text_of(kept_field("Given", 3)));
    for (const auto way : ways)
        for (const bool dropped_first : {true, false}) {
            CAPTURE(static_cast<int>(way));
            CAPTURE(dropped_first);
            const auto store = store_with_a_copy();
            Player player(way, desktop, store);
            INFO(player.parks().told());
            REQUIRE(player.parks().page() == ParksPage::question);
            store->feels(MoodyStore::Mood::refuses_removing);
            const auto drop = [&] {
                player.touch.input.drop(file);
                player.touch.frames(3);
            };
            if (dropped_first)
                drop();
            player.press(ParksButton::other);
            if (!dropped_first)
                drop();
            REQUIRE(player.parks().visible());
            REQUIRE_FALSE(player.parks().waiting());
            CHECK(player.parks().told().find("could not be removed") != std::string::npos);
            player.press(ParksButton::no);
            player.touch.frames(3);
            CHECK(player.parks().told().find("was not opened") == std::string::npos);
            CHECK_FALSE(player.parks().visible());
            CHECK(player.session->park() == field(3));
            CHECK(parks_of(*store).size() == 1);
        }
}

TEST_CASE("A dropped file waits while the saved park cannot be read, and opens after the answer" *
          doctest::test_suite("long")) {
    const Folder folder;
    constexpr auto mine = "skatepark/scenes/mine.json";
    const auto store = store_with_a_copy(mine);
    store->write(mine, text_of(kept_field("Mine", 1)));
    const auto changed = field(2);
    Player player(Way::keys, desktop, store);
    INFO(player.parks().told());
    REQUIRE(player.parks().page() == ParksPage::question);
    player.touch.input.drop(folder.file("given.json", text_of(kept_field("Given", 3))));
    player.touch.frames(3);
    store->feels(MoodyStore::Mood::refuses_reading);
    player.press(ParksButton::yes);
    CHECK(player.parks().told().find("could not be read") != std::string::npos);
    CHECK(player.parks().brought());
    store->feels(MoodyStore::Mood::fine);
    player.press(ParksButton::yes);
    player.touch.frames(3);
    CHECK(player.session->park() == changed);
    CHECK(player.parks().entry() == mine);
    REQUIRE(player.parks().page() == ParksPage::question);
    player.press(ParksButton::yes);
    player.touch.frames(3);
    CHECK(skatepark::load_park(*store, mine).kept.park == changed);
    CHECK(player.session->park() == field(3));
}

TEST_CASE("A file that is there in the first frame waits for the question, which is asked once") {
    const Folder folder;
    const auto file = folder.file("given.json", text_of(kept_field("Given", 3)));
    auto store = std::make_shared<MoodyStore>();
    {
        Player player(Way::keys, desktop, store);
        player.build_something();
    }
    const auto session = skatepark::create_session(field(), field_start, Player::memory(store));
    INFO(session->parks().told());
    kinetra_lab::testing::TouchSession touch{*session, {}};
    touch.camera.viewport = desktop;
    touch.input.drop(file);
    touch.frames(3);
    REQUIRE(session->parks().page() == ParksPage::question);
    for (int times = 0; times < 2; ++times) {
        REQUIRE(session->parks().visible());
        touch.input.tap(kinetra::Key::escape);
        touch.frames(3);
    }
    touch.frames(30);
    CHECK_FALSE(session->parks().visible());
    CHECK(store->read(skatepark::unsaved_entry));
}
