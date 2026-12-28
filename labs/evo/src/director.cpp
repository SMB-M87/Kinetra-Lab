#include "evo/director.h"

#include <algorithm>
#include <utility>

namespace evo {

namespace {

std::optional<std::uint32_t> about(const Story &story) {
    return story.subject ? story.subject : story.other;
}

int repeats(const Story &story, const Story &shown) {
    if (about(story) && about(story) == about(shown))
        return 2;
    return story.kind == shown.kind ? 1 : 0;
}

bool near_view(kinetra::Vec2 place, kinetra::Aabb view) {
    return view.expanded(view.half_extents()).overlaps({place, place});
}

}

bool Scene::worth_reading() const {
    return seconds < Director::longest_scene;
}

const Creature *living_subject(const World &world, const Story &story) {
    if (!story.subject)
        return nullptr;
    const auto found = std::ranges::find(world.creatures(), *story.subject, &Creature::id);
    return found == world.creatures().end() ? nullptr : &*found;
}

void Director::observe(const World &world, std::span<const NamedCreature> named) {
    std::vector<std::uint32_t> ids;
    for (const auto &one : named)
        ids.push_back(one.id);
    stories_.observe(world, ids);
    const auto faded = [&](const Story &story) { return stories_.score(story, world.ticks()) <= 0; };
    std::erase_if(shown_, faded);
    std::erase_if(names_, [&](const Names &names) { return faded(names.story); });
    const auto name_of = [&](std::optional<std::uint32_t> id) {
        const auto found = id ? std::ranges::find(named, *id, &NamedCreature::id) : named.end();
        return found == named.end() ? std::string{} : found->name;
    };
    for (const auto &story : stories_.fresh())
        if (story.named)
            names_.push_back({story, name_of(story.subject), name_of(story.other), name_of(story.second)});
}

bool Director::told(const Story &story) const {
    return std::ranges::find(stories_.recent(), story) != stories_.recent().end();
}

const Story *Director::next(std::uint64_t tick) const {
    if (scene_ && scene_->seconds < shortest_scene)
        return nullptr;
    const bool due = !scene_ || scene_->seconds >= longest_scene;
    const Story *best = nullptr;
    int fewest = 0;
    double most = 0;
    for (const auto &story : stories_.recent()) {
        const double score = stories_.score(story, tick);
        const int again = scene_ ? repeats(story, scene_->story) : 0;
        if (score <= 0 || std::ranges::find(shown_, story) != shown_.end())
            continue;
        if (!due && (again > 0 || score < better * scene_->score))
            continue;
        if (!best || again < fewest || (again == fewest && score >= most)) {
            best = &story;
            fewest = again;
            most = score;
        }
    }
    return best;
}

bool Director::advance(double viewer_seconds, const World &world, kinetra::Aabb view, bool calm) {
    if (scene_)
        scene_->seconds += viewer_seconds;
    const auto *story = next(world.ticks());
    if (!story)
        return false;
    Scene scene;
    scene.story = *story;
    scene.score = stories_.score(*story, world.ticks());
    if (const auto names = std::ranges::find(names_, *story, &Names::story); names != names_.end()) {
        scene.subject_name = names->subject;
        scene.other_name = names->other;
        scene.second_name = names->second;
    }
    const auto *subject = living_subject(world, *story);
    scene.cuts = calm || !near_view(subject ? subject->position : story->place, view);
    shown_.push_back(*story);
    scene_ = std::move(scene);
    return true;
}

}
