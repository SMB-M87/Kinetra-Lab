#include "i4sim/blueprint/blueprint.h"
#include "i4sim/presentation/detail/world_view.h"
#include "i4sim/presentation/start_cards.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/view/pixel_canvas.h>

#include <doctest/doctest.h>

#include <array>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

using namespace i4sim;
using kinetra::Color;
using kinetra::Runtime;

namespace {
constexpr int picture_width = 384, picture_height = 216;
constexpr Color backdrop{8.f / 255, 8.f / 255, 8.f / 255};

using Pixel = std::array<int, 3>;

Pixel bytes(Color color) {
    return {kinetra::color_byte(color.r), kinetra::color_byte(color.g), kinetra::color_byte(color.b)};
}

struct Shown {
    Runtime runtime{"i4sim floor picture", picture_width, picture_height};

    explicit Shown(const Blueprint &floor) {
        const auto picture = floor_picture(floor);
        REQUIRE(picture->width() == picture_width);
        REQUIRE(picture->height() == picture_height);
        runtime.reader().read_back(true);
        for (int i = 0; i < 2; ++i) {
            REQUIRE(runtime.poll(false));
            runtime.begin({1, 0, 1});
            runtime.renderer().image(picture, runtime.camera.screen_to_world({0, 0}),
                                     Vec2{picture_width, picture_height} / runtime.camera.pixels_per_unit);
            runtime.end();
        }
    }
    Pixel at(int x, int y) {
        const auto pixel = runtime.reader().frame().pixel(x, y);
        return {int(pixel[0]), int(pixel[1]), int(pixel[2])};
    }
    int count(Color color) {
        int found = 0;
        for (int y = 0; y < picture_height; ++y)
            for (int x = 0; x < picture_width; ++x)
                found += at(x, y) == bytes(color);
        return found;
    }
};

Blueprint one_to_one() {
    Blueprint floor;
    floor.name = "ONE TO ONE";
    floor.dimension = {370, 202};
    floor.cell_size = {40, 40};
    floor.mover_max_extent = 40;
    return floor;
}

ProducerDefinition station(Vec2 position, Vec2 stop, bool rectangular) {
    return {"Kuka_1", Model::kuka, position, stop, rectangular};
}
}

TEST_CASE("a floor's picture puts each edge on the pixel nearest to it, with the border around the floor") {
    auto floor = one_to_one();
    floor.zones.push_back({"wall", {20.4f, 30.6f}, {40, 50}});
    floor.movers.push_back({"APM4220_1", Model::apm4220, {200, 40}});
    Shown shown(floor);

    for (const int inset : {0, 1}) {
        CAPTURE(inset);
        CHECK(shown.at(5 + inset, 108) == bytes(plan_color::border));
        CHECK(shown.at(377 + inset, 108) == bytes(plan_color::border));
        CHECK(shown.at(192, 5 + inset) == bytes(plan_color::border));
        CHECK(shown.at(192, 209 + inset) == bytes(plan_color::border));
    }
    CHECK(shown.at(4, 108) == bytes(backdrop));
    CHECK(shown.at(379, 108) == bytes(backdrop));
    CHECK(shown.at(192, 4) == bytes(backdrop));
    CHECK(shown.at(192, 211) == bytes(backdrop));
    CHECK(shown.at(7, 7) == bytes(plan_color::floor));
    CHECK(shown.at(376, 208) == bytes(plan_color::floor));

    CHECK(shown.at(26, 60) == bytes(plan_color::floor));
    CHECK(shown.at(27, 60) == bytes(disruption_color::closed));
    CHECK(shown.at(66, 60) == bytes(disruption_color::closed));
    CHECK(shown.at(67, 60) == bytes(plan_color::floor));
    CHECK(shown.at(47, 37) == bytes(plan_color::floor));
    CHECK(shown.at(47, 38) == bytes(disruption_color::closed));
    CHECK(shown.at(47, 87) == bytes(disruption_color::closed));
    CHECK(shown.at(47, 88) == bytes(plan_color::floor));

    CHECK(shown.at(206, 100) == bytes(plan_color::floor));
    CHECK(shown.at(207, 100) == bytes(mover_color::normal));
    CHECK(shown.at(319, 100) == bytes(mover_color::normal));
    CHECK(shown.at(320, 100) == bytes(plan_color::floor));
    CHECK(shown.count(mover_color::normal) == 113 * 113);
}

TEST_CASE("a floor's picture shows a round station round and a rectangular one square, each in its cell") {
    for (const bool rectangular : {false, true}) {
        CAPTURE(rectangular);
        auto floor = one_to_one();
        floor.producers.push_back(station({100, 100}, {200, 100}, rectangular));
        Shown shown(floor);
        const Pixel color = bytes(station_color(Model::kuka));
        const Pixel corner = rectangular ? color : bytes(plan_color::blocked_cell);
        CHECK(shown.at(106, 106) == color);
        for (const int middle : {106, 107}) {
            CAPTURE(middle);
            CHECK(shown.at(87, middle) == color);
            CHECK(shown.at(126, middle) == color);
            CHECK(shown.at(middle, 87) == color);
            CHECK(shown.at(middle, 126) == color);
            CHECK(shown.at(86, middle) == bytes(plan_color::floor));
            CHECK(shown.at(127, middle) == bytes(plan_color::floor));
            CHECK(shown.at(middle, 86) == bytes(plan_color::floor));
            CHECK(shown.at(middle, 127) == bytes(plan_color::floor));
        }
        for (const int x : {87, 126})
            for (const int y : {87, 126})
                CHECK(shown.at(x, y) == corner);
    }
}

TEST_CASE("a station beside the floor is cut off at the picture's edge and leaves the floor as it was") {
    const Pixel color = bytes(station_color(Model::kuka));
    for (const bool rectangular : {false, true})
        for (const Vec2 beside : {Vec2{740, 404}, Vec2{-740, -404}, Vec2{-10, 101}}) {
            CAPTURE(rectangular);
            CAPTURE(beside.x);
            auto floor = one_to_one();
            floor.producers.push_back(station(beside, {200, 100}, rectangular));
            Shown shown(floor);
            CHECK((shown.at(0, 108) == color) == (beside.x == -10));
            CHECK(shown.at(100, 20) == bytes(plan_color::floor));
            CHECK(shown.at(376, 108) == bytes(plan_color::floor));
        }
}

TEST_CASE("every piece of a large floor shows in its picture, also in the last column and the last row") {
    constexpr float cell = 240;
    constexpr int columns = 1000, rows = 540;
    const std::array places{std::pair{0, 0}, std::pair{columns - 1, rows / 2},
                            std::pair{columns / 2, rows - 1}};
    for (const auto &[column, row] : places)
        for (const std::string_view piece : {"wall", "mover", "round station", "rectangular station"}) {
            CAPTURE(column);
            CAPTURE(row);
            CAPTURE(piece);
            Blueprint floor;
            floor.name = "LARGE";
            floor.dimension = {columns * cell, rows * cell};
            floor.cell_size = {cell, cell};
            floor.mover_max_extent = cell;
            floor.producer_max_queue = 1;
            const Vec2 corner{float(column) * cell, float(row) * cell};
            Color color = station_color(Model::kuka);
            if (piece == "wall") {
                floor.zones.push_back({"wall", corner, floor.cell_size});
                color = disruption_color::closed;
            } else if (piece == "mover") {
                floor.movers.push_back({"APM4220_1", Model::apm4220, corner + Vec2{60, 60}});
                color = mover_color::normal;
            } else
                floor.producers.push_back(
                    station(corner + floor.cell_size / 2, floor.cell_size * 100, piece != "round station"));
            REQUIRE_NOTHROW(check_blueprint(floor));
            CHECK(Shown(floor).count(color) > 0);
        }
}
