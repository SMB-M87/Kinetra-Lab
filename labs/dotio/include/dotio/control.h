#pragma once

#include "dotio/application.h"
#include "dotio/difficulty.h"
#include "dotio/zoom.h"
#include "kinetra_lab/arguments.h"

#include <kinetra/control/interpreter.h>
#include <kinetra/control/value.h>
#include <kinetra/simulation/log.h>
#include <kinetra/view/camera.h>
#include <kinetra/view/debug_steer.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace dotio {

inline constexpr std::string_view record_kind = "dotio";
inline constexpr std::uint32_t record_version = 1;

struct InspectedEnemy {
    std::size_t slot{};
    std::uint64_t generation{};
};

inline InspectedEnemy inspected_enemy(std::string_view object) {
    const auto dash = object.find('-');
    if (dash == std::string_view::npos)
        throw std::invalid_argument("Expected the enemy's slot and generation");
    const auto number = [](std::string_view text, auto zero) {
        return kinetra_lab::number_argument<decltype(zero)>(text,
                                                            "Invalid numeric argument: " + std::string(text));
    };
    return {number(object.substr(0, dash), std::size_t{}), number(object.substr(dash + 1), std::uint64_t{})};
}

inline constexpr float control_widest_view = 65536;

inline kinetra::Vec2 decimal_pair(std::span<const std::string_view> words, std::string_view usage,
                                  float lowest, float highest) {
    if (words.size() != 2)
        throw std::invalid_argument("usage: " + std::string(usage));
    const auto value = [&](std::string_view word) {
        const auto parsed = kinetra_lab::number_argument<float>(word, "not a number: " + std::string(word));
        if (!std::isfinite(parsed))
            throw std::invalid_argument("not a number: " + std::string(word));
        if (parsed < lowest || parsed > highest)
            throw std::invalid_argument("out of range: " + std::string(word));
        return parsed;
    };
    return {value(words[0]), value(words[1])};
}

inline kinetra::ControlObject observed_body(const kinetra::Body &body, kinetra::Vec2 offset) {
    const auto position = to_world(body.position + offset);
    const auto velocity = to_world(body.velocity);
    return {{"x", position.x},
            {"y", position.y},
            {"vx", velocity.x},
            {"vy", velocity.y},
            {"radius", world_length(body.radius)}};
}

inline constexpr float observed_wall_reach = 8;
inline constexpr float observed_spot_distance = Grid::cell_size / world_units;

inline std::array<kinetra::Vec2, 8> observed_directions() {
    const auto diagonal = kinetra::normalized(kinetra::Vec2{1, 1});
    return {kinetra::Vec2{1, 0},  kinetra::Vec2{diagonal.x, -diagonal.y}, kinetra::Vec2{0, -1}, -diagonal,
            kinetra::Vec2{-1, 0}, kinetra::Vec2{-diagonal.x, diagonal.y}, kinetra::Vec2{0, 1},  diagonal};
}

inline bool sees(Simulation &world, kinetra::Vec2 from, kinetra::Vec2 to) {
    kinetra::Vec2 hit{};
    return !world.grid().is_intersecting_any_cell({from, to}, hit);
}

inline int watchers(Simulation &world, kinetra::Vec2 spot) {
    int count = 0;
    for (const auto &enemy : world.get_enemies())
        count += enemy.is_active && !enemy.frozen && sees(world, enemy.body.position, spot);
    return count;
}

inline kinetra::ControlArray observed_spots(Simulation &world, kinetra::Vec2 offset) {
    const auto from = world.get_player().body.position;
    kinetra::ControlArray spots;
    for (const auto direction : observed_directions()) {
        const auto spot = from + direction * (observed_spot_distance * world_units);
        if (!sees(world, from, spot))
            continue;
        const auto point = to_world(spot + offset);
        spots.emplace_back(
            kinetra::ControlObject{{"x", point.x}, {"y", point.y}, {"watchers", watchers(world, spot)}});
    }
    return spots;
}

inline kinetra::ControlArray observed_walls(Simulation &world, kinetra::Vec2 offset) {
    const auto from = world.get_player().body.position;
    kinetra::ControlArray walls;
    for (const auto direction : observed_directions()) {
        kinetra::Vec2 hit{};
        if (!world.grid().is_intersecting_any_cell(
                {from, from + direction * (observed_wall_reach * world_units)}, hit))
            continue;
        const auto point = to_world(hit + offset);
        walls.emplace_back(kinetra::ControlObject{{"x", point.x}, {"y", point.y}});
    }
    return walls;
}

inline constexpr float observed_gift_reach = 32;

inline kinetra::ControlArray observed_gifts(const Simulation &world, kinetra::Vec2 from,
                                            kinetra::Vec2 offset) {
    kinetra::ControlArray gifts;
    for (const auto &gift : world.gifts()) {
        if (kinetra::length(gift.position - from) > observed_gift_reach * world_units)
            continue;
        const auto position = to_world(gift.position + offset);
        gifts.emplace_back(kinetra::ControlObject{{"kind", traits_of(gift.kind).name},
                                                  {"x", position.x},
                                                  {"y", position.y},
                                                  {"radius", world_length(gift.radius())}});
    }
    return gifts;
}

inline kinetra::ControlArray observed_cages(const Simulation &world, kinetra::Vec2 from,
                                            kinetra::Vec2 offset) {
    kinetra::ControlArray cages;
    for (const auto &cage : world.cages().all()) {
        if (kinetra::length(cage.position - from) > observed_gift_reach * world_units)
            continue;
        const auto position = to_world(cage.position + offset);
        cages.emplace_back(kinetra::ControlObject{{"x", position.x},
                                                  {"y", position.y},
                                                  {"radius", world_length(Cages::radius)},
                                                  {"empty", cage.opened}});
    }
    return cages;
}

inline kinetra::ControlValue observed_ally(const Ally &ally, kinetra::Vec2 offset) {
    if (!ally.is_active)
        return nullptr;
    auto seen = observed_body(ally.body, offset);
    seen.push_back({"state", ally.label()});
    seen.push_back({"health", ally.hits_left()});
    seen.push_back({"max_health", Ally::full_hits});
    return seen;
}

inline kinetra::ControlValue observed_hunter(const Simulation &world, kinetra::Vec2 offset) {
    const auto &call = world.hunts().call();
    if (!call)
        return nullptr;
    const auto from = to_world(world.place_of(call->from) + offset);
    return kinetra::ControlObject{
        {"x", from.x}, {"y", from.y}, {"seconds", call->arrives - world.survival_seconds()}};
}

inline std::string_view death_reason(DeathCause cause) {
    switch (cause) {
    case DeathCause::arrow:
        return "arrow";
    case DeathCause::kamikaze:
        return "kamikaze";
    case DeathCause::hunter:
        return "hunter";
    }
    throw std::invalid_argument("Unknown Dotio death cause");
}

inline kinetra::ControlValue observation(Application &application, bool over) {
    auto &world = application.simulation();
    const auto offset = world.world_offset();
    const auto &player = world.get_player();
    auto seen = observed_body(player.body, offset);
    seen.push_back({"health", player.health});
    seen.push_back({"max_health", player.max_health});
    seen.push_back({"bolt_speed", world_length(player.shot_speed())});
    seen.push_back({"mana", player.mana});
    seen.push_back({"max_mana", player.max_mana});
    seen.push_back({"cooldown", player.cooldown});
    seen.push_back({"top_speed", world_length(player.settling_speed(player.speed))});
    seen.push_back({"settle_ticks", player.settling_speed(1)});
    kinetra::ControlArray enemies;
    auto &tracked = world.get_enemies();
    for (std::size_t slot = 0; slot < tracked.get_size(); ++slot) {
        const auto &enemy = tracked.get_instances()[slot];
        if (!enemy.is_active)
            continue;
        auto each = observed_body(enemy.body, offset);
        each.insert(each.begin(), {"id", std::to_string(slot) + "-" + std::to_string(enemy.generation())});
        each.push_back({"state", enemy.state_traits().label});
        each.push_back({"frozen", enemy.frozen});
        each.push_back({"elite", enemy.elite()});
        each.push_back({"hits", enemy.hits_remaining});
        each.push_back({"sight", sees(world, player.body.position, enemy.body.position)});
        enemies.emplace_back(std::move(each));
    }
    kinetra::ControlArray arrows;
    for (const auto &arrow : world.get_arrows())
        if (arrow.is_active)
            arrows.emplace_back(observed_body(arrow.body, offset));
    return kinetra::ControlObject{{"player", std::move(seen)},
                                  {"enemies", std::move(enemies)},
                                  {"arrows", std::move(arrows)},
                                  {"walls", observed_walls(world, offset)},
                                  {"spots", observed_spots(world, offset)},
                                  {"gifts", observed_gifts(world, player.body.position, offset)},
                                  {"cages", observed_cages(world, player.body.position, offset)},
                                  {"ally", observed_ally(world.ally(), offset)},
                                  {"hunter", observed_hunter(world, offset)},
                                  {"round", kinetra::ControlObject{{"seconds", world.survival_seconds()},
                                                                   {"kills", world.round_kills()},
                                                                   {"over", over}}}};
}

inline kinetra::ControlOutcome round_outcome(const Simulation &world) {
    const auto &last = world.last_round();
    if (!last)
        return {.ended = false,
                .reason = "",
                .numbers = {{"seconds", world.survival_seconds()},
                            {"kills", double(world.round_kills())},
                            {"counts", world.round_counts() ? 1.0 : 0.0}}};
    return {.ended = true,
            .reason = std::string(death_reason(last->cause)),
            .numbers = {{"seconds", double(last->numbers.seconds_survived)},
                        {"kills", double(last->numbers.kills)},
                        {"counts", last->counts() ? 1.0 : 0.0}}};
}

class ControlledRun {
  public:
    ControlledRun(std::uint32_t seed, Difficulty difficulty, kinetra::Log *log = nullptr)
        : application_(std::make_unique<Application>(seed, difficulty)), log_(log) {
        camera_.pixels_per_unit = initial_zoom;
    }
    ControlledRun(const ControlledRun &) = delete;
    ControlledRun &operator=(const ControlledRun &) = delete;

    std::unique_ptr<ControlledRun> branch(std::uint32_t dice) const {
        std::unique_ptr<ControlledRun> made(new ControlledRun(application_->copy()));
        made->application().simulation().roll_anew(dice);
        made->commands_ = commands_;
        made->first_end_ = first_end_;
        made->camera_ = camera_;
        made->ticks_ = ticks_;
        return made;
    }

    Application &application() { return *application_; }
    kinetra::TimeControl &time() { return application_->time(); }
    std::uint64_t ticks() const { return ticks_; }
    std::uint64_t fingerprint() const { return application_->fingerprint(); }
    bool quit() const { return quit_; }
    const bool &quit_flag() const { return quit_; }

    kinetra::ControlTarget target() {
        return {.rows =
                    [this] {
                        auto rows = application_->debug_entries();
                        if (log_)
                            kinetra::log_swaps(rows, *log_);
                        return rows;
                    },
                .time = &application_->time(),
                .tick = [this] { return ticks_; },
                .inspect =
                    [this](std::string_view object) {
                        const auto enemy = inspected_enemy(object);
                        return application_->inspect_enemy(enemy.slot, enemy.generation);
                    },
                .log = log_,
                .quit = [this] { quit_ = true; },
                .commands = commands(),
                .outcome =
                    [this] { return first_end_ ? *first_end_ : round_outcome(application_->simulation()); }};
    }

    const Commands &commands_held() const { return commands_; }
    kinetra::Vec2 view() const { return camera_.viewport; }

    void frame() {
        auto sent = commands_;
        const auto corner = application_->simulation().window_corner();
        if (sent.shoot && (corner.row != 0 || corner.column != 0))
            sent.aim = commands_.aim - to_world(application_->simulation().world_offset());
        application_->advance(Application::tick_seconds, sent, camera_);
        ticks_ += application_->ticks_run();
        if (!first_end_) {
            auto outcome = round_outcome(application_->simulation());
            if (outcome.ended)
                first_end_ = std::move(outcome);
        }
        if (log_)
            log_->set_time({ticks_, 0});
    }

  private:
    explicit ControlledRun(std::unique_ptr<Application> application) : application_(std::move(application)) {}

    std::vector<kinetra::ControlCommand> commands() {
        constexpr float widest = std::numeric_limits<float>::max();
        return {
            {"go",
             [this](std::span<const std::string_view> words) {
                 commands_.direction = decimal_pair(words, "go <x> <y>", -1, 1);
             }},
            {"shoot",
             [this](std::span<const std::string_view> words) {
                 commands_.aim = decimal_pair(words, "shoot <x> <y>", -widest, widest);
                 commands_.shoot = true;
             }},
            {"cease",
             [this](std::span<const std::string_view> words) {
                 if (!words.empty())
                     throw std::invalid_argument("usage: cease");
                 commands_.shoot = false;
                 commands_.aim = {};
             }},
            {.name = "observe",
             .query =
                 [this](std::span<const std::string_view> words) {
                     if (!words.empty())
                         throw std::invalid_argument("usage: observe");
                     return observation(*application_, first_end_.has_value());
                 }},
            {"view",
             [this](std::span<const std::string_view> words) {
                 camera_.viewport = decimal_pair(words, "view <width> <height>", 0, control_widest_view);
             }},
        };
    }

    std::unique_ptr<Application> application_;
    Commands commands_{};
    std::optional<kinetra::ControlOutcome> first_end_{};
    kinetra::Camera2D camera_{};
    kinetra::Log *log_{};
    std::uint64_t ticks_{};
    bool quit_{};
};

}
