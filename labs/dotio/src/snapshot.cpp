#include "dotio/snapshot.h"
#include "dotio/ai/passing.h"
#include "dotio/ai/pursuit_search.h"
#include "dotio/ai/state.h"
#include "dotio/application.h"
#include "dotio/difficulty.h"
#include "dotio/entities/ally.h"
#include "dotio/entities/cages.h"
#include "dotio/entities/crates.h"
#include "dotio/entities/enemy.h"
#include "dotio/entities/hunts.h"
#include "dotio/entities/pickups.h"
#include "dotio/entities/player.h"
#include "dotio/entities/projectiles.h"
#include "dotio/entities/weapon.h"
#include "dotio/navigation/grid.h"
#include "dotio/round.h"
#include "dotio/simulation.h"

#include <kinetra/simulation/clock.h>
#include <kinetra/simulation/fingerprint.h>
#include <kinetra/simulation/physics.h>
#include <kinetra/simulation/random.h>
#include <kinetra/simulation/snapshot.h>
#include <kinetra/simulation/state_text.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <istream>
#include <memory>
#include <optional>
#include <ostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace dotio {

using kinetra::StateReader;
using kinetra::StateWriter;

namespace {

constexpr std::string_view state_tag = "dotio-state";
constexpr std::uint32_t state_version = 4;

[[noreturn]] void invalid(const std::string &what) {
    throw std::runtime_error("Invalid dotio state: " + what);
}

void write(StateWriter &out, math::GridEntry cell) {
    out << cell.row << cell.column;
}
math::GridEntry read_cell(StateReader &in) {
    const int row = in.value<int>();
    const int column = in.value<int>();
    return {row, column};
}
void write(StateWriter &out, const std::optional<math::GridEntry> &cell) {
    out << cell.has_value();
    if (cell)
        write(out, *cell);
}
std::optional<math::GridEntry> read_optional_cell(StateReader &in) {
    if (!in.value<bool>())
        return std::nullopt;
    return read_cell(in);
}

void store_object(StateWriter &out, const StaticObject &object) {
    out.line("object") << object.is_active;
    kinetra::store_state(out, object.body);
}
void restore_object(StateReader &in, StaticObject &object) {
    in.line("object") >> object.is_active;
    kinetra::restore_state(in, object.body);
}

template <class T, std::size_t Size>
void store_pool(StateWriter &out, std::string_view tag, const TrackerData<T, Size> &pool) {
    out.line(tag) << pool.next();
    for (std::size_t i = 0; i < Size; ++i)
        pool.at(i).store_state(out);
}
template <class T, std::size_t Size>
void restore_pool(StateReader &in, std::string_view tag, TrackerData<T, Size> &pool) {
    const auto next = in.line(tag).value<std::size_t>();
    if (next >= Size)
        invalid(std::string(tag) + " next slot");
    in.end_line();
    pool.get_tracker().set_next(next);
    for (std::size_t i = 0; i < Size; ++i)
        pool[i].restore_state(in);
}

enum class StoredLevel { none, usual_weights, own_weights };

StoredLevel stored_level(const std::optional<StrengthLevel> &level) {
    if (!level)
        return StoredLevel::none;
    auto usual = *level;
    usual.set_weights(pursuit_weights);
    return *level == usual ? StoredLevel::usual_weights : StoredLevel::own_weights;
}
void store_level(StateWriter &out, const StrengthLevel &level) {
    out << level.group_size << level.budget << level.monte_carlo_from << level.noise
        << level.reaction_decisions;
    if (stored_level(level) == StoredLevel::own_weights)
        out << level.territory_weight << level.exits_weight << level.distance_weight;
}
StrengthLevel read_level(StateReader &in, StoredLevel stored) {
    StrengthLevel level{};
    in >> level.group_size >> level.budget >> level.monte_carlo_from >> level.noise >>
        level.reaction_decisions;
    if (stored == StoredLevel::own_weights)
        in >> level.territory_weight >> level.exits_weight >> level.distance_weight;
    if (!valid_weights(level.weights()))
        invalid("pursuit weights");
    return level;
}

void store_balance(StateWriter &out, const Balance &balance) {
    const auto &s = balance.settings;
    out.line("balance") << balance.difficulty << s.active_spawn_limit << s.spawn_rate_multiplier
                        << s.crowd_load_multiplier << s.spawn_spacing << s.movement_multiplier
                        << s.fire_interval_multiplier << s.projectile_speed << s.prediction
                        << s.pursuit_cycles << s.enemy_hits << s.kill_gift_chance << s.first_elite_share
                        << s.later_elite_share << s.first_hunter_seconds << s.later_hunter_seconds;
    const auto &t = balance.tuning;
    out.line("tuning") << t.wander << t.wander_force << t.attack_force << t.pursue_force << t.recover_force
                       << t.kamikaze_force << t.hunt_force << t.paths.smoothing << t.paths.pursuit
                       << t.strength;
}
Balance restore_balance(StateReader &in) {
    in.line("balance");
    Balance balance(in.choice(Difficulty::legendary));
    auto &s = balance.settings;
    in >> s.active_spawn_limit >> s.spawn_rate_multiplier >> s.crowd_load_multiplier >> s.spawn_spacing >>
        s.movement_multiplier >> s.fire_interval_multiplier >> s.projectile_speed >> s.prediction >>
        s.pursuit_cycles >> s.enemy_hits >> s.kill_gift_chance >> s.first_elite_share >>
        s.later_elite_share >> s.first_hunter_seconds >> s.later_hunter_seconds;
    auto &t = balance.tuning;
    in.line("tuning");
    t.wander = in.choice(WanderMode::path);
    in >> t.wander_force >> t.attack_force >> t.pursue_force >> t.recover_force >> t.kamikaze_force >>
        t.hunt_force;
    t.paths.smoothing = in.choice(kinetra::PathSmoothing::fillet);
    in >> t.paths.pursuit >> t.strength;
    try {
        validate(s);
        validate(t);
    } catch (const std::invalid_argument &error) {
        invalid(std::string("balance: ") + error.what());
    }
    return balance;
}

void store_shelter(StateWriter &out, const std::optional<ShelterSearch> &shelter) {
    out << shelter.has_value();
    if (shelter)
        out << shelter->enemy_cell << shelter->player_cell << shelter->fear << shelter->walls
            << shelter->generation;
}
std::optional<ShelterSearch> read_shelter(StateReader &in) {
    if (!in.value<bool>())
        return std::nullopt;
    ShelterSearch shelter{};
    in >> shelter.enemy_cell >> shelter.player_cell >> shelter.fear >> shelter.walls >> shelter.generation;
    return shelter;
}

}

void Weapon::store_state(StateWriter &out) const {
    out.line("weapon") << arrows_fired_ << cooldown_;
}
void Weapon::restore_state(StateReader &in) {
    in.line("weapon") >> arrows_fired_ >> cooldown_;
}

void Arrow::store_state(StateWriter &out) const {
    store_object(out, *this);
}
void Arrow::restore_state(StateReader &in) {
    restore_object(in, *this);
}
void Bolt::store_state(StateWriter &out) const {
    store_object(out, *this);
}
void Bolt::restore_state(StateReader &in) {
    restore_object(in, *this);
}

void Enemy::store_state(StateWriter &out) const {
    store_object(out, *this);
    weapon_.store_state(out);
    out.line("enemy") << generation_ << target << target_velocity << pursuit_goal << passing_target << fear
                      << hits_remaining << line_of_sight << invulnerable << frozen << wander_heading
                      << wander_side << elite_ << full_hits_;
    write(out, route_via);
    out << states_.index();
    if (const auto *pursue = states_.get_if<Pursue>())
        out << pursue->cycles_used;
    if (const auto *hunt = states_.get_if<Hunt>())
        out << hunt->touch_wait;
    store_shelter(out, states_.memory<Recover>().failed_shelter);
    route.store_state(out);
}
void Enemy::restore_state(StateReader &in) {
    restore_object(in, *this);
    weapon_.restore_state(in);
    in.line("enemy") >> generation_ >> target >> target_velocity >> pursuit_goal >> passing_target >> fear >>
        hits_remaining >> line_of_sight >> invulnerable >> frozen >> wander_heading >> wander_side >>
        elite_ >> full_hits_;
    route_via = read_optional_cell(in);
    const auto state = in.value<std::size_t>();
    std::optional<int> count;
    if (state == EnemyStates::index_of<Pursue> || state == EnemyStates::index_of<Hunt>)
        count = in.value<int>();
    Recover::Memory memory{read_shelter(in)};
    switch (state) {
    case EnemyStates::index_of<Wander>:
        states_ = EnemyStates{Wander{}};
        break;
    case EnemyStates::index_of<Attack>:
        states_ = EnemyStates{Attack{}};
        break;
    case EnemyStates::index_of<Pursue>:
        states_ = EnemyStates{Pursue{*count}};
        break;
    case EnemyStates::index_of<Recover>:
        states_ = EnemyStates{Recover{memory}};
        break;
    case EnemyStates::index_of<Kamikaze>:
        states_ = EnemyStates{Kamikaze{}};
        break;
    case EnemyStates::index_of<Hunt>:
        states_ = EnemyStates{Hunt{*count}};
        break;
    default:
        invalid("an enemy's state");
    }
    states_.memory<Recover>() = memory;
    route.restore_state(in);
    steering_ = separation_ = wanted_ = {};
    steered_passing_ = false;
    searched_.reset();
    contacts_.clear();
}

void Player::store_state(StateWriter &out) const {
    store_object(out, *this);
    out.line("player") << speed << health << max_health << mana << max_mana << cooldown << max_cooldown
                       << bolt_speed << kills << max_bullet_kills << heading;
}
void Player::restore_state(StateReader &in) {
    restore_object(in, *this);
    in.line("player") >> speed >> health >> max_health >> mana >> max_mana >> cooldown >> max_cooldown >>
        bolt_speed >> kills >> max_bullet_kills >> heading;
}

void Grid::store_state(StateWriter &out) const {
    raster_.store_state(out);
}
void Grid::restore_state(StateReader &in) {
    raster_.restore_state(in);
}

void Crates::store_state(StateWriter &out) const {
    out.count("crates", crates_.size());
    for (const auto &crate : crates_) {
        out.line("crate") << crate.row << crate.column << crate.hits << crate.gift.has_value();
        if (crate.gift)
            out << *crate.gift;
        kinetra::store_state(out, crate.body);
    }
    out.count("crates.broken", broken_.size());
    for (const auto &cell : broken_)
        write(out.line("broken"), cell);
}
void Crates::restore_state(StateReader &in) {
    std::vector<Crate> crates(in.count("crates"));
    for (auto &crate : crates) {
        in.line("crate") >> crate.row >> crate.column >> crate.hits;
        if (in.value<bool>())
            crate.gift = in.choice(GiftKind::health);
        kinetra::restore_state(in, crate.body);
    }
    std::vector<math::GridEntry> broken(in.count("crates.broken"));
    for (auto &cell : broken)
        cell = read_cell(in.line("broken"));
    crates_ = std::move(crates);
    broken_ = std::move(broken);
}

void Pickups::store_state(StateWriter &out) const {
    out.count("gifts", gifts_.size());
    for (const auto &gift : gifts_) {
        out.line("gift") << gift.kind << gift.position << gift.lasts << gift.ticks_left << gift.large;
        write(out, gift.dead_end);
    }
    out.count("gifts.taken", taken_.size());
    for (const auto &cell : taken_)
        write(out.line("taken"), cell);
    out.line("gifts.aid") << low_mana_ticks_ << aid_pause_;
}
void Pickups::restore_state(StateReader &in) {
    std::vector<Gift> gifts(in.count("gifts"));
    for (auto &gift : gifts) {
        in.line("gift");
        gift.kind = in.choice(GiftKind::health);
        in >> gift.position >> gift.lasts >> gift.ticks_left >> gift.large;
        gift.dead_end = read_optional_cell(in);
    }
    std::vector<math::GridEntry> taken(in.count("gifts.taken"));
    for (auto &cell : taken)
        cell = read_cell(in.line("taken"));
    in.line("gifts.aid") >> low_mana_ticks_ >> aid_pause_;
    gifts_ = std::move(gifts);
    taken_ = std::move(taken);
}

void Cages::store_state(StateWriter &out) const {
    out.count("cages", cages_.size());
    for (const auto &cage : cages_) {
        out.line("cage") << cage.position << cage.opened;
        write(out, cage.cell);
    }
    out.count("cages.opened", opened_.size());
    for (const auto &cell : opened_)
        write(out.line("opened"), cell);
}
void Cages::restore_state(StateReader &in) {
    std::vector<Cage> cages(in.count("cages"));
    for (auto &cage : cages) {
        in.line("cage") >> cage.position >> cage.opened;
        cage.cell = read_cell(in);
    }
    std::vector<math::GridEntry> opened(in.count("cages.opened"));
    for (auto &cell : opened)
        cell = read_cell(in.line("opened"));
    cages_ = std::move(cages);
    opened_ = std::move(opened);
}

void Ally::store_state(StateWriter &out) const {
    store_object(out, *this);
    const auto *fall = states_.get_if<Fall>();
    out.line("ally") << states_.index() << (fall ? fall->ticks_left : 0) << hits_left_ << shot_wait_
                     << gift_wait_ << facing_;
    route_.store_state(out);
}
void Ally::restore_state(StateReader &in) {
    restore_object(in, *this);
    const auto state = in.line("ally").value<std::size_t>();
    const auto ticks_left = in.value<int>();
    switch (state) {
    case AllyStates::index_of<Held>:
        states_ = AllyStates{Held{}};
        break;
    case AllyStates::index_of<Follow>:
        states_ = AllyStates{Follow{}};
        break;
    case AllyStates::index_of<Fight>:
        states_ = AllyStates{Fight{}};
        break;
    case AllyStates::index_of<Fall>:
        states_ = AllyStates{Fall{ticks_left}};
        break;
    default:
        invalid("the ally's state");
    }
    in >> hits_left_ >> shot_wait_ >> gift_wait_ >> facing_;
    route_.restore_state(in);
}

void Hunts::store_state(StateWriter &out) const {
    out.line("hunts") << rests_since_ << came_ << slot_.has_value();
    if (slot_)
        out << *slot_;
    out << call_.has_value();
    if (call_) {
        write(out, call_->from);
        out << call_->arrives;
    }
}
void Hunts::restore_state(StateReader &in, std::size_t enemy_slots) {
    in.line("hunts") >> rests_since_ >> came_;
    slot_.reset();
    if (in.value<bool>())
        slot_ = in.value<std::size_t>();
    if (slot_ && *slot_ >= enemy_slots)
        invalid("the hunter's slot");
    call_.reset();
    if (in.value<bool>()) {
        const auto from = read_cell(in);
        call_ = {from, in.value<double>()};
    }
}

void Projectiles::store_state(StateWriter &out) const {
    store_pool(out, "arrows", arrows_);
    store_pool(out, "bolts", bolts_);
    store_pool(out, "bolts.ally", ally_bolts_);
    out.line("projectiles") << enemies_moved_;
    if (enemies_moved_)
        out.list("projectiles.previous",
                 std::vector(previous_enemy_positions_.begin(), previous_enemy_positions_.end()));
}
void Projectiles::restore_state(StateReader &in) {
    restore_pool(in, "arrows", arrows_);
    restore_pool(in, "bolts", bolts_);
    restore_pool(in, "bolts.ally", ally_bolts_);
    in.line("projectiles") >> enemies_moved_;
    if (enemies_moved_) {
        const auto previous =
            in.list<kinetra::Vec2>("projectiles.previous", previous_enemy_positions_.size());
        if (previous.size() != previous_enemy_positions_.size())
            invalid("projectiles.previous count");
        std::copy(previous.begin(), previous.end(), previous_enemy_positions_.begin());
    }
}

void EnemyPassing::store_state(StateWriter &out) const {
    out.line("passing") << on_;
    coordinator_.store_state(out);
    out.list("passing.generations", std::vector(generations_.begin(), generations_.end()));
}
void EnemyPassing::restore_state(StateReader &in) {
    in.line("passing") >> on_;
    coordinator_.restore_state(in);
    const auto generations = in.list<std::uint64_t>("passing.generations", generations_.size());
    if (generations.size() != generations_.size())
        invalid("passing.generations count");
    std::copy(generations.begin(), generations.end(), generations_.begin());
    events_.clear();
}

void PursuitPlanner::store_state(StateWriter &out) const {
    out.line("pursuit") << ring_.size();
    for (const auto &cell : ring_)
        write(out, cell);
    out << goals_set_ << stored_level(override_);
    if (override_)
        store_level(out, *override_);
    out << window_.has_value();
    if (window_) {
        write(out, window_->center());
        out << window_->revision();
    }
    out << stored_level(key_ ? std::optional(key_->level) : std::nullopt);
    if (key_) {
        out << key_->player;
        store_level(out, key_->level);
        out.list("pursuit.members", key_->members);
    }
    out.line("pursuit.plan") << plan_.depth << plan_.value << plan_.nodes << plan_.monte_carlo;
    out.list("pursuit.goals", plan_.goals);
    out.count("pursuit.line", plan_.line.size());
    for (const auto &move : plan_.line)
        out.line("pursuit.move") << move.mover << move.round << move.vertex;
    out.count("pursuit.paths", plan_.paths.size());
    for (const auto &path : plan_.paths)
        out.list("pursuit.path", path);
    out.list("pursuit.slots", planned_slots_);
    out.line("pursuit.group") << group_.has_value();
    if (group_) {
        write(out, group_->player_cell);
        out.list("pursuit.group_slots", group_->slots);
    }
}
void PursuitPlanner::restore_state(StateReader &in, const Grid &grid, std::size_t enemy_slots) {
    std::vector<std::optional<math::GridEntry>> ring(in.line("pursuit").value<std::size_t>());
    if (ring.size() > ring_size)
        invalid("pursuit ring");
    for (auto &cell : ring)
        cell = read_optional_cell(in);
    const auto goals_set = in.value<bool>();
    std::optional<StrengthLevel> level;
    if (const auto stored = in.choice(StoredLevel::own_weights); stored != StoredLevel::none)
        level = read_level(in, stored);
    std::optional<SearchWindow> window;
    if (in.value<bool>()) {
        const auto center = read_cell(in);
        window.emplace(grid, center, in.value<std::uint64_t>());
    }
    std::optional<Key> key;
    if (const auto stored = in.choice(StoredLevel::own_weights); stored != StoredLevel::none) {
        Key read;
        in >> read.player;
        read.level = read_level(in, stored);
        read.members = in.list<std::size_t>("pursuit.members");
        key = std::move(read);
    }
    PursuitPlan plan;
    in.line("pursuit.plan") >> plan.depth >> plan.value >> plan.nodes >> plan.monte_carlo;
    plan.goals = in.list<std::size_t>("pursuit.goals");
    for (auto left = in.count("pursuit.line"); left > 0; --left) {
        PursuitMove move;
        in.line("pursuit.move") >> move.mover >> move.round >> move.vertex;
        plan.line.push_back(move);
    }
    plan.paths.resize(in.count("pursuit.paths"));
    for (auto &path : plan.paths)
        path = in.list<std::size_t>("pursuit.path");
    auto slots = in.list<std::size_t>("pursuit.slots");
    std::optional<math::GridEntry> group_cell;
    std::vector<std::size_t> group_slots;
    if (in.line("pursuit.group").value<bool>()) {
        group_cell = read_cell(in);
        group_slots = in.list<std::size_t>("pursuit.group_slots");
    }
    const auto vertices = window ? window->vertex_count() : 0;
    const auto in_window = [&](const std::vector<std::size_t> &list) {
        return std::all_of(list.begin(), list.end(), [&](std::size_t v) { return v < vertices; });
    };
    bool fits =
        in_window(plan.goals) && plan.paths.size() == slots.size() && plan.goals.size() == slots.size();
    for (const auto &path : plan.paths)
        fits = fits && !path.empty() && in_window(path);
    std::size_t round = 0;
    for (const auto &move : plan.line) {
        fits = fits && move.vertex < vertices && move.mover <= slots.size() &&
               move.round >= std::max<std::size_t>(round, 1) && move.round <= round + 1;
        round = move.round;
    }
    if (group_cell)
        fits = fits && key && window && window->vertex(*group_cell) && !slots.empty() &&
               std::ranges::is_permutation(group_slots, slots);
    for (const auto slot : slots)
        fits = fits && slot < enemy_slots;
    if (!fits)
        invalid("a pursuit plan outside its window or pool");
    ring_ = std::move(ring);
    goals_set_ = goals_set;
    override_ = level;
    window_ = std::move(window);
    ranking_.reset();
    key_ = std::move(key);
    plan_ = std::move(plan);
    planned_slots_ = std::move(slots);
    group_.reset();
    if (group_cell)
        group_ = group_of(std::move(group_slots), *group_cell);
}

void Simulation::store(std::ostream &out) const {
    StateWriter state(out);
    state.line(state_tag) << state_version << seed_ << after_death_;
    store_balance(state, balance_);
    state.line("world") << spawn_credit_ << survival_seconds_ << resets_ << smoothing_fallbacks_
                        << offset_row_ << offset_column_ << waiting_ << round_kills_ << highest_bolt_speed_
                        << round_ticks_ << trace_count_ << invulnerable_used_ << balance_changed_
                        << table_filled_;
    state.list("resident", std::vector(resident_cells_.begin(), resident_cells_.end()));
    state.list("trace", std::vector(trace_.begin(), trace_.end()));
    state.line("round") << last_round_.has_value();
    if (last_round_) {
        const auto &r = *last_round_;
        state << r.numbers.difficulty << r.numbers.seconds_survived << r.numbers.kills
              << r.numbers.highest_bolt_speed << r.cause << r.from << r.invulnerable_used
              << r.balance_changed;
        state.list("round.trace", std::vector(r.health_trace.begin(), r.health_trace.end()));
    }
    kinetra::store_state(state, "random.population", random_.population);
    kinetra::store_state(state, "random.wander", random_.wander);
    kinetra::store_state(state, "random.behavior", random_.behavior);
    kinetra::store_state(state, "random.placement", random_.placement);
    kinetra::store_state(state, "random.search", random_.search);
    kinetra::store_state(state, "random.gifts", random_.gifts);
    kinetra::store_state(state, "random.elites", random_.elites);
    kinetra::store_state(state, "random.allies", random_.allies);
    kinetra::store_state(state, "random.hunter", random_.hunter);
    player_.store_state(state);
    ghost_.store_state(state);
    store_pool(state, "enemies", enemies_);
    grid_.store_state(state);
    crates_.store_state(state);
    pickups_.store_state(state);
    cages_.store_state(state);
    ally_.store_state(state);
    projectiles_.store_state(state);
    passing_.store_state(state);
    pursuit_.store_state(state);
    hunter_pursuit_.store_state(state);
    hunts_.store_state(state);
    state.line("end");
}

void Simulation::restore(std::istream &in) {
    StateReader state(in);
    const auto version = state.line(state_tag).value<std::uint32_t>();
    if (version != state_version)
        invalid("version " + std::to_string(version) + " is not supported, only " +
                std::to_string(state_version));
    moments_.clear();
    state >> seed_;
    after_death_ = state.choice(AfterDeath::wait);
    balance_ = restore_balance(state);
    state.line("world") >> spawn_credit_ >> survival_seconds_ >> resets_ >> smoothing_fallbacks_ >>
        offset_row_ >> offset_column_ >> waiting_ >> round_kills_ >> highest_bolt_speed_ >> round_ticks_ >>
        trace_count_ >> invulnerable_used_ >> balance_changed_ >> table_filled_;
    const auto resident = state.list<int>("resident", resident_cells_.size());
    const auto trace = state.list<float>("trace", trace_.size());
    if (resident.size() != resident_cells_.size() || trace.size() != trace_.size())
        invalid("resident cells or trace count");
    std::copy(resident.begin(), resident.end(), resident_cells_.begin());
    std::copy(trace.begin(), trace.end(), trace_.begin());
    if (state.line("round").value<bool>()) {
        RoundEnd r;
        r.numbers.difficulty = state.choice(Difficulty::legendary);
        state >> r.numbers.seconds_survived >> r.numbers.kills >> r.numbers.highest_bolt_speed;
        r.cause = state.choice(DeathCause::hunter);
        state >> r.from >> r.invulnerable_used >> r.balance_changed;
        const auto health = state.list<float>("round.trace", r.health_trace.size());
        if (health.size() != r.health_trace.size())
            invalid("round trace count");
        std::copy(health.begin(), health.end(), r.health_trace.begin());
        last_round_ = r;
    } else {
        last_round_.reset();
    }
    kinetra::restore_state(state, "random.population", random_.population);
    kinetra::restore_state(state, "random.wander", random_.wander);
    kinetra::restore_state(state, "random.behavior", random_.behavior);
    kinetra::restore_state(state, "random.placement", random_.placement);
    kinetra::restore_state(state, "random.search", random_.search);
    kinetra::restore_state(state, "random.gifts", random_.gifts);
    kinetra::restore_state(state, "random.elites", random_.elites);
    kinetra::restore_state(state, "random.allies", random_.allies);
    kinetra::restore_state(state, "random.hunter", random_.hunter);
    player_.restore_state(state);
    ghost_.restore_state(state);
    restore_pool(state, "enemies", enemies_);
    grid_.restore_state(state);
    crates_.restore_state(state);
    pickups_.restore_state(state);
    cages_.restore_state(state);
    ally_.restore_state(state);
    projectiles_.restore_state(state);
    passing_.restore_state(state);
    pursuit_.restore_state(state, grid_, decltype(enemies_)::capacity);
    hunter_pursuit_.restore_state(state, grid_, decltype(enemies_)::capacity);
    hunts_.restore_state(state, decltype(enemies_)::capacity);
    state.line("end");
    state.end_line();
}

std::uint64_t Simulation::fingerprint() const {
    kinetra::Fingerprint hash;
    const auto add_object = [&](const StaticObject &object) {
        hash.add(object.is_active);
        if (!object.is_active)
            return;
        hash.add(object.body.position);
        hash.add(object.body.velocity);
    };
    add_object(player_);
    hash.add(player_.health);
    hash.add(player_.kills);
    for (std::size_t i = 0; i < decltype(enemies_)::capacity; ++i) {
        const auto &enemy = enemies_.at(i);
        add_object(enemy);
        hash.add(enemy.generation());
        if (enemy.is_active)
            hash.add(enemy.states().index());
        if (enemy.is_active && (enemy.elite() || enemy.hunter()))
            hash.add(enemy.hits_remaining);
    }
    if (const auto *hunting = hunter()) {
        hash.add(hunting->states().get_if<Hunt>()->touch_wait);
        hash.add(hunting->weapon().cooldown());
    }
    if (const auto &call = hunts_.call()) {
        hash.add(call->from.row);
        hash.add(call->from.column);
        hash.add(call->arrives);
    }
    const auto &arrows = projectiles_.arrow_pool();
    for (std::size_t i = 0; i < std::remove_cvref_t<decltype(arrows)>::capacity; ++i)
        add_object(arrows.at(i));
    const auto &bolts = projectiles_.bolt_pool();
    for (std::size_t i = 0; i < std::remove_cvref_t<decltype(bolts)>::capacity; ++i)
        add_object(bolts.at(i));
    for (const auto &gift : pickups_.all()) {
        hash.add(static_cast<int>(gift.kind));
        hash.add(gift.position);
        hash.add(gift.ticks_left);
        if (gift.large)
            hash.add(gift.large);
    }
    for (const auto &cell : pickups_.taken()) {
        hash.add(cell.row);
        hash.add(cell.column);
    }
    for (const auto &crate : crates_.all())
        if (crate.hits > 0) {
            hash.add(crate.row);
            hash.add(crate.column);
            hash.add(crate.hits);
        }
    for (const auto &cell : crates_.broken()) {
        hash.add(cell.row);
        hash.add(cell.column);
    }
    if (ally_.is_active) {
        add_object(ally_);
        hash.add(ally_.states().index());
        hash.add(ally_.hits_left());
        hash.add(ally_.shot_wait());
        hash.add(ally_.gift_wait());
    }
    const auto &ally_bolts = projectiles_.ally_bolt_pool();
    for (std::size_t i = 0; i < std::remove_cvref_t<decltype(ally_bolts)>::capacity; ++i)
        if (ally_bolts.at(i).is_active)
            add_object(ally_bolts.at(i));
    for (const auto &cell : cages_.opened()) {
        hash.add(cell.row);
        hash.add(cell.column);
    }
    hash.add(pickups_.low_mana_ticks());
    hash.add(pickups_.aid_pause());
    hash.add(grid_.revision());
    hash.add(offset_row_);
    hash.add(offset_column_);
    hash.add(survival_seconds_);
    hash.add(waiting_);
    hash.add(resets_);
    return hash.value();
}

void Application::store(std::ostream &out) const {
    {
        StateWriter state(out);
        state.line("dotio-application") << simulation_->seed() << ticks_total_;
        tick_.store_switches(state, "systems");
        tick_.system<decide_system>().store_state(state, "decide");
        run_.store_state(state);
    }
    simulation_->store(out);
}

std::unique_ptr<Application> Application::restored(std::istream &in) {
    std::uint32_t seed{};
    std::uint64_t ticks{};
    StateReader state(in);
    state.line("dotio-application") >> seed >> ticks;
    auto application = std::make_unique<Application>(seed);
    application->ticks_total_ = ticks;
    application->tick_.restore_switches(state, "systems");
    application->tick_.system<decide_system>().restore_state(state, "decide");
    application->run_.restore_state(state);
    state.end_line();
    application->simulation_->restore(in);
    application->before_tick_ = application->after_tick_ = application->moving_positions();
    return application;
}

std::unique_ptr<Application> Application::copy() const {
    std::unique_ptr<Application> made(new Application(simulation_->copy()));
    made->ticks_total_ = ticks_total_;
    made->tick_ = tick_;
    made->run_ = run_;
    made->time_ = time_;
    made->selected_enemy_ = selected_enemy_;
    made->camera_locked = camera_locked;
    made->debug = debug;
    made->ghost = ghost;
    made->invulnerable = invulnerable;
    made->ups = ups;
    made->tick_limit = tick_limit;
    made->run_factor = run_factor;
    return made;
}

std::uint64_t Application::fingerprint() const {
    kinetra::Fingerprint hash;
    hash.add(simulation_->fingerprint());
    for (std::size_t i = 0; i < GameTick::size; ++i)
        hash.add(tick_.enabled(i));
    hash.add(tick_.system<decide_system>().phase());
    return hash.value();
}

void store_snapshot(std::ostream &out, const Application &application, std::uint64_t tick) {
    kinetra::write_snapshot_header(
        out, {std::string(snapshot_kind), snapshot_version, tick, application.fingerprint()});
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

}
