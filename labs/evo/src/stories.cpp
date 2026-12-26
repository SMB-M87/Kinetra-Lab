#include "evo/stories.h"

#include <kinetra/simulation/clock.h>

#include <algorithm>
#include <limits>
#include <utility>

namespace evo {

namespace {

struct Rule {
    StoryKind kind;
    double drama;
};

constexpr std::array<Rule, story_kinds> rules{{
    {StoryKind::camp_founded, 4},
    {StoryKind::craft_found, 8},
    {StoryKind::fire_lit, 3},
    {StoryKind::fire_out, 3},
    {StoryKind::built, 5},
    {StoryKind::camp_left, 2},
    {StoryKind::night_lit, 2},
    {StoryKind::night_dark, 3},
    {StoryKind::died_in_night, 10},
    {StoryKind::crossed, 6},
    {StoryKind::reached, 8},
    {StoryKind::caught, 7},
    {StoryKind::starved, 1},
    {StoryKind::old_age, 2},
    {StoryKind::newcomer, 4},
    {StoryKind::birth, 4},
}};

constexpr bool in_order() {
    for (std::size_t row = 0; row < rules.size(); ++row)
        if (static_cast<std::size_t>(rules[row].kind) != row)
            return false;
    return true;
}
static_assert(in_order());

struct Scene {
    kinetra::Vec2 place;
    std::optional<std::uint32_t> subject{}, other{};
    std::uint32_t children{};
    bool guessed{};
};

struct Catch {
    const Death *prey{};
    std::optional<Scene> scene;
};

using Seen = Stories::Seen;

Seen seen(const Creature &creature) {
    return {.id = creature.id,
            .position = creature.position,
            .tribe = creature.tribe,
            .role = creature.role,
            .eaten = creature.eaten,
            .know_how = creature.know_how,
            .carried = creature.carried,
            .cart = creature.cart,
            .stone_across = creature.wayfare.stone_across};
}

template <class Range> auto with_id(const Range &range, std::uint32_t id) {
    const auto found = std::ranges::lower_bound(range, id, {}, [](const auto &each) { return each.id; });
    return found != range.end() && found->id == id ? &*found : nullptr;
}

int held(const Seen &creature) {
    return creature.carried[0] + creature.carried[1];
}

bool shows(std::uint8_t know_how, Craft craft) {
    return (know_how & static_cast<std::uint8_t>(craft)) != 0;
}

bool about_craft(EventKind kind) {
    return kind == EventKind::craft_found || kind == EventKind::built;
}

bool same_matter(const Event &one, const Event &other) {
    return one.kind == other.kind && one.tribe == other.tribe && one.craft == other.craft &&
           one.region == other.region;
}

struct Site {
    kinetra::Vec2 place;
    std::size_t count{};
};

Site site_of(const Camp &camp, Craft craft, std::size_t hut = 0) {
    switch (craft) {
    case Craft::building:
        return {hut < camp.hut_count ? camp.huts.at(hut) : camp.center, camp.hut_count};
    case Craft::farming:
        return {camp.field ? camp.field->center : camp.center, camp.field ? 1u : 0u};
    case Craft::smelting:
        return {camp.kiln ? camp.kiln->center : camp.center, camp.kiln ? 1u : 0u};
    case Craft::engine:
        return {camp.center, camp.engine ? 1u : 0u};
    case Craft::mining:
        return {camp.mine ? camp.mine->center : camp.center, camp.mine ? 1u : 0u};
    case Craft::wheel:
        return {camp.center, camp.shows & static_cast<std::uint8_t>(craft) ? 1u : 0u};
    case Craft::fire:
        break;
    }
    return {camp.center, camp.fire ? 1u : 0u};
}

class Moment {
  public:
    Moment(const World &world, std::span<const Seen> before, std::span<const Camp> camps_before,
           std::span<const Event> events, bool hand_lit)
        : world_(world), before_(before.begin(), before.end()), camps_before_(camps_before), events_(events),
          hand_lit_(hand_lit) {
        const auto creatures = world.creatures();
        auto first = creatures.size();
        while (first > 0 && (before_.empty() || creatures[first - 1].id > before.back().id))
            --first;
        for (const auto &creature : creatures.subspan(first)) {
            auto fresh = seen(creature);
            fresh.eaten = 0;
            before_.push_back(fresh);
        }
        find_catches();
    }

    std::span<const Catch> catches() const { return catches_; }

    std::optional<kinetra::Vec2> place_of(std::uint32_t id) const {
        const auto *creature = with_id(before_, id);
        return creature ? std::optional(creature->position) : std::nullopt;
    }

    std::optional<Scene> among(std::uint8_t tribe) const {
        const auto grazer = std::ranges::find_if(before_, [&](const Seen &creature) {
            return creature.tribe == tribe && creature.role == Role::grazer;
        });
        return grazer == before_.end() ? std::nullopt : std::optional(Scene{.place = grazer->position});
    }

    std::optional<Scene> walked_in(const Arrival &arrival, std::uint8_t tribe) const {
        if (const auto place = place_of(arrival.first))
            return Scene{.place = *place, .subject = arrival.first};
        const auto member = std::ranges::find_if(world_.creatures(), [&](const Creature &creature) {
            return creature.tribe == tribe && creature.id == creature.parent;
        });
        if (member == world_.creatures().end())
            return std::nullopt;
        return Scene{.place = member->position, .subject = member->id};
    }

    std::vector<Scene> scenes(const Event &event) const {
        switch (event.kind) {
        case EventKind::camp_founded:
            return founded(event.tribe);
        case EventKind::craft_found:
            return found(event);
        case EventKind::fire_lit:
            return risen(event, Craft::fire);
        case EventKind::fire_out:
            return out(event.tribe);
        case EventKind::built:
            return risen(event, event.craft);
        case EventKind::camp_left:
            return left(event.tribe);
        case EventKind::night_lit:
            return burning(event.tribe);
        case EventKind::night_dark:
            return dark(event.tribe);
        case EventKind::died_in_night:
            return last_caught(event.tribe);
        case EventKind::crossed:
            return crossed(event.tribe);
        case EventKind::reached:
            return reached(event.region);
        }
        return {};
    }

  private:
    const World &world_;
    std::vector<Seen> before_;
    std::span<const Camp> camps_before_;
    std::span<const Event> events_;
    bool hand_lit_;
    std::vector<Catch> catches_;

    struct Eater {
        const Seen *hunter{};
        std::uint32_t meals{};
    };

    std::vector<Eater> eaters() const {
        std::vector<Eater> found;
        const auto look = [&](std::uint32_t id, Role role, std::uint32_t eaten) {
            const auto *hunter = with_id(before_, id);
            if (role == Role::hunter && hunter && eaten > hunter->eaten)
                found.push_back({hunter, eaten - hunter->eaten});
        };
        for (const auto &creature : world_.creatures())
            look(creature.id, creature.role, creature.eaten);
        for (const auto &death : world_.deaths())
            look(death.id, death.role, death.eaten);
        return found;
    }

    void find_catches() {
        for (const auto &death : world_.deaths())
            if (death.cause == Cause::caught)
                catches_.push_back({&death, std::nullopt});
        if (catches_.empty())
            return;
        struct Meal {
            float distance{};
            Catch *one{};
            Eater *eater{};
        };
        auto hunters = eaters();
        std::vector<Meal> meals;
        for (auto &one : catches_) {
            const auto place = place_of(one.prey->id);
            if (place)
                one.scene = {.place = *place, .other = one.prey->id, .children = one.prey->children};
            for (auto &eater : hunters)
                meals.push_back({place ? kinetra::distance(eater.hunter->position, *place)
                                       : std::numeric_limits<float>::max(),
                                 &one, &eater});
        }
        std::ranges::stable_sort(meals, {}, &Meal::distance);
        for (const auto &[distance, one, eater] : meals) {
            if (eater->meals == 0 || (one->scene && one->scene->subject))
                continue;
            if (!one->scene)
                one->scene = {.place = eater->hunter->position,
                              .other = one->prey->id,
                              .children = one->prey->children};
            one->scene->subject = eater->hunter->id;
            one->scene->guessed = hunters.size() > 1;
            --eater->meals;
        }
    }

    const Camp *before(const Camp &camp) const {
        const auto same = std::ranges::find_if(camps_before_, [&](const Camp &other) {
            return other.tribe == camp.tribe && other.center == camp.center;
        });
        return same == camps_before_.end() ? nullptr : &*same;
    }

    bool all_left(std::uint8_t tribe) const {
        return std::ranges::none_of(world_.camps(), [&](const Camp &camp) { return camp.tribe == tribe; });
    }

    bool grazed(const Seen &creature, std::uint8_t tribe) const {
        return creature.tribe == tribe && creature.role == Role::grazer &&
               !with_id(world_.creatures(), creature.id);
    }

    bool laid_down(const Seen &creature) const {
        const auto deaths = world_.deaths();
        const auto death = std::ranges::find(deaths, creature.id, &Death::id);
        if (held(creature) == 0 || death == deaths.end())
            return false;
        const auto dropped = std::ranges::count(world_.materials(), death->position, &Loose::position);
        return dropped < held(creature) + (creature.cart ? world_.settings().cart_wood : 0);
    }

    std::size_t times(const Event &event) const {
        return static_cast<std::size_t>(
            std::ranges::count_if(events_, [&](const Event &other) { return same_matter(event, other); }));
    }

    static std::vector<Scene> named_if_certain(std::vector<Scene> scenes, std::size_t times) {
        if (scenes.size() > times)
            for (auto &scene : scenes)
                scene.subject.reset();
        return scenes;
    }

    std::vector<Scene> founded_and_left(std::uint8_t tribe) const {
        std::vector<Scene> scenes;
        for (const auto &creature : before_)
            if (grazed(creature, tribe) && held(creature) + 1 >= carry_limit &&
                std::ranges::none_of(camps_before_, [&](const Camp &camp) {
                    return kinetra::distance(creature.position, camp.center) < world_.settings().camp_spacing;
                }))
                scenes.push_back({.place = creature.position, .subject = creature.id});
        return named_if_certain(std::move(scenes), times({.kind = EventKind::camp_founded, .tribe = tribe}));
    }

    std::vector<Scene> found_and_left(const Event &event) const {
        const bool new_camp = times({.kind = EventKind::camp_founded, .tribe = event.tribe}) > 0;
        const auto at_camp = [&](const Seen &creature) {
            return new_camp || std::ranges::any_of(camps_before_, [&](const Camp &camp) {
                       return camp.tribe == event.tribe && kinetra::distance(creature.position, camp.center) <
                                                               world_.settings().camp_radius;
                   });
        };
        std::vector<Scene> scenes;
        for (const auto &creature : before_)
            if (grazed(creature, event.tribe) && !shows(creature.know_how, event.craft) &&
                knows_now(creature.id, event.craft) && at_camp(creature))
                scenes.push_back({.place = creature.position, .subject = creature.id});
        return named_if_certain(std::move(scenes), times(event));
    }

    template <class Had> std::vector<Scene> done_and_left(std::uint8_t tribe, Had had) const {
        std::vector<Scene> scenes, unattended;
        for (const auto &camp : camps_before_) {
            if (camp.tribe != tribe || had(camp))
                continue;
            const bool attended = std::ranges::any_of(before_, [&](const Seen &creature) {
                return grazed(creature, tribe) && laid_down(creature) &&
                       kinetra::distance(creature.position, camp.center) < world_.settings().camp_radius;
            });
            (attended ? scenes : unattended).push_back({.place = camp.center});
        }
        if (times({.kind = EventKind::camp_founded, .tribe = tribe}) > 0)
            for (const auto &camp : founded_and_left(tribe))
                scenes.push_back({.place = camp.place});
        scenes.insert(scenes.end(), unattended.begin(), unattended.end());
        return scenes;
    }

    std::vector<Scene> raised_and_left(std::uint8_t tribe, std::size_t raised) const {
        struct Raised {
            kinetra::Vec2 place;
            int doubt{};
        };
        const auto &settings = world_.settings();
        const bool fire_lit = times({.kind = EventKind::fire_lit, .tribe = tribe}) > 0;
        std::vector<Raised> sites;
        for (auto camp : camps_before_) {
            if (camp.tribe != tribe)
                continue;
            constexpr auto wood = static_cast<std::size_t>(Material::wood),
                           stone = static_cast<std::size_t>(Material::stone);
            std::size_t deliverers = 0;
            int gatherers = 0;
            for (const auto &creature : before_) {
                if (!grazed(creature, tribe) ||
                    kinetra::distance(creature.position, camp.center) >= settings.camp_radius)
                    continue;
                if (laid_down(creature)) {
                    ++deliverers;
                    for (const auto kind : {wood, stone})
                        camp.stock.at(kind) += creature.carried.at(kind);
                } else if (held(creature) == 0)
                    ++gatherers;
            }
            camp.fire = camp.fire || fire_lit;
            const auto builders = deliverers + static_cast<std::size_t>(gatherers);
            for (std::size_t hut = 0; hut < builders && camp.hut_count < hut_limit; ++hut) {
                auto fuller = camp;
                for (const auto kind : {wood, stone})
                    fuller.stock.at(kind) += gatherers;
                const bool certain = hut < deliverers && world_.pays(camp, Craft::building),
                           possible = world_.pays(fuller, Craft::building);
                const int unpaid = hut < deliverers ? 2 : 3;
                sites.push_back({camp.center, !camp.fire || !possible ? unpaid : certain ? 0 : 1});
                ++camp.hut_count;
                camp.stock.at(wood) -= settings.hut_wood;
                camp.stock.at(stone) -= settings.hut_stone;
            }
        }
        std::ranges::stable_sort(sites, {}, &Raised::doubt);
        std::vector<Scene> scenes;
        for (const auto &site : sites)
            scenes.push_back({.place = site.place});
        if (scenes.size() < raised)
            for (const auto &camp : founded_and_left(tribe))
                scenes.push_back({.place = camp.place});
        return scenes;
    }

    std::vector<Scene> founded(std::uint8_t tribe) const {
        if (all_left(tribe))
            return founded_and_left(tribe);
        std::vector<Scene> scenes;
        for (const auto &camp : world_.camps()) {
            if (camp.tribe != tribe || before(camp))
                continue;
            const Seen *founder = nullptr;
            for (const auto &creature : before_)
                if (creature.tribe == tribe && creature.role == Role::grazer &&
                    (!founder || kinetra::distance(creature.position, camp.center) <
                                     kinetra::distance(founder->position, camp.center)))
                    founder = &creature;
            scenes.push_back(
                {.place = camp.center, .subject = founder ? std::optional(founder->id) : std::nullopt});
        }
        return scenes;
    }

    bool knows_now(std::uint32_t id, Craft craft) const {
        if (const auto *creature = with_id(world_.creatures(), id))
            return shows(creature->know_how, craft);
        const auto deaths = world_.deaths();
        const auto death = std::ranges::find(deaths, id, &Death::id);
        return death != deaths.end() && shows(death->know_how, craft);
    }

    const Seen *first_learner(const Camp &camp, Craft craft) const {
        const auto learner = std::ranges::find_if(before_, [&](const Seen &creature) {
            return creature.tribe == camp.tribe && creature.role == Role::grazer &&
                   !shows(creature.know_how, craft) &&
                   kinetra::distance(creature.position, camp.center) <= world_.settings().fire_glow &&
                   knows_now(creature.id, craft);
        });
        return learner == before_.end() ? nullptr : &*learner;
    }

    bool another_could_begin(const Camp &camp, const Camp *earlier, Craft craft, const Seen &learner) const {
        if (craft == Craft::fire && hand_lit_ && earlier && earlier->hearth)
            return true;
        return std::ranges::any_of(before_, [&](const Seen &creature) {
            return creature.id < learner.id && creature.tribe == camp.tribe &&
                   creature.role == Role::grazer && shows(creature.know_how, craft) &&
                   kinetra::distance(creature.position, camp.center) < world_.settings().camp_radius;
        });
    }

    std::vector<Scene> found(const Event &event) const {
        if (all_left(event.tribe))
            return found_and_left(event);
        const auto teaches = [&](const Camp &camp) {
            return event.craft == Craft::fire ? camp.fire : shows(camp.shows, event.craft);
        };
        std::vector<Scene> sure, unsure;
        for (const auto &camp : world_.camps()) {
            const auto *earlier = before(camp);
            if (camp.tribe != event.tribe || !teaches(camp) || (earlier && teaches(*earlier)))
                continue;
            const auto *learner = first_learner(camp, event.craft);
            if (!learner ||
                kinetra::distance(learner->position, camp.center) >= world_.settings().camp_radius)
                continue;
            auto &scenes = another_could_begin(camp, earlier, event.craft, *learner) ? unsure : sure;
            scenes.push_back({.place = learner->position, .subject = learner->id});
        }
        if (sure.size() + unsure.size() > times(event))
            for (auto &scene : unsure)
                scene.subject.reset();
        sure.insert(sure.end(), unsure.begin(), unsure.end());
        return sure;
    }

    std::vector<Scene> risen(const Event &event, Craft craft) const {
        const auto tribe = event.tribe;
        if (all_left(tribe))
            return craft == Craft::building ? raised_and_left(tribe, times(event))
                                            : done_and_left(tribe, [&](const Camp &camp) {
                                                  return site_of(camp, craft).count > 0;
                                              });
        std::vector<Scene> scenes;
        for (const auto &camp : world_.camps()) {
            if (camp.tribe != tribe)
                continue;
            const auto *earlier = before(camp);
            const auto count = site_of(camp, craft).count;
            for (auto next = earlier ? site_of(*earlier, craft).count : 0; next < count; ++next)
                scenes.push_back({.place = site_of(camp, craft, next).place});
        }
        return scenes;
    }

    const Camp *now(const Camp &camp) const {
        const auto same = std::ranges::find_if(world_.camps(), [&](const Camp &other) {
            return other.tribe == camp.tribe && other.center == camp.center;
        });
        return same == world_.camps().end() ? nullptr : &*same;
    }

    std::vector<Scene> out(std::uint8_t tribe) const {
        std::vector<Scene> scenes, had_fuel;
        for (const auto &camp : camps_before_) {
            if (camp.tribe != tribe || !camp.fire)
                continue;
            const auto *still = now(camp);
            const bool burnt_out = camp.burn_left <= world_.settings().tick_seconds &&
                                   camp.stock.at(static_cast<std::size_t>(Material::wood)) == 0;
            if (still ? !still->fire : burnt_out)
                scenes.push_back({.place = camp.center});
            else if (!still)
                had_fuel.push_back({.place = camp.center});
        }
        scenes.insert(scenes.end(), had_fuel.begin(), had_fuel.end());
        return scenes;
    }

    std::vector<Scene> left(std::uint8_t tribe) const {
        std::vector<Scene> scenes;
        for (const auto &camp : camps_before_)
            if (camp.tribe == tribe && !now(camp))
                scenes.push_back({.place = camp.center});
        for (const auto &camp : founded_and_left(tribe))
            scenes.push_back({.place = camp.place});
        return scenes;
    }

    std::vector<Scene> burning(std::uint8_t tribe) const {
        std::vector<Scene> scenes;
        for (const auto &camp : world_.camps())
            if (camp.tribe == tribe && camp.fire)
                scenes.push_back({.place = camp.center});
        return scenes;
    }

    std::vector<Scene> dark(std::uint8_t tribe) const {
        for (const auto &camp : world_.camps())
            if (camp.tribe == tribe)
                return {{.place = camp.center}};
        const Creature *oldest = nullptr;
        for (const auto &creature : world_.creatures())
            if (creature.tribe == tribe && creature.role == Role::grazer &&
                (!oldest || creature.age > oldest->age))
                oldest = &creature;
        if (!oldest)
            return {};
        return {{.place = oldest->position, .subject = oldest->id}};
    }

    std::vector<Scene> last_caught(std::uint8_t tribe) const {
        std::vector<Scene> scenes;
        for (const auto &one : catches_)
            if (one.scene && one.prey->tribe == tribe && one.prey->role == Role::grazer)
                scenes.assign(1, *one.scene);
        return scenes;
    }

    std::vector<Scene> crossed(std::uint8_t tribe) const {
        if (all_left(tribe))
            return done_and_left(tribe, [](const Camp &camp) { return camp.ford.has_value(); });
        std::vector<Scene> scenes;
        for (const auto &camp : world_.camps()) {
            const auto *earlier = before(camp);
            if (camp.tribe != tribe || !camp.ford || (earlier && earlier->ford))
                continue;
            Scene scene{.place = camp.center};
            for (const auto &creature : before_) {
                const auto *living = with_id(world_.creatures(), creature.id);
                if (!scene.subject && creature.tribe == tribe && creature.stone_across && living &&
                    !living->wayfare.stone_across &&
                    kinetra::distance(creature.position, camp.center) < world_.settings().camp_radius)
                    scene.subject = creature.id;
            }
            scenes.push_back(scene);
        }
        return scenes;
    }

    std::vector<Scene> reached(Region region) const {
        const auto &settings = world_.settings();
        const float sight = settings.sense.radii * settings.creature_radius;
        for (const auto &creature : before_)
            if (creature.role == Role::grazer && region_in_sight(region, creature.position, sight))
                return {{.place = creature.position, .subject = creature.id}};
        return {};
    }
};

Story story_at(std::uint64_t tick, StoryKind kind, const Scene &scene, std::uint8_t tribe) {
    Story story;
    story.tick = tick;
    story.kind = kind;
    story.place = scene.place;
    story.subject = scene.subject;
    story.other = scene.other;
    story.tribe = tribe;
    story.children = scene.children;
    story.guessed = scene.guessed;
    return story;
}

Story story_at(const Event &event, const Scene &scene) {
    auto story = story_at(event.tick, story_of(event.kind), scene, event.tribe);
    if (about_craft(event.kind))
        story.craft = event.craft;
    if (event.kind == EventKind::reached)
        story.region = event.region;
    return story;
}

StoryKind story_of(Cause cause) {
    return cause == Cause::caught ? StoryKind::caught
           : cause == Cause::aged ? StoryKind::old_age
                                  : StoryKind::starved;
}

}

StoryKind story_of(EventKind kind) {
    switch (kind) {
    case EventKind::camp_founded:
        return StoryKind::camp_founded;
    case EventKind::craft_found:
        return StoryKind::craft_found;
    case EventKind::fire_lit:
        return StoryKind::fire_lit;
    case EventKind::fire_out:
        return StoryKind::fire_out;
    case EventKind::built:
        return StoryKind::built;
    case EventKind::camp_left:
        return StoryKind::camp_left;
    case EventKind::night_lit:
        return StoryKind::night_lit;
    case EventKind::night_dark:
        return StoryKind::night_dark;
    case EventKind::crossed:
        return StoryKind::crossed;
    case EventKind::reached:
        return StoryKind::reached;
    case EventKind::died_in_night:
        break;
    }
    return StoryKind::died_in_night;
}

double drama_of(StoryKind kind) {
    return rules.at(static_cast<std::size_t>(kind)).drama;
}

double Stories::score(const Story &story, std::uint64_t tick) const {
    const auto age = tick > story.tick ? tick - story.tick : 0;
    return age >= fade_ ? 0 : story.score * static_cast<double>(fade_ - age) / static_cast<double>(fade_);
}

const Story *Stories::best(std::uint64_t tick) const {
    const Story *best = nullptr;
    double most = 0;
    for (const auto &story : recent_)
        if (const double now = score(story, tick); now > 0 && now >= most) {
            best = &story;
            most = now;
        }
    return best;
}

bool &Stories::told(const Story &story) {
    std::size_t variant = 0;
    if (story.craft)
        variant = static_cast<std::size_t>(std::ranges::find(ladder, *story.craft) - ladder.begin());
    else if (story.region)
        variant = static_cast<std::size_t>(*story.region);
    return told_.at(static_cast<std::size_t>(story.kind)).at(variant);
}

bool Stories::same_world(const World &world) const {
    const auto chronicle = world.chronicle();
    if (!observed_ || world.seed() != seed_ || chronicle.size() < chronicle_read_)
        return false;
    if (chronicle_read_ == 0)
        return true;
    const auto &last = chronicle[chronicle_read_ - 1];
    return last.tick == last_event_.tick && same_matter(last, last_event_);
}

void Stories::begin(const World &world) {
    clear();
    const double per_second = 1.0 / static_cast<double>(world.settings().tick_seconds);
    memory_ = kinetra::ticks_in(story_memory_seconds, per_second);
    fade_ = kinetra::ticks_in(story_fade_seconds, per_second);
    for (const auto &event : world.chronicle()) {
        const auto story = story_at(event, {});
        told(story) = true;
        if (event.tick + memory_ > world.ticks())
            ticks_told_.at(static_cast<std::size_t>(story.kind)).push_back(event.tick);
    }
    const auto &tally = world.tally();
    for (const auto &[kind, count] : {std::pair{StoryKind::birth, tally.births},
                                      {StoryKind::starved, tally.starved},
                                      {StoryKind::old_age, tally.aged},
                                      {StoryKind::caught, tally.caught},
                                      {StoryKind::newcomer, tally.newcomers}})
        told_.at(static_cast<std::size_t>(kind)).front() = count > 0;
    observed_ = true;
    remember(world);
}

void Stories::remember(const World &world) {
    tick_ = world.ticks();
    seed_ = world.seed();
    chronicle_read_ = world.chronicle().size();
    if (chronicle_read_ > 0)
        last_event_ = world.chronicle().back();
    hand_fires_ = world.tally().hand_fires;
    creatures_.clear();
    for (const auto &creature : world.creatures()) {
        creatures_.push_back(seen(creature));
        last_id_ = std::max(last_id_, creature.id);
    }
    camps_.assign(world.camps().begin(), world.camps().end());
    for (std::size_t slot = 0; slot < newcomer_lines; ++slot)
        arrived_.at(slot) = world.arrivals().at(slot).has_value();
}

void Stories::tell(Story story, std::span<const std::uint32_t> named) {
    auto &earlier = ticks_told_.at(static_cast<std::size_t>(story.kind));
    while (!earlier.empty() && earlier.front() + memory_ <= story.tick)
        earlier.pop_front();
    const auto known = [&](std::optional<std::uint32_t> id) {
        return id && std::ranges::find(named, *id) != named.end();
    };
    story.first = !std::exchange(told(story), true);
    story.named = story.kind == StoryKind::newcomer || known(story.subject) || known(story.other);
    story.score = drama_of(story.kind) / static_cast<double>(1 + earlier.size());
    if (story.first)
        story.score *= 2;
    if (story.named)
        story.score *= 2;
    if (story.children >= many_children)
        story.score *= 2;
    earlier.push_back(story.tick);
    recent_.push_back(story);
}

void Stories::pass_over(const Story &story) {
    told(story) = true;
    ticks_told_.at(static_cast<std::size_t>(story.kind)).push_back(story.tick);
}

void Stories::observe(const World &world, std::span<const std::uint32_t> named) {
    const bool same = same_world(world);
    if (same && world.ticks() == tick_) {
        kept_ = recent_.size();
        return;
    }
    if (!same || world.ticks() != tick_ + 1) {
        begin(world);
        return;
    }
    std::erase_if(recent_, [&](const Story &story) { return story.tick + fade_ <= world.ticks(); });
    kept_ = recent_.size();
    const auto events = world.chronicle().subspan(chronicle_read_);
    const Moment moment(world, creatures_, camps_, events, world.tally().hand_fires != hand_fires_);
    for (std::size_t index = 0; index < events.size(); ++index) {
        const auto &event = events[index];
        const auto scenes = moment.scenes(event);
        const auto turn = static_cast<std::size_t>(std::ranges::count_if(
            events.first(index), [&](const Event &earlier) { return same_matter(earlier, event); }));
        const auto scene = turn < scenes.size() ? std::optional(scenes[turn]) : moment.among(event.tribe);
        if (scene)
            tell(story_at(event, *scene), named);
        else
            pass_over(story_at(event, {}));
    }
    for (const auto &one : moment.catches()) {
        const auto story =
            story_at(world.ticks(), StoryKind::caught, one.scene.value_or(Scene{}), one.prey->tribe);
        if (one.scene)
            tell(story, named);
        else
            pass_over(story);
    }
    for (const auto &death : world.deaths()) {
        if (death.cause == Cause::left || death.cause == Cause::caught)
            continue;
        const auto place = moment.place_of(death.id);
        if (!place) {
            pass_over(story_at(world.ticks(), story_of(death.cause), {}, death.tribe));
            continue;
        }
        auto story =
            story_at(world.ticks(), story_of(death.cause),
                     {.place = *place, .subject = death.id, .children = death.children}, death.tribe);
        story.role = death.role;
        tell(story, named);
    }
    for (std::size_t slot = 0; slot < newcomer_lines; ++slot)
        if (const auto &arrival = world.arrivals().at(slot); arrival && !arrived_.at(slot)) {
            const auto tribe = static_cast<std::uint8_t>(first_newcomer_tribe + slot);
            const auto scene = moment.walked_in(*arrival, tribe);
            const auto story = story_at(arrival->tick, StoryKind::newcomer, scene.value_or(Scene{}), tribe);
            if (scene)
                tell(story, named);
            else
                pass_over(story);
        }
    const auto creatures = world.creatures();
    auto first = creatures.size();
    while (first > 0 && creatures[first - 1].id > last_id_)
        --first;
    for (const auto &creature : creatures.subspan(first)) {
        if (creature.id == creature.parent)
            continue;
        auto story = story_at(world.ticks(), StoryKind::birth,
                              {.place = creature.position, .subject = creature.id, .other = creature.parent},
                              creature.tribe);
        story.role = creature.role;
        tell(story, named);
    }
    remember(world);
}

}
