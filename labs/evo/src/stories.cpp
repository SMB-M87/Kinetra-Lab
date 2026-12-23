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
};

struct Catch {
    const Death *prey{};
    Scene scene;
};

using Seen = Stories::Seen;

Seen seen(const Creature &creature) {
    return {.id = creature.id,
            .position = creature.position,
            .tribe = creature.tribe,
            .role = creature.role,
            .eaten = creature.eaten,
            .know_how = creature.know_how,
            .stone_across = creature.wayfare.stone_across};
}

template <class Range> auto with_id(const Range &range, std::uint32_t id) {
    const auto found = std::ranges::lower_bound(range, id, {}, [](const auto &each) { return each.id; });
    return found != range.end() && found->id == id ? &*found : nullptr;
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

    std::vector<Scene> scenes(const Event &event) const {
        switch (event.kind) {
        case EventKind::camp_founded:
            return founded(event.tribe);
        case EventKind::craft_found:
            return found(event);
        case EventKind::fire_lit:
            return risen(event.tribe, Craft::fire);
        case EventKind::fire_out:
            return out(event.tribe);
        case EventKind::built:
            return risen(event.tribe, event.craft);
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

    void find_catches() {
        const auto caught = [](const Death &death) { return death.cause == Cause::caught; };
        if (std::ranges::none_of(world_.deaths(), caught))
            return;
        std::vector<const Seen *> eaters;
        const auto look = [&](std::uint32_t id, Role role, std::uint32_t eaten) {
            const auto *hunter = with_id(before_, id);
            if (role == Role::hunter && hunter && eaten > hunter->eaten)
                eaters.push_back(hunter);
        };
        for (const auto &creature : world_.creatures())
            look(creature.id, creature.role, creature.eaten);
        for (const auto &death : world_.deaths())
            look(death.id, death.role, death.eaten);
        if (eaters.empty())
            return;
        for (const auto &death : world_.deaths()) {
            if (!caught(death))
                continue;
            const auto known = place_of(death.id);
            const auto place = known ? *known : eaters.front()->position;
            const auto *hunter = *std::ranges::min_element(
                eaters, {}, [&](const Seen *eater) { return kinetra::distance(eater->position, place); });
            catches_.push_back(
                {&death,
                 {.place = place, .subject = hunter->id, .other = death.id, .children = death.children}});
        }
    }

    const Camp *before(const Camp &camp) const {
        const auto same = std::ranges::find_if(camps_before_, [&](const Camp &other) {
            return other.tribe == camp.tribe && other.center == camp.center;
        });
        return same == camps_before_.end() ? nullptr : &*same;
    }

    std::vector<Scene> founded(std::uint8_t tribe) const {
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
        const auto finds = static_cast<std::size_t>(
            std::ranges::count_if(events_, [&](const Event &other) { return same_matter(event, other); }));
        if (sure.size() + unsure.size() > finds)
            for (auto &scene : unsure)
                scene.subject.reset();
        sure.insert(sure.end(), unsure.begin(), unsure.end());
        return sure;
    }

    std::vector<Scene> risen(std::uint8_t tribe, Craft craft) const {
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
        std::vector<Scene> scenes, gone;
        for (const auto &camp : camps_before_) {
            if (camp.tribe != tribe || !camp.fire)
                continue;
            const auto *still = now(camp);
            if (!still)
                gone.push_back({.place = camp.center});
            else if (!still->fire)
                scenes.push_back({.place = camp.center});
        }
        scenes.insert(scenes.end(), gone.begin(), gone.end());
        return scenes;
    }

    std::vector<Scene> left(std::uint8_t tribe) const {
        std::vector<Scene> scenes;
        for (const auto &camp : camps_before_)
            if (camp.tribe == tribe && !now(camp))
                scenes.push_back({.place = camp.center});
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
            if (one.prey->tribe == tribe && one.prey->role == Role::grazer)
                scenes.assign(1, one.scene);
        return scenes;
    }

    std::vector<Scene> crossed(std::uint8_t tribe) const {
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

void Stories::observe(const World &world, std::span<const std::uint32_t> named) {
    const bool same = same_world(world);
    if (same && world.ticks() == tick_)
        return;
    if (!same || world.ticks() != tick_ + 1) {
        begin(world);
        return;
    }
    std::erase_if(recent_, [&](const Story &story) { return story.tick + fade_ <= world.ticks(); });
    const auto events = world.chronicle().subspan(chronicle_read_);
    const Moment moment(world, creatures_, camps_, events, world.tally().hand_fires != hand_fires_);
    for (std::size_t index = 0; index < events.size(); ++index) {
        const auto &event = events[index];
        const auto scenes = moment.scenes(event);
        const auto turn = static_cast<std::size_t>(std::ranges::count_if(
            events.first(index), [&](const Event &earlier) { return same_matter(earlier, event); }));
        if (turn < scenes.size())
            tell(story_at(event, scenes[turn]), named);
        else
            told(story_at(event, {})) = true;
    }
    for (const auto &one : moment.catches())
        tell(story_at(world.ticks(), StoryKind::caught, one.scene, one.prey->tribe), named);
    for (const auto &death : world.deaths()) {
        if (death.cause == Cause::left || death.cause == Cause::caught)
            continue;
        const auto place = moment.place_of(death.id);
        if (!place) {
            told(story_at(world.ticks(), story_of(death.cause), {}, death.tribe)) = true;
            continue;
        }
        auto story =
            story_at(world.ticks(), story_of(death.cause),
                     {.place = *place, .subject = death.id, .children = death.children}, death.tribe);
        story.role = death.role;
        tell(story, named);
    }
    for (std::size_t slot = 0; slot < newcomer_lines; ++slot)
        if (const auto &arrival = world.arrivals().at(slot); arrival && !arrived_.at(slot))
            if (const auto place = moment.place_of(arrival->first))
                tell(story_at(arrival->tick, StoryKind::newcomer,
                              {.place = *place, .subject = arrival->first},
                              static_cast<std::uint8_t>(first_newcomer_tribe + slot)),
                     named);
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
