#include "evo/application.h"
#include "evo/configuration.h"
#include "evo/graduates.h"
#include "evo/ladder.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

/// A world of one line, as the launcher's ONE LINE founds it, on `seed`.
evo::World one_line(std::uint32_t seed) {
    return {evo::one_line_settings(), seed, evo::graduate_founders(evo::stored_schools())};
}

/// A session of one line, as the launcher starts it, on `seed`.
evo::Application line_session(std::uint32_t seed) {
    return {seed, evo::graduate_founders(evo::stored_schools()), evo::one_line_settings()};
}

kinetra::Camera2D window() {
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    return camera;
}

/// Runs `application` a second at a time until `done` or `seconds` of world time have passed.
template <typename Done>
void run_until(evo::Application &application, kinetra::Camera2D &camera, double seconds, Done done) {
    while (!done() && application.world().seconds() < seconds)
        application.advance(1, {}, camera);
}

} // namespace

TEST_CASE("each rung has its name and its event, and no other craft is a rung") {
    CHECK(evo::rung_name(evo::Rung::child) == "CHILD");
    CHECK(evo::rung_name(evo::Rung::field) == "FIELD");
    using evo::Craft;
    using evo::EventKind;
    CHECK(evo::rung_of({0, EventKind::camp_founded}) == evo::Rung::camp);
    CHECK(evo::rung_of({0, EventKind::fire_lit}) == evo::Rung::fire);
    CHECK(evo::rung_of({0, EventKind::built, 0, Craft::building}) == evo::Rung::hut);
    CHECK(evo::rung_of({0, EventKind::built, 0, Craft::farming}) == evo::Rung::field);
    // A cart, a kiln, an engine or a mine is never HUT (#1007).
    for (const auto craft : {Craft::wheel, Craft::smelting, Craft::engine, Craft::mining, Craft::fire})
        CHECK_FALSE(evo::rung_of({0, EventKind::built, 0, craft}));
    for (const auto kind : {EventKind::craft_found, EventKind::fire_out, EventKind::camp_left})
        CHECK_FALSE(evo::rung_of({0, kind, 0, Craft::building}));
}

TEST_CASE("each built craft is told by its own words, a cart as a cart") {
    CHECK(evo::built_words(evo::Craft::building).thing == "hut");
    CHECK(evo::built_words(evo::Craft::wheel).thing == "cart");
    CHECK(evo::built_words(evo::Craft::engine).article == "an");
    for (const auto craft : evo::ladder)
        if (craft != evo::Craft::building)
            CHECK(evo::built_words(craft).thing != "hut");
}

TEST_CASE("a line's ladder marks each rung at the tick of its first sign, as pace.py reads it") {
    auto world = one_line(1);
    evo::Ladder ladder;
    CHECK(ladder.next() == evo::Rung::child);
    // Kept apart from the ladder: the first birth's tick, and each rung's first event.
    std::optional<std::uint64_t> first_birth;
    std::array<std::optional<std::uint64_t>, evo::rung_count> first{};
    const auto ticks = static_cast<std::uint64_t>(120 / world.settings().tick_seconds);
    while (world.ticks() < ticks) {
        world.tick();
        ladder.observe(world);
        if (!first_birth && world.tally().births > 0)
            first_birth = world.ticks();
    }
    for (const auto &event : world.chronicle())
        if (const auto rung = evo::rung_of(event); rung && !first[static_cast<std::size_t>(*rung)])
            first[static_cast<std::size_t>(*rung)] = event.tick;
    first[static_cast<std::size_t>(evo::Rung::child)] = first_birth;
    // Seed 1 reaches CHILD, CAMP and FIRE within two minutes (findings.md, the sparse meadow).
    for (const auto rung : {evo::Rung::child, evo::Rung::camp, evo::Rung::fire})
        CHECK(ladder.reached(rung).has_value());
    std::uint32_t generation = 0;
    for (const auto rung : evo::all_rungs) {
        const auto &reached = ladder.reached(rung);
        CHECK(reached.has_value() == first[static_cast<std::size_t>(rung)].has_value());
        if (!reached)
            continue;
        CHECK(reached->tick == *first[static_cast<std::size_t>(rung)]);
        // The first child is generation 1; the front never goes back.
        if (rung == evo::Rung::child)
            CHECK(reached->generation == 1);
        CHECK(reached->generation >= generation);
        generation = reached->generation;
    }
    if (ladder.next())
        CHECK_FALSE(ladder.reached(*ladder.next()));
}

TEST_CASE("a ladder keeps a rung once reached, and starts over with a world that starts over") {
    auto world = one_line(2);
    const auto began = world;
    evo::Ladder ladder;
    while (!ladder.reached(evo::Rung::child)) {
        world.tick();
        ladder.observe(world);
    }
    const auto child = *ladder.reached(evo::Rung::child);
    for (int tick = 0; tick < 60; ++tick) {
        world.tick();
        ladder.observe(world);
    }
    CHECK(ladder.reached(evo::Rung::child) == child);
    world = began;
    world.tick();
    ladder.observe(world);
    CHECK_FALSE(ladder.reached(evo::Rung::child));
    CHECK(ladder.next() == evo::Rung::child);
}

TEST_CASE("a settling meadow of one founder without rescue or hunters is ONE LINE") {
    auto settings = evo::one_line_settings();
    CHECK(evo::configuration_of(settings) == evo::Configuration::one_line);
    CHECK(evo::configuration_label(evo::Configuration::one_line) == "ONE LINE");
    CHECK(settings.founders == 1);
    CHECK(settings.rescue_below == 0);
    CHECK(settings.food_at_start == evo::one_line_food_at_start);
    // Night and day (#1048): hunters come only by night, none of the world's own.
    CHECK(settings.night.on);
    CHECK(settings.night.shelter);
    CHECK(settings.hunters == 0);
    CHECK(settings.hunter_rescue_below == 0);
    CHECK_NOTHROW(evo::validate(settings));
    auto rescued = settings;
    rescued.rescue_below = 6;
    CHECK(evo::configuration_of(rescued) == evo::Configuration::settlers);
    auto two = settings;
    two.founders = 2;
    CHECK(evo::configuration_of(two) == evo::Configuration::settlers);
    auto hunted = settings;
    hunted.hunters = 2;
    CHECK(evo::configuration_of(hunted) == evo::Configuration::meadow_with_camps);
    auto unsettled = settings;
    unsettled.settling = false;
    CHECK(evo::configuration_of(unsettled) == evo::Configuration::meadow);
}

TEST_CASE("one line follows its founder by the seed's name from the first frame, zoomed in, without "
          "inspecting it") {
    auto application = line_session(1);
    auto camera = window();
    REQUIRE(application.one_line());
    const auto founder = application.world().creatures().front().id;
    application.advance(0, {}, camera);
    REQUIRE(application.selected());
    CHECK(application.selected()->id == founder);
    // Seed 1 names its founder YARA (evo::line_name()).
    CHECK(application.selected_name() == "YARA");
    CHECK(application.line_name() == "YARA");
    CHECK(application.following_line());
    CHECK(application.camera_locked());
    CHECK(camera.pixels_per_unit == doctest::Approx(evo::Application::line_zoom));
    CHECK(application.ladder().next() == evo::Rung::child);
}

TEST_CASE("the founder's first child is named BO in the tick it is born, the tick of CHILD") {
    auto application = line_session(1);
    auto camera = window();
    run_until(application, camera, 60, [&] { return application.first_child().has_value(); });
    REQUIRE(application.first_child());
    const auto &child = *application.first_child();
    CHECK(application.name_of(child.id) == "BO");
    REQUIRE(application.ladder().reached(evo::Rung::child));
    CHECK(application.ladder().reached(evo::Rung::child)->tick == child.tick);
    // The camera stays with the founder.
    CHECK(application.selected_name() == "YARA");
}

TEST_CASE("when the followed creature dies, the camera follows the oldest living grazer, named") {
    auto application = line_session(1);
    auto camera = window();
    application.advance(0, {}, camera);
    const auto founder = application.selected()->id;
    const auto alive = [&](std::uint32_t id) {
        return std::ranges::any_of(application.world().creatures(),
                                   [id](const evo::Creature &creature) { return creature.id == id; });
    };
    // The founder dies of age within the first two minutes on seed 1.
    run_until(application, camera, 300, [&] { return !alive(founder); });
    REQUIRE_FALSE(alive(founder));
    const auto *followed = application.selected();
    REQUIRE(followed);
    CHECK(application.following_line());
    CHECK(application.camera_locked());
    for (const auto &creature : application.world().creatures())
        if (creature.role == evo::Role::grazer)
            CHECK(creature.age <= followed->age);
    const auto name = application.selected_name();
    CHECK((name == "BO" || name == "TOLA"));
}

TEST_CASE("a click hands a line's camera to the user, and no hand-over follows") {
    auto application = line_session(1);
    auto camera = window();
    run_until(application, camera, 60, [&] { return application.first_child().has_value(); });
    REQUIRE(application.first_child());
    const auto *child = [&]() -> const evo::Creature * {
        for (const auto &creature : application.world().creatures())
            if (creature.id == application.first_child()->id)
                return &creature;
        return nullptr;
    }();
    REQUIRE(child);
    evo::Commands click;
    click.select = child->position;
    application.advance(0, click, camera);
    REQUIRE(application.selected());
    CHECK(application.selected_name() == "BO");
    CHECK_FALSE(application.following_line());
    // A pan ends the lock; the selection stays, and nobody takes over when it ends.
    evo::Commands pan;
    pan.pan = {1, 0};
    application.advance(0.1, pan, camera);
    CHECK_FALSE(application.camera_locked());
    CHECK_FALSE(application.following_line());
}

TEST_CASE("only a world of one line is followed by itself or keeps a ladder") {
    auto settings = evo::one_line_settings();
    settings.rescue_below = 6;
    evo::Application application(1, evo::graduate_founders(evo::stored_schools()), settings);
    auto camera = window();
    application.advance(0, {}, camera);
    application.advance(5, {}, camera);
    CHECK_FALSE(application.one_line());
    CHECK_FALSE(application.selected());
    CHECK_FALSE(application.following_line());
    CHECK_FALSE(application.ladder().reached(evo::Rung::child));
}

TEST_CASE("a restart takes the line up again from its founder, named by the new seed") {
    auto application = line_session(3);
    auto camera = window();
    run_until(application, camera, 30, [&] { return application.first_child().has_value(); });
    REQUIRE(application.first_child());
    application.restart();
    CHECK_FALSE(application.first_child());
    CHECK_FALSE(application.ladder().reached(evo::Rung::child));
    // A restart founds the next seed's world, whose founder has that seed's name: seed 3's
    // founder was LENA, seed 4's is YARA.
    CHECK(application.seed() == 4);
    application.advance(0, {}, camera);
    CHECK(application.selected_name() == "YARA");
    CHECK(application.line_name() == "YARA");
    CHECK(application.following_line());
}

TEST_CASE(
    "the seed names the founder: the same name for a seed on every platform, and seeds differ (#1050)") {
    // Fixed names for fixed seeds: the generator (std::mt19937) and kinetra::uniform_index are
    // the same on every platform, so Linux, Windows and the web build give these.
    CHECK(evo::line_name(1) == "YARA");
    CHECK(evo::line_name(2) == "DARA");
    CHECK(evo::line_name(3) == "LENA");
    CHECK(evo::line_name(7) == "VERA");
    CHECK(evo::line_name(20) == "ADA");
    CHECK(evo::line_name(42) == evo::line_name(42));
    std::set<std::string_view> seen;
    for (std::uint32_t seed = 1; seed <= 20; ++seed)
        seen.insert(evo::line_name(seed));
    CHECK(seen.size() >= 15);
}

TEST_CASE("the names of a line are short capitals, apart from one another, BO and the hand-over names") {
    std::set<std::string_view> names(evo::line_names.begin(), evo::line_names.end());
    CHECK(names.size() == evo::line_names.size());
    for (const auto name : evo::line_names) {
        CHECK(name.size() >= 2);
        CHECK(name.size() <= 5);
        CHECK(std::ranges::all_of(name, [](char letter) { return letter >= 'A' && letter <= 'Z'; }));
    }
    for (const auto taken : {"BO", "TOLA", "KAI", "MIRA", "ODE", "SAGE", "IVO", "LUMA", "REN"})
        CHECK_FALSE(names.contains(taken));
    CHECK(evo::written_name("YARA") == "Yara");
}

TEST_CASE("every name of the list is given by some seed, and the ends of the seed range give one") {
    // A draw that leaves out a name of the list (one too few, an off-by-one) would leave it to
    // no seed: over 4800 seeds, 100 for each name on average, each of the 48 appears.
    std::set<std::string_view> seen;
    for (std::uint32_t seed = 0; seed < 4800; ++seed)
        seen.insert(evo::line_name(seed));
    CHECK(seen.size() == evo::line_names.size());
    // The seed wraps with the name's offset: the last seed names a founder from the list too.
    for (const auto seed : {std::uint32_t{0}, UINT32_MAX})
        CHECK(std::ranges::find(evo::line_names, evo::line_name(seed)) != evo::line_names.end());
}

TEST_CASE("a restart forgets the founder's name until the line is taken up again") {
    auto application = line_session(1);
    auto camera = window();
    CHECK(application.line_name().empty());
    application.advance(0, {}, camera);
    REQUIRE(application.line_name() == evo::line_name(1));
    application.restart();
    // The next world has no founder named yet: the old seed's name does not show for a frame.
    CHECK(application.line_name().empty());
    application.advance(0, {}, camera);
    CHECK(application.line_name() == evo::line_name(2));
    application.restart();
    application.advance(0, {}, camera);
    CHECK(application.seed() == 3);
    CHECK(application.line_name() == evo::line_name(3));
    CHECK(application.selected_name() == evo::line_name(3));
}

TEST_CASE("a restart of a standing world of one line keeps its seed and its founder's name") {
    evo::Application application(one_line(5));
    auto camera = window();
    application.advance(0, {}, camera);
    REQUIRE(application.line_name() == evo::line_name(5));
    application.advance(5, {}, camera);
    application.restart();
    application.advance(0, {}, camera);
    CHECK(application.seed() == 5);
    CHECK(application.line_name() == evo::line_name(5));
    CHECK(application.selected_name() == evo::line_name(5));
}

TEST_CASE("a world not of one line names no founder") {
    evo::Application application(1, evo::graduate_founders(evo::stored_schools()), evo::WorldSettings{});
    auto camera = window();
    application.advance(0, {}, camera);
    application.advance(5, {}, camera);
    CHECK(application.line_name().empty());
    CHECK(application.selected_name().empty());
}

TEST_CASE("drawing the founder's name leaves the world's run as it was") {
    auto application = line_session(1);
    auto camera = window();
    auto world = one_line(1);
    application.advance(0, {}, camera);
    REQUIRE(application.line_name() == "YARA");
    while (application.world().ticks() < 600)
        application.advance(1, {}, camera);
    while (world.ticks() < application.world().ticks())
        world.tick();
    // The same creatures in the same places: the name's draw took nothing from the world's streams.
    const auto &drawn = application.world().creatures();
    REQUIRE(drawn.size() == world.creatures().size());
    for (std::size_t index = 0; index < drawn.size(); ++index) {
        CHECK(drawn[index].id == world.creatures()[index].id);
        CHECK(drawn[index].position.x == world.creatures()[index].position.x);
        CHECK(drawn[index].position.y == world.creatures()[index].position.y);
        CHECK(drawn[index].energy == world.creatures()[index].energy);
    }
}

// The tester's cases (#1034): what the issue and the contract promise, from outside the code.

namespace {

bool lives(const evo::Application &application, std::uint32_t id) {
    return std::ranges::any_of(application.world().creatures(),
                               [id](const evo::Creature &creature) { return creature.id == id; });
}

/// A rung's time as the chips and pace.py show it: whole seconds.
long seconds_of(const evo::Application &application, evo::Rung rung) {
    const auto &reached = application.ladder().reached(rung);
    REQUIRE(reached);
    return std::lround(static_cast<double>(reached->tick) *
                       static_cast<double>(application.world().settings().tick_seconds));
}

/// Takes up a session of one line on `seed` and returns its founder's id.
std::uint32_t take_up(evo::Application &application, kinetra::Camera2D &camera) {
    application.advance(0, {}, camera);
    REQUIRE(application.selected());
    REQUIRE(application.following_line());
    return application.selected()->id;
}

/// Runs until the founder `ada` dies, at most ten minutes, and requires that she did.
void run_until_dead(evo::Application &application, kinetra::Camera2D &camera, std::uint32_t ada) {
    run_until(application, camera, 600, [&] { return !lives(application, ada); });
    REQUIRE_FALSE(lives(application, ada));
}

/// Whether any creature of the world carries a name from the hand-over list's start.
bool handed_over(const evo::Application &application) {
    return std::ranges::any_of(application.world().creatures(), [&](const evo::Creature &creature) {
        return application.name_of(creature.id) == "TOLA";
    });
}

} // namespace

TEST_CASE("the window's line climbs at the times and generations the measurement gives for seed 1") {
    // findings.md, night and day for one line (#1048): seed 1 of `--graduates --settle
    // --one-founder`, with its night, reaches CHILD at 5 s (gen 1), CAMP 28 s (gen 2), FIRE 87 s
    // (gen 5) and HUT 167 s (gen 7) before the first night, as without it, and FIELD at 311 s
    // (gen 13) after it (298 s without). The window gives the measurement's times.
    auto application = line_session(1);
    auto camera = window();
    run_until(application, camera, 330, [&] { return !application.ladder().next(); });
    constexpr std::array<std::pair<long, std::uint32_t>, evo::rung_count> measured{
        {{5, 1}, {28, 2}, {87, 5}, {167, 7}, {311, 13}}};
    for (const auto rung : evo::all_rungs) {
        CAPTURE(evo::rung_name(rung));
        const auto [seconds, generation] = measured[static_cast<std::size_t>(rung)];
        CHECK(seconds_of(application, rung) == seconds);
        CHECK(application.ladder().reached(rung)->generation == generation);
    }
}

TEST_CASE("a creature the user clicked is not handed over when it dies") {
    auto application = line_session(1);
    auto camera = window();
    const auto ada = take_up(application, camera);
    evo::Commands click;
    click.select = application.selected()->position;
    application.advance(0, click, camera);
    REQUIRE(application.selected());
    REQUIRE(application.selected()->id == ada);
    CHECK_FALSE(application.following_line());
    run_until_dead(application, camera, ada);
    CHECK_FALSE(application.selected());
    CHECK_FALSE(application.following_line());
    CHECK_FALSE(handed_over(application));
}

TEST_CASE("the lock button hands a line's camera to the user, and no hand-over follows") {
    auto application = line_session(1);
    auto camera = window();
    const auto ada = take_up(application, camera);
    evo::Commands lock;
    lock.toggle_camera_lock = true;
    application.advance(0, lock, camera);
    CHECK_FALSE(application.camera_locked());
    CHECK_FALSE(application.following_line());
    REQUIRE(application.selected());
    CHECK(application.selected()->id == ada);
    run_until_dead(application, camera, ada);
    CHECK_FALSE(application.selected());
    CHECK_FALSE(handed_over(application));
}

TEST_CASE("a pan hands a followed line's camera to the user, and no hand-over follows") {
    auto application = line_session(1);
    auto camera = window();
    const auto ada = take_up(application, camera);
    evo::Commands pan;
    pan.pan = {1, 0};
    application.advance(0.1, pan, camera);
    CHECK_FALSE(application.camera_locked());
    CHECK_FALSE(application.following_line());
    run_until_dead(application, camera, ada);
    CHECK_FALSE(application.selected());
    CHECK_FALSE(handed_over(application));
}

TEST_CASE("hand-overs follow living grazers and name the unnamed from the list, TOLA first") {
    auto application = line_session(1);
    auto camera = window();
    take_up(application, camera);
    std::vector<std::uint32_t> followed;
    std::vector<std::string> given;
    while (application.world().seconds() < 600 && given.size() < 2) {
        application.advance(1, {}, camera);
        if (!application.following_line())
            break;
        const auto *creature = application.selected();
        REQUIRE(creature);
        CHECK(creature->role == evo::Role::grazer);
        CHECK(application.camera_locked());
        if (followed.empty() || followed.back() != creature->id) {
            followed.push_back(creature->id);
            const auto name = std::string(application.selected_name());
            CHECK_FALSE(name.empty());
            if (name != "YARA" && name != "BO")
                given.push_back(name);
        }
    }
    // Seed 1's line lives past two hand-overs to creatures without a name.
    REQUIRE(given.size() == 2);
    CHECK(given[0] == "TOLA");
    CHECK(given[1] == "KAI");
}
