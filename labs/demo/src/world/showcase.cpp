#include "demo/world/showcase.h"

#include <cmath>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace demo {
using kinetra::Vec2;

Showcase::Showcase(Script script, float held)
    : script_(std::move(script)),
      legs_(std::visit([](const auto &alternative) { return alternative.agent_count(); }, script_), held) {
}

Showcase Showcase::shuttle(std::vector<std::vector<Vec2>> stops, Turn turn, float pause) {
    // Holding at the first stop for the whole pause already: the first update turns.
    return {ShuttleScript(std::move(stops), turn, pause), pause};
}

Showcase Showcase::roam(std::size_t agents, kinetra::Aabb area, float pause, std::uint32_t seed) {
    // Holding for the whole pause already: the first update sends every agent.
    return {RoamScript(agents, area, pause, seed), pause};
}

Showcase Showcase::follow(std::vector<Lure> lures, std::vector<Slot> slots, bool rotate) {
    return {FollowScript(std::move(lures), std::move(slots), rotate), 0};
}

Vec2 Showcase::lure_position(std::size_t index) const {
    const auto *follow = std::get_if<FollowScript>(&script_);
    if (!follow)
        throw std::out_of_range("Only a follow script has lures");
    return follow->lure_position(index);
}

std::size_t Showcase::lure_count() const {
    const auto *follow = std::get_if<FollowScript>(&script_);
    return follow ? follow->lure_count() : 0;
}

std::span<const Vec2> Showcase::lure_loop(std::size_t index) const {
    const auto *follow = std::get_if<FollowScript>(&script_);
    if (!follow)
        throw std::out_of_range("Only a follow script has lures");
    return follow->lure_loop(index);
}

std::span<const Vec2> Showcase::stops(std::size_t index) const {
    if (index >= agent_count())
        throw std::out_of_range("Showcase agent index out of range");
    const auto *shuttle = std::get_if<ShuttleScript>(&script_);
    return shuttle ? shuttle->stops(index) : std::span<const Vec2>{};
}

std::optional<Vec2> Showcase::stop(std::size_t index) const {
    if (index >= agent_count())
        throw std::out_of_range("Showcase agent index out of range");
    const auto *shuttle = std::get_if<ShuttleScript>(&script_);
    return shuttle ? std::optional<Vec2>(shuttle->stop(index)) : std::nullopt;
}

Vec2 Showcase::slot_target(std::size_t index) const {
    const auto *follow = std::get_if<FollowScript>(&script_);
    if (!follow)
        throw std::out_of_range("Only a follow script has slots");
    return follow->slot_target(index);
}

Vec2 Showcase::slot_position(std::size_t index) const {
    const auto *follow = std::get_if<FollowScript>(&script_);
    if (!follow)
        throw std::out_of_range("Only a follow script has slots");
    return follow->slot_position(index);
}

std::optional<Vec2> Showcase::tracking_velocity(std::size_t index, const Agent &agent, Vec2 position,
                                                float max_speed) const {
    if (index >= agent_count())
        throw std::out_of_range("Showcase agent index out of range");
    const auto *follow = std::get_if<FollowScript>(&script_);
    if (!follow || !tracking_ || !agent.active() || !agent.holding() || legs_.released(index))
        return std::nullopt;
    return follow->tracking_velocity(index, position, max_speed);
}

std::span<const std::size_t> Showcase::update(float dt, std::span<Agent> agents, const SlotKeeping &keeping) {
    if (!std::isfinite(dt) || dt < 0)
        throw std::invalid_argument("A showcase advances by a finite time that is not negative");
    if (agents.size() != agent_count())
        throw std::invalid_argument("A showcase needs exactly the agents it was made for");
    legs_.begin(dt, agents);
    std::visit(
        [&](auto &script) {
            if constexpr (std::is_same_v<std::decay_t<decltype(script)>, FollowScript>)
                script.update(dt, agents, legs_, keeping);
            else
                script.update(dt, agents, legs_);
        },
        script_);
    tracking_ = keeping.assign && keeping.track;
    return legs_.commanded();
}

void Showcase::release(std::size_t index) {
    legs_.release(index);
}
} // namespace demo
