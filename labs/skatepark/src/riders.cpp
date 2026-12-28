#include "skatepark/riders.h"

#include <kinetra/simulation/fingerprint.h>
#include <kinetra/simulation/random.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <ranges>
#include <utility>

namespace skatepark {
namespace {

using kinetra::Vec2;

constexpr std::uint64_t second = feel::ticks_per_second;
constexpr int thinks = 100, thinks_when_held_up = 40, thinks_at_most = 165, thinks_for_each = 21,
              thinks_after_a_search = 40, rolling_steps = 2;
constexpr int price_of_a_step = 3, price_of_terrain = 1, price_in_the_air = 2, solids_for_a_price = 4,
              most_solids = 16, price_of_an_edge = 3;
constexpr std::uint64_t rolls_on_before = 60, first_ticks = 90, next_ticks = 30, last_ticks = 390;
constexpr std::uint64_t segment_ticks = 12, lead_ticks = 90, quick_ticks = 50, wait_ticks = 15,
                        setback_ticks = 60, most_setbacks = 3, wriggles_often = 2, wriggles_seldom = 4;
constexpr std::uint64_t restless = 120, gives_up = 240, gives_up_surely = 300, too_long = 480,
                        leaves_within = 240, soon = 4, later_on = 40;
constexpr float moved_on = 1, near_a_part = 1.8f, room_to_leave = 1.8f, off_the_start = 0.2f,
                clear_of_starts = 1.7f, clear_of_the_stuck = 1.3f, may_stray = Riders::spare_room / 2;
constexpr std::uint64_t looks_ahead = 8 * second, hurry = 2 * second, head_start_for_each = 5 * second;
constexpr std::size_t longest = 18 * second;
constexpr std::size_t longest_stop = 4 * second;
constexpr int most_tries = 5, most_looks = 8, settling_ticks = 60, rolls_off_ticks = 72, warming_rounds = 80,
              stops_ticks = 240, most_other_stops = 2;
constexpr float far_enough = 5, last_stretch = 0.6f, on_the_run_up = 2, one_go = 20, spare_seconds = 2,
                escape_reach = 8, near_enough = 20, off_too_long = 0.3f;
constexpr float at_rest = 0.05f, rest_long_enough = 0.3f, flat_enough = 0.97f, slow = 0.3f;
constexpr float nearest_start = 0.8f, beyond_start = 1, widest_start = 0.35f, faces = 0.9f,
                farthest_pop = 1.2f;
constexpr float front_wheels =
                    kinetra::RollingSettings{}.wheelbase / 2 + kinetra::RollingSettings{}.wheel_radius,
                pop_builds_up = feel::pop_speed / feel::pop_acceleration;
constexpr double for_ever = std::numeric_limits<double>::infinity();
constexpr float miss_weight = 0.03f, metres_like_a_ride = 25;

kinetra::PlanningShape shape(float radius = Riders::room) {
    kinetra::PlanningShape shape;
    shape.shape.count = 1;
    shape.shape.radius = radius;
    return shape;
}

ParkScene without_surroundings(ParkScene place) {
    for (const auto solid : place.around)
        place.scene.remove(solid);
    place.around.clear();
    return place;
}

double seconds(std::uint64_t tick) {
    return static_cast<double>(tick) / feel::ticks_per_second;
}

Vec2 place_of(const RiderState &state) {
    const auto at = state.board.pose().position;
    return {at.x, at.y};
}

Vec2 place_of(const Rider &rider) {
    return place_of(rider.state());
}

Vec2 direction_of(const Rider &rider) {
    const auto forward = rider.state().board.forward() * rider.state().travel;
    return kinetra::normalized(Vec2{forward.x, forward.y});
}

bool lines_up(const Line &line, Vec2 place) {
    const float behind = -line.along(place) - line.half_length;
    const float off = std::abs(line.aside(place)) - line.reach();
    return behind >= nearest_start && behind <= line.run_ups.back() + beyond_start &&
           off <= behind * widest_start;
}

bool on_the_level(const Rider &rider) {
    const auto &board = rider.state().board;
    return std::ranges::all_of(board.wheels,
                               [](const auto &wheel) { return wheel && wheel->normal.z > flat_enough; });
}

}

void Riders::Stay::follow(Vec2 at, std::uint64_t tick) {
    if (kinetra::distance(at, place) > moved_on)
        *this = {at, tick};
}

Riders::Riders(const Park &park, std::size_t count, std::uint32_t seed)
    : place_(without_surroundings(park_scene(park))), lines_(count > 0 ? park : Park{}, place_),
      random_(seed), chosen_(park.size()), tried_(lines_.lines().size()) {
    step_price_ = price_of_a_step;
    if (std::ranges::find(park, PartKind::terrain, &Part::kind) != park.end())
        step_price_ += price_of_terrain;
    for (std::size_t part = 0; part < park.size(); ++part)
        if (const int solids = static_cast<int>(place_.parts[part].size()); solids > 1)
            crowded_.push_back({park_extent({park[part]}).expanded({near_a_part, near_a_part}), solids});
    const auto stands = [this](const Spot &spot) {
        Rider rider(place_.scene, spot);
        for (int tick = 0; tick < settling_ticks; ++tick)
            rider.step(place_.scene, hold_still(rider));
        if (rider.speed() > at_rest || !on_the_level(rider))
            return false;
        for (int tick = 0; tick < rolls_off_ticks; ++tick)
            rider.step(place_.scene, {.direction = {0, 1}});
        for (int tick = 0; tick < stops_ticks && rider.speed() > at_rest; ++tick)
            rider.step(place_.scene, hold_still(rider));
        return rider.state().stance == Stance::riding && lines_.level(place_of(rider)) &&
               kinetra::distance(place_of(rider), spot.place) > moved_on;
    };
    for (const auto &start : lines_.starts(count, random_, stands)) {
        Planned rider{.rider = Rider(place_.scene, start)};
        rider.others = kinetra::ReservationTable({.clearance = spare_room});
        rider.rides.resize(park.size());
        rider.chosen.resize(park.size());
        const Vec2 place = place_of(rider.rider);
        rider.start = rider.stay.place = place;
        rider.yet_to_ride = lines_.any_from(place);
        rider.path = {{place, place, 0, for_ever}};
        const auto first = std::min(first_ticks + riders_.size() * next_ticks, last_ticks);
        stand_on(rider, first, static_cast<int>(first));
        leave_at(rider, first);
        riders_.push_back(std::move(rider));
    }
    for (std::size_t i = 0; i < riders_.size(); ++i)
        tell_others(i);
    warm_up();
}

void Riders::warm_up() {
    const auto first = [](const Planned &rider) {
        return rider.handover <= last_ticks && rider.path.size() < 2;
    };
    for (int round = 0; round < warming_rounds && std::ranges::any_of(riders_, first); ++round) {
        for (auto &rider : riders_)
            rider.looks_again = 0;
        think();
    }
}

void Riders::step() {
    think();
    for (auto &rider : riders_) {
        const auto &moment = rider.script.at(static_cast<std::size_t>(tick_ - rider.script_begin));
        rider.given = moment.controls;
        rider.rider.state(moment.after);
    }
    ++tick_;
    for (auto &rider : riders_)
        std::erase_if(rider.coming, [this, &rider](const Crossing &crossing) {
            if (crossing.tick > tick_)
                return false;
            ++rider.rides[crossing.part];
            return true;
        });
}

template <typename Fits> const Line *Riders::cheapest(const Planned &rider, Vec2 place, Fits fits) {
    const Line *best = nullptr;
    float lowest = std::numeric_limits<float>::max();
    for (const auto &line : lines_.lines()) {
        if (!fits(line))
            continue;
        const auto &tried = tried_[line.number];
        const float cost =
            static_cast<float>(rider.chosen[line.part]) +
            static_cast<float>(chosen_[line.part]) / static_cast<float>(riders_.size()) +
            static_cast<float>(tried.misses) / static_cast<float>(1 + tried.rides) * miss_weight +
            kinetra::distance(line.middle, place) / metres_like_a_ride + kinetra::uniform_unit(random_);
        if (cost < lowest) {
            lowest = cost;
            best = &line;
        }
    }
    return best;
}

std::optional<Riders::Wish> Riders::wish(const Planned &rider, Vec2 place) {
    const auto region = lines_.region(place);
    const Line *best = cheapest(rider, place, [region, place](const Line &line) {
        return line.region == region && kinetra::distance(line.middle, place) < near_enough;
    });
    if (!best)
        best = cheapest(rider, place, [region](const Line &line) { return line.region == region; });
    if (!best)
        return std::nullopt;
    const auto comfortable =
        std::ranges::count_if(best->run_ups, [](float run_up) { return run_up <= far_enough; });
    const int any = kinetra::uniform_index(random_, static_cast<int>(best->run_ups.size()));
    const int run_up = std::max(any, static_cast<int>(comfortable) - 1);
    Wish wish{.line = *best,
              .run_up = best->run_ups[static_cast<std::size_t>(run_up)],
              .aside = best->reach() * kinetra::uniform_signed_unit(random_)};
    if (!lines_.level(wish.start()))
        wish.aside = 0;
    return wish;
}

void Riders::miss(Planned &rider, const Plan &plan) {
    if (plan.line)
        ++tried_[plan.line->number].misses;
    if ((!plan.line || plan.in_one_go()) && rider.wish && ++rider.wish->tries > most_tries) {
        ++tried_[rider.wish->line.number].misses;
        rider.wish.reset();
    }
}

std::optional<Plan> Riders::plan_lined_up(const Planned &rider, const Rider &from) {
    const Vec2 place = place_of(from), going = direction_of(from);
    const Line *best = cheapest(rider, place, [place, rolls = from.speed() >= slow](const Line &line) {
        return lines_up(line, place) && (rolls || !line.uphill);
    });
    if (!best)
        return std::nullopt;
    Plan plan{.line = *best, .aside = std::clamp(best->aside(place), -best->reach(), best->reach())};
    draw_crossing(plan, *best);
    plan.back_off = kinetra::dot(going, best->way) < 0;
    return plan;
}

void Riders::draw_crossing(Plan &plan, const Line &line) {
    plan.pop = line.hop || (!line.uphill && kinetra::uniform_index(random_, 3) == 0);
    plan.speed =
        line.uphill ? kinetra::uniform_between(random_, 1.5f, 3) : kinetra::uniform_between(random_, 3, 7);
    plan.pop_before =
        kinetra::uniform_between(random_, front_wheels + plan.speed * pop_builds_up, farthest_pop);
}

std::optional<Plan> Riders::plan_line(Planned &rider, Vec2 place) {
    if (!rider.wish)
        rider.wish = wish(rider, place);
    if (!rider.wish)
        return std::nullopt;
    const auto &wish = *rider.wish;
    const Line &line = wish.line;
    Plan plan{.speed = kinetra::uniform_between(random_, 2, 5)};
    plan.seconds = kinetra::uniform_between(random_, 3, 5);
    plan.route = lines_.route(place, wish.start());
    if (plan.route.empty()) {
        ++tried_[line.number].misses;
        rider.wish.reset();
        return std::nullopt;
    }
    if (const float way = kinetra::polyline_length(place, plan.route); line.uphill && way < one_go) {
        plan.line = line;
        plan.aside = wish.aside;
        draw_crossing(plan, line);
        plan.seconds = way / plan.speed + spare_seconds;
        return plan;
    }
    const Vec2 last = wish.start(last_stretch);
    if (kinetra::distance(place, last) > on_the_run_up)
        plan.route.push_back(last);
    return plan;
}

bool Riders::looks_free(const Planned &rider, Vec2 from, Vec2 to, float speed, std::uint64_t leaves) const {
    const double begin = seconds(leaves), there = begin + kinetra::distance(from, to) / speed;
    return !rider.others.conflicts(shape(room_to_leave), {to, to, there, for_ever}) &&
           !rider.others.conflicts(shape(), {from, to, begin, there});
}

std::optional<Plan> Riders::plan_escape(const Planned &rider, Vec2 place, std::uint64_t leaves) {
    Plan plan{.speed = kinetra::uniform_between(random_, 1, 4)};
    plan.seconds = kinetra::uniform_between(random_, 1.5f, 3);
    const auto places = lines_.resting_places(place, escape_reach);
    if (places.empty())
        return std::nullopt;
    const auto draw = [this, &places] {
        const int drawn = kinetra::uniform_index(random_, static_cast<int>(places.size()));
        return places[static_cast<std::size_t>(drawn)];
    };
    Vec2 goal = draw();
    for (int look = 1; look < most_looks && !looks_free(rider, place, goal, plan.speed, leaves); ++look)
        goal = draw();
    plan.route = lines_.route(place, goal);
    if (plan.route.empty())
        return std::nullopt;
    return plan;
}

std::optional<Plan> Riders::plan_straight_on(const Planned &rider, const Rider &from) {
    const Vec2 place = place_of(from), way = direction_of(from);
    auto goals = lines_.straight_on(place, way);
    std::erase_if(goals, [this, &rider](Vec2 goal) { return near_a_start(rider, goal); });
    const float speed = kinetra::uniform_between(random_, 1, 3);
    for (int look = 0; look < most_looks && !goals.empty(); ++look) {
        const Vec2 goal =
            goals[static_cast<std::size_t>(kinetra::uniform_index(random_, static_cast<int>(goals.size())))];
        if (!looks_free(rider, place, goal, speed, rider.handover))
            continue;
        Plan plan{.speed = speed, .back_off = kinetra::dot(goal - place, way) < 0};
        plan.seconds = kinetra::distance(place, goal) / speed + (plan.back_off ? 2.f : 1.f);
        plan.route = lines_.route(place, goal);
        if (!plan.route.empty())
            return plan;
    }
    return std::nullopt;
}

Plan Riders::plan_wriggle(const Planned &rider, std::uint64_t turn) {
    constexpr std::array<float, 5> ways{0, 0.5f, -0.5f, 1, -1};
    Plan plan{.back_off = turn % 2 == 1, .wriggle = ways[turn / 2 % ways.size()]};
    if (rider.no_floor_ahead != rider.no_floor_behind)
        plan.back_off = rider.no_floor_ahead;
    plan.seconds = plan.back_off ? kinetra::uniform_between(random_, 1.8f, 3)
                                 : kinetra::uniform_between(random_, 0.5f, 1.2f);
    return plan;
}

int Riders::stand_on(Planned &rider, std::uint64_t until, int steps) {
    const std::uint64_t end = rider.script_begin + rider.script.size();
    if (end >= until || steps <= 0)
        return 0;
    Rider later = rider.rider;
    if (!rider.script.empty())
        later.state(rider.script.back().after);
    const int taken =
        static_cast<int>(std::min<std::uint64_t>(until - end, static_cast<std::uint64_t>(steps)));
    for (int step = 0; step < taken; ++step) {
        const auto controls = hold_still(later);
        later.step(place_.scene, controls);
        rider.script.push_back({controls, later.state()});
    }
    return taken;
}

std::uint64_t Riders::lead(const Planned &rider) const {
    return held_up(rider) > restless ? quick_ticks + waiting() * wait_ticks : lead_ticks;
}

void Riders::postpone(Planned &rider) {
    leave_at(rider, std::min(rider.handover + lead(rider), rider.script_begin + rider.script.size()));
}

void Riders::take_time(Planned &rider) {
    const auto start = std::min(tick_ + lead(rider), rider.script_begin + rider.script.size());
    if (start > rider.handover || seconds(start) >= rider.path.back().start)
        leave_at(rider, start);
}

void Riders::leave_at(Planned &rider, std::uint64_t handover) {
    for (std::uint64_t tick = rider.handover; tick < handover; ++tick)
        rider.stay.follow(place_of(rider.script[static_cast<std::size_t>(tick - rider.script_begin)].after),
                          tick);
    rider.handover = handover;
    auto later = rider.rider;
    later.state(rider.script[static_cast<std::size_t>(handover - rider.script_begin) - 1].after);
    rider.next = std::move(later);
}

void Riders::choose_way(Plan &plan, const Rider &from) {
    const bool behind = kinetra::dot(plan.route.front() - place_of(from), direction_of(from)) < 0;
    const float back_off = from.speed() < slow ? 0.5f : behind ? 0.8f : 0.f;
    plan.back_off = kinetra::uniform_unit(random_) < back_off;
}

bool Riders::near_a_climb(const Planned &rider, Vec2 place) const {
    return rider.wish && rider.wish->line.uphill && kinetra::distance(place, rider.wish->start()) < one_go;
}

bool Riders::leads_nowhere(Vec2 place) const {
    return !lines_.any_from(place) &&
           std::ranges::none_of(lines_.lines(), [place](const Line &line) { return lines_up(line, place); });
}

bool Riders::stranded(const Planned &rider, Vec2 place) const {
    return leads_nowhere(place) && leads_nowhere(rider.path.back().to) && lines_.any_from(rider.start);
}

std::optional<Plan> Riders::idea(Planned &rider, const Rider &from) {
    const Vec2 place = place_of(from);
    const bool late = rider.handover < tick_ + hurry;
    const bool surely = held_up(rider) > gives_up_surely;
    const float back = kinetra::distance(rider.start, place);
    if (held_up(rider) > gives_up && back > (surely ? off_the_start : 2 * moved_on) &&
        kinetra::uniform_index(random_, surely ? 4 : 2) != 0)
        return Plan{.restart = true};
    const bool stuck = held_up(rider) > restless;
    auto straight_on = stuck ? plan_straight_on(rider, from) : std::nullopt;
    const std::uint64_t each = straight_on ? wriggles_seldom : wriggles_often;
    if (from.speed() < slow && rider.setbacks % each == 1)
        return plan_wriggle(rider, rider.setbacks / each);
    const int chances = stuck ? 4 : late ? 2 : 1;
    if ((late || !near_a_climb(rider, place)) && kinetra::uniform_index(random_, chances) == 0)
        if (auto plan = plan_lined_up(rider, from))
            return plan;
    if (straight_on)
        return straight_on;
    if (stranded(rider, place))
        return Plan{.restart = true};
    const bool escape = stuck || (late && kinetra::uniform_index(random_, 2) == 0);
    auto plan = escape ? plan_escape(rider, place, rider.handover) : plan_line(rider, place);
    if (plan)
        choose_way(*plan, from);
    return plan;
}

std::uint64_t Riders::held_up(const Planned &rider) const {
    return std::max(rider.handover, tick_) - std::min(rider.stay.since, rider.handover);
}

std::uint64_t Riders::waiting() const {
    return static_cast<std::uint64_t>(
        std::ranges::count_if(riders_, [this](const Planned &rider) { return held_up(rider) > restless; }));
}

std::pair<int, double> Riders::urgency(const Planned &rider, bool head_start_over) const {
    const bool stuck = held_up(rider) > restless;
    const auto left = static_cast<double>(rider.handover - tick_);
    const double need =
        stuck ? static_cast<double>(held_up(rider)) - 2 * left
              : -left - static_cast<double>(std::min(rider.setbacks, most_setbacks) * setback_ticks);
    if (head_start_over)
        return {0, need};
    return {stuck ? 2 : rider.yet_to_ride ? 1 : 0, need};
}

void Riders::begin(Planned &rider) {
    if (tick_ > 0 && rider.next->speed() < slow)
        take_time(rider);
    const Rider &from = *rider.next;
    auto idea = this->idea(rider, from);
    if (!idea) {
        rider.looks_again = tick_ + (held_up(rider) > restless ? soon : later_on);
        return;
    }
    rider.thought.emplace(
        Rehearsal{.rider = from, .pilot = Pilot(lines_, std::move(*idea)), .begin = rider.handover});
    rider.thought->from = place_of(from);
    rider.thought->stay = rider.stay;
    rider.thought->since = rider.handover;
}

bool Riders::hand_over(const Planned &rider, Rehearsal &thought) const {
    const auto &plan = thought.pilot.plan();
    if (thought.rider.state().stance != Stance::riding || thought.rider.airborne())
        return true;
    if (plan.line && !thought.used)
        return false;
    if (plan.leg() && kinetra::distance(place_of(thought.rider), place_of(*rider.next)) < moved_on)
        return false;
    if (!plan.restart && thought.begin + thought.script.size() > thought.stay.since + leaves_within)
        return false;
    thought.handed_over.emplace(Handover{.length = thought.script.size(),
                                         .booked = thought.path.size(),
                                         .rider = thought.rider,
                                         .from = thought.from,
                                         .since = thought.since,
                                         .stay = thought.stay});
    return true;
}

bool Riders::stops_elsewhere(const Planned &rider, Rehearsal &thought) {
    if (!thought.handed_over || thought.pilot.plan().restart || thought.other_stops == most_other_stops)
        return false;
    const auto &back = *thought.handed_over;
    auto stop = plan_escape(rider, place_of(back.rider), thought.begin + back.length);
    if (!stop)
        return false;
    choose_way(*stop, back.rider);
    thought.other_stop.emplace(lines_, std::move(*stop));
    ++thought.other_stops;
    thought.rider = back.rider;
    thought.script.resize(back.length);
    thought.path.resize(back.booked);
    thought.from = back.from;
    thought.since = back.since;
    thought.stay = back.stay;
    thought.rest_seconds = thought.off_seconds = thought.tilted_seconds = 0;
    return true;
}

bool Riders::off_the_floor(const Rider &rider) const {
    return std::ranges::any_of(rider.state().board.wheels, [this](const auto &wheel) {
        return wheel && std::ranges::find(place_.land, wheel->solid) != place_.land.end();
    });
}

bool Riders::goes_well(Rehearsal &thought) const {
    const auto length = thought.script.size();
    if (thought.rider.state().stance == Stance::fallen || length > longest ||
        (thought.handed_over &&
         length > thought.handed_over->length + (thought.other_stop ? 2 : 1) * longest_stop))
        return false;
    if (off_the_floor(thought.rider))
        return false;
    const Vec2 place = place_of(thought.rider);
    const auto &plan = thought.pilot.plan();
    if (!thought.used && thought.pilot.crossing() && plan.line->over(place))
        thought.used = thought.begin + length;
    if (plan.leg()) {
        const bool open = lines_.open(place);
        thought.been_open = thought.been_open || open;
        thought.off_seconds = open || !thought.been_open ? 0 : thought.off_seconds + feel::tick_seconds;
    }
    const bool stands = thought.handed_over && thought.rider.speed() < at_rest;
    const bool level = stands && on_the_level(thought.rider);
    thought.rest_seconds = level ? thought.rest_seconds + feel::tick_seconds : 0;
    thought.tilted_seconds = stands && !level ? thought.tilted_seconds + feel::tick_seconds : 0;
    return thought.off_seconds <= off_too_long && thought.tilted_seconds <= rest_long_enough;
}

bool Riders::leads_on(const Rider &rests) const {
    const Vec2 place = place_of(rests), way = direction_of(rests);
    return !lines_.straight_on(place, way).empty() ||
           std::ranges::any_of(lines_.lines(), [place, way](const Line &line) {
               return !line.uphill && lines_up(line, place) && std::abs(kinetra::dot(line.way, way)) >= faces;
           });
}

bool Riders::near_a_start(const Planned &rider, Vec2 place) const {
    return std::ranges::any_of(riders_, [&rider, place](const Planned &other) {
        return &other != &rider && kinetra::distance(other.start, place) < clear_of_starts;
    });
}

bool Riders::room_for(const Planned &rider, const Rehearsal &thought) const {
    const auto &rest = thought.path.back();
    const auto &plan = thought.pilot.plan();
    const float clear = plan.restart ? room : room_to_leave;
    const bool crossed = plan.line && !thought.other_stop, level = lines_.level(rest.from),
               may_tilt = crossed || held_up(rider) > restless;
    return (plan.restart || (crossed && level) || ((level || may_tilt) && leads_on(thought.rider))) &&
           !rider.others.conflicts(shape(clear), rest) && !near_a_start(rider, rest.from) &&
           std::ranges::none_of(riders_,
                                [&](const Planned &other) {
                                    return &other != &rider && held_up(rider) <= restless &&
                                           held_up(other) > restless &&
                                           std::ranges::any_of(thought.path, [&other](const auto &booked) {
                                               return kinetra::distance(other.start, booked.to) <
                                                      clear_of_the_stuck;
                                           });
                                }) &&
           std::ranges::none_of(thought.path, [&rider](const kinetra::TrajectorySegment &booked) {
               return rider.others.conflicts(shape(), booked);
           });
}

void Riders::book(Rehearsal &thought, std::uint64_t now) {
    const auto place_at = [&thought](std::uint64_t tick) {
        return place_of(thought.script[static_cast<std::size_t>(tick - thought.begin) - 1].after);
    };
    const Vec2 from = thought.from, to = place_at(now);
    const std::uint64_t since = thought.since, ticks = now - since;
    std::uint64_t step = ticks;
    for (std::uint64_t tick = 1; tick < ticks; ++tick) {
        const float share = static_cast<float>(tick) / static_cast<float>(ticks);
        if (kinetra::distance(kinetra::lerp(from, to, share), place_at(since + tick)) > may_stray)
            step = 1;
    }
    for (; thought.since < now; thought.since += step) {
        const Vec2 next = place_at(thought.since + step);
        thought.path.push_back({thought.from, next, seconds(thought.since), seconds(thought.since + step)});
        thought.from = next;
    }
}

Riders::Verdict Riders::rehearse(const Planned &rider, Rehearsal &thought) const {
    if (thought.pilot.finished() && !thought.handed_over && !hand_over(rider, thought))
        return Verdict::failed;
    auto &pilot = thought.other_stop ? *thought.other_stop : thought.pilot;
    const auto controls = !pilot.finished()     ? pilot.steer(thought.rider)
                          : thought.handed_over ? hold_still(thought.rider)
                                                : RideControls{};
    thought.rider.step(place_.scene, controls);
    thought.script.push_back({controls, thought.rider.state()});
    if (!goes_well(thought))
        return Verdict::failed;
    const Vec2 place = place_of(thought.rider);
    const std::uint64_t now = thought.begin + thought.script.size();
    thought.stay.follow(place, now);
    if (!thought.handed_over && now > std::max(thought.stay.since + too_long, thought.begin + leaves_within))
        return Verdict::failed;
    if (controls.restart)
        thought.from = place;
    if (now - thought.since < segment_ticks)
        return Verdict::going;
    const auto booked = static_cast<std::ptrdiff_t>(thought.path.size());
    book(thought, now);
    if (std::ranges::any_of(thought.path | std::views::drop(booked), [&rider](const auto &segment) {
            return rider.others.conflicts(shape(), segment);
        }))
        return Verdict::failed;
    if (thought.rest_seconds <= rest_long_enough)
        return Verdict::going;
    thought.path.push_back({place, place, seconds(now), for_ever});
    return room_for(rider, thought) ? Verdict::succeeded : Verdict::failed;
}

void Riders::tell_others(std::size_t index) {
    for (std::size_t i = 0; i < riders_.size(); ++i)
        if (i != index) {
            riders_[i].others.release(index);
            riders_[i].others.reserve(index, shape(), riders_[index].path);
        }
}

void Riders::agree(std::size_t index, Rehearsal thought) {
    auto &rider = riders_[index];
    const double begin = seconds(thought.begin), now = seconds(tick_);
    std::vector<kinetra::TrajectorySegment> path;
    for (auto segment : rider.path)
        if (segment.start < begin && segment.end > now) {
            if (segment.from == segment.to)
                segment.end = std::min(segment.end, begin);
            path.push_back(segment);
        }
    path.insert(path.end(), thought.path.begin(), thought.path.end());
    rider.path = std::move(path);
    const auto done = static_cast<std::ptrdiff_t>(tick_ - rider.script_begin),
               kept = static_cast<std::ptrdiff_t>(thought.begin - rider.script_begin);
    std::vector<Moment> script(rider.script.begin() + done, rider.script.begin() + kept);
    script.insert(script.end(), thought.script.begin(), thought.script.end());
    rider.script = std::move(script);
    rider.script_begin = tick_;
    rider.handover = thought.begin + thought.handed_over->length;
    rider.setbacks = 0;
    rider.no_floor_ahead = rider.no_floor_behind = false;
    rider.next = std::move(thought.handed_over->rider);
    rider.stay = thought.handed_over->stay;
    if (const auto &line = thought.pilot.plan().line) {
        rider.yet_to_ride = false;
        rider.coming.push_back({*thought.used, line->part});
        ++rider.chosen[line->part];
        ++chosen_[line->part];
        ++tried_[line->number].rides;
        if (rider.wish && rider.wish->line.part == line->part)
            rider.wish.reset();
    }
    tell_others(index);
}

int Riders::price(const Rider &rider) const {
    const Vec2 place = place_of(rider);
    int solids = 0;
    for (const auto &part : crowded_)
        if (part.around.overlaps({place, place}))
            solids += part.solids;
    const auto wheels = rider.state().board.wheels_touching();
    const bool scrapes = wheels > 0 && wheels < kinetra::RollingState::wheel_count;
    return (step_price_ + std::min(solids, most_solids) / solids_for_a_price +
            (rider.airborne() ? price_in_the_air : 0)) *
           (scrapes ? price_of_an_edge : 1);
}

void Riders::think() {
    const int most = std::max(thinks_at_most, thinks_for_each * static_cast<int>(riders_.size()));
    int left = std::min(thinks + static_cast<int>(waiting()) * thinks_when_held_up, most);
    std::vector<std::size_t> order;
    for (std::size_t i = 0; i < riders_.size(); ++i) {
        auto &rider = riders_[i];
        if (rider.handover <= tick_) {
            rider.thought.reset();
            postpone(rider);
        }
        if (rider.handover < tick_ + rolls_on_before)
            left -= stand_on(rider, rider.handover + lead_ticks + segment_ticks, rolling_steps) * step_price_;
        if (rider.handover < tick_ + looks_ahead)
            order.push_back(i);
    }
    const bool head_start_over =
        tick_ >= riders_.size() * head_start_for_each || std::ranges::none_of(riders_, &Planned::yet_to_ride);
    std::ranges::stable_sort(order, std::ranges::greater{}, [this, head_start_over](std::size_t i) {
        return urgency(riders_[i], head_start_over);
    });
    const auto idle = std::ranges::find_if(order, [this](std::size_t i) {
        return !riders_[i].thought.has_value() && riders_[i].looks_again <= tick_;
    });
    if (idle != order.end()) {
        auto &rider = riders_[*idle];
        begin(rider);
        if (!rider.thought || !rider.thought->pilot.plan().route.empty())
            left = std::min(left, thinks_after_a_search);
    }
    for (const std::size_t index : order) {
        auto &rider = riders_[index];
        const int kept = held_up(rider) > restless ? left / 4 : 0;
        while (rider.thought && left > kept) {
            left -= price(rider.thought->rider);
            const auto verdict = rehearse(rider, *rider.thought);
            if (verdict == Verdict::going ||
                (verdict == Verdict::failed && stops_elsewhere(rider, *rider.thought)))
                continue;
            auto thought = std::move(*rider.thought);
            rider.thought.reset();
            if (verdict == Verdict::succeeded) {
                agree(index, std::move(thought));
            } else {
                const auto &plan = thought.pilot.plan();
                miss(rider, plan);
                if (plan.wriggle && off_the_floor(thought.rider))
                    (plan.back_off ? rider.no_floor_behind : rider.no_floor_ahead) = true;
                ++rider.setbacks;
            }
        }
    }
}

std::uint64_t Riders::fingerprint() const {
    kinetra::Fingerprint print;
    print.add(tick_);
    for (const auto &rider : riders_)
        print.add(rider.rider.state().fingerprint());
    return print.value();
}

}
