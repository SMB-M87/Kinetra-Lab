// The application's fingerprint, its journal and its snapshot (SMB-M87/Kinetra#426).
#include "dotio/snapshot.h"

#include <kinetra/simulation/exact_text.h>
#include <kinetra/simulation/fingerprint.h>
#include <kinetra/simulation/snapshot.h>

#include <cstddef>
#include <istream>
#include <limits>
#include <memory>
#include <ostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace dotio {

namespace {

/// The first line of a journal, with its version.
constexpr std::string_view journal_heading = "dotio-journal 1";

using kinetra::double_of;
using kinetra::double_text;
using kinetra::flag_of;
using kinetra::flag_text;
using kinetra::float_of;
using kinetra::float_text;
using kinetra::number_of;
using kinetra::point_text;

/// `line` split into words at spaces.
std::vector<std::string_view> words_of(std::string_view line) {
    std::vector<std::string_view> words;
    while (!line.empty()) {
        const auto start = line.find_first_not_of(' ');
        if (start == std::string_view::npos)
            break;
        line.remove_prefix(start);
        const auto end = std::min(line.find(' '), line.size());
        words.push_back(line.substr(0, end));
        line.remove_prefix(end);
    }
    return words;
}

void expect(const std::vector<std::string_view> &words, std::size_t count, std::string_view line) {
    if (words.size() != count)
        throw std::runtime_error("Dotio journal: malformed line '" + std::string(line) + "'");
}

/// The words of a balance: its difficulty, then every number of DifficultySettings but the
/// name, then every field of EnemyTuning. A new field of either joins it and balance_of().
std::string balance_text(Difficulty difficulty, const DifficultySettings &settings,
                         const EnemyTuning &tuning) {
    return std::to_string(int(difficulty)) + ' ' + std::to_string(settings.active_spawn_limit) + ' ' +
           float_text(settings.spawn_rate_multiplier) + ' ' + float_text(settings.crowd_load_multiplier) +
           ' ' + float_text(settings.spawn_spacing) + ' ' + float_text(settings.movement_multiplier) + ' ' +
           float_text(settings.fire_interval_multiplier) + ' ' + float_text(settings.projectile_speed) + ' ' +
           float_text(settings.prediction) + ' ' + std::to_string(settings.pursuit_cycles) + ' ' +
           std::to_string(settings.enemy_hits) + ' ' + std::to_string(int(tuning.wander)) + ' ' +
           float_text(tuning.wander_force) + ' ' + float_text(tuning.attack_force) + ' ' +
           float_text(tuning.pursue_force) + ' ' + float_text(tuning.recover_force) + ' ' +
           float_text(tuning.kamikaze_force) + ' ' + std::to_string(int(tuning.paths.smoothing)) +
           flag_text(tuning.paths.pursuit) + ' ' + std::to_string(tuning.strength);
}
/// The words balance_text() writes.
constexpr std::size_t balance_words = 20;

Difficulty difficulty_of(std::string_view word) {
    const auto value = number_of<int>(word, "difficulty");
    if (value < 0 || value > int(Difficulty::legendary))
        throw std::runtime_error("Dotio journal: unknown difficulty " + std::string(word));
    return Difficulty(value);
}

/// The balance balance_text() wrote at `words[first]`.
Balance balance_of(const std::vector<std::string_view> &words, std::size_t first) {
    const auto at = [&](std::size_t i) { return words[first + i]; };
    Balance balance(difficulty_of(at(0)));
    auto &settings = balance.settings;
    settings.active_spawn_limit = number_of<int>(at(1), "active spawn limit");
    settings.spawn_rate_multiplier = float_of(at(2), "spawn rate");
    settings.crowd_load_multiplier = float_of(at(3), "crowd load");
    settings.spawn_spacing = float_of(at(4), "spawn spacing");
    settings.movement_multiplier = float_of(at(5), "movement");
    settings.fire_interval_multiplier = float_of(at(6), "fire interval");
    settings.projectile_speed = float_of(at(7), "projectile speed");
    settings.prediction = float_of(at(8), "prediction");
    settings.pursuit_cycles = number_of<int>(at(9), "pursuit cycles");
    settings.enemy_hits = number_of<int>(at(10), "enemy hits");
    auto &tuning = balance.tuning;
    const auto wander = number_of<int>(at(11), "wander");
    if (wander < 0 || wander > int(WanderMode::path))
        throw std::runtime_error("Dotio journal: unknown wander mode");
    tuning.wander = WanderMode(wander);
    tuning.wander_force = float_of(at(12), "wander force");
    tuning.attack_force = float_of(at(13), "attack force");
    tuning.pursue_force = float_of(at(14), "pursue force");
    tuning.recover_force = float_of(at(15), "recover force");
    tuning.kamikaze_force = float_of(at(16), "kamikaze force");
    const auto smoothing = number_of<int>(at(17), "smoothing");
    if (smoothing < 0 || smoothing > int(kinetra::PathSmoothing::funnel_catmull_rom))
        throw std::runtime_error("Dotio journal: unknown path smoothing");
    tuning.paths.smoothing = kinetra::PathSmoothing(smoothing);
    tuning.paths.pursuit = flag_of(at(18));
    tuning.strength = number_of<int>(at(19), "strength");
    return balance;
}

kinetra::Vec2 point_of(const std::vector<std::string_view> &words, std::size_t first) {
    return {float_of(words[first], "point"), float_of(words[first + 1], "point")};
}

} // namespace

void Application::start_journal(std::uint32_t seed, Difficulty difficulty) noexcept {
    journal_seed_ = seed;
    journal_balance_.difficulty = difficulty;
    journal_balance_.settings = simulation_->difficulty_settings();
    journal_balance_.tuning = std::as_const(*simulation_).enemy_tuning();
    journal_.clear();
    journaled_settings_ = journal_balance_.settings;
    journaled_tuning_ = journal_balance_.tuning;
    journaled_passing_ = simulation_->passing();
    journaled_after_death_ = AfterDeath::restart;
    journaled_systems_.fill(true);
}

void Application::journal_changes() {
    const auto &settings = simulation_->difficulty_settings();
    const auto &tuning = std::as_const(*simulation_).enemy_tuning();
    if (!(settings == journaled_settings_) || !(tuning == journaled_tuning_)) {
        journal_.push_back("balance " + balance_text(journal_balance_.difficulty, settings, tuning));
        journaled_settings_ = settings;
        journaled_tuning_ = tuning;
    }
    if (simulation_->passing() != journaled_passing_) {
        journaled_passing_ = simulation_->passing();
        journal_.push_back(std::string("passing") + flag_text(journaled_passing_));
    }
    if (simulation_->after_death() != journaled_after_death_) {
        journaled_after_death_ = simulation_->after_death();
        journal_.push_back("after_death " + std::to_string(int(journaled_after_death_)));
    }
    for (std::size_t system = 0; system < GameTick::size; ++system)
        if (tick_.enabled(system) != journaled_systems_[system]) {
            journaled_systems_[system] = tick_.enabled(system);
            journal_.push_back("system " + std::to_string(system) + flag_text(journaled_systems_[system]));
        }
}

void Application::journal_frame(double elapsed, int steps, const Commands &commands,
                                const kinetra::Camera2D &camera) {
    journal_.push_back("frame " + double_text(elapsed) + ' ' + std::to_string(steps) + ' ' +
                       point_text(commands.direction) + ' ' + point_text(commands.camera_pan) + ' ' +
                       point_text(commands.aim) + flag_text(commands.shoot) + flag_text(commands.teleport) +
                       ' ' + point_text(commands.teleport_target) + ' ' + point_text(camera.position) + ' ' +
                       float_text(camera.pixels_per_unit) + ' ' + point_text(camera.viewport) +
                       flag_text(debug) + flag_text(ghost) + flag_text(invulnerable));
}

std::uint64_t Application::fingerprint() const {
    kinetra::Fingerprint hash;
    hash.add(ticks_total_);
    hash.add(simulation_->reset_count());
    hash.add(simulation_->survival_seconds());
    const auto corner = simulation_->window_corner();
    hash.add(corner.row);
    hash.add(corner.column);
    hash.add(simulation_->round_over() != nullptr);
    const auto &player = simulation_->get_player();
    hash.add(player.health);
    hash.add(player.mana);
    for (const auto *object : dotio::moving_objects(*simulation_)) {
        hash.add(object->is_active);
        hash.add(object->body.position);
        hash.add(object->body.velocity);
    }
    return hash.value();
}

void Application::store(std::ostream &out) const {
    out << journal_heading << '\n'
        << "start " << journal_seed_ << ' '
        << balance_text(journal_balance_.difficulty, journal_balance_.settings, journal_balance_.tuning)
        << '\n';
    for (const auto &line : journal_)
        out << line << '\n';
    out << "end\n";
}

std::unique_ptr<Application> Application::restored(std::istream &in) {
    std::string line;
    if (!std::getline(in, line) || line != journal_heading)
        throw std::runtime_error("Not a Dotio journal of version 1: '" + line + "'");
    if (!std::getline(in, line))
        throw std::runtime_error("Dotio journal: ends early");
    auto words = words_of(line);
    expect(words, 2 + balance_words, line);
    if (words[0] != "start")
        throw std::runtime_error("Dotio journal: expected 'start', not '" + line + "'");
    auto restored =
        std::make_unique<Application>(number_of<std::uint32_t>(words[1], "seed"), balance_of(words, 2));
    auto &application = *restored;
    for (;;) {
        if (!std::getline(in, line))
            throw std::runtime_error("Dotio journal: ends early");
        words = words_of(line);
        if (words.empty())
            throw std::runtime_error("Dotio journal: an empty line");
        const auto command = words[0];
        if (command == "end") {
            expect(words, 1, line);
            break;
        }
        auto &world = *application.simulation_;
        if (command == "frame") {
            expect(words, 21, line);
            const auto elapsed = double_of(words[1], "elapsed");
            const auto steps = number_of<int>(words[2], "steps");
            if (steps < 0)
                throw std::runtime_error("Dotio journal: negative steps");
            Commands commands;
            commands.direction = point_of(words, 3);
            commands.camera_pan = point_of(words, 5);
            commands.aim = point_of(words, 7);
            commands.shoot = flag_of(words[9]);
            commands.teleport = flag_of(words[10]);
            commands.teleport_target = point_of(words, 11);
            kinetra::Camera2D camera;
            camera.position = point_of(words, 13);
            camera.pixels_per_unit = float_of(words[15], "zoom");
            camera.viewport = point_of(words, 16);
            camera.validate();
            application.debug = flag_of(words[18]);
            application.ghost = flag_of(words[19]);
            application.invulnerable = flag_of(words[20]);
            application.play(elapsed, steps, commands, camera, true);
            application.journal_.push_back(line);
            continue;
        } else if (command == "balance") {
            expect(words, 1 + balance_words, line);
            const auto balance = balance_of(words, 1);
            world.settings() = balance.settings;
            world.enemy_tuning() = balance.tuning;
        } else if (command == "passing") {
            expect(words, 2, line);
            world.set_passing(flag_of(words[1]));
        } else if (command == "after_death") {
            expect(words, 2, line);
            const auto after = number_of<int>(words[1], "after death");
            if (after < 0 || after > int(AfterDeath::wait))
                throw std::runtime_error("Dotio journal: unknown after death");
            world.set_after_death(AfterDeath(after));
        } else if (command == "system") {
            expect(words, 3, line);
            const auto system = number_of<std::size_t>(words[1], "system");
            if (system >= GameTick::size)
                throw std::runtime_error("Dotio journal: unknown system " + std::string(words[1]));
            if (flag_of(words[2]))
                application.tick_.enable(system);
            else
                application.tick_.disable(system);
        } else
            throw std::runtime_error("Dotio journal: unknown command '" + std::string(command) + "'");
        // The restored journal names the change as the stored one did.
        application.journal_changes();
    }
    return restored;
}

void store_snapshot(std::ostream &out, const Application &application) {
    kinetra::write_snapshot_header(out, {std::string(snapshot_kind), snapshot_version,
                                         application.ticks_total(), application.fingerprint()});
    application.store(out);
}

std::unique_ptr<Application> restored_snapshot(std::istream &in) {
    const auto header = kinetra::read_snapshot_header(in, snapshot_kind);
    if (header.version != snapshot_version)
        throw std::runtime_error("Dotio snapshot version " + std::to_string(header.version) +
                                 " is not supported, only " + std::to_string(snapshot_version));
    auto application = Application::restored(in);
    kinetra::check_restored(header, *application);
    return application;
}

static_assert(kinetra::Snapshot<Application>);

} // namespace dotio
