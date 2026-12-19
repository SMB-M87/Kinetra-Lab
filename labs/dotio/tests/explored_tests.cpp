#include "dotio/application.h"
#include "dotio/navigation/explored.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <map>
#include <utility>
#include <vector>

namespace {

using dotio::ExploredMap;
using Range = ExploredMap::CellRange;

bool checker(int row, int column) {
    return ((row + column) % 2 + 2) % 2 == 1;
}

std::vector<ExploredMap::Run> runs(const ExploredMap &map, Range range) {
    std::vector<ExploredMap::Run> found;
    map.for_each_run(range, [&](const ExploredMap::Run &run) { found.push_back(run); });
    return found;
}

void frame(dotio::Application &application, float width = 1920, float height = 1080) {
    kinetra::Camera2D camera;
    camera.viewport = {width, height};
    camera.pixels_per_unit = dotio::initial_zoom;
    application.advance(dotio::Application::tick_seconds, {}, camera);
}

std::pair<int, int> player_cell(dotio::Application &application) {
    auto &world = application.simulation();
    dotio::math::GridEntry cell;
    dotio::math::GridEntry::from_world(world.get_player().body.position, {}, dotio::Grid::cell_size,
                                       dotio::Grid::grid_size, cell);
    const auto corner = world.window_corner();
    return {corner.row + cell.row, corner.column + cell.column};
}

}

TEST_CASE("an explored map holds the marked cells across district borders with their walls asked once") {
    ExploredMap map;
    CHECK_FALSE(map.bounds());
    CHECK(map.cells() == 0);
    std::map<std::pair<int, int>, int> asked;
    const auto wall = [&](int row, int column) {
        ++asked[{row, column}];
        return checker(row, column);
    };
    const Range range{-3, 30, 2, 33};
    map.mark(range, wall);
    CHECK(map.districts() == 4);
    CHECK(map.cells() == 6 * 4);
    CHECK(map.bounds() == range);
    CHECK(asked.size() == 4 * 32 * 32);
    for (const auto &[cell, count] : asked)
        CHECK(count == 1);
    for (int row = -5; row <= 4; ++row)
        for (int column = 28; column <= 35; ++column) {
            CAPTURE(row);
            CAPTURE(column);
            const bool inside = row >= -3 && row <= 2 && column >= 30 && column <= 33;
            CHECK(map.explored(row, column) == inside);
            CHECK(map.wall(row, column) == checker(row, column));
        }
    CHECK_FALSE(map.wall(-40, 30));

    asked.clear();
    map.mark({0, 31, 5, 31}, wall);
    CHECK(asked.empty());
    CHECK(map.districts() == 4);
    CHECK(map.cells() == 6 * 4 + 3);
    CHECK(map.bounds() == Range{-3, 30, 5, 33});
    map.mark({}, wall);
    CHECK(map.cells() == 6 * 4 + 3);

    map.clear();
    CHECK(map.districts() == 0);
    CHECK_FALSE(map.bounds());
    CHECK_FALSE(map.explored(0, 31));
}

TEST_CASE("an explored map's runs join wall or floor across districts and break at unseen cells") {
    ExploredMap map;
    const auto wall = [](int, int column) { return column >= 30 && column <= 33; };
    map.mark({0, 28, 1, 35}, wall);
    map.mark({1, 37, 1, 38}, wall);
    using Run = ExploredMap::Run;
    CHECK(runs(map, {0, 20, 1, 40}) == std::vector<Run>{{0, 28, 2, false},
                                                        {0, 30, 4, true},
                                                        {0, 34, 2, false},
                                                        {1, 28, 2, false},
                                                        {1, 30, 4, true},
                                                        {1, 34, 2, false},
                                                        {1, 37, 2, false}});
    CHECK(runs(map, {1, 31, 1, 34}) == std::vector<Run>{{1, 31, 3, true}, {1, 34, 1, false}});
    CHECK(runs(map, {5, 0, 9, 60}).empty());
    CHECK(runs(map, {}).empty());
}

TEST_CASE("the application marks the player's normal view in absolute cells and forgets it at death") {
    dotio::Application application(42);
    auto &world = application.simulation();
    CHECK(application.explored().cells() == 0);

    CHECK(dotio::Application::explored_half({1920, 1080}) == dotio::math::GridEntry{6, 10});
    CHECK(dotio::Application::explored_half({}) == dotio::math::GridEntry{1, 1});
    frame(application);
    const auto [row, column] = player_cell(application);
    CHECK(application.explored().bounds() == Range{row - 6, column - 10, row + 6, column + 10});
    CHECK(application.explored().cells() == 13 * 21);
    const auto corner = world.window_corner();
    for (int r = row - 6; r <= row + 6; ++r)
        for (int c = column - 10; c <= column + 10; ++c)
            CHECK(application.explored().wall(r, c) ==
                  (world.terrain_cell(r - corner.row, c - corner.column) != 0));

    kinetra::Camera2D zoomed;
    zoomed.viewport = {1920, 1080};
    zoomed.pixels_per_unit = dotio::zoom_limits.maximum;
    application.advance(dotio::Application::tick_seconds, {}, zoomed);
    CHECK(application.explored().cells() == 13 * 21);

    auto &player = world.get_player();
    player.body.position = player.body.position + kinetra::Vec2{40 * dotio::Grid::cell_size, 0};
    frame(application);
    CHECK(world.window_corner().column != corner.column);
    CHECK(application.explored().explored(row, column));
    const auto [moved_row, moved_column] = player_cell(application);
    CHECK(moved_column >= column + 39);
    CHECK(moved_column <= column + 41);
    CHECK(application.explored().explored(moved_row, moved_column + 10));
    CHECK(application.explored().cells() == 2 * 13 * 21);

    world.reset();
    frame(application);
    CHECK(application.explored().cells() == 13 * 21);
    CHECK(application.explored().explored(player_cell(application).first, player_cell(application).second));
}
