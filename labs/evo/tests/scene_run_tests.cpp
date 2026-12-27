#include "evo/captions.h"
#include "evo/configuration.h"
#include "evo/graduates.h"
#include "evo/scene_run.h"

#include "test_worlds.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {

using evo::Application;
using evo::SceneFilm;
using evo::SceneRun;
using evo::StoryKind;
using evo::testing::one_line;
using evo::testing::pulse;
using kinetra::Vec2;

constexpr auto second = SceneRun::steps_per_second;

evo::World grown_line() {
    auto world = one_line();
    while (world.ticks() < 500)
        world.tick();
    return world;
}

evo::World growing_world() {
    evo::WorldSettings settings;
    settings.habitat = evo::Habitat::open;
    settings.settling = true;
    settings.ecology = evo::Ecology::flow;
    return {settings, 3, evo::graduate_founders(evo::stored_schools())};
}

evo::SceneList scenes_of(evo::World world, std::uint64_t seconds, const evo::SceneChoice &last = {}) {
    Application application(std::move(world));
    return evo::list_scenes(application, seconds, last);
}

bool same(const evo::ListedScene &one, const evo::ListedScene &other) {
    return one.number == other.number && one.scene.story == other.scene.story && one.steps == other.steps &&
           evo::caption_lines(one.scene) == evo::caption_lines(other.scene);
}

void check_film(evo::World world, const evo::ListedScene &listed) {
    CAPTURE(listed.number);
    const auto &story = listed.scene.story;
    const auto began = world.ticks();
    Application application(std::move(world));
    SceneFilm film(application, listed);
    CHECK(application.world().ticks() ==
          std::max(began, story.told_at - std::min(story.told_at, 4 * second)));
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    std::uint64_t told = 0;
    while (!film.over()) {
        const auto ticks = application.world().ticks();
        const auto shown = film.shown();
        REQUIRE((shown.scene != nullptr) == (ticks >= story.told_at));
        film.aim(camera);
        if (shown.scene) {
            ++told;
            REQUIRE(shown.scene->story == story);
            REQUIRE(shown.scene->cuts);
            REQUIRE(shown.scene->seconds == doctest::Approx(static_cast<double>(ticks - story.told_at) /
                                                            static_cast<double>(second)));
            REQUIRE(shown.subject == evo::living_subject(application.world(), story));
            REQUIRE(camera.position == shown.place);
            if (shown.subject)
                REQUIRE(shown.place == application.drawn(*shown.subject).position);
            else if (!story.subject)
                REQUIRE(shown.place == story.place);
        }
        film.step();
    }
    CHECK(told == listed.steps);
    CHECK(application.world().ticks() == story.told_at + listed.steps);
}

}

TEST_CASE(
    "the list of scenes is the same twice, and a longer look keeps the scenes of a shorter one (#647)") {
    const auto longer = scenes_of(one_line(), 60);
    REQUIRE(longer.scenes.size() == 4);
    for (const bool whole : {true, false}) {
        CAPTURE(whole);
        const auto list = scenes_of(one_line(), whole ? 60 : 25);
        REQUIRE(list.scenes.size() == (whole ? 4 : 2));
        for (std::size_t at = 0; at < list.scenes.size(); ++at)
            CHECK(same(list.scenes[at], longer.scenes[at]));
    }
}

TEST_CASE(
    "each scene of a list lasts six to twenty seconds, and a look ends with the scene asked for (#647)") {
    const auto list = scenes_of(one_line(), 60);
    for (std::size_t at = 0; at < list.scenes.size(); ++at) {
        const auto &listed = list.scenes[at];
        CHECK(listed.number == at + 1);
        CHECK(listed.steps >= 6 * second);
        CHECK(listed.steps <= 20 * second + 1);
        CHECK(listed.scene.story.told_at <= 60 * second);
    }
    const auto asked =
        scenes_of(one_line(), 600, [](const evo::ListedScene &listed) { return listed.number == 2; });
    REQUIRE(asked.scenes.size() == 2);
    CHECK(same(asked.scenes.back(), list.scenes[1]));
}

TEST_CASE("a listed scene lasts as long as the window has its caption to read, also in a world that already "
          "lived and when the camera turns to it late (#647)") {
    const auto list = scenes_of(grown_line(), 45);
    REQUIRE(list.began == 500);
    REQUIRE(list.scenes.size() >= 3);
    Application window(grown_line());
    window.set_documentary(true);
    kinetra::Camera2D camera;
    camera.viewport = SceneRun::viewport;
    std::vector<std::uint64_t> readable(list.scenes.size()), late(list.scenes.size());
    while (window.world().ticks() < list.began + 65 * second) {
        window.advance(SceneRun::step_seconds, {}, camera);
        const auto *scene = window.scene();
        if (!scene || !scene->worth_reading())
            continue;
        const auto found = std::ranges::find_if(
            list.scenes, [&](const evo::ListedScene &listed) { return listed.scene.story == scene->story; });
        if (found == list.scenes.end())
            continue;
        const auto at = static_cast<std::size_t>(found - list.scenes.begin());
        if (readable[at]++ == 0)
            late[at] = window.world().ticks() - scene->story.told_at;
    }
    for (std::size_t at = 0; at < list.scenes.size(); ++at) {
        CAPTURE(at);
        CHECK(list.scenes[at].steps == readable[at]);
    }
    CHECK(std::ranges::max(late) > second);
}

TEST_CASE(
    "a window of 1280 by 800 shows the listed scenes, also in a world whose plants grow where its camera "
    "looks (#647)") {
    const auto list = scenes_of(growing_world(), 5);
    REQUIRE(list.scenes.size() == 1);
    Application window(growing_world());
    window.set_documentary(true);
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    while (window.world().ticks() < 5 * second) {
        window.advance(SceneRun::step_seconds, {}, camera);
        const auto &story = list.scenes[0].scene.story;
        const auto *scene = window.scene();
        REQUIRE((scene != nullptr) == (window.world().ticks() >= story.told_at));
        if (scene)
            REQUIRE(scene->story == story);
    }
}

TEST_CASE("the times and the films of a world that already lived count from where it goes on (#647)") {
    const auto list = scenes_of(grown_line(), 25);
    REQUIRE(list.scenes.size() == 2);
    std::ostringstream out;
    evo::print_scenes(out, list);
    std::istringstream lines(out.str());
    std::string line;
    std::getline(lines, line);
    CHECK(list.scenes[0].scene.story.told_at < 500 + 4 * second);
    CHECK(list.scenes[1].scene.story.told_at > 500 + 4 * second);
    for (const auto &listed : list.scenes) {
        REQUIRE(std::getline(lines, line));
        CAPTURE(line);
        std::istringstream words(line);
        std::size_t number = 0;
        std::uint64_t tick = 0;
        double at = 0, from = 0;
        words >> number >> tick >> at >> from;
        const auto &story = listed.scene.story;
        CHECK(tick == story.tick);
        CHECK(std::abs(at - static_cast<double>(story.tick - 500) / 60) < 0.06);
        CHECK(std::abs(from - std::max(0., static_cast<double>(story.told_at) / 60 - 500. / 60 - 4)) < 0.06);
        check_film(grown_line(), listed);
    }
}

TEST_CASE("a line that dies out has its last scenes in the list, also where a window would stop the world "
          "(#647)") {
    auto settings = evo::regions_settings(evo::Region::meadow);
    settings.lifespan = 15;
    Application application(evo::World{settings, 3, evo::graduate_founders(evo::stored_schools())});
    application.stop_at_end = true;
    const auto list = evo::list_scenes(application, 25);
    REQUIRE_FALSE(list.scenes.empty());
    CHECK(list.scenes.back().scene.story.kind == StoryKind::old_age);
    CHECK(list.scenes.back().steps == 20 * second);
    CHECK(application.world().creatures().empty());
}

TEST_CASE("the film of a scene begins four seconds before its event, or with the world, tells it at its tick "
          "and never before, and ends with it (#647)") {
    const auto list = scenes_of(one_line(), 30);
    REQUIRE(list.scenes.size() == 3);
    CHECK(list.scenes[0].scene.story.told_at < 4 * second);
    CHECK(list.scenes[1].scene.story.told_at > 4 * second);
    for (const auto &listed : list.scenes)
        check_film(one_line(), listed);
}

TEST_CASE("a film follows its subject from its first picture, and waits where a child will be born (#647)") {
    const auto list = scenes_of(one_line(), 30);
    for (const auto &listed : list.scenes) {
        Application application(one_line());
        SceneFilm film(application, listed);
        const auto &story = listed.scene.story;
        const auto *subject = evo::living_subject(application.world(), story);
        kinetra::Camera2D camera;
        camera.viewport = {1280, 800};
        film.aim(camera);
        CHECK(camera.position == (subject ? application.drawn(*subject).position : story.place));
    }
}

TEST_CASE("a film stops with an error when its scene does not come again, or one tick off (#647)") {
    const auto list = scenes_of(one_line(), 25);
    REQUIRE(list.scenes.size() == 2);
    const auto &listed = list.scenes.back();
    const auto refused = [](const evo::ListedScene &scene) {
        Application application(one_line());
        CHECK_THROWS_WITH_AS(
            [&] {
                SceneFilm film(application, scene);
                while (!film.over())
                    film.step();
            }(),
            doctest::Contains("did not happen again in the run that films it"), std::runtime_error);
    };
    auto other = listed;
    ++other.scene.story.told_at;
    refused(other);
    other.scene.story.told_at -= 2;
    refused(other);
    other = listed;
    ++other.scene.story.tick;
    refused(other);
    other = listed;
    other.scene.story.place.x += 1;
    refused(other);
}

TEST_CASE("a film of an open world that grows its plants shows the same lives as the list saw (#647)") {
    Application seen(growing_world());
    const auto list = evo::list_scenes(seen, 5);
    REQUIRE(list.scenes.size() == 1);
    REQUIRE(seen.world().plants());
    Application application(growing_world());
    SceneFilm film(application, list.scenes.back());
    kinetra::Camera2D camera;
    camera.viewport = {1920, 1080};
    while (application.world().ticks() < seen.world().ticks()) {
        film.aim(camera);
        film.step();
    }
    CHECK(film.over());
    CHECK(pulse(application.world()) == pulse(seen.world()));
}

TEST_CASE(
    "the written list has a line for each scene with its number, tick, times, kind and caption (#647)") {
    const auto list = scenes_of(one_line(), 25);
    REQUIRE(list.scenes.size() == 2);
    std::ostringstream out;
    evo::print_scenes(out, list);
    const auto text = out.str();
    CHECK(std::ranges::count(text, '\n') == 3);
    std::istringstream lines(text);
    std::string line;
    std::getline(lines, line);
    for (const auto &listed : list.scenes) {
        const auto &story = listed.scene.story;
        REQUIRE(std::getline(lines, line));
        CAPTURE(line);
        std::istringstream words(line);
        std::size_t number = 0;
        std::uint64_t tick = 0;
        double at = 0, from = 0, length = 0;
        std::string kind;
        words >> number >> tick >> at >> from >> length >> kind;
        CHECK(number == listed.number);
        CHECK(tick == story.tick);
        CHECK(at == doctest::Approx(static_cast<double>(story.tick) / 60).epsilon(0.1));
        CHECK(from == doctest::Approx(at < 4 ? 0 : at - 4).epsilon(0.1));
        CHECK(length == doctest::Approx(at - from + static_cast<double>(listed.steps) / 60).epsilon(0.1));
        CHECK(kind == evo::story_name(story.kind));
        std::string caption;
        for (const auto &words_of_line : evo::caption_lines(listed.scene))
            caption += (caption.empty() ? "" : " ") + words_of_line;
        CHECK(line.ends_with(" " + caption));
    }
}

TEST_CASE("the written list counts seconds from the tick it began at, and has a dash for a scene without a "
          "creature (#647)") {
    evo::ListedScene listed;
    auto &story = listed.scene.story;
    listed.number = 1;
    listed.steps = 1200;
    story.tick = 36002;
    story.told_at = 36003;
    story.kind = StoryKind::fire_lit;
    story.place = {-5.04f, 12.5f};
    story.first = true;
    evo::SceneList list{.began = 36000, .scenes = {listed}};
    listed.number = 2;
    listed.steps = 720;
    story.tick = 49962;
    story.told_at = 49963;
    story.first = false;
    list.scenes.push_back(listed);
    std::ostringstream out;
    evo::print_scenes(out, list);
    CHECK(
        out.str() ==
        "scene     tick  seconds  film from   for  kind          place             creature  caption\n"
        "    1    36002      0.0        0.0  20.1  fire_lit      -5.0,12.5         -         The first fire "
        "here is lit.\n"
        "    2    49962    232.7      228.7  16.0  fire_lit      -5.0,12.5         -         A fire is "
        "lit.\n");
}
