#include "evo/scene_run.h"

#include "evo/captions.h"

#include <algorithm>
#include <iomanip>
#include <ios>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>

namespace evo {

namespace {

double seconds_of(std::uint64_t steps) {
    return static_cast<double>(steps) * SceneRun::step_seconds;
}

std::string fixed(double value) {
    std::ostringstream out;
    out << std::fixed << std::setprecision(1) << value;
    return out.str();
}

std::string words_of(const Scene &scene) {
    std::string words;
    for (const auto &line : caption_lines(scene))
        words += (words.empty() ? "" : " ") + line;
    return words;
}

}

SceneRun::SceneRun(Application &application) : application_(application) {
    camera_.viewport = viewport;
    application_.stop_at_end = false;
    application_.set_documentary(true);
}

SceneList list_scenes(Application &application, std::uint64_t seconds, const SceneChoice &last) {
    SceneList list{.began = application.world().ticks(), .scenes = {}};
    SceneRun run(application);
    std::optional<ListedScene> now;
    const auto finish = [&] {
        list.scenes.push_back(*std::exchange(now, std::nullopt));
        return last && last(list.scenes.back());
    };
    for (std::uint64_t step = 0; now || step < seconds * SceneRun::steps_per_second; ++step) {
        run.step();
        const auto *scene = application.scene();
        if (!scene)
            continue;
        if (now && (!scene->worth_reading() || scene->story != now->scene.story) && finish())
            break;
        const bool listed = !list.scenes.empty() && list.scenes.back().scene.story == scene->story;
        if (!now && !listed && step < seconds * SceneRun::steps_per_second)
            now = ListedScene{.number = list.scenes.size() + 1, .scene = *scene, .steps = 0};
        if (now)
            ++now->steps;
    }
    return list;
}

void print_scenes(std::ostream &out, const SceneList &list) {
    out << std::right << std::setw(5) << "scene" << std::setw(9) << "tick" << std::setw(9) << "seconds"
        << std::setw(11) << "film from" << std::setw(6) << "for" << "  " << std::left << std::setw(14)
        << "kind" << std::setw(18) << "place" << std::setw(10) << "creature" << "caption\n";
    for (const auto &[number, scene, steps] : list.scenes) {
        const auto &story = scene.story;
        const auto first = SceneFilm::first_tick(story, list.began);
        out << std::right << std::setw(5) << number << std::setw(9) << story.tick << std::setw(9)
            << fixed(seconds_of(story.tick - list.began)) << std::setw(11)
            << fixed(seconds_of(first - list.began)) << std::setw(6)
            << fixed(seconds_of(story.told_at + steps - first)) << "  " << std::left << std::setw(14)
            << story_name(story.kind) << std::setw(18) << fixed(story.place.x) + "," + fixed(story.place.y)
            << std::setw(10) << (story.subject ? std::to_string(*story.subject) : "-") << words_of(scene)
            << '\n';
    }
}

std::uint64_t SceneFilm::first_tick(const Story &story, std::uint64_t began) {
    return std::max(began + lead_steps, story.told_at) - lead_steps;
}

SceneFilm::SceneFilm(Application &application, ListedScene listed)
    : run_(application), listed_(std::move(listed)), place_(listed_.scene.story.place) {
    const auto &world = application.world();
    const auto first = first_tick(listed_.scene.story, world.ticks());
    while (world.ticks() < first)
        run_.step();
    listed_.scene.seconds = 0;
    listed_.scene.cuts = true;
    look();
}

void SceneFilm::step() {
    run_.step();
    if (told_)
        listed_.scene.seconds += SceneRun::step_seconds;
    look();
}

void SceneFilm::look() {
    const auto &application = run_.application();
    const auto &story = listed_.scene.story;
    if (!told_ && application.world().ticks() >= story.told_at) {
        if (!application.told(story))
            throw std::runtime_error("Scene " + std::to_string(listed_.number) + " of tick " +
                                     std::to_string(story.tick) + " (" + std::string(story_name(story.kind)) +
                                     ") did not happen again in the run that films it");
        told_ = true;
    }
    place_ = application.place_in_scene(story, place_);
}

bool SceneFilm::over() const {
    return run_.application().world().ticks() >= listed_.scene.story.told_at + listed_.steps;
}

ShownScene SceneFilm::shown() const {
    if (!told_)
        return {};
    return {&listed_.scene, living_subject(run_.application().world(), listed_.scene.story), place_};
}

}
