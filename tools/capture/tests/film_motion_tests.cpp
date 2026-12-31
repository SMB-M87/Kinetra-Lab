#include "capture/scenes/film_takes.h"
#include "capture/stage.h"
#include "evo/hand.h"
#include "evo/inspection.h"
#include "evo/presentation/brain_graph.h"
#include "evo/presentation/brain_in_place.h"
#include "evo/presentation/session.h"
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
#include <limits>
#include <map>
#include <optional>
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
    capture::Land land = Dive::begun();
    const auto &world = land.world();
    CHECK(world.night());
    CHECK(std::ranges::count_if(world.camps(), [](const auto &camp) { return camp.fire; }) >= 5);
    const auto wide = Dive::seen_in(land, 0);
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
        const auto camera = land.camera(Dive::seen_in(land, float(part) / 20));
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

TEST_CASE("the film's dive goes one way at one smooth pace, while the creature it lands on comes to rest in "
          "the middle of the picture (#644)") {
    using capture::Dive;
    using kinetra::Vec2;
    constexpr int creature_is_large = 60, lands = 130, last_second_and_a_bit = 118, last_pictures = 146;
    constexpr float one_way = 2;
    capture::Land land = Dive::begun();
    std::optional<Vec2> middle, pace, disc;
    float most_left = std::numeric_limits<float>::infinity(), highest = most_left;
    for (int picture = 0; picture < Dive::pictures; ++picture) {
        CAPTURE(picture);
        for (int step = 0; step < capture::Stage::film_steps_per_frame; ++step)
            land.step(Dive::speed(picture));
        const auto seen = Dive::seen_in(land, Dive::share(picture));
        land.look(seen, Dive::larger);
        const Vec2 brain = land.in_the_picture(
            land.shown_at(), evo::creature_rise(land.creature(), land.world().settings()).body.top());
        CHECK(brain.x < most_left + one_way);
        CHECK(brain.y < highest + one_way);
        most_left = std::min(most_left, brain.x);
        highest = std::min(highest, brain.y);
        if (disc && picture >= last_second_and_a_bit)
            CHECK(kinetra::distance(brain, *disc) < (picture < last_pictures ? 4 : 1));
        disc = brain;
        const float pixels = land.camera(seen).pixels_per_unit * Dive::larger;
        const float beside = kinetra::distance(land.shown_at(), Dive::lands_on) * pixels;
        if (picture >= creature_is_large)
            CHECK(beside < (picture < lands ? 300 : 130));
        if (middle) {
            const Vec2 now = (seen.middle - *middle) * pixels;
            CHECK(now.x > -0.5f);
            if (pace)
                CHECK(kinetra::distance(now, *pace) < 1);
            pace = now;
        }
        middle = seen.middle;
    }
}

TEST_CASE("the ground beside the film's fires keeps one brightness by night, as the game's calm mode has it "
          "(#644)") {
    constexpr std::array<int, 3> lit{87, 43, 13};
    kinetra::Runtime runtime{"Film fire check", 960, 540};
    runtime.reader().read_back(true);
    capture::Land land(250);
    REQUIRE(land.world().night());
    const auto &camps = land.world().camps();
    const auto fire = std::ranges::find_if(camps, [](const auto &camp) { return bool(camp.fire); });
    REQUIRE(fire != camps.end());
    const auto beside_the_fire = [&] {
        land.draw(runtime, {capture::Land::view, fire->center, 13});
        const auto &frame = runtime.reader().frame();
        int count = 0;
        for (int y = 0; y < frame.height; ++y)
            for (int x = 0; x < frame.width; ++x) {
                const auto pixel = frame.pixel(x, y);
                count += pixel[0] == lit[0] && pixel[1] == lit[1] && pixel[2] == lit[2];
            }
        return count;
    };
    const int first = beside_the_fire();
    CHECK(first > 1000);
    for (int picture = 0; picture < 12; ++picture) {
        for (int step = 0; step < capture::Stage::film_steps_per_frame; ++step)
            land.step();
        CAPTURE(picture);
        CHECK(beside_the_fire() > first * 3 / 4);
    }
}

TEST_CASE("the film's hand takes the creature of its opening from its fire, sets it down across the river, "
          "floods its camp and gives it food that it eats, with a player's clicks (#644)") {
    using capture::Hand;
    using kinetra::Vec2;
    struct Span {
        int from, until;
        bool holds(int picture) const { return picture >= from && picture <= until; }
    };
    constexpr Span says_hungry{44, 71}, says_others_call{107, 144}, says_home{161, 188}, says_relax{480, 517},
        says_oops{384, 399};
    constexpr int caller_in_sight = 109;
    constexpr float rounding = 0.01f, half_a_menu = 250, lying_down = 1.6f;
    Hand hand;
    auto &land = hand.land();
    const auto &world = land.world();
    const auto home = [&]() -> const evo::Camp & {
        return *std::ranges::min_element(world.camps(), {}, [](const evo::Camp &camp) {
            return kinetra::distance(camp.center, Hand::beside_the_fire);
        });
    };
    const auto away = [&] { return kinetra::distance(land.creature().position, home().center); };
    const auto shown = [&](Vec2 place) {
        const Vec2 at = land.in_the_picture(place);
        return at.x > 0 && at.x < 1920 && at.y > 0 && at.y < 1080;
    };
    const auto pixels = [&](Vec2 middle, float units) {
        return land.in_the_picture({middle.x + units / 2, middle.y}).x -
               land.in_the_picture({middle.x - units / 2, middle.y}).x;
    };
    const auto clear_of_the_picture = [&](const evo::Creature &body) {
        const Vec2 at = land.in_the_picture(body.position);
        const float reach = pixels(body.position, evo::body_radius(body, world.settings())) * lying_down;
        return at.x < -reach || at.x > 1920 + reach || at.y < -reach || at.y > 1080 + reach;
    };
    const auto to_play = evo::tools_for(evo::HandTarget::creature, false),
               in_the_lab = evo::tools_for(evo::HandTarget::creature, true);
    CHECK(std::ranges::count(to_play, evo::HandTool::move) == 0);
    CHECK(std::ranges::count(in_the_lab, evo::HandTool::move) == 1);
    CHECK(land.application().lab());

    float hunger = 0, nearness = 0;
    int words_that_switch = 0;
    std::set<std::uint32_t> heard, heard_and_seen;
    std::map<std::uint32_t, evo::Creature> alive;
    std::optional<evo::BrainAtWork> before;
    std::uint32_t eaten = 0, children = 0;
    Vec2 taken_from;
    for (int picture = 0; picture < Hand::pictures; ++picture) {
        CAPTURE(picture);
        if (picture == Hand::puts_it_down)
            taken_from = land.creature().position;
        if (picture == Hand::floods) {
            CHECK(home().fire);
            CHECK(home().burn_left > 1);
        }
        if (picture == Hand::feeds) {
            eaten = land.creature().eaten;
            children = land.creature().children;
            const auto food = land.on_hand("evo.hand.food");
            REQUIRE(food);
            CHECK(food->x > half_a_menu);
            CHECK(food->x < 1920 - half_a_menu);
        }
        hand.play(picture);
        const auto &creature = land.creature();
        const auto brain = evo::brain_now(creature);
        REQUIRE(creature.id == capture::Dive::creature);
        REQUIRE(world.night());
        CHECK(world.tally().moved == (picture >= Hand::puts_it_down));
        CHECK(world.tally().floods == (picture >= Hand::floods));
        CHECK(world.tally().scattered == (picture >= Hand::feeds ? 12 : 0));
        CHECK(home().fire == (picture < Hand::floods));
        if (picture < Hand::moves_out) {
            CHECK(land.brain_input(Hand::hunger));
            const auto switched = [](const auto &now, const auto &then) {
                int count = 0;
                for (std::size_t word = 0; word < now.size(); ++word)
                    count += evo::at_work(now[word]) != evo::at_work(then[word]);
                return count;
            };
            if (before)
                words_that_switch +=
                    switched(brain.inputs, before->inputs) + switched(brain.outputs, before->outputs);
            before = brain;
        }
        if (says_hungry.holds(picture)) {
            CHECK(land.brain_input(Hand::hunger));
            CHECK(evo::at_work(brain.inputs[Hand::hunger]));
            CHECK(brain.inputs[Hand::hunger] >= hunger);
            hunger = brain.inputs[Hand::hunger];
        }
        if (says_others_call.holds(picture)) {
            CHECK(evo::at_work(brain.inputs[Hand::hear]));
            REQUIRE(creature.heard_from);
            const auto caller =
                std::ranges::find(world.creatures(), *creature.heard_from, &evo::Creature::id);
            REQUIRE(caller != world.creatures().end());
            CHECK(caller->role == evo::Role::grazer);
            heard.insert(caller->id);
            const auto place = hand.caller();
            const bool in_sight = place && place->x > 0 && place->x < 1920 && place->y > 0 && place->y < 1080;
            CHECK(in_sight == (picture >= caller_in_sight));
            if (in_sight)
                heard_and_seen.insert(caller->id);
        }
        if (says_home.holds(picture)) {
            CHECK(home().tribe == creature.tribe);
            for (const auto &camp : world.camps())
                CHECK(kinetra::distance(creature.position, camp.center) >= away());
        }
        if (picture >= Hand::stands_still)
            CHECK(shown(creature.position));
        if (picture == Hand::puts_it_down) {
            REQUIRE(world.river());
            CHECK(kinetra::distance(taken_from, home().center) < world.settings().fire_glow);
            CHECK(taken_from.x < world.river()->near_x);
            CHECK(creature.position.x > world.river()->far_x);
        }
        if (says_oops.holds(picture))
            CHECK(shown(home().center));
        if (picture >= Hand::floods) {
            CHECK(world.flooded(home().center));
            CHECK(pixels(Hand::across_the_river, 1) >= nearness - rounding);
            nearness = pixels(Hand::across_the_river, 1);
        }
        if (picture >= says_relax.from) {
            for (const auto &other : world.creatures())
                CHECK_FALSE((other.role == evo::Role::hunter && shown(other.position)));
            REQUIRE(world.carcasses());
            for (const auto &fallen : world.carcasses()->lying())
                CHECK_FALSE(shown(fallen.position));
        }
        if (picture >= Hand::turns_to_it)
            for (const auto &[id, body] : alive)
                CHECK((std::ranges::count(world.creatures(), id, &evo::Creature::id) == 1 ||
                       clear_of_the_picture(body)));
        alive.clear();
        for (const auto &other : world.creatures())
            alive.emplace(other.id, other);
        if (picture == Hand::feeds) {
            CHECK(creature.eaten == eaten);
            CHECK(pixels(creature.position, 2 * evo::body_radius(creature, world.settings())) > 160);
        }
        if (picture > Hand::feeds) {
            CHECK((creature.eaten > eaten) == (picture >= Hand::first_bite));
            CHECK((creature.children > children) == (picture >= Hand::young_one));
        }
        if (picture >= Hand::stands_still) {
            REQUIRE(land.application().selected());
            CHECK(land.application().selected()->id == creature.id);
        }
    }
    CHECK(words_that_switch <= 5);
    CHECK(heard.size() >= 2);
    CHECK(heard_and_seen.size() == 1);
    CHECK(land.creature().eaten == eaten + 6);
    CHECK(land.creature().children == children + 2);
    CHECK(std::ranges::count_if(world.creatures(), [](const evo::Creature &young) {
              return young.parent == capture::Dive::creature && young.eaten > 0;
          }) == 2);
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
