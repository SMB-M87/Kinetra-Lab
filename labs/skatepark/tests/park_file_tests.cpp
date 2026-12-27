#include "skatepark/control.h"
#include "skatepark/park_file.h"

#include "kinetra_lab/record.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <optional>
#include <random>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace skatepark;
using nlohmann::json;

namespace {

KeptPark reference() {
    return {.name = "Reference", .park = reference_park(), .start = reference_start()};
}

Part ground(float length, float width) {
    return {.kind = PartKind::ground,
            .surface = Surface::asphalt,
            .sizes = {{Size::length, length}, {Size::width, width}}};
}

Part pad(float x) {
    return {.kind = PartKind::pad,
            .place = {x, 0},
            .sizes = {{Size::length, 1}, {Size::width, 1}, {Size::height, 0.2f}}};
}

KeptPark every_part() {
    KeptPark kept{.name = "Every part", .park = {}, .start = {.place = {0.1f, -20}, .turn = 3}};
    kept.park = {
        ground(200, 100),
        {.kind = PartKind::terrain,
         .surface = Surface::grass,
         .place = {0.3f, -0.0f},
         .grid = {.across = {-90.1f, 0, 1.0f / 3, 95.7f},
                  .along = {-50, 50.05f},
                  .heights = {0, -0.15f, 0.1f, 2.0f / 3, 1.42f, -0.0f, 1e-7f, 29.999f}}},
        {.kind = PartKind::platform,
         .surface = Surface::sand,
         .place = {-80, 30},
         .sizes = {{Size::length, 6.1f}, {Size::width, 6.3f}, {Size::height, 1.35f}}},
        {.kind = PartKind::bowl,
         .place = {-50, 30},
         .sizes = {{Size::length, 17.1f},
                   {Size::width, 9.72f},
                   {Size::height, 2.7f},
                   {Size::radius, 1.8f},
                   {Size::basin_length, 10.8f},
                   {Size::basin_width, 3.6f},
                   {Size::basin_offset, -0.54f}}},
        {.kind = PartKind::bank,
         .surface = Surface::wood,
         .place = {-20, 30},
         .turn = 1,
         .sizes = {{Size::length, 3.6f}, {Size::width, 3.7f}, {Size::height, 1.1f}, {Size::deck, 0.9f}}},
        {.kind = PartKind::kicker,
         .surface = Surface::wood,
         .place = {0, 30},
         .turn = 2,
         .sizes = {{Size::length, 1.8f}, {Size::width, 1.7f}, {Size::height, 0.4f}, {Size::crest, 0.45f}}},
        {.kind = PartKind::quarter,
         .place = {20, 30},
         .turn = 3,
         .sizes = {{Size::radius, 1.9f}, {Size::height, 1.7f}, {Size::width, 5.4f}, {Size::deck, 1.26f}}},
        {.kind = PartKind::funbox,
         .place = {50, 30},
         .turn = 4,
         .sizes = {{Size::length, 3.3f},
                   {Size::width, 6.1f},
                   {Size::height, 0.7f},
                   {Size::deck, 1.1f},
                   {Size::deck_width, 2.2f},
                   {Size::ledge_length, 4.4f},
                   {Size::ledge_width, 0.55f},
                   {Size::ledge_height, 0.9f},
                   {Size::bench_length, 2.3f},
                   {Size::bench_width, 1.2f},
                   {Size::bench_height, 0.45f}}},
        {.kind = PartKind::pad,
         .place = {-80, 0},
         .turn = 5,
         .sizes = {{Size::length, 3.1f}, {Size::width, 1.3f}, {Size::height, 0.2f}}},
        {.kind = PartKind::ledge,
         .surface = Surface::metal,
         .place = {-60, 0},
         .turn = 6,
         .sizes = {{Size::length, 3.7f}, {Size::width, 0.6f}, {Size::height, 0.45f}}},
        {.kind = PartKind::down_ledge,
         .place = {-76.25f, 30},
         .base = 1.35f,

         .sizes = {{Size::length, 0.3f},
                   {Size::run, 1.7f},
                   {Size::width, 0.4f},
                   {Size::height, 0.3f},
                   {Size::drop, 1.35f}}},
        {.kind = PartKind::stairs,
         .place = {-40, 0},
         .turn = 7,
         .sizes = {{Size::length, 2.4f}, {Size::width, 3.3f}, {Size::height, 1.2f}, {Size::steps, 8}}},
        {.kind = PartKind::square_rail,
         .surface = Surface::metal,
         .place = {-20, 0},
         .sizes = {{Size::length, 5.5f}, {Size::width, 0.06f}, {Size::height, 0.35f}}},
        {.kind = PartKind::round_rail,
         .surface = Surface::metal,
         .place = {0, 0},
         .sizes = {{Size::length, 4.7f}, {Size::width, 0.07f}, {Size::height, 0.55f}}},
        {.kind = PartKind::down_rail,
         .surface = Surface::metal,
         .place = {-19.682f, 30.318f},
         .base = 1.1f,
         .turn = 1,
         .sizes = {{Size::run, 3.6f}, {Size::width, 0.05f}, {Size::height, 0.6f}, {Size::drop, 1.1f}}},
        {.kind = PartKind::speed_bump,
         .place = {40, 0},
         .sizes = {{Size::length, 2.1f},
                   {Size::width, 4.3f},
                   {Size::height, 0.35f},
                   {Size::radius, 1.9f},
                   {Size::crest_radius, 0.12f}}}};
    return kept;
}

bool same(float a, float b) {
    return std::bit_cast<std::uint32_t>(a) == std::bit_cast<std::uint32_t>(b);
}

bool same(const std::vector<float> &a, const std::vector<float> &b) {
    return std::ranges::equal(a, b, [](float x, float y) { return same(x, y); });
}

void check_same(const KeptPark &a, const KeptPark &b) {
    CHECK(a.name == b.name);
    CHECK(same(a.start.place.x, b.start.place.x));
    CHECK(same(a.start.place.y, b.start.place.y));
    CHECK(a.start.turn == b.start.turn);
    REQUIRE(a.park.size() == b.park.size());
    for (std::size_t at = 0; at < a.park.size(); ++at) {
        const auto &mine = a.park[at], &other = b.park[at];
        CAPTURE(at);
        CHECK(mine.kind == other.kind);
        CHECK(mine.surface == other.surface);
        CHECK(same(mine.place.x, other.place.x));
        CHECK(same(mine.place.y, other.place.y));
        CHECK(same(mine.base, other.base));
        CHECK(mine.turn == other.turn);
        for (std::size_t size = 0; size < static_cast<std::size_t>(Size::count); ++size)
            CHECK(same(mine.sizes[static_cast<Size>(size)], other.sizes[static_cast<Size>(size)]));
        CHECK(same(mine.grid.across, other.grid.across));
        CHECK(same(mine.grid.along, other.grid.along));
        CHECK(same(mine.grid.heights, other.grid.heights));
    }
}

std::string text_of(const KeptPark &kept) {
    const auto written = write_park(kept);
    INFO(written.message);
    REQUIRE(written.message.empty());
    return written.text;
}

std::string record(const char *file) {
    std::ifstream in(std::string(SKATEPARK_TEST_RECORDS) + "/" + file, std::ios::binary);
    REQUIRE(in);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

std::string changed(const std::string &pointer, const json &value) {
    auto document = json::parse(text_of(every_part()));
    document[json::json_pointer(pointer)] = value;
    return document.dump();
}

std::string message_of(std::string_view text) {
    const auto file = read_park(text);
    CHECK_FALSE(file.ridable());
    CHECK_FALSE(file.problems.empty());
    CHECK(file.kept.park.empty());
    CHECK(file.message.size() < 400);
    CHECK(file.problems.size() <= 20);
    return file.message;
}

bool holds(std::string_view text, std::string_view words) {
    return text.find(words) != std::string_view::npos;
}

enum class Failure { reading, writing, full };

class FailingStore final : public kinetra_lab::Store {
  public:
    explicit FailingStore(Failure failure) : failure_(failure) {}

  private:
    std::optional<std::string> load(const std::string &) const override {
        if (failure_ == Failure::reading)
            throw std::runtime_error("disk");
        return std::nullopt;
    }
    bool save(const std::string &, std::string_view) override {
        if (failure_ == Failure::writing)
            throw std::runtime_error("disk");
        return false;
    }
    void erase(const std::string &) override {}
    std::vector<kinetra_lab::StoreEntry> list() const override { return {}; }
    Failure failure_;
};

}

TEST_CASE("Every part kind, surface, size and height grid is the same after writing and reading") {
    const auto kept = every_part();
    std::vector<bool> kinds(static_cast<std::size_t>(PartKind::count)),
        surfaces(static_cast<std::size_t>(Surface::count)), turned(turns);
    for (const auto &part : kept.park) {
        kinds[static_cast<std::size_t>(part.kind)] = true;
        surfaces[static_cast<std::size_t>(part.surface)] = true;
        turned[static_cast<std::size_t>(part.turn)] = true;
        for (const auto &limit : size_limits(part.kind))
            CHECK(part.sizes[limit.size] != 0);
    }
    for (const auto &seen : {kinds, surfaces, turned})
        CHECK(std::ranges::all_of(seen, [](bool each) { return each; }));
    const auto text = text_of(kept);
    const auto file = read_park(text);
    INFO(file.message);
    REQUIRE(file.ridable());
    check_same(file.kept, kept);
    CHECK(text_of(file.kept) == text);
}

TEST_CASE("Any place and size keeps its last bit") {
    std::minstd_rand random(262);
    std::uniform_real_distribution<float> share(0, 1);
    for (int round = 0; round < 300; ++round) {
        KeptPark kept{.name = "Bits", .park = {ground(200, 200)}, .start = {}};
        auto part = pad(0);
        part.place.x = share(random) * 90;
        part.place.y = share(random) * -90;
        for (const auto &limit : size_limits(part.kind)) {
            const float along = share(random);
            part.sizes[limit.size] = std::lerp(limit.minimum, limit.maximum, along);
        }
        kept.start.place = part.place;
        kept.park.push_back(part);
        const auto file = read_park(text_of(kept));
        REQUIRE(file.ridable());
        check_same(file.kept, kept);
    }
}

TEST_CASE("A size at its limit is not refused after reading") {
    int kept_at_limits = 0;
    for (std::size_t at = 0; at < static_cast<std::size_t>(PartKind::count); ++at)
        for (const bool least : {true, false}) {
            Part part{.kind = static_cast<PartKind>(at)};
            for (const auto &limit : size_limits(part.kind))
                part.sizes[limit.size] = least ? limit.minimum : limit.maximum;
            const KeptPark kept{.name = "Limits", .park = {part}, .start = {}};
            if (!park_problems(kept.park).empty())
                continue;
            const auto file = read_park(text_of(kept));
            INFO(file.message);
            REQUIRE(file.ridable());
            check_same(file.kept, kept);
            ++kept_at_limits;
        }
    CHECK(kept_at_limits > static_cast<int>(PartKind::count));
}

TEST_CASE("The reference park rides the recorded first ride after writing and reading") {
    const auto file = read_park(text_of(reference()));
    REQUIRE(file.ridable());
    check_same(file.kept, reference());
    const auto ride = kinetra_lab::read_record(std::string(SKATEPARK_TEST_RECORDS) + "/first-ride.run",
                                               record_kind, record_version);
    ControlledRun run(file.kept.park, file.kept.start);
    CHECK(kinetra_lab::replay_run(run, ride, std::nullopt, nullptr).passed());
    auto moved = file.kept;
    moved.start.place.x += 0.01f;
    ControlledRun other(moved.park, moved.start);
    CHECK_FALSE(kinetra_lab::replay_run(other, ride, std::nullopt, nullptr).passed());
}

TEST_CASE("A park read from a file has the same solid grass around it") {
    for (const auto &kept :
         {reference(), every_part(), KeptPark{.name = "Pad", .park = {ground(10, 10)}, .start = {}}}) {
        CAPTURE(kept.name);
        const auto read = read_park(write_park(kept).text);
        REQUIRE(read.ridable());
        const auto place = park_scene(read.kept.park);
        const auto before = park_scene(kept.park);
        CHECK(place.land.size() == before.land.size());
        CHECK(place.land.size() >= 4);
        const auto edge = park_extent(read.kept.park);
        const kinetra::Vec2 middle = edge.center();
        for (const kinetra::Vec2 at : {kinetra::Vec2{edge.max.x + 100, middle.y},
                                       {edge.min.x - 100, middle.y},
                                       {middle.x, edge.max.y + 100},
                                       {middle.x, edge.min.y - 100}}) {
            const kinetra::Ray3 down{{at.x, at.y, 50}, {0, 0, -1}};
            const auto now = place.scene.cast(down, 100), was = before.scene.cast(down, 100);
            REQUIRE(now);
            REQUIRE(was);
            CHECK(now->distance == was->distance);
        }
    }
}

TEST_CASE("The kept file of version 1 still opens, and is written the same") {
    const auto text = record("every-part.park.json");
    const auto file = read_park(text);
    INFO(file.message);
    REQUIRE(file.ridable());
    check_same(file.kept, every_part());
    CHECK(text_of(every_part()) == text);
}

TEST_CASE(
    "A park file that a mail program or an editor changed the line ends of still opens as the same park") {
    const auto text = record("every-part.park.json");
    std::string other = "\xEF\xBB\xBF";
    for (const char letter : text)
        other += letter == '\n' ? "\r\n" : std::string(1, letter);
    const auto file = read_park_from_outside(other);
    INFO(file.message);
    REQUIRE(file.ridable());
    check_same(file.kept, every_part());
    CHECK(text_of(file.kept) == text);
}

TEST_CASE("A name from outside has no line ends or other letters that cannot be drawn") {
    auto kept = every_part();
    kept.name = "One\nTwo\tThree\x7F";
    CHECK(read_park_from_outside(text_of(kept)).kept.name == "One Two Three ");
    kept.name = "One\xC2\x85Two\xC2\x9F\xC2\xA0\xC3\x85";
    CHECK(read_park_from_outside(text_of(kept)).kept.name == "One Two \xC2\xA0\xC3\x85");
    auto unknown = json::parse(text_of(every_part()));
    unknown["data"]["a\nb\xC2\x85"] = 1;
    const auto refused = read_park_from_outside(unknown.dump());
    INFO(refused.message);
    REQUIRE_FALSE(refused.ridable());
    CHECK(refused.message.find("a b ") != std::string::npos);
    CHECK(handed_out_name("My Line!") == "skatepark-my-line.json");
    CHECK(handed_out_name("../../etc") == "skatepark-etc.json");
}

TEST_CASE("A file of a newer version says so, whatever its data looks like") {
    for (const json &data : {json::object(), json{{"parts", "in a new form"}}, json(3)}) {
        auto document = json::parse(text_of(every_part()));
        document["version"] = park_version + 1;
        document["data"] = data;
        document["new"] = true;
        CHECK(message_of(document.dump()) ==
              "This park was made with a newer version of Skatepark: update Skatepark to open it");
    }
}

TEST_CASE("What is not a park file is refused") {
    for (const std::string &text :
         {std::string(), std::string("hello"), std::string("[]"), std::string("{}"), std::string("null"),
          std::string("\0\xff", 2), std::string("{\"format\": \"demo.scene\", \"version\": 1}"),
          changed("/format", 3), changed("/version", "1"), changed("/version", 0),
          changed("/data", json::array()), text_of(every_part()).substr(0, 500)}) {
        CAPTURE(text.substr(0, 60));
        CHECK(holds(message_of(text), "is not a park, or it is damaged"));
    }
}

TEST_CASE("A damaged value is refused and names its place") {
    const std::vector<std::pair<std::string, json>> cases{{"/data/parts/0/kind", "volcano"},
                                                          {"/data/parts/0/kind", ""},
                                                          {"/data/parts/0/kind", 4},
                                                          {"/data/parts/0/surface", "lava"},
                                                          {"/data/parts/0/place", json::array()},
                                                          {"/data/parts/0/place", {1e300, 0}},
                                                          {"/data/parts/0/base", "high"},
                                                          {"/data/parts/0/turn", 8},
                                                          {"/data/parts/0/turn", 0.5},
                                                          {"/data/parts/0/sizes", 1},
                                                          {"/data/parts/0/sizes/length", 1e39},
                                                          {"/data/parts/0/sizes/radius", 1},
                                                          {"/data/parts/1/grid", 1},
                                                          {"/data/parts/1/grid/heights", 1},
                                                          {"/data/parts/1/grid/heights/2", nullptr},
                                                          {"/data/parts/0/grid", json::object()},
                                                          {"/data/parts/0", nullptr},
                                                          {"/data/parts", json::object()},
                                                          {"/data/start", 1},
                                                          {"/data/start/turn", -1},
                                                          {"/data/secret", 1}};
    for (const auto &[place, value] : cases) {
        CAPTURE(place);
        CHECK(holds(message_of(changed(place, value)), "it is damaged: " + place));
    }
    for (const char *place :
         {"/data/parts", "/data/start", "/data/parts/0/kind", "/data/parts/0/sizes/length",
          "/data/parts/1/grid", "/data/parts/1/grid/along", "/data/start/place"}) {
        CAPTURE(place);
        auto document = json::parse(text_of(every_part()));
        const json::json_pointer pointer(place);
        document[pointer.parent_pointer()].erase(pointer.back());
        CHECK(holds(message_of(document.dump()), "it is damaged: " + std::string(place) + ": is missing"));
    }
}

TEST_CASE("A park that reads well but cannot stand is refused with the reason, also when it is written") {
    const auto both = [](const KeptPark &kept, const std::string &file, std::string_view reason) {
        CAPTURE(reason);
        const auto message = message_of(file);
        CHECK(holds(message, "This park cannot be ridden: "));
        CHECK(holds(message, reason));
        const auto written = write_park(kept);
        CHECK(written.text.empty());
        CHECK(written.message == message);
    };
    auto kept = every_part();
    kept.park[2].place = kept.park[3].place;
    both(kept, changed("/data/parts/2/place", {-50, 30}),
         "platform and bowl take the same place (parts 3 and 4)");
    kept = every_part();
    kept.park[9].base = 1;
    both(kept, changed("/data/parts/9/base", 1), "ledge stands on nothing (part 10)");
    kept = every_part();
    kept.park[8].sizes[Size::length] = 99;
    both(kept, changed("/data/parts/8/sizes/length", 99), "pad has a length out of its limits (part 9)");
    kept = every_part();
    kept.park[1].grid.across[1] = 200;
    both(kept, changed("/data/parts/1/grid/across/1", 200), "terrain needs its lines in rising order");
    kept = every_part();
    kept.park[1].grid.heights.pop_back();
    auto heights = json::parse(text_of(every_part()))["data"]["parts"][1]["grid"]["heights"];
    heights.erase(heights.size() - 1);
    both(kept, changed("/data/parts/1/grid/heights", heights), "terrain needs one height for each crossing");
    kept = every_part();
    kept.start.place = {150, 150};
    both(kept, changed("/data/start/place", {150, 150}), "its start is beside the park");
    kept = every_part();
    kept.park.clear();
    both(kept, changed("/data/parts", json::array()), "its start is beside the park");
}

TEST_CASE("A park holds at most its budget of parts") {
    KeptPark kept{.name = "Full", .park = {ground(200, 200)}, .start = {}};
    const auto add = [&kept] {
        const auto at = static_cast<float>(kept.park.size());
        auto part = pad(-90 + 1.5f * std::fmod(at, 100.f));
        part.place.y = 3 * std::floor(at / 100);
        kept.park.push_back(part);
    };
    while (kept.park.size() < most_parts)
        add();
    const auto text = text_of(kept);
    REQUIRE(read_park(text).ridable());
    add();
    const auto message = write_park(kept).message;
    CHECK(message == "This park cannot be ridden: it has 201 parts, and a park holds at most 200");
    auto document = json::parse(text);
    document["data"]["parts"].push_back(document["data"]["parts"][1]);
    CHECK(message_of(document.dump()) == message);
}

TEST_CASE("A file with a floor hidden by the grass of a hill beside it is refused with the reason") {
    auto beside = ground(9, 9);
    beside.place = {41, 0};
    const KeptPark kept{.name = "Hill",
                        .park = {{.kind = PartKind::terrain,
                                  .surface = Surface::grass,
                                  .grid = {.across = {-15, 15}, .along = {-15, 15}, .heights = {0, 1, 0, 1}}},
                                 beside},
                        .start = {}};
    auto document = json::parse(text_of(kept));
    CHECK(read_park(document.dump()).ridable());
    document["data"]["parts"][1]["place"][0] = 25;
    const std::string message =
        "This park cannot be ridden: ground lies under the grass of the terrain (parts 2 and 1)";
    CHECK(message_of(document.dump()) == message);
    auto hidden = kept;
    hidden.park[1].place.x = 25;
    CHECK(write_park(hidden).message == message);
}

TEST_CASE("The largest terrain fits in a file, and more is refused when it is written") {
    KeptPark kept{.name = "Hills", .park = {{.kind = PartKind::terrain}}, .start = {}};
    auto &grid = kept.park[0].grid;
    for (int line = 0; line < 256; ++line)
        grid.across.push_back(static_cast<float>(line) + 0.1234567f);
    grid.along = grid.across;
    kept.start.place = {5, 5};
    for (int height = 0; height < 256 * 256; ++height)
        grid.heights.push_back(-static_cast<float>(height % 997 + 1) / 997.3f);
    const auto text = text_of(kept);
    MESSAGE("largest terrain: ", text.size(), " bytes");
    const auto file = read_park(text);
    REQUIRE(file.ridable());
    check_same(file.kept, kept);
    auto second = kept.park[0];
    for (auto &line : second.grid.across)
        line -= 300;
    kept.park.push_back(second);
    CHECK(write_park(kept).message == "This park is too large to keep");
}

TEST_CASE("A hostile file is refused without a crash") {
    CHECK(message_of(std::string(park_file_limit + 1, ' ')) == "This file is too large to be a park");
    const std::string deep(park_file_limit - 100, '[');
    CHECK(holds(message_of(deep), "is not a park"));
    CHECK(holds(message_of("{\"format\":" + deep), "is not a park"));
    CHECK(holds(message_of("{\"format\":\"skatepark.park\",\"version\":" + deep), "is not a park"));
    std::string many = "{\"format\":\"skatepark.park\",\"version\":1,\"name\":\"x\",\"data\":{";
    for (int field = 0; field < 100000; ++field)
        many += "\"" + std::to_string(field) + "\":0,";
    many += "\"parts\":[]}}";
    message_of(many);
    message_of(changed("/data/parts", json::array_t(100000)));
    CHECK(holds(message_of(changed("/data/parts/1/grid/heights", json::array_t(100000))),
                "has 100000 elements, at most 65536"));
    message_of(changed("/" + std::string(100000, 'x'), 1));
    message_of(changed("/name", std::string(100000, 'x')));
}

TEST_CASE("Any damaged byte gives a park or a message, never a crash") {
    const auto whole = json::parse(text_of(every_part())).dump();
    std::minstd_rand random(1295);
    for (std::size_t end = 0; end < whole.size(); end += 37)
        message_of(std::string_view(whole).substr(0, end));
    int ridable = 0;
    constexpr std::string_view bytes = "0129-+.eE,:[]{}\"\\ntfu \x01\x80\xff";
    for (int round = 0; round < 1500; ++round) {
        auto text = whole;
        const auto changes = 1 + random() % 3;
        for (unsigned change = 0; change < changes; ++change) {
            const auto at = random() % text.size();
            text[at] = bytes[random() % bytes.size()];
        }
        const auto file = read_park(text);
        CHECK(file.ridable() == file.problems.empty());
        if (file.ridable()) {
            ++ridable;
            CHECK(park_problems(file.kept.park).empty());
            CHECK(read_park(text_of(file.kept)).ridable());
        }
    }
    CHECK(ridable > 0);
    CHECK(ridable < 1500);
}

TEST_CASE("A name a file cannot hold is refused when it is written") {
    for (const std::string &name : {std::string(), std::string(61, 'x'), std::string("\xff")}) {
        auto kept = reference();
        kept.name = name;
        const auto written = write_park(kept);
        CHECK(written.text.empty());
        CHECK_FALSE(written.message.empty());
    }
    auto kept = reference();
    kept.name = "Børge's \"park\"\n/~1";
    CHECK(read_park(text_of(kept)).kept.name == kept.name);
    kept.start.place.x = std::numeric_limits<float>::quiet_NaN();
    CHECK_FALSE(write_park(kept).message.empty());
}

TEST_CASE("A park is kept in a store and opened again") {
    kinetra_lab::MemoryStore store;
    const auto entry = park_entry("My Park!");
    CHECK(entry == "skatepark/scenes/my-park.json");
    CHECK(holds(load_park(store, entry).message, "no longer there"));
    const auto kept = every_part();
    CHECK(save_park(store, entry, kept).empty());
    const auto file = load_park(store, entry);
    REQUIRE(file.ridable());
    check_same(file.kept, kept);
    auto broken = kept;
    broken.park.clear();
    CHECK_FALSE(save_park(store, entry, broken).empty());
    CHECK(load_park(store, entry).ridable());
    store.write(entry, std::string(park_file_limit + 1, ' '));
    CHECK(holds(load_park(store, entry).message, "too large"));

    FailingStore full(Failure::full), writing(Failure::writing), reading(Failure::reading);
    CHECK(holds(save_park(full, entry, kept), "no room"));
    CHECK(holds(save_park(writing, entry, kept), "could not be kept"));
    CHECK(holds(save_park(reading, entry, kept), "could not be kept"));
    CHECK(holds(load_park(reading, entry).message, "could not be read"));
}

TEST_CASE("A start far out on a turned terrain is read back when it could be written") {
    const Part terrain{.kind = PartKind::terrain,
                       .place = {500, 0},
                       .turn = 1,
                       .grid = {.across = {-500, 500}, .along = {-500, 500}, .heights = {0, 0, 0, 0}}};
    const KeptPark kept{.name = "Far", .park = {terrain}, .start = {.place = {1100, 0}}};
    const auto file = read_park(text_of(kept));
    INFO(file.message);
    REQUIRE(file.ridable());
    check_same(file.kept, kept);
}

TEST_CASE("A start inside the box around a turned part but beside the part is refused") {
    auto path = ground(100, 2);
    path.turn = 1;
    KeptPark kept{.name = "Path", .park = {path}, .start = {.place = in_park(path, {40, 0})}};
    auto document = json::parse(text_of(kept));
    CHECK(read_park(document.dump()).ridable());
    const auto beside = in_park(path, {0, 40});
    kept.start.place = beside;
    CHECK(write_park(kept).message == "This park cannot be ridden: its start is beside the park");
    document["data"]["start"]["place"] = {beside.x, beside.y};
    CHECK(message_of(document.dump()) == "This park cannot be ridden: its start is beside the park");
}

TEST_CASE("A file nested 64 deep is still understood, and one level more is not a park") {
    const auto newer = [](std::size_t depth) {
        return "{\"format\":\"skatepark.park\",\"version\":2,\"name\":\"Deep\",\"data\":" +
               std::string(depth - 1, '[') + std::string(depth - 1, ']') + "}";
    };
    CHECK(message_of(newer(64)) ==
          "This park was made with a newer version of Skatepark: update Skatepark to open it");
    CHECK(message_of(newer(65)) == "This file is not a park, or it is damaged");
}

TEST_CASE("Brackets and quotes inside a text are not nesting") {
    auto document = json::parse(text_of(every_part()));
    document["summary"] = "\"" + std::string(100, '[') + "\\\"" + std::string(100, '{');
    const auto file = read_park(document.dump());
    INFO(file.message);
    REQUIRE(file.ridable());
    check_same(file.kept, every_part());
}

TEST_CASE("A file of exactly 2 MB opens and one byte more is too large, also from a store") {
    kinetra_lab::MemoryStore store;
    const auto entry = park_entry("Padded");
    auto text = text_of(every_part());
    text.resize(2'097'152, ' ');
    store.write(entry, text);
    CHECK(read_park(text).ridable());
    CHECK(load_park(store, entry).ridable());
    text += ' ';
    store.write(entry, text);
    CHECK(message_of(text) == "This file is too large to be a park");
    CHECK(load_park(store, entry).message == "This file is too large to be a park");
}

TEST_CASE("A park cut off at any byte is refused as damaged") {
    const auto text = text_of({.name = "Cut", .park = {ground(20, 20), pad(3)}, .start = {}});
    REQUIRE(text.ends_with("}\n"));
    for (std::size_t end = 0; end + 2 <= text.size(); ++end) {
        CAPTURE(end);
        CHECK(message_of(std::string_view(text).substr(0, end)) ==
              "This file is not a park, or it is damaged");
    }
}

TEST_CASE("Any later version is newer, also with more parts than fit or without a name") {
    for (const auto version :
         {std::uint64_t{3}, std::uint64_t{1} << 40U, std::numeric_limits<std::uint64_t>::max()}) {
        CAPTURE(version);
        auto document = json::parse(text_of(every_part()));
        document["version"] = version;
        document["data"]["parts"] = json::array_t(most_parts + 1);
        document.erase("name");
        CHECK(message_of(document.dump()) ==
              "This park was made with a newer version of Skatepark: update Skatepark to open it");
    }
}

TEST_CASE("A number that is not finite is refused anywhere in a park when it is written") {
    for (const float wrong : {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(),
                              -std::numeric_limits<float>::infinity()}) {
        std::vector<KeptPark> parks(7, every_part());
        parks[0].start.place.y = wrong;
        parks[1].park[0].place.x = wrong;
        parks[2].park[0].base = wrong;
        parks[3].park[0].sizes[Size::length] = wrong;
        parks[4].park[0].sizes[Size::steps] = wrong;
        parks[5].park[1].grid.along[1] = wrong;
        parks[6].park[1].grid.heights[3] = wrong;
        for (std::size_t at = 0; at < parks.size(); ++at) {
            CAPTURE(wrong);
            CAPTURE(at);
            const auto written = write_park(parks[at]);
            CHECK(written.text.empty());
            CHECK(holds(written.message, "This park cannot be ridden: "));
        }
    }
}

TEST_CASE("A name of 60 bytes is kept whole") {
    auto kept = reference();
    kept.name.clear();
    for (int letter = 0; letter < 30; ++letter)
        kept.name += "\xc3\xb8";
    const auto file = read_park(text_of(kept));
    REQUIRE(file.ridable());
    CHECK(file.kept.name == kept.name);
}

TEST_CASE("A park on disk opens in a later session, and a refused save leaves it as it was") {
    const auto root = std::filesystem::temp_directory_path() / "kinetra_skatepark_park_file";
    std::filesystem::remove_all(root);
    const auto entry = park_entry("Every part");
    {
        kinetra_lab::FolderStore store(root);
        CHECK(save_park(store, entry, every_part()).empty());
    }
    {
        kinetra_lab::FolderStore later(root);
        auto broken = every_part();
        broken.start.place = {150, 150};
        CHECK(save_park(later, entry, broken) == write_park(broken).message);
        CHECK(later.read(entry) == text_of(every_part()));
        const auto file = load_park(later, entry);
        CHECK(file.ridable());
        check_same(file.kept, every_part());
    }
    std::filesystem::remove_all(root);
}

TEST_CASE("Every park that is called ridable can also be built, at and near the limits of its sizes") {
    std::minstd_rand random(1410);
    std::uniform_real_distribution<float> share(0, 1);
    for (std::size_t at = 0; at < static_cast<std::size_t>(PartKind::count); ++at) {
        const auto kind = static_cast<PartKind>(at);
        if (kind == PartKind::terrain)
            continue;
        CAPTURE(name(kind));
        int ridable = 0;
        for (int round = 0; round < 150; ++round) {
            Part part{.kind = kind};
            for (const auto &limit : size_limits(kind)) {
                const auto choice = random() % 4;
                const float along = choice == 0   ? 0
                                    : choice == 1 ? 1
                                    : choice == 2 ? share(random) * 0.01f
                                                  : share(random);
                part.sizes[limit.size] = std::lerp(limit.minimum, limit.maximum, along);
            }
            if (kind == PartKind::stairs)
                part.sizes[Size::steps] = std::round(part.sizes[Size::steps]);
            Park park{part};
            if (kind == PartKind::down_ledge || kind == PartKind::down_rail) {
                part.base = part.sizes[Size::drop];
                const float run = part.sizes[Size::run], width = std::max(part.sizes[Size::width], 0.5f);
                park = {part,
                        {.kind = PartKind::bank,
                         .place = {part.sizes[Size::length] / 2, 0},
                         .sizes = {{Size::length, run}, {Size::width, width}, {Size::height, part.base}}}};
            }
            const KeptPark kept{.name = "Limits", .park = park, .start = {}};
            const auto written = write_park(kept);
            if (!written.message.empty())
                continue;
            const auto file = read_park(written.text);
            REQUIRE(file.ridable());
            CHECK_NOTHROW(park_scene(file.kept.park));
            ++ridable;
        }
        CHECK(ridable > 0);
    }
}

TEST_CASE("A part whose sizes are allowed but cannot be built is refused with the reason") {
    const Part rail{.kind = PartKind::square_rail,
                    .surface = Surface::metal,
                    .sizes = {{Size::length, 2}, {Size::width, 0.2f}, {Size::height, 0.1f}}};
    REQUIRE_FALSE(size_problem(rail));
    CHECK_THROWS_AS(park_scene({rail}), std::invalid_argument);
    CHECK(build_problem(rail) == "square rail cannot be built in these sizes");
    const std::string message =
        "This park cannot be ridden: square rail cannot be built in these sizes (part 2)";
    CHECK(write_park({.name = "Low rail", .park = {ground(20, 20), rail}, .start = {}}).message == message);
    auto high = rail;
    high.sizes[Size::height] = 0.5f;
    CHECK_FALSE(build_problem(high));
    auto document = json::parse(text_of({.name = "Low rail", .park = {ground(20, 20), high}, .start = {}}));
    document["data"]["parts"][1]["sizes"]["height"] = 0.1;
    CHECK(message_of(document.dump()) == message);
}

TEST_CASE("A park of a newer version is not replaced, and a damaged one is") {
    kinetra_lab::MemoryStore store;
    const auto entry = park_entry("Shared");
    auto newer = json::parse(text_of(every_part()));
    newer["version"] = park_version + 1;
    for (const auto &text : {newer.dump(), newer.dump() + std::string(park_file_limit, ' ')}) {
        store.write(entry, text);
        CHECK(holds(save_park(store, entry, reference()), "newer version of Skatepark"));
        CHECK(store.read(entry) == text);
    }
    for (const auto &text : {std::string("damaged"), std::string(1000, '['), text_of(every_part())}) {
        store.write(entry, text);
        CHECK(save_park(store, entry, reference()).empty());
        CHECK(load_park(store, entry).ridable());
    }
}
