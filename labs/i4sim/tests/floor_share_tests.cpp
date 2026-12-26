#include "i4sim/blueprint/blueprint.h"
#include "i4sim/blueprint/floor_edit.h"
#include "i4sim/blueprint/scenario.h"
#include "i4sim/presentation/floor_files.h"
#include "i4sim/presentation/start_cards.h"
#include "i4sim/testing/failing_store.h"
#include "i4sim/testing/floor_screen.h"
#include "i4sim/testing/floors.h"
#include "i4sim/testing/page.h"
#include "kinetra_lab/testing/explain_session.h"

#include <kinetra/runtime/error_view.h>

#include <doctest/doctest.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <variant>
#include <vector>

using namespace i4sim;
using i4sim::testing::desktop;
using i4sim::testing::FailingStore;
using i4sim::testing::Page;
using i4sim::testing::phone;
using i4sim::testing::Screen;
using kinetra_lab::testing::rect_of;
using kinetra_lab::testing::shows;
using kinetra_lab::testing::unexplained;

namespace {
namespace fs = std::filesystem;

struct Hand {
    Vec2 viewport;
    bool touch{};
};
constexpr std::array hands{Hand{desktop, false}, Hand{desktop, true}, Hand{phone, false}, Hand{phone, true}};

struct Folder {
    Folder() = default;
    Folder(const Folder &) = delete;
    Folder &operator=(const Folder &) = delete;
    ~Folder() {
        std::error_code ignored;
        fs::remove_all(path, ignored);
    }
    std::string put(const std::string &name, std::string_view text) const {
        fs::create_directories(path);
        std::ofstream(path / name, std::ios::binary) << text;
        return kinetra_lab::utf8_text((path / name).u8string());
    }
    std::ptrdiff_t files() const {
        return fs::exists(path) ? std::distance(fs::directory_iterator(path), fs::directory_iterator()) : 0;
    }

    fs::path path =
        fs::temp_directory_path() /
        ("i4sim-share-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
};

std::string text_of(const fs::path &path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

Blueprint named(Blueprint floor, std::string_view name) {
    floor.name = name;
    return floor;
}

Blueprint edited_floor() {
    auto floor = std::get<Edit>(place_wall(starting_floor("LINE A"), 0)).floor;
    return std::get<Edit>(delete_piece(floor, {PieceKind::station, 1})).floor;
}

std::vector<FloorFile> kept_in(const std::shared_ptr<kinetra_lab::Store> &store) {
    return FloorFiles(store).list().floors;
}

FloorFile keep_floor(const std::shared_ptr<kinetra_lab::Store> &store) {
    FloorFiles files(store);
    auto file = files.fresh(starting_floor("ANY"));
    REQUIRE(files.save(file, edited_floor()));
    return file;
}

std::string floor_named(std::string_view name) {
    return format_blueprint(named(starting_floor("ANY"), name));
}
}

TEST_CASE("a floor saved as a file is a blueprint, and opened again it is the same floor") {
    std::vector floors{starting_floor("MY FLOOR 1"), edited_floor()};
    for (const auto &shipped : test::shipped_floors())
        floors.push_back(load_blueprint(shipped));
    REQUIRE(floors.size() > 8);
    for (const auto &floor : floors) {
        CAPTURE(floor.name);
        const Folder folder;
        const auto handed = hand_out_floor(floor, {nullptr, folder.path, "the Downloads folder"});
        REQUIRE_FALSE(handed.refused);
        CHECK(handed.path == folder.path / floor_file_name(floor.name));
        CHECK(handed.note.find(floor_file_name(floor.name)) != std::string::npos);
        CHECK(load_blueprint(handed.path) == floor);
        CHECK(discover_blueprints(folder.path) == std::vector{handed.path});
        const auto store = std::make_shared<FailingStore>();
        FloorFiles files(store);
        const auto opened = files.take_in(text_of(handed.path), "shared.json");
        CHECK(opened.refusal.empty());
        REQUIRE(opened.file.has_value());
        CHECK(opened.file->state == FloorState::saved);
        CHECK(opened.file->floor == floor);
        REQUIRE(kept_in(store).size() == 1);
        CHECK(kept_in(store)[0].floor == floor);
    }
}

TEST_CASE("a second save of a floor leaves the first file as it was") {
    const Folder folder;
    const kinetra_lab::HandoutPlace place{nullptr, folder.path, "the Downloads folder"};
    const auto first = hand_out_floor(edited_floor(), place);
    const auto second = hand_out_floor(starting_floor("LINE A"), place);
    CHECK(first.path != second.path);
    CHECK(load_blueprint(first.path) == edited_floor());
    CHECK(load_blueprint(second.path) == starting_floor("LINE A"));
}

TEST_CASE("a file that cannot be saved says so") {
    const Folder folder;
    const auto file = folder.put("taken", "a file, no folder");
    const auto floor = starting_floor("LINE A");
    const auto nowhere =
        hand_out_floor(floor, {nullptr, kinetra_lab::utf8_path(file), "the Downloads folder"});
    CHECK(nowhere.refused);
    CHECK(nowhere.note == "Could not save i4sim-line-a.json in the Downloads folder.");
    Page page;
    page.refuses = true;
    CHECK(hand_out_floor(floor, {&page, {}, {}}).refused);
    page.refuses = false;
    auto unwritable = floor;
    unwritable.origin = {1, 0};
    const auto broken = hand_out_floor(unwritable, {&page, {}, {}});
    CHECK(broken.refused);
    CHECK(broken.note == "Could not save i4sim-line-a.json.");
    CHECK(page.names.empty());
}

TEST_CASE("the file name comes from the floor's name and is safe on every system") {
    CHECK(floor_file_name("MY FLOOR 2") == "i4sim-my-floor-2.json");
    CHECK(floor_file_name("a/b\\c:*?\"<>|") == "i4sim-a-b-c.json");
    CHECK(floor_file_name("../../etc") == "i4sim-etc.json");
    CHECK(floor_file_name("CON") == "i4sim-con.json");
    CHECK(floor_file_name("LINE A. ") == "i4sim-line-a.json");
    CHECK(floor_file_name("工場") == "i4sim.json");
    CHECK(floor_file_name(std::string(longest_floor_name, 'W')) ==
          "i4sim-" + std::string(longest_floor_name, 'w') + ".json");
}

TEST_CASE("a file that is no floor, or a damaged one, is refused in plain words and nothing is kept" *
          doctest::test_suite("long")) {
    const std::string no_floor = "This file is not a floor, or it is damaged",
                      damaged = "This floor is damaged: ",
                      odd = damaged + "a value is missing or is not what it should be";
    const auto with = [](std::string_view was, std::string_view is) {
        auto text = floor_named("X");
        const auto at = text.find(was);
        REQUIRE(at != std::string::npos);
        return text.replace(at, was.size(), is);
    };
    const auto changed = [](const auto &change) {
        auto floor = nlohmann::json::parse(floor_named("X"));
        change(floor);
        return floor.dump();
    };
    auto kept =
        nlohmann::json{{"format", "i4sim.floor"}, {"version", 99}, {"data", nlohmann::json::object()}};
    const auto newer = kept.dump();
    kept["version"] = 1;
    const auto kept_nothing = kept.dump();
    kept["data"]["blueprint"] = {{"name", "x"}, {"dimension", 3}};
    const auto kept_odd = kept.dump();
    kept["data"]["blueprint"] = nlohmann::json::parse(with("\"Kuka\"", "\"Kukla\""));
    const auto kept_unknown = kept.dump();
    kept["data"] = "text";
    const auto kept_text = kept.dump();
    auto large = starting_floor("X");
    large.dimension = {240 * 200, 240 * 200};
    const std::size_t deep = 1 << 20;
    const std::string nested = R"({"format":"i4sim.floor","version":1,"data":{"blueprint":)" +
                               std::string(deep, '[') + std::string(deep, ']') + "}}";
    const auto corner = [](double x, double y) { return nlohmann::json{{"X", x}, {"Y", y}}; };
    const auto with_group = [&](std::string_view groups, std::string_view model, const nlohmann::json &size) {
        return changed([&](auto &floor) {
            floor[std::string(groups)] = {{{"id", 1},
                                           {"model", model},
                                           {"position", corner(0, 0)},
                                           {"processingPos", corner(0, 0)},
                                           {"dimension", size}}};
        });
    };
    const auto with_walls = [&](int count, const nlohmann::json &size) {
        return changed([&](auto &floor) {
            for (int wall = 0; wall < count; ++wall)
                floor["forbiddenZones"].push_back(
                    {{"id", wall}, {"position", corner(0, 0)}, {"dimension", size}});
        });
    };
    const auto with_cells = [&](double width) {
        return changed([&](auto &floor) {
            floor["dimension"] = corner(100 * width, 1200);
            floor["cellSize"] = corner(width, 1200);
        });
    };
    const std::string long_id(longest_text + 1, 'W');
    const std::vector<std::pair<std::string, std::string>> files{
        {with_group("moverGroups", "APM4220", corner(1, 1e30)), damaged + "Too many units in a group"},
        {with_group("moverGroups", "APM4220", corner(1e30, 1)), damaged + "Too many units in a group"},
        {with_group("producerGroups", "Kuka", corner(1, 1e30)), damaged + "Too many units in a group"},
        {with_group("producerGroups", "Kuka", corner(1e30, 1)), damaged + "Too many units in a group"},
        {with_group("moverGroups", "Kuka", corner(240, 240)), damaged + "Invalid mover model: Kuka"},
        {changed([](auto &floor) { floor["movers"][0]["model"] = "Kuka"; }),
         damaged + "Invalid mover model: Kuka"},
        {changed([&](auto &floor) { floor["movers"][0]["id"] = long_id; }),
         damaged + "A unit ID has more than 100 characters"},
        {changed([&](auto &floor) { floor["producers"][0]["id"] = long_id; }),
         damaged + "A unit ID has more than 100 characters"},
        {changed([&](auto &floor) {
             floor["forbiddenZones"] = {
                 {{"id", long_id}, {"position", corner(0, 0)}, {"dimension", corner(240, 240)}}};
         }),
         damaged + "A unit ID has more than 100 characters"},
        {with_walls(int(most_units) + 1, corner(1, 1)), damaged + "Too many walls"},
        {with_walls(11, corner(1680, 1200)), damaged + "Walls cover the floor more than 10 times"},
        {with_cells(0.01), damaged + "One side of cellSize must be at most 10000 times the other"},
        {changed([&](auto &floor) {
             floor["movers"] = floor["producers"] = nlohmann::json::array();
             floor["dimension"] = corner(1, 1);
             floor["cellSize"] = corner(0.1, 0.1);
         }),
         "A cell of a floor is at least 1 mm on each side."},
        {changed([&](auto &floor) { floor["dimension"] = floor["cellSize"] = corner(10001, 10001); }),
         damaged + "cellSize must be at most 10000 mm on each side"},
        {changed([](auto &floor) { floor["moverMaxExtent"] = 10001; }),
         damaged + "moverMaxExtent must be at most 10000 mm"},
        {"", no_floor},
        {" \n", no_floor},
        {"{ broken", no_floor},
        {"hello", no_floor},
        {"\xff\xfe\x01", no_floor},
        {"\x89PNG\r\n\x1a\n", no_floor},
        {"<!DOCTYPE html><html></html>", no_floor},
        {"X;Y\n1;2\n", no_floor},
        {with("240", "1e999"), no_floor},
        {std::string(deep, '['), no_floor},
        {std::string(deep, '[') + std::string(deep, ']'), no_floor},
        {"null", no_floor},
        {"[]", no_floor},
        {"{}", no_floor},
        {R"({"name": "package", "version": "1.0"})", no_floor},
        {R"({"format": "skatepark.park", "version": 1, "data": {}})", no_floor},
        {std::string(largest_blueprint_file + 1, ' '), "This file is larger than 8 MB"},
        {format_blueprint(large), "A floor has 1 to 10000 cells."},
        {newer, "A newer Kinetra-Lab made this file"},
        {kept_text, no_floor},
        {kept_nothing, no_floor},
        {kept_odd, odd},
        {nested, no_floor},
        {kept_unknown, damaged + "Unknown unit model: Kukla"},
        {R"({"dimension": 3})", odd},
        {changed([](auto &floor) { floor.erase("cellSize"); }), odd},
        {changed([](auto &floor) { floor["name"] = 7; }), odd},
        {changed([](auto &floor) { floor["movers"][0].erase("position"); }), odd},
        {changed([](auto &floor) { floor["movers"] = "three"; }), damaged + "movers must be an array"},
        {changed([](auto &floor) { floor["dimension"]["X"] = "wide"; }), damaged + "Expected a number"},
        {changed([](auto &floor) { floor["dimension"]["X"] = -240; }),
         damaged + "dimension must be positive"},
        {changed([](auto &floor) { floor["dimension"]["X"] = 1e9; }),
         damaged + "dimension and cellSize must give 1 to 1000000 cells"},
        {changed([](auto &floor) { floor["cellSize"]["X"] = 1e-6; }),
         damaged + "dimension and cellSize must give 1 to 1000000 cells"},
        {changed([](auto &floor) { floor["movers"][0]["position"]["X"] = 99999; }),
         damaged + "Unit or zone lies outside blueprint dimensions"},
        {changed([](auto &floor) { floor["movers"].push_back(floor["movers"][0]); }),
         damaged + "Duplicate unit ID: "},
        {with("\"Kuka\"", "\"Kukla\""), damaged + "Unknown unit model: Kukla"},
        {with("\"Kuka\"", "\"" + std::string(100000, 'K') + "\""), damaged + "Unknown unit model: KKK"}};
    for (const auto &[text, reason] : files) {
        CAPTURE(text.substr(0, 60));
        CAPTURE(reason);
        const auto store = std::make_shared<FailingStore>();
        FloorFiles floors(store);
        const auto opened = floors.take_in(text, "shared.json");
        CHECK_FALSE(opened.file.has_value());
        CAPTURE(opened.refusal);
        CHECK(opened.refusal.starts_with("shared.json: " + reason));
        CHECK(opened.refusal.find("shared.json", 1) == std::string::npos);
        CHECK(opened.refusal.find("json.exception") == std::string::npos);
        CHECK(opened.refusal.size() < 200);
        CHECK(store->kept.empty());
        CHECK(floors.list().floors.empty());
    }
}

TEST_CASE("a group whose places no longer grow ends, and one that is narrower than a unit gives one row") {
    const auto text = [](std::string_view groups, std::string_view place) {
        auto floor = nlohmann::json::parse(floor_named("GROUP"));
        floor["movers"] = floor["producers"] = nlohmann::json::array();
        floor[std::string(groups)] = nlohmann::json::array({nlohmann::json::parse(place)});
        return floor.dump();
    };
    const auto far = parse_blueprint(text("producerGroups",
                                          R"({"id":1,"model":"Kuka","position":{"X":0,"Y":1e12},)"
                                          R"("processingPos":{"X":0,"Y":0},"dimension":{"X":1,"Y":1e6}})"),
                                     "far");
    CHECK(far.producers.empty());
    const auto narrow =
        parse_blueprint(text("moverGroups", R"({"id":1,"model":"APM4220","position":{"X":0,"Y":0},)"
                                            R"("dimension":{"X":1,"Y":1000000}})"),
                        "narrow");
    CHECK(narrow.movers.size() == 1);
}

TEST_CASE("a floor at every limit opens, and is kept and listed") {
    std::string accents;
    for (std::size_t i = 0; i < longest_text; ++i)
        accents += "é";
    auto crowded = starting_floor("CROWDED");
    crowded.movers[0].id = "APM4220_" + accents;
    crowded.producers[0].id = "Kuka_" + accents;
    for (int layer = 0; layer < int(most_wall_layers); ++layer)
        crowded.zones.push_back({accents, {0, 0}, crowded.dimension});
    auto posts = starting_floor("POSTS");
    for (std::size_t post = 0; post < most_units; ++post)
        posts.zones.push_back({"post", {0, 0}, {1, 1}});
    auto fine = starting_floor("FINE"), coarse = fine;
    fine.movers.clear();
    fine.producers.clear();
    coarse.movers.clear();
    coarse.producers.clear();
    fine.cell_size = {shortest_cell_side, longest_side};
    fine.dimension = {100, longest_side};
    coarse.cell_size = coarse.dimension = {longest_side, longest_side};
    coarse.mover_max_extent = longest_side;
    for (const auto &floor : {crowded, posts, fine, coarse}) {
        CAPTURE(floor.name);
        const auto store = std::make_shared<FailingStore>();
        FloorFiles files(store);
        const auto opened = files.take_in(format_blueprint(floor), "limit.json");
        CHECK(opened.refusal.empty());
        REQUIRE(opened.file.has_value());
        CHECK((opened.file->floor == floor));
        CHECK(kept_in(store)[0].state == FloorState::saved);
    }
}

TEST_CASE("a name of any length is cut where a file is read") {
    std::string accents;
    for (std::size_t i = 0; i < longest_text; ++i)
        accents += "é";
    CHECK(parse_blueprint(floor_named(accents), "name").name == accents);
    CHECK(parse_blueprint(floor_named(accents + std::string(1000, 'W')), "name").name == accents);
    const auto opened =
        FloorFiles(std::make_shared<FailingStore>()).take_in(floor_named(std::string(1000, 'W')), "name");
    REQUIRE(opened.file.has_value());
    CHECK(opened.file->name == std::string(longest_floor_name, 'W'));
}

TEST_CASE("a floor's file that is cut off anywhere says that it is damaged") {
    const auto store = std::make_shared<FailingStore>();
    const auto mine = keep_floor(store);
    store->kept.clear();
    for (const auto &text : {floor_named("LINE A"), mine.text})
        for (std::size_t end = 0; end <= text.rfind('}'); ++end) {
            CAPTURE(end);
            const auto opened = FloorFiles(store).take_in(std::string_view(text).substr(0, end), "cut.json");
            CHECK(opened.refusal == "cut.json: This file is not a floor, or it is damaged");
        }
    CHECK(store->kept.empty());
}

TEST_CASE("a damaged floor in the data folder says so on its card") {
    const auto store = std::make_shared<FailingStore>();
    const auto mine = keep_floor(store);
    const auto card = [&](std::string text) {
        store->kept[mine.entry] = std::move(text);
        const auto files = kept_in(store);
        REQUIRE(files.size() == 1);
        CHECK(files[0].state == FloorState::unreadable);
        return floor_card_text(files[0], {});
    };
    const std::string kept = "Cannot be opened. It is kept as i4sim/floors/my-floor-1.json. ";
    CHECK(card(mine.text.substr(0, mine.text.size() / 2)) ==
          kept + "This file is not a floor, or it is damaged.");
    auto odd = mine.text;
    odd.replace(odd.find("cellSize"), 8, "cellSite");
    CHECK(card(odd) == kept + "This floor is damaged: a value is missing or is not what it should be.");
    auto long_id = nlohmann::json::parse(mine.text);
    long_id["data"]["blueprint"]["movers"][0]["id"] = std::string(longest_text + 1, 'W');
    CHECK(card(long_id.dump()) == kept + "This floor is damaged: A unit ID has more than 100 characters.");
}

TEST_CASE("a floor's own file from the data folder opens too, and so does a file with a byte order mark") {
    const auto store = std::make_shared<FailingStore>();
    const auto mine = keep_floor(store);
    FloorFiles files(store);
    const auto copy = files.take_in(mine.text, "my-floor-1.json");
    REQUIRE(copy.file.has_value());
    CHECK(copy.file->floor == named(*mine.floor, "MY FLOOR 2"));
    const auto marked = files.take_in("\xEF\xBB\xBF" + floor_named("LINE A"), "line.json");
    REQUIRE(marked.file.has_value());
    CHECK(marked.file->name == "LINE A");
}

TEST_CASE("an opened floor gets a free name of at most 30 characters and never takes another's file") {
    const auto store = std::make_shared<FailingStore>();
    FloorFiles files(store);
    const auto name_of = [&](std::string_view name) {
        const auto before = store->kept;
        const auto opened = files.take_in(floor_named(name), "shared.json");
        REQUIRE(opened.file.has_value());
        CHECK(store->kept.size() == before.size() + 1);
        for (const auto &[entry, text] : before)
            CHECK(store->kept.at(entry) == text);
        CHECK(kept_in(store).size() == store->kept.size());
        return opened.file->name;
    };
    CHECK(name_of("LINE A") == "LINE A");
    CHECK(name_of("line a") == "line a 2");
    CHECK(name_of("LINE A") == "LINE A 3");
    CHECK(name_of("MY FLOOR 7") == "MY FLOOR 7");
    CHECK(name_of("MY FLOOR 7") == "MY FLOOR 8");
    CHECK(name_of("ORDER 123456789") == "ORDER 123456789");
    CHECK(name_of("ORDER 123456789") == "ORDER 123456789 2");
    CHECK(name_of("   ") == "MY FLOOR 1");
    CHECK(name_of(" two\nlines\t") == "two lines");
    CHECK(name_of(std::string(40, 'W')) == std::string(30, 'W'));
    CHECK(name_of(std::string(40, 'W')) == std::string(28, 'W') + " 2");
    std::string accents, thirty;
    for (int i = 0; i < 40; ++i) {
        accents += "é";
        if (i < 30)
            thirty += "é";
    }
    CHECK(name_of(accents) == thirty);
    CHECK(name_of("工場") == "工場");
    CHECK(name_of("車庫") == "車庫");
    auto first = kept_in(store).back();
    REQUIRE(first.name == "LINE A");
    REQUIRE_FALSE(files.rename(first, "LINE B"));
    CHECK(name_of("LINE A") == "LINE A");
}

TEST_CASE("a full list or a full storage refuses the file and keeps no half floor") {
    const auto store = std::make_shared<FailingStore>();
    FloorFiles files(store);
    const std::vector<std::pair<FailingStore::Fault, std::string>> faults{
        {FailingStore::Fault::full, "there is no room left"},
        {FailingStore::Fault::lost, "there is no room left"},
        {FailingStore::Fault::throws, "the file cannot be written"},
        {FailingStore::Fault::unlisted, "the file cannot be written"}};
    for (const auto &[fault, reason] : faults) {
        store->fault = fault;
        const auto opened = files.take_in(floor_named("LINE A"), "shared.json");
        CHECK_FALSE(opened.file.has_value());
        CHECK(opened.refusal == "shared.json: Not saved: " + reason);
        store->fault = FailingStore::Fault::none;
        CHECK(files.list().floors.empty());
        CHECK(store->kept.empty());
    }
    for (std::size_t i = 0; i < most_kept_floors; ++i)
        store->kept["i4sim/floors/kept-" + std::to_string(i) + ".json"] = "not a floor";
    const auto before = store->kept;
    CHECK(files.take_in(floor_named("LINE A"), "shared.json").refusal ==
          "shared.json: Not saved: 100 floors is the most");
    CHECK(store->kept == before);
    CHECK(files.list().floors.size() == most_kept_floors);
}

TEST_CASE("a scenario is left out and said, and pieces off the grid stay where they are") {
    std::size_t scenes = 0;
    for (const auto &shipped : test::shipped_floors()) {
        CAPTURE(shipped.string());
        const auto store = std::make_shared<FailingStore>();
        const auto opened = FloorFiles(store).take_in(text_of(shipped), "shared.json");
        REQUIRE(opened.file.has_value());
        const bool scene = load_scenario(shipped).has_value();
        scenes += scene ? 1 : 0;
        CHECK(opened.left_scenario_out == scene);
        CHECK(opened.file->floor == load_blueprint(shipped));
        CHECK(opened.file->text.find("scenario") == std::string::npos);
    }
    CHECK(scenes > 0);
    auto off = starting_floor("OFF THE GRID");
    off.movers[0].position += {13, 7};
    off.zones.push_back({"half", {300, 420}, {130, 90}});
    const auto store = std::make_shared<FailingStore>();
    const auto opened = FloorFiles(store).take_in(format_blueprint(off), "off.json");
    REQUIRE(opened.file.has_value());
    CHECK(opened.file->floor == off);
}

TEST_CASE("SAVE AS FILE stands between RENAME and DELETE and downloads the floor on a page") {
    for (const Hand hand : hands) {
        CAPTURE(hand.viewport.x);
        CAPTURE(hand.touch);
        const auto store = std::make_shared<FailingStore>();
        const auto mine = keep_floor(store);
        const auto before = store->kept;
        const auto page = std::make_shared<Page>();
        Screen screen(hand.viewport, store, page);
        screen.touch = hand.touch;
        screen.open("i4sim.screen.own");
        const auto rename = rect_of(*screen.session, "i4sim.floor.rename"),
                   save = rect_of(*screen.session, "i4sim.floor.save_file"),
                   remove = rect_of(*screen.session, "i4sim.floor.delete");
        REQUIRE(rename);
        REQUIRE(save);
        REQUIRE(remove);
        CHECK(rename->bottom() < save->top());
        CHECK(save->bottom() < remove->top());
        CHECK(unexplained(*screen.session) == 0);
        screen.click("i4sim.floor.save_file");
        REQUIRE(page->names == std::vector<std::string>{"i4sim-my-floor-1.json"});
        CHECK(page->media_types[0] == "application/json");
        CHECK(parse_blueprint(page->texts[0], "page") == *mine.floor);
        CHECK(rect_of(*screen.session, "i4sim.floor.save_file") == save);
        CHECK(rect_of(*screen.session, "i4sim.floor.delete") == remove);
        CHECK(unexplained(*screen.session) == 0);
        page->refuses = true;
        screen.click("i4sim.floor.save_file");
        CHECK(page->names.size() == 1);
        CHECK(shows(*screen.session, "i4sim.floor.panel"));
        CHECK(store->kept == before);
        screen.click("i4sim.floor.run");
        CHECK(screen.session->status() == "MY FLOOR 1 | RUNNING");
    }
}

TEST_CASE("the keys reach SAVE AS FILE") {
    const auto store = std::make_shared<FailingStore>();
    keep_floor(store);
    const auto page = std::make_shared<Page>();
    Screen screen(desktop, store, page);
    screen.open("i4sim.screen.own");
    screen.input.move_to({2, 2});
    for (const auto key : {kinetra::Key::up, kinetra::Key::up, kinetra::Key::enter}) {
        screen.input.tap(key);
        screen.frames();
    }
    CHECK(page->names.size() == 1);
    CHECK(shows(*screen.session, "i4sim.floor.panel"));
}

TEST_CASE("a floor there is no room for can still be saved as a file, and a shipped one has no such row") {
    const auto store = std::make_shared<FailingStore>();
    store->fault = FailingStore::Fault::full;
    const auto page = std::make_shared<Page>();
    Screen screen(phone, store, page);
    screen.touch = true;
    screen.open_editor();
    screen.click("i4sim.editor.viper");
    screen.click("i4sim.editor.delete");
    screen.leave_editor();
    screen.open("i4sim.screen.own");
    screen.click("i4sim.floor.save_file");
    REQUIRE(page->texts.size() == 1);
    CHECK(parse_blueprint(page->texts[0], "page").producers.size() == 3);
    screen.click("i4sim.floor.close");
    screen.open("i4sim.screen.scene");
    CHECK(shows(*screen.session, "i4sim.floor.copy"));
    CHECK_FALSE(shows(*screen.session, "i4sim.floor.save_file"));
}

#ifndef _WIN32
TEST_CASE("on a computer SAVE AS FILE writes in the Downloads folder, and a second one beside it") {
    const Folder folder;
    struct Downloads {
        explicit Downloads(const fs::path &path) {
            if (const char *old = std::getenv("XDG_DOWNLOAD_DIR"))
                previous = old;
            ::setenv("XDG_DOWNLOAD_DIR", path.c_str(), 1);
        }
        ~Downloads() {
            if (previous)
                ::setenv("XDG_DOWNLOAD_DIR", previous->c_str(), 1);
            else
                ::unsetenv("XDG_DOWNLOAD_DIR");
        }
        Downloads(const Downloads &) = delete;
        Downloads &operator=(const Downloads &) = delete;
        std::optional<std::string> previous;
    };
    const Downloads downloads(folder.path);
    const auto store = std::make_shared<FailingStore>();
    const auto mine = keep_floor(store);
    Screen screen(desktop, store);
    screen.open("i4sim.screen.own");
    CHECK(folder.files() == 0);
    screen.click("i4sim.floor.save_file");
    screen.click("i4sim.floor.save_file");
    CHECK(folder.files() == 2);
    for (const auto *name : {"i4sim-my-floor-1.json", "i4sim-my-floor-1-2.json"})
        CHECK(load_blueprint(folder.path / name) == *mine.floor);
}
#endif

TEST_CASE("a file dropped on the start screen opens the panel of a new floor of yours") {
    const Folder folder;
    const auto path = folder.put("friend.json", format_blueprint(edited_floor()));
    for (const Hand hand : hands) {
        CAPTURE(hand.viewport.x);
        CAPTURE(hand.touch);
        const auto store = std::make_shared<FailingStore>();
        const auto mine = keep_floor(store);
        const auto text = store->kept.at(mine.entry);
        Screen screen(hand.viewport, store);
        screen.touch = hand.touch;
        screen.open("i4sim.screen.own");
        screen.click("i4sim.floor.delete");
        screen.input.drop(path);
        screen.frames();
        CHECK(shows(*screen.session, "i4sim.floor.run"));
        CHECK(shows(*screen.session, "i4sim.floor.save_file"));
        CHECK(unexplained(*screen.session) == 0);
        REQUIRE(store->kept.size() == 2);
        CHECK(store->kept.at(mine.entry) == text);
        screen.click("i4sim.floor.edit");
        CHECK(screen.session->status() == "Editing | LINE A");
        screen.input.drop(path);
        screen.frames();
        CHECK_MESSAGE(store->kept.size() == 2, "a file dropped on the editor opens nothing");
        CHECK(screen.session->status() == "Editing | LINE A");
    }
}

TEST_CASE("a dropped file that cannot be opened says why and changes nothing") {
    const Folder folder;
    const auto broken = folder.put("broken.json", "{ broken"),
               good = folder.put("good.json", floor_named("GOOD"));
    const auto large = folder.put("large.json", "");
    fs::resize_file(folder.path / "large.json", largest_blueprint_file + 1);
    const auto store = std::make_shared<FailingStore>();
    Screen screen(desktop, store);
    const auto status_after = [&screen](std::initializer_list<std::string> paths) {
        for (const auto &path : paths)
            screen.input.drop(path);
        screen.frames();
        return screen.session->status();
    };
    CHECK(status_after({broken}) == "Loadscreen | broken.json: This file is not a floor, or it is damaged");
    CHECK(status_after({large}) == "Loadscreen | large.json is larger than 8 MB.");
    CHECK(status_after({good + ".gone"}) == "Loadscreen | Could not read good.json.gone.");
    CHECK(store->kept.empty());
    const std::string refusals =
        "broken.json: This file is not a floor, or it is damaged. large.json is larger than 8 MB. "
        "Could not read good.json.gone.";
    CHECK(status_after({broken, good, large, good + ".gone"}) == "Loadscreen | " + refusals);
    for (const Vec2 viewport : {desktop, phone}) {
        std::string drawn;
        for (const auto &line : kinetra::error_panel::lines(refusals, viewport))
            drawn += (drawn.empty() ? "" : " ") + line;
        CHECK(drawn == refusals);
    }
    CHECK(store->kept.size() == 1);
    CHECK(status_after({good}) == "Loadscreen");
    CHECK(store->kept.size() == 2);
    CHECK(shows(*screen.session, "i4sim.floor.panel"));
}

TEST_CASE("a dropped floor whose write cannot be checked opens and is saved once") {
    const Folder folder;
    const auto path = folder.put("friend.json", floor_named("FRIEND"));
    const auto store = std::make_shared<FailingStore>();
    store->fault = FailingStore::Fault::unread;
    Screen screen(desktop, store);
    screen.input.drop(path);
    screen.frames();
    CHECK(screen.session->status() == "Loadscreen");
    CHECK(shows(*screen.session, "i4sim.floor.save_file"));
    CHECK(store->kept.size() == 1);
    screen.click("i4sim.floor.close");
    CHECK(kinetra_lab::testing::count_shown(*screen.session, "i4sim.screen.own") == 1);
    store->fault = FailingStore::Fault::none;
    screen.open("i4sim.screen.own");
    screen.click("i4sim.floor.edit");
    CHECK(screen.session->status() == "Editing | FRIEND");
    screen.session.reset();
    REQUIRE(kept_in(store).size() == 1);
    CHECK(kept_in(store)[0].floor == named(starting_floor("ANY"), "FRIEND"));
}

TEST_CASE("a dropped floor opens its own panel beside a floor of that name that is not saved") {
    const Folder folder;
    const auto path = folder.put("friend.json", floor_named("MY FLOOR 1"));
    for (const bool room : {false, true}) {
        CAPTURE(room);
        const auto store = std::make_shared<FailingStore>();
        store->fault = FailingStore::Fault::full;
        Screen screen(desktop, store);
        screen.open_editor();
        screen.click("i4sim.editor.viper");
        screen.click("i4sim.editor.delete");
        screen.leave_editor();
        if (room)
            store->fault = FailingStore::Fault::none;
        screen.input.drop(path);
        screen.frames();
        if (!room) {
            CHECK(screen.session->status() == "Loadscreen | friend.json: Not saved: there is no room left");
            CHECK(store->kept.empty());
            continue;
        }
        screen.click("i4sim.floor.edit");
        CHECK(screen.session->status() == "Editing | MY FLOOR 2");
        const auto kept = kept_in(store);
        REQUIRE(kept.size() == 2);
        for (const auto &file : kept)
            CHECK(file.floor->producers.size() == (file.name == "MY FLOOR 1" ? 3 : 4));
    }
}

TEST_CASE("a floor with walls off the grid runs as it came and is edited in whole cells") {
    fs::path scene;
    for (const auto &shipped : test::shipped_floors())
        if (shipped.filename() == "corridor-passing.json")
            scene = shipped;
    REQUIRE_FALSE(scene.empty());
    const auto store = std::make_shared<FailingStore>();
    Screen screen(desktop, store);
    screen.input.drop(kinetra_lab::utf8_text(scene.u8string()));
    screen.frames();
    REQUIRE(store->kept.size() == 1);
    const auto before = store->kept;
    const auto floor = load_blueprint(scene);
    screen.click("i4sim.floor.edit");
    CHECK(screen.session->status() == "Editing | " + floor.name);
    CHECK(store->kept == before);
    screen.click("i4sim.editor.mover");
    screen.click("i4sim.editor.delete");
    const auto kept = kept_in(store);
    REQUIRE(kept.size() == 1);
    CHECK(kept[0].floor->movers.size() + 1 == floor.movers.size());
    const auto cells = std::get<Edit>(open_floor(floor)).floor.zones;
    CHECK(cells != floor.zones);
    CHECK(kept[0].floor->zones == cells);
}

TEST_CASE("OPEN A FILE stands right after NEW FLOOR and opens a floor through the page's one dialog") {
    using State = kinetra_lab::TakenIn::State;
    for (const Hand hand : hands) {
        CAPTURE(hand.viewport.x);
        CAPTURE(hand.touch);
        const auto store = std::make_shared<FailingStore>();
        keep_floor(store);
        const auto before = store->kept;
        const auto page = std::make_shared<Page>();
        Screen screen(hand.viewport, store, page);
        screen.touch = hand.touch;
        const auto &shown = screen.session->explained().entries();
        REQUIRE(shown.size() > 2);
        CHECK(shown[0].card == "i4sim.screen.new_floor");
        CHECK(shown[1].card == "i4sim.screen.open_file");
        CHECK(shown[2].card == "i4sim.screen.own");
        CHECK(unexplained(*screen.session) == 0);
        const auto ask = [&] {
            const auto asked = page->wanted.size();
            screen.click("i4sim.screen.open_file");
            if (page->wanted.size() == asked)
                screen.click("i4sim.screen.open_file");
            CHECK(page->wanted.size() == asked + 1);
        };
        ask();
        CHECK(kinetra_lab::accepted_files(page->wanted[0]) == ".json,application/json");
        CHECK(page->wanted[0].limit == largest_blueprint_file);
        screen.frames(20);
        CHECK_MESSAGE(page->wanted.size() == 1, "the dialog opens once");
        page->pick = {State::cancelled};
        screen.frames();
        CHECK(screen.session->status() == "Loadscreen");
        CHECK(screen.session->request() == kinetra::SessionRequest::none);
        CHECK(shows(*screen.session, "i4sim.screen.open_file"));
        CHECK_FALSE(shows(*screen.session, "i4sim.floor.panel"));
        CHECK(store->kept == before);
        ask();
        page->pick = {State::chosen, "broken.json", "{ broken"};
        screen.frames();
        CHECK(screen.session->status().starts_with("Loadscreen | broken.json: "));
        CHECK(store->kept == before);
        screen.input.tap(kinetra::Key::escape);
        screen.frames();
        ask();
        page->pick = {State::chosen, "friend.json", floor_named("FRIEND")};
        screen.frames(10);
        CHECK(shows(*screen.session, "i4sim.floor.rename"));
        CHECK(unexplained(*screen.session) == 0);
        CHECK(store->kept.size() == 2);
        screen.click("i4sim.floor.close");
        screen.input.move_to({2, 2});
        screen.input.tap(kinetra::Key::enter);
        screen.frames();
        CHECK_MESSAGE(shows(*screen.session, "i4sim.floor.rename"), "the opened floor is the lit card");
        screen.click("i4sim.floor.edit");
        CHECK(screen.session->status() == "Editing | FRIEND");
    }
}

TEST_CASE("a file chosen while a floor is open waits for the start screen") {
    const auto store = std::make_shared<FailingStore>();
    const auto page = std::make_shared<Page>();
    Screen screen(desktop, store, page);
    screen.click("i4sim.screen.open_file");
    screen.open_editor();
    page->pick = {kinetra_lab::TakenIn::State::chosen, "friend.json", floor_named("FRIEND")};
    screen.frames();
    CHECK(screen.editing());
    CHECK(store->kept.empty());
    screen.leave_editor();
    screen.frames();
    CHECK(shows(*screen.session, "i4sim.floor.rename"));
    CHECK(store->kept.size() == 1);
}

TEST_CASE(
    "on a computer the dialog's answer opens too, and without a dialog the screen says to drop the file") {
    const Folder folder;
    const auto path = folder.put("friend.json", floor_named("FRIEND"));
    const auto store = std::make_shared<FailingStore>();
    Screen screen(desktop, store);
    screen.click("i4sim.screen.open_file");
    CHECK(screen.session->status() ==
          "Loadscreen | No file dialog can open here: drop the file on this window instead.");
    screen.input.fail_file("no dialog");
    screen.frames();
    CHECK(screen.session->status() ==
          "Loadscreen | The file dialog failed: drop the file on the window instead.");
    screen.input.choose_file(path);
    screen.frames();
    CHECK(screen.session->status() == "Loadscreen");
    CHECK(shows(*screen.session, "i4sim.floor.rename"));
    CHECK(store->kept.size() == 1);
    screen.input.cancel_file();
    screen.frames();
    CHECK(shows(*screen.session, "i4sim.floor.rename"));
    CHECK(screen.session->request() == kinetra::SessionRequest::none);
}

TEST_CASE("OPEN A FILE in the launcher asks at once, and a cancel goes back to the launcher's list") {
    using State = kinetra_lab::TakenIn::State;
    const auto store = std::make_shared<FailingStore>();
    const auto page = std::make_shared<Page>();
    const auto start = [&](kinetra_lab::TakenIn pick) {
        Screen screen(desktop, store, page);
        page->wanted.clear();
        screen.session = create_floor_session({.open_file = true}, 42, KINETRA_I4SIM_BLUEPRINT_SOURCE_DIR,
                                              200, screen.memory);
        screen.frames(5);
        CHECK(page->wanted.size() == 1);
        CHECK(screen.session->status() == "Loadscreen");
        CHECK(screen.session->request() == kinetra::SessionRequest::none);
        page->pick = std::move(pick);
        screen.frames();
        return screen;
    };
    const auto back = start({State::cancelled});
    CHECK(back.session->request() == kinetra::SessionRequest::configurations);
    const auto broken = start({State::chosen, "broken.json", "{ broken"});
    CHECK(broken.session->request() == kinetra::SessionRequest::none);
    CHECK(broken.session->status().starts_with("Loadscreen | broken.json: "));
    CHECK(store->kept.empty());
    auto opened = start({State::chosen, "friend.json", floor_named("FRIEND")});
    CHECK(shows(*opened.session, "i4sim.floor.rename"));
    opened.click("i4sim.floor.close");
    opened.click("i4sim.screen.open_file");
    page->pick = {State::cancelled};
    opened.frames();
    CHECK_MESSAGE(opened.session->request() == kinetra::SessionRequest::none, "a later cancel stays here");
}

TEST_CASE("the largest floor there can be still fits in a file and opens the same" *
          doctest::test_suite("long")) {
    constexpr int side = 100;
    static_assert(std::size_t{side} * side == most_units);
    auto floor = starting_floor("LARGEST");
    floor.dimension = floor.cell_size * float(side);
    floor.movers.clear();
    floor.producers.clear();
    for (int cell = 0; cell < side * side; ++cell) {
        const int column = cell % side, row = cell / side;
        const Vec2 corner{float(column) * floor.cell_size.x, float(row) * floor.cell_size.y};
        const auto number = std::to_string(cell + 1);
        const auto inside = corner + Vec2{0.123f, 0.457f};
        floor.movers.push_back({"APM4220_" + number, Model::apm4220, inside});
        floor.producers.push_back({"Staubli_" + number, Model::staubli, inside, inside, true});
        floor.zones.push_back({"wall_" + number, corner, floor.cell_size});
    }
    Page page;
    REQUIRE_FALSE(hand_out_floor(floor, {&page, {}, {}}).refused);
    CHECK(page.texts[0].size() <= largest_blueprint_file);
    const auto store = std::make_shared<FailingStore>();
    const auto opened = FloorFiles(store).take_in(page.texts[0], page.names[0]);
    CHECK(opened.refusal.empty());
    REQUIRE(opened.file.has_value());
    CHECK(opened.file->state == FloorState::saved);
    CHECK((opened.file->floor == floor));
}

TEST_CASE("a file of exactly the largest size opens, and one byte more does not") {
    const auto store = std::make_shared<FailingStore>();
    FloorFiles files(store);
    auto text = floor_named("EXACT");
    text.resize(largest_blueprint_file, ' ');
    const auto opened = files.take_in(text, "exact.json");
    REQUIRE(opened.file.has_value());
    CHECK(opened.file->floor == named(starting_floor("ANY"), "EXACT"));
    CHECK(files.take_in(text + ' ', "exact.json").refusal == "exact.json: This file is larger than 8 MB");
    CHECK(store->kept.size() == 1);
}

TEST_CASE("a file just under the largest size is opened for good or refused, never kept half") {
    std::string text = R"({"name":"WALLS","dimension":{"X":960,"Y":960},"cellSize":{"X":240,"Y":240},)"
                       R"("moverMaxExtent":235,"producerMaxQueue":2,"forbiddenZones":[)";
    for (int wall = 0; wall < 200; ++wall)
        text += R"({"id":1,"position":{"X":0.1,"Y":0.1},"dimension":{"X":0.1,"Y":0.1}},)";
    const std::string_view before = R"({"id":")",
                           after = R"(","position":{"X":0,"Y":0},"dimension":{"X":1,"Y":1}}]})";
    const auto letters = largest_blueprint_file - text.size() - before.size() - after.size();
    text.append(before).append(letters, 'W').append(after);
    REQUIRE(text.size() == largest_blueprint_file);
    const auto store = std::make_shared<FailingStore>();
    FloorFiles files(store);
    const auto opened = files.take_in(text, "walls.json");
    if (!opened.file) {
        CHECK(store->kept.empty());
        CHECK(files.list().floors.empty());
        return;
    }
    CHECK(opened.file->state == FloorState::saved);
    const auto kept = kept_in(store);
    REQUIRE(kept.size() == 1);
    CHECK(kept[0].state == FloorState::saved);
    Page page;
    REQUIRE_FALSE(hand_out_floor(*opened.file->floor, {&page, {}, {}}).refused);
    CHECK(files.take_in(page.texts[0], page.names[0]).refusal.empty());
}

TEST_CASE("another program's long list is refused without a wait") {
    constexpr int items = 25000;
    std::string text = "[{}";
    for (int item = 1; item < items; ++item)
        text += ",{}";
    text += "]";
    REQUIRE(text.size() < largest_blueprint_file / 100);
    const auto store = std::make_shared<FailingStore>();
    const auto start = std::chrono::steady_clock::now();
    const auto opened = FloorFiles(store).take_in(text, "list.json");
    const auto took = std::chrono::steady_clock::now() - start;
    CHECK(opened.refusal == "list.json: This file is not a floor, or it is damaged");
    CHECK(took < std::chrono::seconds{3});
}

TEST_CASE("a floor's file opens with whatever else stands in it, however deep") {
    constexpr std::size_t deep = 1 << 20;
    auto text = floor_named("EXTRA");
    text.insert(text.find('{') + 1,
                R"("notes":)" + std::string(deep, '[') + std::string(deep, ']') + R"(,"author":null,)");
    const auto store = std::make_shared<FailingStore>();
    const auto opened = FloorFiles(store).take_in(text, "extra.json");
    CHECK(opened.refusal.empty());
    REQUIRE(opened.file.has_value());
    CHECK(opened.file->floor == named(starting_floor("ANY"), "EXTRA"));
    CHECK_FALSE(opened.left_scenario_out);
    CHECK(opened.file->text.find("notes") == std::string::npos);
}

TEST_CASE("a file with two properties whose names differ only in capitals is refused") {
    auto text = floor_named("TWICE");
    text.insert(text.find('{') + 1, R"("notes":[{"By":"me","bY":"you"}],)");
    const auto store = std::make_shared<FailingStore>();
    CHECK(FloorFiles(store).take_in(text, "twice.json").refusal ==
          "twice.json: This floor is damaged: Duplicate case-insensitive property: by");
    CHECK(store->kept.empty());
}

TEST_CASE("an opened floor is the one changed last, whatever day its file holds") {
    const auto theirs = std::make_shared<FailingStore>();
    const FloorTime long_ago{std::chrono::seconds{1'000'000'000}}, today{std::chrono::seconds{1'800'000'000}};
    FloorFiles friends(theirs, [&] { return long_ago; });
    auto sent = friends.fresh(starting_floor("ANY"));
    REQUIRE(friends.save(sent, edited_floor()));
    const auto store = std::make_shared<FailingStore>();
    auto time = today;
    FloorFiles files(store, [&] { return time; });
    auto mine = files.fresh(starting_floor("ANY"));
    REQUIRE(files.save(mine, starting_floor("ANY")));
    time += std::chrono::minutes{1};
    const auto opened = files.take_in(sent.text, "my-floor-1.json");
    REQUIRE(opened.file.has_value());
    CHECK(opened.file->changed == time);
    const auto listed = files.list().floors;
    REQUIRE(listed.size() == 2);
    CHECK(same_floor(listed[0], *opened.file));
    CHECK(same_floor(listed[1], mine));
}

TEST_CASE("a file takes the last of the hundred places, and the next one is refused") {
    const auto store = std::make_shared<FailingStore>();
    for (std::size_t i = 1; i < most_kept_floors; ++i)
        store->kept["i4sim/floors/kept-" + std::to_string(i) + ".json"] = "not a floor";
    FloorFiles files(store);
    const auto open_file_text = [&files] {
        const auto cards = own_cards(files);
        const auto card = std::ranges::find(cards, StartCardKind::open_file, &StartCard::kind);
        REQUIRE(card != cards.end());
        return card->text;
    };
    CHECK(open_file_text().find("delete one") == std::string::npos);
    CHECK(files.take_in(floor_named("LAST"), "last.json").file.has_value());
    CHECK(store->kept.size() == most_kept_floors);
    CHECK(open_file_text().find("delete one") != std::string::npos);
    CHECK_FALSE(files.take_in(floor_named("LATE"), "late.json").file.has_value());
    CHECK(store->kept.size() == most_kept_floors);
}

TEST_CASE("files dropped together each become a floor, and the last one's panel opens") {
    const Folder folder;
    const auto first = folder.put("first.json", format_blueprint(edited_floor())),
               second = folder.put("second.json", floor_named("LINE A"));
    const auto store = std::make_shared<FailingStore>();
    Screen screen(desktop, store);
    screen.input.drop(first);
    screen.input.drop(second);
    screen.frames();
    CHECK(screen.session->status() == "Loadscreen");
    const auto kept = kept_in(store);
    REQUIRE(kept.size() == 2);
    for (const auto &file : kept)
        CHECK(*file.floor ==
              (file.name == "LINE A" ? edited_floor() : named(starting_floor("ANY"), "LINE A 2")));
    screen.click("i4sim.floor.run");
    CHECK(screen.session->status() == "LINE A 2 | RUNNING");
}

TEST_CASE("a file dropped on a run opens nothing, and one chosen before it waits for the start screen") {
    const Folder folder;
    const auto path = folder.put("dropped.json", floor_named("DROPPED"));
    const auto store = std::make_shared<FailingStore>();
    keep_floor(store);
    const auto page = std::make_shared<Page>();
    Screen screen(desktop, store, page);
    screen.open("i4sim.screen.open_file");
    screen.open("i4sim.screen.own");
    screen.click("i4sim.floor.run");
    REQUIRE(screen.session->status() == "MY FLOOR 1 | RUNNING");
    page->pick = {kinetra_lab::TakenIn::State::chosen, "chosen.json", floor_named("CHOSEN")};
    screen.frames();
    page->pick = {};
    screen.input.drop(path);
    screen.frames();
    CHECK(screen.session->status() == "MY FLOOR 1 | RUNNING");
    CHECK(store->kept.size() == 1);
    screen.input.tap(kinetra::Key::control);
    screen.frames();
    screen.click("i4sim.settings.blueprints");
    screen.frames();
    std::vector<std::string> names;
    for (const auto &file : kept_in(store))
        names.push_back(file.name);
    std::ranges::sort(names);
    CHECK(names == std::vector<std::string>{"CHOSEN", "MY FLOOR 1"});
    screen.click("i4sim.floor.run");
    CHECK(screen.session->status() == "CHOSEN | RUNNING");
}

TEST_CASE("a floor dropped while the launcher's dialog is open stays when the dialog is cancelled") {
    const Folder folder;
    const auto path = folder.put("friend.json", floor_named("FRIEND"));
    const auto store = std::make_shared<FailingStore>();
    const auto page = std::make_shared<Page>();
    Screen screen(desktop, store, page);
    screen.session =
        create_floor_session({.open_file = true}, 42, KINETRA_I4SIM_BLUEPRINT_SOURCE_DIR, 200, screen.memory);
    screen.frames();
    screen.input.drop(path);
    screen.frames();
    page->pick = {kinetra_lab::TakenIn::State::cancelled};
    screen.frames();
    CHECK(screen.session->request() == kinetra::SessionRequest::none);
    screen.click("i4sim.floor.run");
    CHECK(screen.session->status() == "FRIEND | RUNNING");
}

TEST_CASE("a cancel of the launcher's dialog leaves alone what you did on the start screen meanwhile") {
    const Folder folder;
    const auto good = folder.put("good.json", floor_named("GOOD")),
               broken = folder.put("broken.json", "{ broken");
    enum class Meanwhile { refused_drop, closed_floor, closed_card, nothing };
    for (const auto meanwhile :
         {Meanwhile::refused_drop, Meanwhile::closed_floor, Meanwhile::closed_card, Meanwhile::nothing}) {
        CAPTURE(int(meanwhile));
        const auto store = std::make_shared<FailingStore>();
        keep_floor(store);
        const auto page = std::make_shared<Page>();
        Screen screen(desktop, store, page);
        screen.session = create_floor_session({.open_file = true}, 42, KINETRA_I4SIM_BLUEPRINT_SOURCE_DIR,
                                              200, screen.memory);
        screen.frames();
        REQUIRE(page->wanted.size() == 1);
        if (meanwhile == Meanwhile::refused_drop || meanwhile == Meanwhile::closed_floor) {
            screen.input.drop(meanwhile == Meanwhile::refused_drop ? broken : good);
            screen.frames();
        }
        if (meanwhile == Meanwhile::closed_card)
            screen.open("i4sim.screen.own");
        if (meanwhile == Meanwhile::closed_floor || meanwhile == Meanwhile::closed_card)
            screen.click("i4sim.floor.close");
        const auto before = screen.session->status();
        page->pick = {kinetra_lab::TakenIn::State::cancelled};
        screen.frames();
        CHECK(screen.session->request() == (meanwhile == Meanwhile::nothing
                                                ? kinetra::SessionRequest::configurations
                                                : kinetra::SessionRequest::none));
        CHECK(screen.session->status() == before);
        CHECK(before.starts_with("Loadscreen | broken.json: ") == (meanwhile == Meanwhile::refused_drop));
    }
}

TEST_CASE("a refused file does not stand in the way of the floor you choose next") {
    const Folder folder;
    const auto broken = folder.put("broken.json", "{ broken");
    for (const Hand hand : hands) {
        CAPTURE(hand.viewport.x);
        CAPTURE(hand.touch);
        const auto store = std::make_shared<FailingStore>();
        keep_floor(store);
        Screen screen(hand.viewport, store);
        screen.touch = hand.touch;
        screen.input.drop(broken);
        screen.frames();
        REQUIRE(screen.session->status().starts_with("Loadscreen | broken.json: "));
        screen.open("i4sim.screen.own");
        screen.click("i4sim.floor.run");
        CHECK(screen.session->status() == "MY FLOOR 1 | RUNNING");
    }
}

TEST_CASE("a file refused while a floor's panel is open leaves that panel usable or closed, not hidden") {
    const Folder folder;
    const auto broken = folder.put("broken.json", "{ broken");
    const auto store = std::make_shared<FailingStore>();
    keep_floor(store);
    Screen screen(desktop, store);
    screen.open("i4sim.screen.own");
    REQUIRE(shows(*screen.session, "i4sim.floor.run"));
    screen.input.drop(broken);
    screen.frames();
    REQUIRE(screen.session->status().starts_with("Loadscreen | broken.json: "));
    if (!shows(*screen.session, "i4sim.floor.run"))
        screen.open("i4sim.screen.own");
    screen.click("i4sim.floor.run");
    CHECK(screen.session->status() == "MY FLOOR 1 | RUNNING");
}

TEST_CASE("a floor of yours opens with whatever else stands in it, however deep") {
    constexpr std::size_t deep = 1 << 18;
    const auto notes = R"("notes":)" + std::string(deep, '[') + std::string(deep, ']') + ",";
    const auto store = std::make_shared<FailingStore>();
    const auto mine = keep_floor(store);
    const auto text = store->kept.at(mine.entry);
    for (const std::string_view inside : {"{", "\"data\": {", "\"blueprint\": {"}) {
        CAPTURE(inside);
        const auto at = text.find(inside);
        REQUIRE(at != std::string::npos);
        auto noted = text;
        noted.insert(at + inside.size(), notes);
        store->kept.at(mine.entry) = noted;
        const auto listed = kept_in(store);
        REQUIRE(listed.size() == 1);
        CHECK(listed[0].state == FloorState::saved);
        CHECK(listed[0].floor == mine.floor);
        const auto opened = FloorFiles(std::make_shared<FailingStore>()).take_in(noted, "noted.json");
        CHECK(opened.refusal.empty());
        REQUIRE(opened.file.has_value());
        CHECK(opened.file->floor == mine.floor);
    }
}

TEST_CASE("a floor that would be too large as a file is not written, and what was saved stays") {
    const auto store = std::make_shared<FailingStore>();
    FloorFiles files(store);
    auto mine = files.fresh(starting_floor("ANY"));
    REQUIRE(files.save(mine, edited_floor()));
    const auto before = store->kept;
    auto large = edited_floor();
    large.zones.front().id = std::string(largest_blueprint_file, 'W');
    CHECK_FALSE(files.save(mine, large));
    CHECK(mine.state == FloorState::unsaved);
    CHECK(mine.trouble == "a floor's file is at most 8 MB");
    CHECK(store->kept == before);
    CHECK(files.save(mine, starting_floor("ANY")));
    CHECK(mine.trouble.empty());
}

TEST_CASE("a floor that could not be opened again is not saved as a file either") {
    auto large = edited_floor();
    large.zones.front().id = std::string(largest_blueprint_file, 'W');
    const Folder folder;
    Page page;
    for (const kinetra_lab::HandoutPlace &place :
         {kinetra_lab::HandoutPlace{&page, {}, {}},
          kinetra_lab::HandoutPlace{nullptr, folder.path, "the Downloads folder"}}) {
        const auto handed = hand_out_floor(large, place);
        CHECK(handed.refused);
        CHECK(handed.note == "Not saved: a floor's file is at most 8 MB");
    }
    CHECK(page.names.empty());
    CHECK(folder.files() == 0);
}

TEST_CASE("Esc on a refusal closes the refusal, and only the next one leaves the start screen") {
    const Folder folder;
    const auto broken = folder.put("broken.json", "{ broken");
    for (const bool on_panel : {false, true}) {
        CAPTURE(on_panel);
        const auto store = std::make_shared<FailingStore>();
        keep_floor(store);
        Screen screen(desktop, store);
        if (on_panel)
            screen.open("i4sim.screen.own");
        screen.input.drop(broken);
        screen.frames();
        REQUIRE(screen.session->status().starts_with("Loadscreen | broken.json: "));
        CHECK_FALSE(shows(*screen.session, "i4sim.floor.panel"));
        CHECK(shows(*screen.session, "i4sim.screen.own"));
        CHECK(unexplained(*screen.session) == 0);
        screen.input.tap(kinetra::Key::escape);
        screen.frames();
        CHECK(screen.session->status() == "Loadscreen");
        CHECK(screen.session->request() == kinetra::SessionRequest::none);
        CHECK(shows(*screen.session, "i4sim.screen.own"));
        screen.input.tap(kinetra::Key::escape);
        screen.frames();
        CHECK(screen.session->request() == kinetra::SessionRequest::menu);
    }
}

TEST_CASE("a floor dropped together with a broken file waits on the list, under the refusal") {
    const Folder folder;
    const auto good = folder.put("good.json", floor_named("GOOD")),
               broken = folder.put("broken.json", "{ broken");
    Screen screen(desktop, std::make_shared<FailingStore>());
    screen.input.drop(good);
    screen.input.drop(broken);
    screen.frames();
    CHECK(screen.session->status().starts_with("Loadscreen | broken.json: "));
    CHECK_FALSE(shows(*screen.session, "i4sim.floor.panel"));
    screen.open("i4sim.screen.own");
    CHECK(screen.session->status() == "Loadscreen");
    screen.click("i4sim.floor.run");
    CHECK(screen.session->status() == "GOOD | RUNNING");
}
