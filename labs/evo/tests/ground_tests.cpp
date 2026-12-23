#include "evo/configuration.h"
#include "evo/ground.h"
#include "evo/observatory.h"
#include "evo/regions.h"
#include "evo/world.h"

#include "test_worlds.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <map>
#include <numeric>
#include <random>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {
using evo::testing::bare;
using evo::testing::run;
using evo::testing::stored;

constexpr kinetra::Vec2 here{4, 4}, there{-4, 4}, beyond{-4, -4};

std::vector<evo::Founder> grazers() {
    return {{evo::testing::chaser(), 0}};
}

std::vector<evo::Founder> still() {
    return {{evo::testing::steady(0, 0), 0}};
}

evo::Ground fresh(const evo::GroundSettings &settings = {}, float food_per_second = 14) {
    return {settings, food_per_second, {32, 20}, 1};
}

evo::WorldSettings with_ground(evo::WorldSettings settings, evo::GroundMode mode) {
    settings.ground.mode = mode;
    return settings;
}

evo::WorldSettings untouched(evo::WorldSettings settings) {
    settings.ground.feet = settings.ground.ash = settings.ground.smoke = 0;
    return settings;
}

evo::World restored(const std::string &text, const evo::WorldSettings &rules) {
    std::istringstream in(text);
    return evo::World::restored(in, rules);
}

std::string changed(std::string text, const std::string &from, const std::string &to) {
    const auto at = text.find(from);
    REQUIRE(at != std::string::npos);
    return text.replace(at, from.size(), to);
}

std::string hex(float value) {
    std::ostringstream out;
    out << std::hex << std::setw(8) << std::setfill('0') << std::bit_cast<std::uint32_t>(value);
    return out.str();
}

std::string with_cells(const std::string &text, const std::vector<std::array<int, 2>> &cells,
                       float richness) {
    std::string lines = "\nground " + std::to_string(cells.size()) + "\n";
    for (const auto &[column, row] : cells)
        lines += "g " + std::to_string(column) + ' ' + std::to_string(row) + ' ' + hex(richness) + '\n';
    return changed(text, "\nground 0\n", lines);
}

std::string without_ground(std::string text) {
    const auto cut = [&](std::string_view from, std::string_view to) {
        const auto first = text.find(from);
        REQUIRE(first != std::string::npos);
        text.erase(first, text.find(to, first) - first);
    };
    cut("evo-world", "\n");
    if (text.find("\nlayers ") == std::string::npos)
        return text;
    cut("\nlayers ", "\nsquares ");
    cut("\nground ", "\nstream ");
    text.erase(text.rfind("\nstream "));
    text += "\nend\n";
    for (auto piece = text.find("\np "); piece != std::string::npos; piece = text.find("\np ", piece + 1)) {
        const auto source = text.find('\n', piece + 1) - 1;
        if (text[source] == '2')
            text[source] = '0';
    }
    return text;
}

std::string line_of(const std::string &text, const std::string &name) {
    const auto first = text.find('\n' + name + ' ');
    REQUIRE(first != std::string::npos);
    return text.substr(first + 1, text.find('\n', first + 1) - first - 1);
}

struct Peopled {
    evo::WorldSettings settings;
    std::vector<evo::Founder> founders;
};

Peopled peopled(evo::Habitat habitat) {
    Peopled world{{}, grazers()};
    world.settings.habitat = habitat;
    world.settings.settling = true;
    world.settings.founders = 16;
    world.settings.ground.recovery_seconds = 200;
    world.settings.ground.feet = 1.5f;
    if (habitat == evo::Habitat::rift) {
        world.settings.founders = world.settings.population_limit = 96;
        world.settings.rest_cost = world.settings.speed_cost = 0;
        world.founders = {{evo::testing::steady(0.9f, 0), 0}};
    }
    return world;
}

float worn_ground(const evo::World &world) {
    const auto &cells = world.ground()->state().cells;
    return std::accumulate(cells.begin(), cells.end(), 0.f,
                           [](float sum, const auto &cell) { return sum + 1 - cell.second; });
}

struct Site {
    kinetra::Vec2 center;
    bool fire{}, field{}, kiln{};
};

evo::World with_camp(const evo::WorldSettings &settings, const Site &site, float worn = 1,
                     const std::vector<evo::Founder> &founders = still()) {
    const evo::World world(settings, 3, founders);
    std::string camp = "\ncamps 1\nk " + hex(site.center.x) + ' ' + hex(site.center.y) + " 0 12 12 1 " +
                       (site.fire ? "1 " : "0 ") + hex(1000) + " 0 0";
    for (std::size_t hut = 0; hut < evo::hut_limit; ++hut)
        camp += ' ' + hex(0) + ' ' + hex(0);
    camp += " 0 0 0 " + hex(0) + " 0";
    const auto at = ' ' + hex(site.center.x) + ' ' + hex(site.center.y) + ' ';
    camp += site.field ? " 1" + at + "6 " + hex(settings.ripen_seconds) : " 0";
    camp += site.kiln ? " 1" + at + hex(settings.smelt_seconds) + " 0" : " 0";
    camp += settings.habitat == evo::Habitat::regions ? " 0 0" : " 0";
    auto text = changed(stored(world), "\ncamps 0", camp);
    if (worn != 1)
        text = with_cells(text, {{0, 0}}, worn);
    return restored(text, settings);
}

evo::WorldSettings camp_ground(evo::GroundMode mode = evo::GroundMode::on) {
    auto settings = untouched(with_ground(bare(1, 0), mode));
    settings.half_extents = {24, 20};
    settings.settling = true;
    settings.material_per_second = 0;
    settings.rest_cost = settings.speed_cost = 0;
    return settings;
}

std::map<std::pair<int, int>, int> creatures_per_cell(const evo::World &world) {
    std::map<std::pair<int, int>, int> cells;
    for (const auto &creature : world.creatures())
        ++cells[{static_cast<int>(std::floor(creature.position.x / 8)),
                 static_cast<int>(std::floor(creature.position.y / 8))}];
    return cells;
}

struct GroundLines final : evo::ObservationSink {
    void open(std::string_view) override {}
    void line(std::string_view file, std::string_view text) override {
        if (file == "ground.jsonl")
            lines.emplace_back(text);
    }
    void flush() override {}
    void close() override {}

    std::vector<std::string> lines;
};

std::string tribe_line(const evo::World &world) {
    constexpr std::array<std::string_view, 1> schools{"meadow"};
    GroundLines sink;
    evo::Observatory observatory(sink, world, schools);
    observatory.close(world);
    const auto found = std::ranges::find_if(sink.lines, [](const std::string &line) {
        return line.find("\"of\":\"tribe\"") != std::string::npos;
    });
    REQUIRE(found != sink.lines.end());
    return *found;
}

void check_refused(const std::string &text, const std::string &reason) {
    CAPTURE(reason);
    CHECK_THROWS_WITH_AS(restored(text, {}), doctest::Contains(reason.c_str()), std::runtime_error);
}
}

TEST_CASE("the ground is off, watch or on, and off is what a world has (#632)") {
    for (const auto mode : evo::ground_modes)
        CHECK(evo::ground_mode_named(evo::ground_mode_name(mode)) == mode);
    CHECK_FALSE(evo::ground_mode_named("soil"));
    CHECK(evo::WorldSettings{}.ground.mode == evo::GroundMode::off);
    const evo::World world(bare(1, 0), 1, grazers());
    CHECK(world.ground() == nullptr);
    CHECK(stored(world).find("\nground") == std::string::npos);
}

TEST_CASE("a grazed cell gets poorer and returns to its own richness in the stated time, from below and from "
          "above (#632)") {
    auto ground = fresh();
    const auto seconds_back = [&] {
        int seconds = 0;
        for (; !ground.state().cells.empty(); ++seconds)
            ground.recover();
        return seconds;
    };
    ground.graze(here, 1);
    CHECK(ground.richness(here) == doctest::Approx(1 - ground.meal(1)));
    CHECK(ground.richness({7.9f, 0.1f}) == ground.richness(here));
    CHECK(ground.richness(there) == 1);
    CHECK(ground.state().cells.size() == 1);
    ground.wear(here, 5);
    CHECK(ground.richness(here) == 0);
    CHECK(seconds_back() == doctest::Approx(300).epsilon(0.01));
    CHECK(ground.richness(here) == 1);
    ground.enrich(here, 5);
    CHECK(ground.richness(here) == 1.5f);
    CHECK(seconds_back() == doctest::Approx(150).epsilon(0.01));
    CHECK(ground.richness(here) == 1);
}

TEST_CASE("a change that brings a cell back to its own richness leaves nothing stored (#632)") {
    auto ground = fresh();
    ground.wear(here, 0.25f);
    ground.enrich(here, 0.25f);
    ground.wear(there, 0);
    CHECK(ground.state().cells.empty());
}

TEST_CASE("food that follows the ground holds it at the balance when it is grazed evenly (#632)") {
    for (const float balance : {0.5f, 0.8f})
        for (const float share : {0.5f, 1.f, 2.5f}) {
            CAPTURE(balance);
            CAPTURE(share);
            evo::GroundSettings settings;
            settings.balance = balance;
            constexpr float food = 14, cells = 4 * 32 * 20 / 64.f;
            auto ground = fresh(settings, food);
            for (int second = 0; second < 3000; ++second) {
                ground.wear(here, ground.meal(share) * share * food / cells * ground.richness(here));
                ground.recover();
            }
            CHECK(ground.richness(here) == doctest::Approx(balance).epsilon(0.02));
        }
    CHECK(fresh({}, 0).meal(1) == 0);
    CHECK(fresh().meal(0) == 0);
}

TEST_CASE("the share of the food that falls on a cell follows its richness, and only poor ground loses food "
          "(#632)") {
    constexpr std::array places{here, there, beyond};
    constexpr int pieces = 30000;
    const auto shares = [&](std::array<float, 3> richness) {
        auto ground = fresh();
        for (std::size_t place = 0; place < places.size(); ++place)
            ground.enrich(places[place], richness[place] - 1);
        std::array<float, 4> fallen{};
        for (int piece = 0; piece < pieces; ++piece)
            ++fallen[ground.choose(places).value_or(3)];
        for (auto &share : fallen)
            share /= pieces;
        return fallen;
    };
    const auto close = [](float share, float expected) {
        CHECK(share == doctest::Approx(expected).epsilon(0.01).scale(1));
    };
    const auto poor = shares({0.25f, 0.5f, 1});
    close(poor[0], 0.25f / 3);
    close(poor[1], 0.5f / 3);
    close(poor[2], 1.f / 3);
    close(poor[3], 1.25f / 3);
    const auto even = shares({1, 1, 1});
    CHECK(even[3] == 0);
    close(even[0], 1.f / 3);
    const auto fed = shares({1.5f, 0.5f, 1});
    CHECK(fed[3] == 0);
    close(fed[0], 0.5f);
    close(fed[1], 0.5f / 3);
    CHECK(shares({0, 0, 0})[3] == 1);
}

TEST_CASE("food in a world falls on the rich half of the ground, and fresh ground loses none (#632)") {
    auto settings = with_ground(bare(0, 0), evo::GroundMode::on);
    settings.half_extents = {16, 16};
    settings.food_per_second = 60;
    settings.food_limit = 100000;
    settings.ground.recovery_seconds = 1e6f;
    evo::World even(settings, 5, grazers());
    std::vector<std::array<int, 2>> west;
    for (const int column : {-2, -1})
        for (int row = -2; row < 2; ++row)
            west.push_back({column, row});
    auto half = restored(with_cells(stored(even), west, 0), settings);
    run(even, 100 * 60);
    run(half, 100 * 60);
    CHECK(even.ground()->state().barren == 0);
    CHECK(even.food().size() == doctest::Approx(6000).epsilon(0.001));
    const auto in_the_west = [](kinetra::Vec2 piece) { return piece.x < 0; };
    CHECK(std::ranges::count_if(even.food(), in_the_west) == doctest::Approx(3000).epsilon(0.05));
    CHECK(std::ranges::count_if(half.food(), in_the_west) < 5);
    CHECK(half.ground()->state().barren > 2400);
    CHECK(half.food().size() + half.ground()->state().barren == even.food().size());
}

TEST_CASE("patches choose within the patch, and the large world never lays food in a wall (#632)") {
    auto patched = with_ground(evo::with_patches(bare(6, 0)), evo::GroundMode::on);
    patched.half_extents = {24, 20};
    patched.food_per_second = 30;
    evo::World patches(patched, 4, grazers());
    for (int second = 0; second < 30; ++second) {
        const auto centers = std::vector(patches.patches().begin(), patches.patches().end());
        const auto before = patches.food().size();
        patches.tick();
        const auto food = patches.food();
        for (auto piece = before; piece < food.size(); ++piece)
            CHECK(std::ranges::any_of(centers, [&](const evo::Patch &patch) {
                return kinetra::distance(patch.center, food[piece]) <= patched.patch_radius;
            }));
        run(patches, 59);
    }

    auto large = with_ground(evo::one_line_settings(), evo::GroundMode::on);
    large.habitat = evo::Habitat::regions;
    large.start = evo::Region::maze;
    large.food_per_second = 60;
    large.food_limit = 5000;
    evo::World maze(large, 4, still());
    run(maze, 60 * 60);
    REQUIRE(maze.food().size() > 2000);
    const auto walls = evo::region_walls({{-1000, -1000}, {1000, 1000}});
    REQUIRE_FALSE(walls.empty());
    CHECK(std::ranges::none_of(maze.food(), [&](kinetra::Vec2 piece) {
        const auto touched = kinetra::Aabb{piece, piece}.expanded({0.1f, 0.1f});
        return std::ranges::any_of(walls, [&](const auto &wall) { return wall.overlaps(touched); });
    }));
}

TEST_CASE("a watched ground wears, and the world is the one without it (#632)") {
    auto settings = bare(12, 0);
    settings.half_extents = {24, 20};
    settings.food_at_start = 60;
    settings.food_per_second = 8;
    settings.settling = true;
    settings.rescue_below = 6;
    evo::World off(settings, 8, grazers()),
        watched(with_ground(settings, evo::GroundMode::watch), 8, grazers());
    auto rules = off.rules();
    rules.mutation_chance = 0.2f;
    off.set_rules(rules);
    watched.set_rules(rules);
    std::size_t worn = 0;
    for (int minute = 0; minute < 10; ++minute) {
        run(off, 3600);
        run(watched, 3600);
        worn = std::max(worn, watched.ground()->survey().worn);
        REQUIRE(without_ground(stored(watched)) == without_ground(stored(off)));
    }
    CHECK(off.tally().eaten > 500);
    CHECK(worn > 0);
    CHECK(watched.ground()->state().barren == 0);
}

TEST_CASE("a meal wears the ground it grew on, and food from the hand does not (#632)") {
    auto settings = untouched(with_ground(bare(1, 0), evo::GroundMode::watch));
    settings.food_per_second = 1e-6f;
    settings.ground.balance = 100;
    settings.energy_limit = 1000;
    evo::World hand(settings, 2, still());
    REQUIRE(hand.scatter_food(hand.creatures()[0].position) > 0);
    auto text = stored(hand);
    std::string grown;
    std::istringstream lines(text);
    for (std::string line; std::getline(lines, line);) {
        if (line.starts_with("p "))
            line.back() = '0';
        grown += line + '\n';
    }
    auto meadow = restored(grown, settings);
    run(hand, 6);
    run(meadow, 6);
    REQUIRE(hand.tally().eaten > 0);
    CHECK(meadow.tally().eaten == hand.tally().eaten);
    CHECK(hand.ground()->state().cells.empty());
    CHECK(meadow.ground()->survey().worn > 0);
}

TEST_CASE("feet wear the ground, and more feet than it can bear make it poor (#632)") {
    auto settings = untouched(with_ground(bare(1, 0), evo::GroundMode::on));
    settings.rest_cost = 0;
    evo::World alone(settings, 2, still());
    settings.ground.feet = 0.5f;
    evo::World light(settings, 2, still());
    settings.ground.feet = 3;
    evo::World heavy(settings, 2, still());
    for (auto *world : {&alone, &light, &heavy})
        run(*world, 30 * 60);
    const auto under = [](const evo::World &world) {
        return world.ground()->richness(world.creatures()[0].position);
    };
    CHECK(under(alone) == 1);
    CHECK(under(light) == 1);
    CHECK(under(heavy) == doctest::Approx(1 - 30 * (3 - 1) / 300.f).epsilon(0.02));
}

TEST_CASE("the ash of a burning fire feeds the camp's cell (#632)") {
    auto settings = camp_ground();
    auto plain = with_camp(settings, {here, true});
    settings.ground.ash = 2.5f;
    auto burning = with_camp(settings, {here, true}), cold = with_camp(settings, {here, false});
    for (auto *world : {&plain, &burning, &cold})
        run(*world, 20 * 60);
    REQUIRE(burning.camps().size() == 1);
    REQUIRE(burning.camps()[0].fire);
    REQUIRE_FALSE(cold.camps()[0].fire);
    CHECK(burning.ground()->richness(here) == doctest::Approx(1 + 20 * (2.5f - 1) / 300).epsilon(0.01));
    CHECK(burning.ground()->richness(there) == 1);
    CHECK(plain.ground()->richness(here) == 1);
    CHECK(cold.ground()->richness(here) == 1);
}

TEST_CASE("a fire feeds its cell on the river's bank as fast as in the meadow (#632)") {
    auto settings = camp_ground();
    settings.habitat = evo::Habitat::regions;
    settings.half_extents = evo::WorldSettings{}.half_extents;
    settings.start = evo::Region::river;
    settings.ground.ash = evo::GroundSettings{}.ash;
    const auto bank = evo::region_place(evo::Region::river).start;
    constexpr kinetra::Vec2 meadow{-20, 4};
    REQUIRE(evo::ground_place(settings.ground, bank).recovery == 2);
    REQUIRE(evo::ground_place(settings.ground, meadow).recovery == 1);
    for (const auto fire : {bank, meadow}) {
        CAPTURE(fire.x);
        auto burning = with_camp(settings, {fire, true}), cold = with_camp(settings, {fire, false});
        for (auto *world : {&burning, &cold})
            run(*world, 60 * 60);
        REQUIRE(burning.camps().size() == 1);
        REQUIRE(burning.camps()[0].fire);
        CHECK(burning.ground()->richness(fire) == doctest::Approx(1 + 60 * (1.5f - 1) / 300).epsilon(0.005));
        CHECK(cold.ground()->richness(fire) == 1);
    }
}

TEST_CASE("fed ground fades alike everywhere, and what wears a place is held against its own recovery "
          "(#632)") {
    constexpr kinetra::Vec2 meadow{4, 4}, bank{12, 4}, rift{-124, 4};
    const evo::GroundSettings settings;
    const auto after = [&](kinetra::Vec2 point, float start, auto each_second) {
        evo::Ground ground(settings, 14, {32, 20}, 1, true);
        const float own = ground.richness(point);
        ground.enrich(point, start);
        for (int second = 0; second < 30; ++second) {
            each_second(ground);
            ground.recover();
        }
        return ground.richness(point) - own;
    };
    const auto rest = [](evo::Ground &) {};
    for (const auto point : {meadow, bank})
        CHECK(after(point, 0.3f, rest) == doctest::Approx(0.3f - 30 / 300.f).epsilon(1e-3));

    const auto kiln = [&](kinetra::Vec2 at) { return [at](evo::Ground &ground) { ground.smoke(at, 1); }; };
    CHECK(after(meadow, 0, kiln(meadow)) == doctest::Approx(-30 * (1.5f - 1) / 300).epsilon(1e-3));
    CHECK(after(bank, 0, kiln(bank)) == 0);
    CHECK(after(rift, 0, kiln(rift)) == doctest::Approx(-30 * (1.5f - 0.25f) / 300).epsilon(1e-3));

    const auto two = [](kinetra::Vec2 at) {
        return [at](evo::Ground &ground) {
            ground.tread(at);
            ground.tread(at);
        };
    };
    CHECK(after(meadow, 0, two(meadow)) == 0);
    CHECK(after(bank, 0, two(bank)) == 0);
    CHECK(after(rift, 0, two(rift)) == doctest::Approx(-30 * (0.4f - 0.25f) / 300).scale(0).epsilon(1e-2));
}

TEST_CASE("the smoke of a working kiln wears the cells it reaches (#632)") {
    auto settings = camp_ground();
    auto plain = with_camp(settings, {here, true, false, true});
    settings.ground.smoke = 3;
    auto smoking = with_camp(settings, {here, true, false, true});
    run(plain, 10 * 60);
    run(smoking, 10 * 60);
    REQUIRE(smoking.camps()[0].kiln->working);
    const auto &ground = *smoking.ground();
    CHECK(ground.richness(here) == doctest::Approx(1 - 10 * (3 - 1) / 300.f).epsilon(0.01));
    CHECK(ground.richness(there) == ground.richness(here));
    CHECK(ground.richness(beyond) == ground.richness(here));
    CHECK(ground.richness({20, 4}) == 1);
    CHECK(ground.survey().worn == 9);
    CHECK(plain.ground()->state().cells.empty());
}

TEST_CASE("a field on worn ground ripens more slowly, and a watched one as ever (#632)") {
    const Site field{here, false, true};
    auto fresh_field = with_camp(camp_ground(), field), worn = with_camp(camp_ground(), field, 0.25f),
         watched = with_camp(camp_ground(evo::GroundMode::watch), field, 0.25f);
    for (auto *world : {&fresh_field, &worn, &watched})
        run(*world, 13 * 60);
    CHECK(fresh_field.tally().ripened == 4);
    CHECK(worn.tally().ripened == 1);
    CHECK(watched.tally().ripened == 4);
}

TEST_CASE("a field and the hand give as much food in the deepest winter as without seasons (#632)") {
    const auto plain = camp_ground(evo::GroundMode::off);
    auto winter = plain;
    winter.climate = {true, 1e6f, 1, here.y / 1.5f};
    const Site field{here, false, true};
    auto ordinary = with_camp(plain, field), cold = with_camp(winter, field);
    REQUIRE(cold.season(here).value_or(1) < 0.001f);
    for (auto *world : {&ordinary, &cold}) {
        run(*world, 13 * 60);
        CHECK(world->tally().ripened == 4);
        CHECK(world->food().size() + world->tally().eaten == 4);
        CHECK(world->scatter_food(here) == plain.hand_pieces);
    }
}

TEST_CASE("smoke smothers the pieces of a season, not those that the season refuses (#632)") {
    auto settings = camp_ground();
    settings.food_per_second = 120;
    settings.smelt_seconds = 1000;
    settings.smoke_reach = 1000;
    settings.climate = {true, 40, 1, 1e6f};
    auto world = with_camp(settings, {here, true, false, true});
    run(world, 1);
    REQUIRE(world.camps()[0].kiln->working);
    const auto lying = world.food().size();
    double before = 0;
    for (const double season : {1.5, 1.5, 0.5, 0.5}) {
        run(world, 10 * 60);
        const auto smothered = static_cast<double>(world.tally().smothered);
        CHECK(smothered - before == doctest::Approx(season * 1200).epsilon(0.08));
        before = smothered;
    }
    CHECK(world.food().size() == lying);
}

TEST_CASE("a stored world with a ground goes on as the world that ran on (#632)") {
    for (const auto mode : {evo::GroundMode::watch, evo::GroundMode::on})
        for (const auto habitat : evo::all_habitats) {
            CAPTURE(evo::ground_mode_name(mode));
            CAPTURE(evo::habitat_name(habitat));
            auto [settings, founders] = peopled(habitat);
            settings.ground.mode = mode;
            evo::World world(settings, 6, founders);
            run(world, 15 * 60 + 17);
            const auto text = stored(world);
            CHECK(text.starts_with("evo-world 12\n"));
            REQUIRE(world.ground()->survey().worn > 0);
            auto rules = settings;
            rules.ground = {};
            auto again = restored(text, rules);
            CHECK(again.settings().ground == settings.ground);
            CHECK(stored(again) == text);
            run(world, 10 * 60);
            run(again, 10 * 60);
            CHECK(stored(again) == stored(world));
            CHECK(world.beyond_rift().has_value() == (habitat == evo::Habitat::rift));
        }
}

TEST_CASE("a world without a ground keeps its version, and one restored with a ground begins fresh (#632)") {
    auto settings = evo::one_line_settings();
    settings.habitat = evo::Habitat::regions;
    const evo::World large(settings, 3, still());
    const auto text = stored(large);
    CHECK(text.starts_with("evo-world 11\n"));
    CHECK(text.find("\nlayers") == std::string::npos);
    const auto again = restored(text, with_ground(settings, evo::GroundMode::on));
    REQUIRE(again.ground());
    CHECK(again.ground()->state().cells.empty());
    CHECK(stored(again).starts_with("evo-world 12\n"));
}

TEST_CASE("a stored ground that names something unknown or out of range is refused (#632)") {
    const evo::World world(with_ground(bare(1, 0), evo::GroundMode::on), 3, still());
    const auto text = stored(world);
    const auto one = hex(1), ordinary = "balance " + one;
    REQUIRE(text.find("\nlayers ground on cell " + hex(8) + ' ' + ordinary + " recovery ") !=
            std::string::npos);
    check_refused(changed(text, ordinary, "weather " + one), "names no number of a layer: 'weather'");
    check_refused(changed(text, ' ' + ordinary, ""), "names no 'balance'");
    check_refused(changed(text, ordinary, ordinary + ' ' + ordinary), "names 'balance' twice");
    check_refused(changed(text, ordinary, "balance " + hex(0)), "Invalid settings of the ground");
    check_refused(changed(text, "cell " + hex(8), "cell " + hex(0.5f)), "Invalid settings of the ground");
    check_refused(changed(text, "ground on", "ground off"), "is neither watch nor on");
    check_refused(changed(text, "layers ground on", "layers"), "names neither a ground nor seasons");
    check_refused(changed(text, "\nground 0", "\nground 1\ng 0 0 " + hex(2)), "is no richness");
    check_refused(changed(text, "\nground 0", "\nground 1\ng 0 0 " + hex(-1)), "is no richness");
    check_refused(changed(text, "\nground 0", "\nground 2\ng 0 0 " + hex(0) + "\ng 0 0 " + hex(0)),
                  "names twice");
    check_refused(changed(text, "\nground 0", "\nground 1"), "expected 'g'");
    check_refused(changed(text, " glide pieces", " glide flow"), "ecology flow");
    check_refused(changed(text, "evo-world 12", "evo-world 13"), "versions 2 to 12");
}

TEST_CASE("a world refuses a ground it cannot have (#632)") {
    const auto refused = [](const evo::WorldSettings &settings, const char *reason) {
        CHECK_THROWS_WITH_AS(evo::validate(settings), doctest::Contains(reason), std::invalid_argument);
    };
    const auto on = with_ground({}, evo::GroundMode::on);
    CHECK_NOTHROW(evo::validate(on));
    auto flow = on;
    flow.ecology = evo::Ecology::flow;
    refused(flow, "leave --ground out");
    auto odd = on;
    odd.tick_seconds = 0.03f;
    refused(odd, "whole number of ticks");
    for (float evo::GroundSettings::*number :
         {&evo::GroundSettings::cell, &evo::GroundSettings::balance, &evo::GroundSettings::recovery_seconds,
          &evo::GroundSettings::richest, &evo::GroundSettings::feet, &evo::GroundSettings::ash,
          &evo::GroundSettings::smoke})
        for (const float wrong : {-1.f, 1e9f, std::nanf("")}) {
            auto settings = on;
            settings.ground.*number = wrong;
            refused(settings, "Invalid settings of the ground");
            settings.ground.mode = evo::GroundMode::off;
            CHECK_NOTHROW(evo::validate(settings));
        }
}

TEST_CASE(
    "a point that dropped out is no poor ground: the ones left lose food only when they are poor (#632)") {
    constexpr std::array places{here, there};
    constexpr int pieces = 20000;
    const auto refused = [&](float first, float second, std::size_t count) {
        auto ground = fresh();
        ground.enrich(here, first - 1);
        ground.enrich(there, second - 1);
        int lost = 0;
        for (int piece = 0; piece < pieces; ++piece)
            lost += ground.choose(std::span(places).first(count)) ? 0 : 1;
        return static_cast<double>(lost) / pieces;
    };
    CHECK(refused(1, 1, 1) == 0);
    CHECK(refused(1, 1, 2) == 0);
    CHECK(refused(1.5f, 0.5f, 2) == 0);
    CHECK(refused(0.25f, 1, 1) == doctest::Approx(0.75).epsilon(0.02));
    CHECK(refused(0.25f, 0.75f, 2) == doctest::Approx(0.5).epsilon(0.02));
}

TEST_CASE("a piece whose every place lies in a wall is lost, and the ground did not refuse it (#632)") {
    for (const auto mode : {evo::GroundMode::off, evo::GroundMode::watch, evo::GroundMode::on}) {
        CAPTURE(evo::ground_mode_name(mode));
        auto settings = with_ground(evo::with_patches(bare(1, 0)), mode);
        settings.habitat = evo::Habitat::regions;
        settings.start = evo::Region::maze;
        settings.half_extents = {32, 32};
        settings.food_patches = 1;
        settings.patch_radius = 1;
        settings.patch_pieces = 30;
        settings.food_per_second = 60;
        const evo::World world(settings, 4, still());
        REQUIRE(world.patches().size() == 1);
        REQUIRE(world.food().empty());
        const auto at = evo::region_place(evo::Region::maze).start;
        const auto walls = evo::region_stone_walls(kinetra::Aabb{at, at}.expanded({32, 32}));
        const auto wide = std::ranges::find_if(walls, [&](const kinetra::Aabb &wall) {
            return std::min(wall.half_extents().x, wall.half_extents().y) > settings.patch_radius;
        });
        REQUIRE(wide != walls.end());
        const auto line = [](kinetra::Vec2 center) {
            return "\npatches 1\na " + hex(center.x) + ' ' + hex(center.y);
        };
        auto walled =
            restored(changed(stored(world), line(world.patches()[0].center), line(wide->center())), settings);
        run(walled, 20);
        REQUIRE(walled.patches()[0].center.x == wide->center().x);
        CHECK(walled.patches()[0].grown >= 19);
        CHECK(walled.food().empty());
        if (walled.ground())
            CHECK(walled.ground()->state().barren == 0);
        run(walled, 40);
        CHECK_FALSE(walled.food().empty());
    }
}

TEST_CASE("a patch on bare ground moves on after its pieces, though every one was refused (#632)") {
    auto settings = untouched(with_ground(evo::with_patches(bare(1, 0)), evo::GroundMode::on));
    settings.half_extents = {24, 20};
    settings.food_patches = 1;
    settings.patch_pieces = 20;
    settings.food_per_second = 30;
    settings.ground.recovery_seconds = 1e6f;
    std::vector<std::array<int, 2>> all;
    for (int column = -3; column < 3; ++column)
        for (int row = -3; row < 3; ++row)
            all.push_back({column, row});
    auto world = restored(with_cells(stored(evo::World(settings, 4, still())), all, 0), settings);
    REQUIRE(world.patches().size() == 1);
    REQUIRE(world.patches()[0].grown == 0);
    const auto first = world.patches()[0].center;
    const auto until = [&](std::uint64_t refused) {
        for (int tick = 0; tick < 600 && world.ground()->state().barren < refused; ++tick)
            world.tick();
        REQUIRE(world.ground()->state().barren == refused);
    };
    until(19);
    CHECK(world.patches()[0].center == first);
    CHECK(world.patches()[0].grown == 19);
    until(20);
    CHECK(world.patches()[0].center != first);
    CHECK(world.patches()[0].grown == 0);
    CHECK(world.food().empty());
}

TEST_CASE(
    "every meal takes the same from the ground: what a second of even grazing at the balance gives back "
    "(#632)") {
    for (const auto mode : {evo::GroundMode::watch, evo::GroundMode::on}) {
        CAPTURE(evo::ground_mode_name(mode));
        auto settings = untouched(with_ground(bare(12, 0), mode));
        settings.half_extents = {24, 20};
        settings.food_at_start = 200;
        settings.food_per_second = 6;
        settings.ground.balance = 0.5f;
        evo::World world(settings, 8, grazers());
        const auto seconds = [&](int ticks) {
            run(world, ticks);
            const auto &cells = world.ground()->state().cells;
            return std::accumulate(cells.begin(), cells.end(), 0.,
                                   [](double sum, const auto &cell) { return sum + 1 - cell.second; });
        };
        const double worn = seconds(59);
        REQUIRE(world.tally().eaten > 5);
        constexpr double food_in_a_cell = 6. * 64 / (48 * 40);
        CHECK(worn == doctest::Approx(static_cast<double>(world.tally().eaten) / (300 * food_in_a_cell * 0.5))
                          .epsilon(1e-4));
    }
}

TEST_CASE("a meal wears by the live share of the food, a drought does not change it, and a share of 0 wears "
          "nothing (#632)") {
    const auto meals = [](float share, bool drought) {
        auto settings = untouched(with_ground(bare(12, 0), evo::GroundMode::on));
        settings.half_extents = {24, 20};
        settings.food_at_start = 200;
        settings.food_per_second = 6;
        evo::World world(settings, 8, grazers());
        auto rules = world.rules();
        rules.food_share = share;
        world.set_rules(rules);
        if (drought)
            REQUIRE(world.start_drought());
        run(world, 59);
        REQUIRE(world.tally().eaten > 5);
        double worn = 0;
        for (const auto &[cell, richness] : world.ground()->state().cells)
            worn += 1 - richness;
        constexpr double food_in_a_cell = 6. * 64 / (48 * 40);
        return worn * 300 * food_in_a_cell / static_cast<double>(world.tally().eaten);
    };
    for (const bool drought : {false, true}) {
        CAPTURE(drought);
        CHECK(meals(1, drought) == doctest::Approx(1).epsilon(1e-4));
        CHECK(meals(2, drought) == doctest::Approx(0.5).epsilon(1e-4));
        CHECK(meals(0.5f, drought) == doctest::Approx(2).epsilon(1e-4));
        CHECK(meals(0, drought) == 0);
    }
}

TEST_CASE(
    "a grazed meadow settles at the same richness for two shares of the food, and twice the share feeds "
    "twice as much (#632)") {
    auto settings = untouched(with_ground(bare(16, 0), evo::GroundMode::on));
    settings.half_extents = {16, 16};
    settings.food_per_second = 4;
    settings.rescue_below = 8;
    settings.ground.balance = 0.5f;
    settings.ground.recovery_seconds = 120;
    evo::World world(settings, 8, grazers());
    struct Settled {
        double richness{}, eaten{};
    };
    const auto settled = [&](float share) {
        auto rules = world.rules();
        rules.food_share = share;
        world.set_rules(rules);
        run(world, 300 * 60);
        const auto before = world.tally().eaten;
        constexpr int seconds = 300;
        double richness = 0;
        for (int second = 0; second < seconds; ++second) {
            run(world, 60);
            for (const float x : {-12.f, -4.f, 4.f, 12.f})
                for (const float y : {-12.f, -4.f, 4.f, 12.f})
                    richness += world.ground()->richness({x, y}) / (16. * seconds);
        }
        return Settled{richness, static_cast<double>(world.tally().eaten - before)};
    };
    const auto once = settled(1), twice = settled(2);
    CHECK(once.richness == doctest::Approx(0.5).epsilon(0.1));
    CHECK(twice.richness == doctest::Approx(once.richness).epsilon(0.1));
    CHECK(twice.eaten == doctest::Approx(2 * once.eaten).epsilon(0.1));
}

TEST_CASE("every creature in a cell treads it, a hunter as much as a grazer (#632)") {
    auto settings = untouched(with_ground(bare(6, 3), evo::GroundMode::watch));
    settings.rest_cost = 0;
    settings.ground.feet = 3;
    const auto grazer = evo::testing::steady(0, 0);
    const evo::World empty(settings, 2,
                           std::vector<evo::Founder>{{grazer, 0}, {grazer, 1, evo::Role::hunter}});
    auto world = empty;
    run(world, 60);
    const auto cells = creatures_per_cell(world);
    REQUIRE(std::ranges::any_of(cells, [](const auto &cell) { return cell.second > 1; }));
    REQUIRE(std::ranges::any_of(world.creatures(),
                                [](const auto &creature) { return creature.role == evo::Role::hunter; }));
    CHECK(world.ground()->state().cells.size() == cells.size());
    for (const auto &[cell, creatures] : cells) {
        const kinetra::Vec2 center{static_cast<float>(cell.first) * 8 + 4,
                                   static_cast<float>(cell.second) * 8 + 4};
        CHECK(world.ground()->richness(center) ==
              doctest::Approx(1 - static_cast<float>(creatures * 3 - 1) / 300).epsilon(1e-5));
    }
}

TEST_CASE("a camp gives and takes: ash and smoke of one second cancel in its cell and wear the cells around "
          "(#632)") {
    auto settings = camp_ground();
    settings.ground.ash = settings.ground.smoke = 3;
    auto world = with_camp(settings, {here, true, false, true});
    run(world, 10 * 60);
    REQUIRE(world.camps()[0].fire);
    REQUIRE(world.camps()[0].kiln->working);
    CHECK(world.ground()->richness(here) == doctest::Approx(1));
    CHECK(world.ground()->richness(there) == doctest::Approx(1 - 10 * (3 - 1) / 300.f).epsilon(0.01));
}

TEST_CASE("the smoke of a kiln wears the cell it stands in, whatever the size of a cell (#632)") {
    for (const float cell : {4.f, 8.f, 16.f, 32.f, 64.f}) {
        CAPTURE(cell);
        evo::GroundSettings settings;
        settings.cell = cell;
        for (const auto kiln : {here, kinetra::Vec2{cell / 2, cell / 2}}) {
            auto ground = fresh(settings);
            ground.smoke(kiln, evo::WorldSettings{}.smoke_reach);
            CHECK(ground.richness(kiln) < 1);
        }
    }
}

TEST_CASE("smoke wears every cell its circle covers a part of, and no other, at any size of a cell (#632)") {
    using Cells = std::vector<std::pair<int, int>>;
    const auto worn = [](float cell, kinetra::Vec2 kiln) {
        evo::GroundSettings settings;
        settings.cell = cell;
        auto ground = fresh(settings);
        ground.smoke(kiln, 8);
        Cells cells;
        for (const auto &[at, richness] : ground.state().cells) {
            CHECK(richness == doctest::Approx(1 - 1.5f / 300));
            cells.push_back(at);
        }
        return cells;
    };
    CHECK(worn(32, {16, 16}) == Cells{{0, 0}});
    CHECK(worn(32, {4, 16}) == Cells{{-1, 0}, {0, 0}});
    CHECK(worn(32, {4, 4}) == Cells{{-1, -1}, {-1, 0}, {0, -1}, {0, 0}});
    CHECK(worn(32, {6, 6}) == Cells{{-1, 0}, {0, -1}, {0, 0}});
    CHECK(worn(8, {0, 0}) == Cells{{-1, -1}, {-1, 0}, {0, -1}, {0, 0}});
}

TEST_CASE("a field on fed ground ripens faster than one on ordinary ground (#632)") {
    const Site field{here, false, true};
    auto ordinary = with_camp(camp_ground(), field), fed = with_camp(camp_ground(), field, 1.5f);
    for (auto *world : {&ordinary, &fed})
        run(*world, 10 * 60);
    CHECK(ordinary.tally().ripened == 3);
    CHECK(fed.tally().ripened == 4);
}

TEST_CASE(
    "the observatory gives the ground at a tribe's camps, and null for what a tribe has none of (#632)") {
    auto settings = camp_ground(evo::GroundMode::watch);
    const auto worn = with_camp(settings, {here}, 0.25f);
    CHECK(tribe_line(worn).find("\"camps\":0.25}") != std::string::npos);
    CHECK(tribe_line(worn).find("\"grazers\":null") == std::string::npos);
    const evo::World homeless(settings, 3, still());
    CHECK(tribe_line(homeless).find("\"grazers\":1,\"camps\":null") != std::string::npos);
    auto without = settings;
    without.founders = 0;
    without.hunters = 1;
    const evo::World hunters(without, 3,
                             std::vector<evo::Founder>{{evo::testing::steady(0, 0), 0},
                                                       {evo::testing::steady(0, 0), 0, evo::Role::hunter}});
    REQUIRE(hunters.creatures().size() == 1);
    GroundLines sink;
    constexpr std::array<std::string_view, 1> schools{"meadow"};
    evo::Observatory observatory(sink, hunters, schools);
    observatory.close(hunters);
    CHECK(std::ranges::none_of(sink.lines, [](const std::string &line) {
        return line.find("\"of\":\"tribe\"") != std::string::npos &&
               line.find("\"grazers\":null") == std::string::npos;
    }));
}

TEST_CASE("in every habitat a watched ground wears, and the world is the one without it (#632)") {
    for (const auto habitat : evo::all_habitats) {
        CAPTURE(evo::habitat_name(habitat));
        const auto [settings, founders] = peopled(habitat);
        evo::World off(settings, 8, founders),
            watched(with_ground(settings, evo::GroundMode::watch), 8, founders);
        auto rules = off.rules();
        rules.mutation_chance = 0.2f;
        off.set_rules(rules);
        watched.set_rules(rules);
        for (int stretch = 0; stretch < 6; ++stretch) {
            run(off, 5 * 60);
            run(watched, 5 * 60);
            REQUIRE(without_ground(stored(watched)) == without_ground(stored(off)));
        }
        CHECK(off.tally().eaten > 0);
        CHECK(watched.ground()->survey().worn > 0);
        CHECK(watched.ground()->state().barren == 0);
        CHECK(watched.beyond_rift().has_value() == (habitat == evo::Habitat::rift));
    }
}

TEST_CASE("in every habitat food avoids bare ground and walls, and what the ground refuses is counted "
          "(#632)") {
    for (const auto habitat : evo::all_habitats) {
        CAPTURE(evo::habitat_name(habitat));
        auto settings = untouched(with_ground(peopled(habitat).settings, evo::GroundMode::on));
        settings.food_per_second = 60;
        settings.food_limit = 5000;
        settings.ground.recovery_seconds = 1e6f;
        settings.founders = 1;
        const evo::World start(settings, 5, still());
        const auto cell_of = [](kinetra::Vec2 point) {
            return std::array{static_cast<int>(std::floor(point.x / 8)),
                              static_cast<int>(std::floor(point.y / 8))};
        };
        std::vector<std::array<int, 2>> bare_cells;
        for (const auto piece : start.food())
            if (std::ranges::find(bare_cells, cell_of(piece)) == bare_cells.end())
                bare_cells.push_back(cell_of(piece));
        REQUIRE(bare_cells.size() > 10);
        bare_cells.resize(bare_cells.size() / 2);
        auto fresh_ground = restored(stored(start), settings);
        auto half_bare = restored(with_cells(stored(start), bare_cells, 0), settings);
        const auto lying = start.food().size();
        run(fresh_ground, 20 * 60);
        run(half_bare, 20 * 60);
        CHECK(fresh_ground.ground()->state().barren == 0);
        CHECK(half_bare.ground()->state().barren > 10);
        CHECK(half_bare.food().size() < fresh_ground.food().size());
        REQUIRE(half_bare.food().size() > lying + 100);
        const auto new_food = half_bare.food().subspan(lying);
        CHECK(std::ranges::count_if(new_food, [&](kinetra::Vec2 piece) {
                  return std::ranges::find(bare_cells, cell_of(piece)) != bare_cells.end();
              }) <= 1);
        CHECK(std::ranges::none_of(half_bare.food(), [&](kinetra::Vec2 piece) {
            const auto touched = kinetra::Aabb{piece, piece}.expanded({0.24f, 0.24f});
            return std::ranges::any_of(half_bare.walls(),
                                       [&](const auto &wall) { return wall.overlaps(touched); });
        }));
    }
}

TEST_CASE("for one seed the founders start at the same spots with and without a ground, and whatever its "
          "mode (#632)") {
    for (const auto habitat : evo::all_habitats)
        for (const bool patched : {false, true}) {
            CAPTURE(evo::habitat_name(habitat));
            CAPTURE(patched);
            auto settings = peopled(habitat).settings;
            if (patched)
                settings = evo::with_patches(settings);
            settings.hunters = 3;
            const std::vector<evo::Founder> founders{{evo::testing::steady(0, 0), 0},
                                                     {evo::testing::steady(0, 0), 1},
                                                     {evo::testing::steady(0, 0), 0, evo::Role::hunter}};
            const auto started = [&](evo::GroundMode mode) {
                return evo::World(with_ground(settings, mode), 9, founders);
            };
            auto off = started(evo::GroundMode::off), watched = started(evo::GroundMode::watch),
                 on = started(evo::GroundMode::on);
            const auto spots = [](const evo::World &world) {
                std::vector<std::array<float, 2>> found;
                for (const auto &creature : world.creatures())
                    found.push_back({creature.position.x, creature.position.y});
                return found;
            };
            REQUIRE(spots(off).size() == static_cast<std::size_t>(settings.founders + settings.hunters));
            CHECK(spots(watched) == spots(off));
            CHECK(spots(on) == spots(off));
            CHECK(line_of(stored(on), "stream") == line_of(stored(watched), "stream"));
            REQUIRE(on.food().size() == watched.food().size());
            std::size_t shared = 0;
            for (std::size_t piece = 0; piece < on.food().size(); ++piece)
                shared += kinetra::distance(on.food()[piece], watched.food()[piece]) == 0 ? 1u : 0u;
            CHECK(shared > on.food().size() / 5);
            CHECK(shared < on.food().size() / 2);
        }
}

TEST_CASE("a piece from a field wears the same at every share of the food, also after the world is stored "
          "(#632)") {
    for (const auto mode : {evo::GroundMode::watch, evo::GroundMode::on}) {
        CAPTURE(evo::ground_mode_name(mode));
        auto settings = camp_ground(mode);
        settings.food_per_second = 0.01f;
        settings.ground.recovery_seconds = 1e4f;
        settings.ground.balance = 3;
        const auto beside = evo::World(settings, 3, grazers()).creatures()[0].position;
        const auto fed = [&](float share, bool again) {
            auto world = with_camp(settings, {beside, false, true}, 1, grazers());
            auto rules = world.rules();
            rules.food_share = share;
            world.set_rules(rules);
            for (int tick = 0; tick < 600 && world.food().empty(); ++tick)
                world.tick();
            REQUIRE(world.food().size() == 1);
            REQUIRE(world.tally().ripened == 1);
            CHECK(line_of(stored(world), "p").ends_with(" 2"));
            if (again)
                world = restored(stored(world), settings);
            run(world, 20 * 60);
            REQUIRE(world.tally().eaten > 2);
            CHECK(worn_ground(world) ==
                  doctest::Approx(static_cast<float>(world.tally().eaten) * world.ground()->meal(1))
                      .epsilon(0.02)
                      .scale(0));
            return world.ground()->state().cells;
        };
        const auto ordinary = fed(1, false);
        for (const float share : {0.5f, 0.1f, 0.f})
            for (const bool again : {false, true}) {
                CAPTURE(share);
                CAPTURE(again);
                CHECK(fed(share, again) == ordinary);
            }
    }
}

TEST_CASE("a store beyond the rift wears as an ordinary meal, though no food grows (#632)") {
    auto settings = untouched(with_ground(peopled(evo::Habitat::rift).settings, evo::GroundMode::watch));
    settings.food_per_second = 0.001f;
    settings.ground.recovery_seconds = 1e6f;
    evo::World world(settings, 8, peopled(evo::Habitat::rift).founders);
    auto rules = world.rules();
    rules.food_share = 0;
    world.set_rules(rules);
    for (int tick = 0; tick < 1800 && !world.beyond_rift(); ++tick)
        world.tick();
    REQUIRE(world.beyond_rift());
    CHECK(world.ground()->state().cells.empty());
    const auto pieces_beyond = [&] {
        return std::ranges::count_if(
            world.food(), [&](kinetra::Vec2 piece) { return piece.x > world.beyond_rift()->min.x; });
    };
    const auto store = pieces_beyond();
    REQUIRE(store == settings.food_at_start / 4);
    run(world, 600);
    REQUIRE(pieces_beyond() < store);
    CHECK(worn_ground(world) ==
          doctest::Approx(static_cast<float>(store - pieces_beyond()) * world.ground()->meal(1))
              .epsilon(0.01)
              .scale(0));
}

TEST_CASE("only a world with a ground stores where its food came from (#632)") {
    const auto ripened = [](evo::GroundMode mode) {
        auto world = with_camp(camp_ground(mode), {here, false, true});
        auto rules = world.rules();
        rules.food_share = 0.5f;
        world.set_rules(rules);
        run(world, 4 * 60);
        REQUIRE(world.food().size() == 1);
        return stored(world);
    };
    const auto off = ripened(evo::GroundMode::off), watched = ripened(evo::GroundMode::watch);
    CHECK(off.starts_with("evo-world 10\n"));
    CHECK(line_of(off, "p").ends_with(" 0"));
    CHECK(line_of(watched, "p").ends_with(" 2"));
    CHECK(without_ground(watched) == without_ground(off));
    const auto from = [](const std::string &text, char source) {
        auto piece = line_of(text, "p");
        const auto before = piece;
        piece.back() = source;
        return changed(text, before, piece);
    };
    CHECK_THROWS_AS(restored(from(off, '2'), {}), std::runtime_error);
    CHECK_THROWS_AS(restored(from(watched, '3'), {}), std::runtime_error);
}
