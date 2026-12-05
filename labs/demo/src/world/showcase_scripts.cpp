#include "demo/world/showcase_scripts.h"

#include <kinetra/simulation/random.h>

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace demo {
namespace {
using kinetra::Vec2;

void check_pause(float pause) {
    if (!std::isfinite(pause) || pause < 0)
        throw std::invalid_argument("Showcase pause must be finite and not negative");
}

/// Sends every agent that holds and has held for `pause` seconds; `send(index, agent)`
/// starts its leg.
template <class Send>
void send_rested(std::span<Agent> agents, const ShowcaseLegs &legs, float pause, Send &&send) {
    for (std::size_t i = 0; i < agents.size(); ++i)
        if (agents[i].holding() && legs.held(i) >= pause)
            send(i, agents[i]);
}
} // namespace

ShuttleScript::ShuttleScript(std::vector<std::vector<Vec2>> stops, Turn turn, float pause)
    : turn_(turn), pause_(pause), group_held_(pause) {
    check_pause(pause);
    for (const auto &agent : stops)
        if (agent.size() < 2 || !std::ranges::all_of(agent, kinetra::finite))
            throw std::invalid_argument("Every shuttling agent needs two or more finite stops");
    stops_ = std::move(stops);
    next_.assign(stops_.size(), 0);
}

void ShuttleScript::send(std::size_t index, Agent &agent, ShowcaseLegs &legs) {
    legs.send(index, agent, [&] {
        // Together, every agent of a turn heads for the group's stop, so one that missed a
        // turn rejoins in step with its group; alone, each goes on to its own next stop.
        const std::size_t count = stops_[index].size();
        next_[index] = turn_ == Turn::together ? turns_ % count : (next_[index] + 1) % count;
        return stops_[index][next_[index]];
    });
}

void ShuttleScript::update(float dt, std::span<Agent> agents, ShowcaseLegs &legs) {
    const auto send_one = [&](std::size_t index, Agent &agent) { send(index, agent, legs); };
    if (turn_ == Turn::alone) {
        send_rested(agents, legs, pause_, send_one);
        return;
    }
    // An agent a user sent away misses the turn: the group waits only for the agents the
    // script owns, and turns only when it owns one. After CLICK SETS GOAL, which releases
    // them all, the first agents back turn; the others join a later turn. A turn needs an
    // awake agent to send, so the count of turns stays the group's.
    bool owned = false, awake = false, all_held = true;
    for (std::size_t i = 0; i < agents.size(); ++i)
        if (!legs.released(i)) {
            owned = true;
            awake = awake || agents[i].active();
            all_held = all_held && agents[i].holding();
        }
    const bool turn = owned && awake && all_held;
    group_held_ = turn ? group_held_ + dt : 0;
    if (turn && group_held_ >= pause_) {
        ++turns_;
        for (std::size_t i = 0; i < agents.size(); ++i)
            if (!legs.released(i))
                send_one(i, agents[i]);
        group_held_ = 0;
    }
}

RoamScript::RoamScript(std::size_t agents, kinetra::Aabb area, float pause, std::uint32_t seed)
    : agents_(agents), area_(area), pause_(pause), random_(seed) {
    check_pause(pause);
    if (!kinetra::finite(area.min) || !kinetra::finite(area.max) || !(area.min.x < area.max.x) ||
        !(area.min.y < area.max.y))
        throw std::invalid_argument("A roaming showcase needs a finite area that is not empty");
}

void RoamScript::update(float, std::span<Agent> agents, ShowcaseLegs &legs) {
    send_rested(agents, legs, pause_, [&](std::size_t index, Agent &agent) {
        legs.send(index, agent, [&]() -> Vec2 {
            return {kinetra::uniform_between(random_, area_.min.x, area_.max.x),
                    kinetra::uniform_between(random_, area_.min.y, area_.max.y)};
        });
    });
}

FollowScript::FollowScript(std::vector<Lure> lures, std::vector<Slot> slots, bool rotate) : rotate_(rotate) {
    for (const auto &lure : lures)
        if (lure.loop.size() < 2 || !std::ranges::all_of(lure.loop, kinetra::finite) ||
            !std::isfinite(lure.speed) || lure.speed < 0 || !std::isfinite(lure.start) ||
            !(kinetra::loop_length(lure.loop) > 0))
            throw std::invalid_argument("Every lure needs a finite loop of some length and a finite speed");
    for (const auto &slot : slots)
        if (slot.lure >= lures.size() || !kinetra::finite(slot.offset))
            throw std::invalid_argument("Every slot needs one of the lures and a finite offset");
    for (const auto &lure : lures) {
        loop_lengths_.push_back(kinetra::loop_length(lure.loop));
        auto &segments = segment_lengths_.emplace_back();
        for (std::size_t i = 0; i < lure.loop.size(); ++i)
            segments.push_back(kinetra::length(lure.loop[(i + 1) % lure.loop.size()] - lure.loop[i]));
        travelled_.push_back(std::fmod(lure.start, loop_lengths_.back()));
    }
    lures_ = std::move(lures);
    slots_ = std::move(slots);
}

Vec2 FollowScript::lure_position(std::size_t index) const {
    return along(index, travelled_.at(index)).first;
}

std::pair<Vec2, Vec2> FollowScript::along(std::size_t index, float distance) const {
    const Lure &lure = lures_[index];
    const std::vector<float> &segments = segment_lengths_[index];
    const float total = loop_lengths_[index];
    float rest = std::fmod(distance, total);
    if (rest < 0)
        rest += total;
    // The next corner by a comparison, not a remainder: along() runs for every slot each tick.
    for (std::size_t i = 0;;) {
        const std::size_t next = i + 1 == lure.loop.size() ? 0 : i + 1;
        const Vec2 from = lure.loop[i], to = lure.loop[next];
        const float segment = segments[i];
        if (segment > 0 && rest <= segment) {
            const Vec2 direction = (to - from) / segment;
            return {from + direction * rest, direction};
        }
        rest -= segment;
        i = next;
    }
}

Vec2 FollowScript::slot_target(std::size_t index) const {
    const Slot &slot = slots_.at(index);
    const Lure &lure = lures_[slot.lure];
    const auto [position, direction] = along(slot.lure, travelled_[slot.lure] + follow_lead * lure.speed);
    const Vec2 offset = rotate_ ? Vec2{slot.offset.x * direction.x - slot.offset.y * direction.y,
                                       slot.offset.x * direction.y + slot.offset.y * direction.x}
                                : slot.offset;
    return position + offset;
}

bool FollowScript::command_due(float dt) {
    // The remainder stays: the next command is due a whole interval after this one was due,
    // not after the tick that gives it.
    command_due_ -= dt;
    if (command_due_ > 0)
        return false;
    while (command_due_ <= 0)
        command_due_ += double(follow_interval);
    return true;
}

void FollowScript::update(float dt, std::span<Agent> agents, ShowcaseLegs &legs) {
    for (std::size_t i = 0; i < lures_.size(); ++i)
        travelled_[i] = std::fmod(travelled_[i] + lures_[i].speed * dt, loop_lengths_[i]);
    if (!command_due(dt))
        return;
    for (std::size_t i = 0; i < agents.size(); ++i)
        if (!legs.released(i))
            legs.send(i, agents[i], [&] { return slot_target(i); });
}
} // namespace demo
