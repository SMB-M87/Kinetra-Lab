#include "evo/ecology.h"

#include <kinetra/simulation/math.h>
#include <kinetra/simulation/random.h>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <stdexcept>

namespace evo {
namespace {
/// Draws for a free point of a piece of fruit in a cell that bears, before it gives up for
/// this second.
constexpr int bearing_tries = 8;
/// Draws for a cell that can bear, for the food at the start.
constexpr int cell_tries = 64;

/// Each rate of a cell in one place, in double from the float settings, rounded down to whole
/// quanta or grains by the caller: no rule reassociates them, so the three compilers agree.

/// Gross growth of `plants` in a second (Liebig: the scarcer of light and soil limits it).
double growth(const FlowSettings &flow, const Star &star, std::int64_t plants, std::int64_t capacity,
              std::int32_t soil) {
    const double crowding = 1.0 - static_cast<double>(plants) / static_cast<double>(capacity);
    const double nutrient = static_cast<double>(soil) / (static_cast<double>(soil) + flow.soil_half);
    const double limit = std::min(static_cast<double>(star.light), nutrient);
    return static_cast<double>(flow.growth_rate) * static_cast<double>(star.rate) *
           static_cast<double>(plants) * crowding * limit;
}

/// What `plants` burn into heat in a second.
double respiration(const FlowSettings &flow, const Star &star, std::int64_t plants) {
    return static_cast<double>(flow.respiration_rate) * static_cast<double>(star.rate) *
           static_cast<double>(plants);
}

/// What of `plants` dies into the litter in a second.
double dieback(const FlowSettings &flow, std::int64_t plants) {
    return static_cast<double>(flow.dieback_rate) * static_cast<double>(plants);
}

/// What of `amount` of litter (quanta or grains) decays in a second.
double decay(const FlowSettings &flow, const Star &star, std::int64_t amount) {
    return static_cast<double>(flow.decay_rate) * static_cast<double>(star.rate) *
           static_cast<double>(amount);
}

/// The chance that a cell of `plants` bears a piece of fruit in a second.
double bearing(const FlowSettings &flow, std::int64_t plants, std::int64_t capacity) {
    return static_cast<double>(flow.fruit_rate) * static_cast<double>(plants) / static_cast<double>(capacity);
}

/// `amount` rounded down to a whole number, at least zero.
std::int64_t whole(double amount) {
    return amount > 0 ? static_cast<std::int64_t>(amount) : 0;
}

/// `amount` rounded up to a whole number, at least zero and at most `limit`.
std::int64_t whole_up(double amount, std::int64_t limit) {
    std::int64_t result = whole(amount);
    if (static_cast<double>(result) < amount)
        ++result;
    return std::min(result, limit);
}
} // namespace

std::string_view ecology_name(Ecology ecology) {
    return ecology == Ecology::flow ? "flow" : "pieces";
}

std::optional<Ecology> ecology_named(std::string_view name) {
    if (name == "pieces")
        return Ecology::pieces;
    if (name == "flow")
        return Ecology::flow;
    return std::nullopt;
}

double Ledger::body_residual() const {
    const auto units = [](std::int64_t quanta) {
        return static_cast<double>(quanta) / static_cast<double>(quanta_per_unit);
    };
    return units(eaten) + body_imported - (bodies + body_heat + units(returned));
}

Star star_at(const FlowSettings &flow, std::uint64_t tick, int ticks_per_second) {
    const auto day =
        static_cast<std::uint64_t>(flow.day_seconds) * static_cast<std::uint64_t>(ticks_per_second);
    // The temperature lags the light by an eighth of a day; whole ticks keep the phase exact.
    const auto lag = day / 8;
    const auto angle = [day](std::uint64_t phase) {
        return 2 * std::numbers::pi_v<float> * static_cast<float>(phase) / static_cast<float>(day);
    };
    Star star;
    // Night is the second half of the day: dark there exactly, whatever the sine's last bit.
    const auto phase = tick % day;
    star.light = phase < day / 2 ? std::max(0.f, kinetra::sin(angle(phase))) : 0.f;
    star.temperature =
        flow.mean_temperature + flow.temperature_swing * kinetra::sin(angle((tick + day - lag) % day));
    star.rate = kinetra::exp(flow.activation * (1 / flow.reference_temperature - 1 / star.temperature));
    return star;
}

Plants::Plants(const FlowSettings &flow, kinetra::Aabb box, int ticks_per_second, float food_energy,
               float food_radius, std::uint32_t seed, const std::function<bool(kinetra::Vec2)> &ground)
    : flow_(flow), ticks_per_second_(ticks_per_second), food_radius_(food_radius),
      plants_(box, flow.cell_size), litter_(box, flow.cell_size), plant_grains_(box, flow.cell_size),
      soil_(box, flow.cell_size), litter_grains_(box, flow.cell_size), fruit_(box, flow.cell_size),
      ground_(box, flow.cell_size), random_(seed) {
    quanta_per_grain_ = quanta_per_unit / flow.grains_per_unit;
    capacity_ = whole(static_cast<double>(flow.plant_capacity) * static_cast<double>(quanta_per_unit));
    fruit_quanta_ = whole(static_cast<double>(food_energy) * static_cast<double>(quanta_per_unit));
    fruit_grains_ = static_cast<std::int32_t>(fruit_quanta_ / quanta_per_grain_);
    const auto start =
        whole(static_cast<double>(flow.plants_at_start) * static_cast<double>(quanta_per_unit));
    for (std::size_t index = 0; index < plants_.size(); ++index) {
        const auto cell = plants_.cell(index);
        if (!ground(plants_.center(cell)))
            continue;
        ground_.values()[index] = 1;
        plants_.values()[index] = start;
        plant_grains_.values()[index] = static_cast<std::int32_t>(start / quanta_per_grain_);
        soil_.values()[index] = flow.soil_at_start;
        ledger_.at_start += start;
        ledger_.plants += start;
        ledger_.plant_grains += start / quanta_per_grain_;
        ledger_.soil += flow.soil_at_start;
    }
    ledger_.grains_at_start = ledger_.plant_grains + ledger_.soil;
    star_ = star_at(flow_, 0, ticks_per_second_);
}

std::size_t Plants::index_of(kinetra::Vec2 point) const {
    const auto box = plants_.bounds();
    const kinetra::Vec2 inside{std::clamp(point.x, box.min.x, box.max.x),
                               std::clamp(point.y, box.min.y, box.max.y)};
    return plants_.index(*plants_.cell_of(inside));
}

bool Plants::can_bear(std::size_t index) const {
    return ground_.values()[index] != 0 && fruit_.values()[index] < flow_.fruit_per_cell &&
           plants_.values()[index] >= fruit_quanta_ && plant_grains_.values()[index] >= fruit_grains_;
}

std::optional<kinetra::Vec2> Plants::bear_on(std::size_t index, const Fits &fits) {
    const auto center = plants_.center(plants_.cell(index));
    const float reach = flow_.cell_size / 2 - food_radius_;
    for (int attempt = 0; attempt < bearing_tries; ++attempt) {
        const kinetra::Vec2 point{kinetra::uniform_between(random_, center.x - reach, center.x + reach),
                                  kinetra::uniform_between(random_, center.y - reach, center.y + reach)};
        if (!fits(point))
            continue;
        plants_.values()[index] -= fruit_quanta_;
        plant_grains_.values()[index] -= fruit_grains_;
        ++fruit_.values()[index];
        ledger_.plants -= fruit_quanta_;
        ledger_.fruit += fruit_quanta_;
        ledger_.plant_grains -= fruit_grains_;
        ledger_.fruit_grains += fruit_grains_;
        return point;
    }
    return std::nullopt;
}

std::optional<kinetra::Vec2> Plants::bear_anywhere(const Fits &fits) {
    for (int attempt = 0; attempt < cell_tries; ++attempt) {
        const auto index =
            static_cast<std::size_t>(kinetra::uniform_index(random_, static_cast<int>(plants_.size())));
        if (!can_bear(index))
            continue;
        if (const auto point = bear_on(index, fits))
            return point;
    }
    return std::nullopt;
}

void Plants::update_cell(std::size_t index, const Fits &fits) {
    auto &plants = plants_.values()[index];
    auto &grains = plant_grains_.values()[index];
    auto &soil = soil_.values()[index];
    auto &litter = litter_.values()[index];
    auto &litter_grains = litter_grains_.values()[index];
    // The litter decays into heat, and its grains into the soil.
    const auto decayed = whole_up(decay(flow_, star_, litter), litter);
    const auto freed = static_cast<std::int32_t>(whole_up(decay(flow_, star_, litter_grains), litter_grains));
    litter -= decayed;
    litter_grains -= freed;
    soil += freed;
    ledger_.litter -= decayed;
    ledger_.heat += decayed;
    ledger_.litter_grains -= freed;
    ledger_.soil += freed;
    if (ground_.values()[index] == 0) {
        // Plants that spread onto rock or wall die there.
        litter += plants;
        litter_grains += grains;
        ledger_.plants -= plants;
        ledger_.litter += plants;
        ledger_.plant_grains -= grains;
        ledger_.litter_grains += grains;
        plants = 0;
        grains = 0;
        return;
    }
    // Growth takes no more grains than the soil holds: the plants after it make at most
    // what their grains and the soil's make.
    const auto room = (static_cast<std::int64_t>(grains) + soil) * quanta_per_grain_ - plants;
    const auto grown = std::clamp(whole(growth(flow_, star_, plants, capacity_, soil)), std::int64_t{0},
                                  std::max(room, std::int64_t{0}));
    const auto burnt = whole(respiration(flow_, star_, plants));
    const auto died = whole(dieback(flow_, plants));
    plants += grown - burnt - died;
    litter += died;
    ledger_.light += grown;
    ledger_.plants += grown - burnt - died;
    ledger_.heat += burnt;
    ledger_.litter += died;
    // The plants keep a grain for every quanta_per_grain_ of them: taken from the soil as they
    // grow, while it has them, and left in the litter as they shrink.
    const auto held = static_cast<std::int32_t>(plants / quanta_per_grain_) - grains;
    if (held > 0) {
        const auto taken = std::min(held, soil);
        soil -= taken;
        grains += taken;
        ledger_.soil -= taken;
        ledger_.plant_grains += taken;
    } else if (held < 0) {
        grains += held;
        litter_grains -= held;
        ledger_.plant_grains += held;
        ledger_.litter_grains -= held;
    }
    if (can_bear(index) &&
        static_cast<double>(kinetra::uniform_unit(random_)) < bearing(flow_, plants, capacity_))
        if (const auto point = bear_on(index, fits))
            born_.push_back(*point);
}

const std::vector<kinetra::Vec2> &Plants::update(std::uint64_t tick, const Fits &fits) {
    born_.clear();
    star_ = star_at(flow_, tick, ticks_per_second_);
    const auto parts = static_cast<std::size_t>(ticks_per_second_);
    const auto slice = plants_.slice(parts, static_cast<std::size_t>(tick % parts));
    for (std::size_t index = slice.first; index < slice.first + slice.count; ++index)
        update_cell(index, fits);
    const kinetra::SpreadShare share{flow_.spread_numerator, flow_.spread_denominator};
    kinetra::spread(plants_, share, slice, &spread_scratch_);
    kinetra::spread(plant_grains_, share, slice, &grain_scratch_);
    return born_;
}

void Plants::sow(kinetra::GridCell cell, std::int64_t quanta) {
    if (quanta < 0)
        throw std::invalid_argument("Plants cannot be sown in a negative amount");
    plants_.at(cell) += quanta;
    ledger_.imported += quanta;
    ledger_.plants += quanta;
}

void Plants::eat_fruit(kinetra::Vec2 point, std::int32_t kept) {
    if (kept < 0 || kept > fruit_grains_)
        throw std::invalid_argument("A creature keeps between none and all of a piece's grains");
    const auto index = index_of(point);
    auto &count = fruit_.values()[index];
    count = std::max(count - 1, 0);
    ledger_.fruit -= fruit_quanta_;
    ledger_.eaten += fruit_quanta_;
    ledger_.fruit_grains -= fruit_grains_;
    ledger_.body_grains += fruit_grains_;
    drop_dung(point, fruit_grains_ - kept);
}

void Plants::drop_dung(kinetra::Vec2 point, std::int32_t grains) {
    if (grains < 0)
        throw std::invalid_argument("A creature cannot drop a negative amount of dung");
    soil_.values()[index_of(point)] += grains;
    ledger_.body_grains -= grains;
    ledger_.soil += grains;
}

void Plants::import_grains(std::int32_t grains) {
    if (grains < 0)
        throw std::invalid_argument("A creature cannot bring a negative amount of grains");
    ledger_.grains_arrived += grains;
    ledger_.body_grains += grains;
}

void Plants::import_fruit(kinetra::Vec2 point) {
    ++fruit_.values()[index_of(point)];
    ledger_.imported += fruit_quanta_;
    ledger_.fruit += fruit_quanta_;
    ledger_.grains_arrived += fruit_grains_;
    ledger_.fruit_grains += fruit_grains_;
}

void Plants::book_body(float before, float after, double source, bool imported) {
    const double change = static_cast<double>(after) - static_cast<double>(before);
    ledger_.bodies += change;
    if (imported)
        ledger_.body_imported += source;
    ledger_.body_heat += source - change;
    ledger_.body_flowed += std::abs(source) + std::abs(change);
}

void Plants::book_death(float energy, std::int32_t grains, kinetra::Vec2 point) {
    // A float times a power of two is exact in double; the litter takes the whole quanta.
    const auto quanta = whole(static_cast<double>(energy) * static_cast<double>(quanta_per_unit));
    const auto index = index_of(point);
    litter_.values()[index] += quanta;
    litter_grains_.values()[index] += grains;
    ledger_.returned += quanta;
    ledger_.litter += quanta;
    ledger_.body_grains -= grains;
    ledger_.litter_grains += grains;
    book_body(energy, 0, -static_cast<double>(quanta) / static_cast<double>(quanta_per_unit), false);
}

Ledger Plants::audited(std::size_t food, const std::vector<float> &energies,
                       const std::vector<std::int32_t> &grains) const {
    Ledger sums = ledger_;
    const auto sum = [](const auto &grid) {
        std::int64_t total = 0;
        for (const auto value : grid.values())
            total += value;
        return total;
    };
    sums.plants = sum(plants_);
    sums.plant_grains = sum(plant_grains_);
    sums.soil = sum(soil_);
    sums.litter = sum(litter_);
    sums.litter_grains = sum(litter_grains_);
    sums.fruit = static_cast<std::int64_t>(food) * fruit_quanta_;
    sums.fruit_grains = static_cast<std::int64_t>(food) * fruit_grains_;
    sums.bodies = 0;
    for (const float energy : energies)
        sums.bodies += static_cast<double>(energy);
    sums.body_grains = 0;
    for (const auto held : grains)
        sums.body_grains += held;
    return sums;
}

} // namespace evo
