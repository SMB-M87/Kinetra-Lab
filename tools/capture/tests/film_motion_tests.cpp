#include "capture/scenes/film_takes.h"
#include "capture/stage.h"
#include "evo/hand.h"
#include "evo/inspection.h"
#include "evo/presentation/brain_graph.h"
#include "kinetra_lab/testing/temporary_path.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/simulation/math.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace {
struct Take {
    std::filesystem::path output = kinetra_lab::testing::unique_temporary_path("capture-film-take");
    kinetra::Runtime runtime{"Film take check", 64, 36};
    capture::Stage stage{runtime, output, "scene"};

    explicit Take(const capture::Scene &scene) { scene.script(stage); }
    ~Take() {
        std::error_code ignored;
        std::filesystem::remove_all(output, ignored);
    }
    Take(const Take &) = delete;
    Take &operator=(const Take &) = delete;

    std::string file(const std::string &name) const {
        std::ifstream in(output / "scene" / name, std::ios::binary);
        return {std::istreambuf_iterator<char>(in), {}};
    }
    std::string picture(int number) const { return file(picture_name(number)); }
    int pictures() const {
        int count = 0;
        while (std::filesystem::exists(output / "scene" / picture_name(count + 1)))
            ++count;
        return count;
    }
    static std::string picture_name(int number) {
        std::array<char, 32> name{};
        std::snprintf(name.data(), name.size(), "frame-%04d.png", number);
        return name.data();
    }
};
}

TEST_CASE("the film's takes run to their end and move, but for the launcher left alone, and the quick ones "
          "are the same again (#644)") {
    struct Length {
        std::string_view scene;
        int pictures;
        bool filmed_again, stands_still = false;
    };
    const std::array lengths{Length{"film-dive-clip", capture::Dive::pictures, false},
                             Length{"film-wrong-guess-clip", 240, true},
                             Length{"film-chase-clip", capture::Chase::pictures, true},
                             Length{"film-closed-machine-clip", capture::ClosedMachine::pictures, true},
                             Length{"film-hand-clip", capture::Hand::pictures, false},
                             Length{"film-left-alone-clip", capture::LeftAlone::pictures, true, true}};
    const auto scenes = capture::film_takes();
    REQUIRE(scenes.size() == lengths.size());
    for (std::size_t at = 0; at < scenes.size(); ++at) {
        CAPTURE(scenes[at].name);
        CHECK(scenes[at].name == lengths[at].scene);
        const auto shown = [&] {
            const Take film(scenes[at]);
            CHECK(std::stoi(film.file("framerate")) == 30);
            CHECK(film.pictures() == lengths[at].pictures);
            return std::array{film.picture(1), film.picture(film.pictures() / 2),
                              film.picture(film.pictures()), film.file("places.txt")};
        };
        const auto first = shown();
        CHECK((first.front() == first[2]) == lengths[at].stands_still);
        if (lengths[at].filmed_again)
            CHECK(shown() == first);
    }
}

TEST_CASE("the film's glimpse of each world runs to its end and moves (#644)") {
    constexpr int a_glimpse = 22, a_look = capture::LeftAlone::pictures;
    for (const auto &scene : capture::film_worlds()) {
        CAPTURE(scene.name);
        const Take film(scene);
        CHECK(film.pictures() == (scene.name.starts_with("film-world-") ? a_glimpse : a_look));
        CHECK(film.picture(1) != film.picture(film.pictures()));
    }
}

TEST_CASE("the place the film's words follow is where the slowed player is drawn, picture after picture "
          "(#644)") {
    kinetra::Runtime runtime{"Film chase check", 960, 540};
    runtime.reader().read_back(true);
    capture::Chase chase;
    const auto drawn = [&] {
        const auto &frame = runtime.reader().frame();
        kinetra::Vec2 sum{};
        int count = 0;
        for (int y = 0; y < frame.height; ++y)
            for (int x = 0; x < frame.width; ++x)
                if (const auto pixel = frame.pixel(x, y);
                    pixel[2] > 150 && pixel[1] < 60 && 2 * pixel[0] < pixel[2] + 40) {
                    sum += kinetra::Vec2{float(x), float(y)};
                    ++count;
                }
        REQUIRE(count > 100);
        return sum / float(count);
    };
    std::vector<kinetra::Vec2> apart;
    for (int picture = 0; picture < 12; ++picture) {
        for (int step = 0; step < capture::Stage::film_steps_per_frame; ++step)
            chase.step(capture::Chase::slowest);
        const auto place = chase.draw(runtime, capture::Chase::round_the_player);
        apart.push_back(drawn() - place);
        CAPTURE(picture);
        CHECK(kinetra::distance(apart.back(), apart.front()) < 0.6f);
    }
}

TEST_CASE(
    "the film dives from a whole land at night into the working brain of one creature that lives there, "
    "in one move (#644)") {
    using capture::Dive;
    capture::Land land(Dive::lead_seconds, Dive::larger);
    land.dive_into(Dive::creature);
    const auto &world = land.world();
    CHECK(world.night());
    CHECK(std::ranges::count_if(world.camps(), [](const auto &camp) { return camp.fire; }) >= 5);
    const auto wide = land.on_the_way_in(Dive::whole_land, 0);
    const kinetra::SceneCamera whole{land.camera(wide), wide.view};
    const kinetra::Vec2 out_of_sight =
        (whole.camera().viewport - kinetra::Vec2{1920, 1080} / Dive::larger) / 2;
    for (const auto &camp : world.camps()) {
        const auto seen = whole.screen(kinetra::at_height(camp.center, 0));
        REQUIRE(seen);
        CHECK(seen->x > out_of_sight.x);
        CHECK(seen->x < whole.camera().viewport.x - out_of_sight.x);
        CHECK(seen->y > out_of_sight.y);
        CHECK(seen->y < whole.camera().viewport.y - out_of_sight.y);
    }
    float nearer = 0;
    for (int part = 0; part <= 20; ++part) {
        const auto camera = land.camera(land.on_the_way_in(Dive::whole_land, float(part) / 20));
        CHECK(camera.pixels_per_unit > nearer);
        nearer = camera.pixels_per_unit;
    }
    CHECK(nearer > 140);
    CHECK(land.creature().id == Dive::creature);
    const auto brain = evo::brain_now(land.creature());
    std::ptrdiff_t working = 0;
    const auto count = [&](const auto &values) { working += std::ranges::count_if(values, evo::at_work); };
    count(brain.inputs);
    count(brain.hidden);
    count(brain.outputs);
    CHECK(working >= 5);
}

TEST_CASE("the film's hand takes the creature of its opening from its fire, sets it down across the river "
          "and floods its camp, with a player's clicks (#644)") {
    using capture::Hand;
    struct Span {
        int from, until;
        bool holds(int picture) const { return picture >= from && picture <= until; }
    };
    constexpr Span says_hungry{63, 90}, says_others_call{109, 148}, says_home{237, 265};
    Hand hand;
    auto &land = hand.land();
    const auto &world = land.world();
    const auto &reach = world.settings();
    const auto home = [&]() -> const evo::Camp & {
        return *std::ranges::min_element(world.camps(), {}, [](const evo::Camp &camp) {
            return kinetra::distance(camp.center, Hand::beside_the_fire);
        });
    };
    const auto away = [&] { return kinetra::distance(land.creature().position, home().center); };
    const auto to_play = evo::tools_for(evo::HandTarget::creature, false),
               in_the_lab = evo::tools_for(evo::HandTarget::creature, true);
    CHECK(std::ranges::count(to_play, evo::HandTool::move) == 0);
    CHECK(std::ranges::count(in_the_lab, evo::HandTool::move) == 1);
    CHECK(land.application().lab());

    float hunger = 0;
    std::set<std::uint32_t> heard;
    bool heads_home = false;
    kinetra::Vec2 taken_from;
    for (int picture = 0; picture < Hand::pictures; ++picture) {
        CAPTURE(picture);
        if (picture == Hand::puts_it_down)
            taken_from = land.creature().position;
        if (picture == Hand::floods) {
            CHECK(home().fire);
            CHECK(home().burn_left > 1);
        }
        hand.play(picture);
        const auto &creature = land.creature();
        const auto brain = evo::brain_now(creature);
        REQUIRE(creature.id == capture::Dive::creature);
        REQUIRE(world.night());
        CHECK(world.tally().moved == (picture >= Hand::puts_it_down));
        CHECK(world.tally().floods == (picture >= Hand::floods));
        CHECK(home().fire == (picture < Hand::floods));
        if (picture <= says_others_call.until)
            CHECK(land.brain_input(Hand::hear));
        if (says_hungry.holds(picture)) {
            CHECK(evo::at_work(brain.inputs[Hand::hunger]));
            CHECK(brain.inputs[Hand::hunger] >= hunger);
            hunger = brain.inputs[Hand::hunger];
        }
        if (says_others_call.holds(picture)) {
            CHECK(evo::at_work(brain.inputs[Hand::hear]));
            REQUIRE(creature.heard_from);
            const auto caller =
                std::ranges::find(world.creatures(), *creature.heard_from, &evo::Creature::id);
            if (caller != world.creatures().end() && caller->role == evo::Role::grazer)
                heard.insert(caller->id);
        }
        if (says_home.holds(picture))
            for (const auto &camp : world.camps())
                CHECK(kinetra::distance(creature.position, camp.center) >= away());
        if (picture < Hand::takes_it)
            heads_home = heads_home || world.attractor_of(creature) == home().center;
        if (picture == Hand::puts_it_down) {
            REQUIRE(world.river());
            CHECK(kinetra::distance(taken_from, home().center) < reach.camp_radius);
            CHECK(taken_from.x < world.river()->near_x);
            CHECK(creature.position.x > world.river()->far_x);
            CHECK(kinetra::distance(creature.position, taken_from) > 12);
        }
        if (picture >= Hand::floods)
            CHECK(world.flooded(home().center));
    }
    CHECK(heard.size() >= 2);
    CHECK(heads_home);
    CHECK(land.creature().position.x < world.river()->near_x);
    CHECK(world.tally().scattered == 0);
}

TEST_CASE("the film's last Reversi moves turn a row of seven, and half of its hall's hundred robots drive at "
          "once (#644)") {
    capture::Guess late(55);
    std::size_t longest = 0;
    for (int step = 0; step < capture::Stage::steps_per_second; ++step) {
        late.step();
        longest = std::max(longest, std::size_t(std::popcount(late.table().newest_turn().flipped)));
    }
    CHECK(longest >= 7);

    capture::Hall hall(capture::Hall::busy_at);
    std::vector<kinetra::Vec2> before;
    for (const auto &mover : hall.simulation().fleet().movers)
        before.push_back(mover.body.position);
    CHECK(before.size() > 100);
    for (int step = 0; step < capture::Stage::steps_per_second; ++step)
        hall.step();
    int moved = 0;
    for (std::size_t mover = 0; mover < before.size(); ++mover)
        moved += kinetra::distance(before[mover], hall.simulation().fleet().movers[mover].body.position) > 30;
    CHECK(moved >= 50);
}

TEST_CASE("while nobody plays, a child is born beside the fire and a robot leaves its machine with the work "
          "done, in the pictures the film shows (#644)") {
    using capture::Birth;
    using capture::Hall;
    using capture::Stage;
    constexpr int shown = capture::LeftAlone::pictures * Stage::film_steps_per_frame;
    capture::Land land(Birth::lead_seconds);
    std::set<std::uint32_t> alive;
    for (const auto &creature : land.world().creatures())
        alive.insert(creature.id);
    int born_in = -1;
    for (int step = 0; step < shown && born_in < 0; ++step) {
        land.step();
        for (const auto &creature : land.world().creatures())
            if (!alive.contains(creature.id) &&
                kinetra::distance(creature.position, Birth::beside_the_fire.middle) < 1) {
                born_in = step / Stage::film_steps_per_frame;
                CHECK(alive.contains(creature.parent));
            }
    }
    CHECK(born_in == Birth::born_in);

    Hall hall(Hall::one_is_served_at);
    const auto served = [&]() -> const i4sim::Producer & {
        const auto &producers = hall.simulation().production().producers();
        return *std::ranges::min_element(producers, {}, [](const i4sim::Producer &producer) {
            return kinetra::distance(producer.definition.position, Hall::one_machine.middle);
        });
    };
    REQUIRE(served().product);
    int done_in = -1;
    for (int step = 0; step < shown && done_in < 0; ++step) {
        hall.step();
        if (!served().product)
            done_in = step / Stage::film_steps_per_frame;
    }
    CHECK(done_in == Hall::done_in);
}
