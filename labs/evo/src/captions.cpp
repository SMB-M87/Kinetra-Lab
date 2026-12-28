#include "evo/captions.h"

#include "evo/configuration.h"
#include "evo/regions.h"
#include "evo/settling.h"

#include <algorithm>
#include <cctype>
#include <string_view>
#include <utility>

namespace evo {

namespace {
using Lines = std::vector<std::string>;

std::string told_name(const std::string &name) {
    const bool capitals = std::ranges::none_of(
        name, [](char letter) { return std::islower(static_cast<unsigned char>(letter)) != 0; });
    return capitals ? written_name(name) : name;
}

std::string capital(std::string words) {
    if (!words.empty())
        words.front() = static_cast<char>(std::toupper(static_cast<unsigned char>(words.front())));
    return words;
}

Lines with_first(std::string words, const Story &story, std::string_view first) {
    if (story.first)
        return {std::move(words) + ",", std::string(first) + "."};
    return {std::move(words) + "."};
}

Lines for_first_time(std::string words, const Story &story) {
    if (story.first)
        return {std::move(words), "for the first time here."};
    return {std::move(words) + "."};
}

std::string parent_words(const Story &story) {
    return "a parent of " + std::to_string(story.children);
}

Lines with_life(std::string words, const Story &story, std::string_view first) {
    if (!story.first && story.children >= many_children)
        return {std::move(words) + ",", parent_words(story) + "."};
    return with_first(std::move(words), story, first);
}

Lines birth_lines(const Scene &scene) {
    const auto &story = scene.story;
    const auto child = told_name(scene.subject_name), other = told_name(scene.other_name),
               second = told_name(scene.second_name);
    const bool both = !other.empty() && !second.empty();
    const auto parents = both ? other + " and " + second : other + second;
    if (!child.empty() && !parents.empty())
        return {child + " is born,", parents + (story.first ? "'s first child." : "'s child.")};
    if (!parents.empty())
        return with_first(parents + (both ? " have a child" : " has a child"), story, "the first here");
    if (child.empty() && story.first)
        return {"The first child here", "is born."};
    const std::string who = !child.empty() ? child : story.role == Role::hunter ? "A hunter" : "A child";
    return with_first(who + " is born", story, "the first child here");
}

Lines catch_lines(const Scene &scene) {
    const auto &story = scene.story;
    const auto prey = scene.other_name.empty() ? std::string("a grazer") : told_name(scene.other_name);
    if (story.guessed)
        return {capital(prey) + (story.first ? " is the first caught here," : " is caught"),
                "by one of the hunters."};
    if (!story.subject && !story.first && story.children >= many_children)
        return {capital(prey) + ", " + parent_words(story) + ",", "is caught by a hunter."};
    if (!story.subject)
        return with_first(capital(prey) + " is caught by a hunter", story, "the first caught here");
    const auto hunter = scene.subject_name.empty() ? std::string("A hunter") : told_name(scene.subject_name);
    return with_life(hunter + " catches " + prey, story, "the first caught here");
}
}

std::vector<std::string> caption_lines(const Scene &scene) {
    const auto &story = scene.story;
    const auto who = [&](std::string_view without) {
        return scene.subject_name.empty() ? std::string(without) : told_name(scene.subject_name);
    };
    const std::string grazer = who(story.role == Role::hunter ? "A hunter" : "A grazer"),
                      settler = story.subject ? grazer : "A tribe";
    constexpr std::string_view first = "the first here";
    switch (story.kind) {
    case StoryKind::camp_founded:
        return with_first(settler + " founds a camp", story, first);
    case StoryKind::craft_found: {
        const std::string craft(craft_words(story.craft.value_or(Craft::fire)));
        if (story.first && !story.subject)
            return {"A tribe is the first here", "to discover " + craft + "."};
        return with_first(settler + " discovers " + craft, story, first);
    }
    case StoryKind::fire_lit:
        return story.first ? Lines{"The first fire here", "is lit."} : Lines{"A fire is lit."};
    case StoryKind::fire_out:
        return for_first_time("A fire goes out", story);
    case StoryKind::built: {
        const auto built = built_words(story.craft.value_or(Craft::building));
        return with_first(capital(std::string(built.article)) + " " + std::string(built.thing) + " is " +
                              std::string(built.verb),
                          story, first);
    }
    case StoryKind::camp_left:
        return {story.first ? "The first camp lost here:" : "A camp is gone:", "its last grazer has died."};
    case StoryKind::night_lit:
        return {"Night falls", "on a burning fire."};
    case StoryKind::night_dark:
        return {scene.subject_name.empty() ? "Night falls on a tribe"
                                           : "Night falls on " + told_name(scene.subject_name) + "'s tribe",
                "without a fire."};
    case StoryKind::died_in_night:
        if (!scene.other_name.empty())
            return {told_name(scene.other_name) + " is caught at night,", "the last of a tribe."};
        return for_first_time("A tribe dies out at night", story);
    case StoryKind::crossed:
        return {grazer + (story.first ? " brings the first" : " brings"), "stone across the river."};
    case StoryKind::reached: {
        const auto place = "the " + std::string(region_name(story.region.value_or(Region::meadow)));
        if (story.first)
            return {grazer + " is the first", "to see " + place + "."};
        return {grazer + " sees " + place + "."};
    }
    case StoryKind::store_built:
        return with_first("A store is raised", story, first);
    case StoryKind::caught:
        return catch_lines(scene);
    case StoryKind::starved:
        return with_life(grazer + " starves", story, first);
    case StoryKind::old_age:
        return with_life(grazer + " dies of old age", story, first);
    case StoryKind::newcomer:
        return {who("A newcomer") + " walks in" + (story.first ? "," : ""),
                story.first ? "the first from elsewhere." : "from elsewhere."};
    case StoryKind::birth:
        return birth_lines(scene);
    case StoryKind::count:
        break;
    }
    return {};
}

}
