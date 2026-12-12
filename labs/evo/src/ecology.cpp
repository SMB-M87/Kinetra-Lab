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
    return units(eaten) + body_imported - (bodies + body_heat + units(returned) + units(sown));
}

namespace {
/// A quotient that holds only when the level below took in something.
std::optional<double> share_of(double part, double whole) {
    if (whole <= 0)
        return std::nullopt;
    return part / whole;
}

double units_of(std::int64_t quanta) {
    return static_cast<double>(quanta) / static_cast<double>(quanta_per_unit);
}
} // namespace

std::optional<double> Flows::grazer_efficiency() const {
    return share_of(intake[static_cast<std::size_t>(Level::grazers)], light);
}

std::optional<double> Flows::hunter_efficiency() const {
    return share_of(intake[static_cast<std::size_t>(Level::hunters)],
                    intake[static_cast<std::size_t>(Level::grazers)]);
}

Flows flows_between(const Ledger &before, const Ledger &after) {
    const auto quanta = [&](std::int64_t Ledger::*field) { return units_of(after.*field - before.*field); };
    Flows flows;
    flows.light = quanta(&Ledger::light);
    flows.respired = quanta(&Ledger::respired);
    flows.died = quanta(&Ledger::died);
    flows.decayed = units_of((after.heat - after.respired) - (before.heat - before.respired));
    for (std::size_t level = 0; level < level_count; ++level) {
        flows.intake.at(level) = after.intake.at(level) - before.intake.at(level);
        flows.heat.at(level) = after.level_heat.at(level) - before.level_heat.at(level);
        flows.returned.at(level) = units_of(after.level_returned.at(level) - before.level_returned.at(level));
    }
    flows.imported = quanta(&Ledger::imported);
    flows.explored = quanta(&Ledger::explored);
    flows.sown = quanta(&Ledger::sown);
    flows.weathered = after.weathered - before.weathered;
    flows.lost = after.lost_grains - before.lost_grains;
    return flows;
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

PlantBlock::PlantBlock(kinetra::Aabb box, float cell_size)
    : plants(box, cell_size), litter(box, cell_size), plant_grains(box, cell_size), soil(box, cell_size),
      litter_grains(box, cell_size), fruit(box, cell_size), ground(box, cell_size), marks(box, cell_size) {
}

Plants::Plants(const FlowSettings &flow, kinetra::Aabb box, int ticks_per_second, float food_energy,
               float food_radius, std::uint32_t seed, const std::function<bool(kinetra::Vec2)> &ground)
    : flow_(flow), ticks_per_second_(ticks_per_second), food_radius_(food_radius), random_(seed) {
    quanta_per_grain_ = quanta_per_unit / flow.grains_per_unit;
    capacity_ = whole(static_cast<double>(flow.plant_capacity) * static_cast<double>(quanta_per_unit));
    fruit_quanta_ = whole(static_cast<double>(food_energy) * static_cast<double>(quanta_per_unit));
    fruit_grains_ = static_cast<std::int32_t>(fruit_quanta_ / quanta_per_grain_);
    auto &block = blocks_.emplace_back(box, flow.cell_size);
    const auto [plants, grains] = seed_block(block, ground);
    ledger_.at_start += plants;
    ledger_.grains_at_start += grains;
    star_ = star_at(flow_, 0, ticks_per_second_);
}

Plants::Plants(const FlowSettings &flow, float square_size, int ticks_per_second, float food_energy,
               float food_radius, std::uint32_t seed)
    : flow_(flow), ticks_per_second_(ticks_per_second), food_radius_(food_radius), square_size_(square_size),
      budget_(flow.open_fruit_budget), random_(seed) {
    quanta_per_grain_ = quanta_per_unit / flow.grains_per_unit;
    capacity_ = whole(static_cast<double>(flow.plant_capacity) * static_cast<double>(quanta_per_unit));
    fruit_quanta_ = whole(static_cast<double>(food_energy) * static_cast<double>(quanta_per_unit));
    fruit_grains_ = static_cast<std::int32_t>(fruit_quanta_ / quanta_per_grain_);
    star_ = star_at(flow_, 0, ticks_per_second_);
}

Plants::Plants(const FlowSettings &flow, float square_size, int ticks_per_second, float food_energy,
               float food_radius, std::uint64_t ticks, PlantsState state)
    : flow_(flow), ticks_per_second_(ticks_per_second), food_radius_(food_radius), square_size_(square_size),
      budget_(square_size > 0 ? flow.open_fruit_budget : 0.f), random_(state.random) {
    quanta_per_grain_ = quanta_per_unit / flow.grains_per_unit;
    capacity_ = whole(static_cast<double>(flow.plant_capacity) * static_cast<double>(quanta_per_unit));
    fruit_quanta_ = whole(static_cast<double>(food_energy) * static_cast<double>(quanta_per_unit));
    fruit_grains_ = static_cast<std::int32_t>(fruit_quanta_ / quanta_per_grain_);
    if (square_size_ > 0 ? state.squares.size() != state.blocks.size()
                         : state.blocks.size() != 1 || !state.squares.empty())
        throw std::invalid_argument(square_size_ > 0 ? "The open world's plants need a square for every block"
                                                     : "An enclosed world's plants are one block");
    for (std::size_t number = 0; number < state.squares.size(); ++number)
        if (!squares_.emplace(state.squares[number], number).second)
            throw std::invalid_argument("Two blocks of plants on one square");
    for (const auto &block : state.blocks)
        if (block.plants.cell_size() != flow.cell_size)
            throw std::invalid_argument("A block of plants whose cells are not of the layer's size");
    blocks_ = std::move(state.blocks);
    for (auto &block : blocks_)
        std::ranges::fill(block.marks.values(), std::uint8_t{0});
    ledger_ = state.ledger;
    fruit_share_ = state.fruit_share;
    chances_ = state.chances;
    sleeps_ = state.sleeps;
    wakes_ = state.wakes;
    // The star of the last update: tick `ticks - 1`, or the first before any.
    star_ = star_at(flow_, ticks > 0 ? ticks - 1 : 0, ticks_per_second_);
}

PlantsState Plants::state() const {
    PlantsState state;
    state.blocks = blocks_;
    for (auto &block : state.blocks)
        std::ranges::fill(block.marks.values(), std::uint8_t{0});
    state.squares.resize(squares_.size());
    for (const auto &[key, number] : squares_)
        state.squares[number] = key;
    state.ledger = ledger_;
    state.fruit_share = fruit_share_;
    state.chances = chances_;
    state.sleeps = sleeps_;
    state.wakes = wakes_;
    state.random = random_;
    return state;
}

void Plants::add_square(kinetra::GridCell square, const std::function<bool(kinetra::Vec2)> &ground,
                        bool at_start) {
    if (square_size_ <= 0)
        throw std::logic_error("Only the layer of an open world has squares");
    const std::pair key{square.column, square.row};
    if (squares_.contains(key))
        return;
    const auto center = kinetra::grid_cell_center(square, square_size_);
    const kinetra::Vec2 half{square_size_ / 2, square_size_ / 2};
    squares_.emplace(key, blocks_.size());
    auto &block = blocks_.emplace_back(kinetra::Aabb{center - half, center + half}, flow_.cell_size);
    const auto [plants, grains] = seed_block(block, ground);
    (at_start ? ledger_.at_start : ledger_.explored) += plants;
    (at_start ? ledger_.grains_at_start : ledger_.grains_explored) += grains;
}

const PlantBlock *Plants::square(kinetra::GridCell square) const {
    const auto found = squares_.find({square.column, square.row});
    return found == squares_.end() ? nullptr : &blocks_[found->second];
}

template <class Visit> void Plants::each_in(kinetra::Vec2 center, float radius, Visit visit) {
    const kinetra::Aabb reach{center - kinetra::Vec2{radius, radius}, center + kinetra::Vec2{radius, radius}};
    for (std::size_t number = 0; number < blocks_.size(); ++number) {
        const auto &cells = blocks_[number].plants;
        const auto box = cells.bounds();
        if (!box.overlaps(reach))
            continue;
        const auto first =
            *cells.cell_of({std::max(reach.min.x, box.min.x), std::max(reach.min.y, box.min.y)});
        const auto last =
            *cells.cell_of({std::min(reach.max.x, box.max.x), std::min(reach.max.y, box.max.y)});
        for (int row = first.row; row <= last.row; ++row)
            for (int column = first.column; column <= last.column; ++column)
                if (kinetra::distance(cells.center({row, column}), center) <= radius)
                    visit(number, cells.index({row, column}));
    }
}

std::vector<kinetra::GridCell> Plants::rest(const std::vector<std::pair<int, int>> &near) {
    std::vector<kinetra::GridCell> slept;
    for (const auto &[key, number] : squares_) {
        auto &block = blocks_[number];
        const bool wanted = std::binary_search(near.begin(), near.end(), key);
        if (wanted && !block.awake)
            ++wakes_;
        if (!wanted && block.awake) {
            ++sleeps_;
            slept.push_back({.row = key.second, .column = key.first});
        }
        block.awake = wanted;
    }
    return slept;
}

void Plants::return_fruit(kinetra::Vec2 point) {
    const auto place = place_of(point);
    auto &block = blocks_[place.block];
    auto &count = block.fruit.values()[place.index];
    count = std::max(count - 1, 0);
    auto &plants = block.plants.values()[place.index];
    const auto kept = std::clamp(capacity_ - plants, std::int64_t{0}, fruit_quanta_);
    plants += kept;
    block.litter.values()[place.index] += fruit_quanta_ - kept;
    block.soil.values()[place.index] += fruit_grains_;
    ledger_.fruit -= fruit_quanta_;
    ledger_.plants += kept;
    ledger_.litter += fruit_quanta_ - kept;
    ledger_.died += fruit_quanta_ - kept;
    ledger_.fruit_grains -= fruit_grains_;
    ledger_.soil += fruit_grains_;
}

void Plants::set_wild_growth(double factor) {
    if (!(factor >= 0 && factor <= 1))
        throw std::invalid_argument("A wild growth factor lies within [0, 1]");
    wild_growth_ = factor;
}

void Plants::set_marks(const std::vector<PlantMark> &marks) {
    if (marks == marks_)
        return;
    for (const auto place : marked_)
        blocks_[place.block].marks.values()[place.index] = 0;
    marked_.clear();
    marks_ = marks;
    for (const auto &mark : marks_)
        each_in(mark.center, mark.radius, [&](std::size_t block, std::size_t index) {
            blocks_[block].marks.values()[index] |= mark.bits;
            marked_.push_back({block, index});
        });
}

std::int64_t Plants::sow_field(kinetra::Vec2 center, float radius, std::int64_t quanta) {
    if (quanta < 0)
        throw std::invalid_argument("Plants cannot be sown in a negative amount");
    std::vector<Place> cells;
    each_in(center, radius, [&](std::size_t block, std::size_t index) {
        if (blocks_[block].ground.values()[index] != 0)
            cells.push_back({block, index});
    });
    if (cells.empty() && covers(center)) {
        const auto place = place_of(center);
        if (blocks_[place.block].ground.values()[place.index] != 0)
            cells.push_back(place);
    }
    if (cells.empty())
        return 0;
    const auto count = static_cast<std::int64_t>(cells.size());
    for (std::size_t cell = 0; cell < cells.size(); ++cell)
        blocks_[cells[cell].block].plants.values()[cells[cell].index] +=
            quanta / count + (cell == 0 ? quanta % count : 0);
    ledger_.sown += quanta;
    ledger_.plants += quanta;
    return quanta;
}

std::pair<std::int64_t, std::int64_t> Plants::seed_block(PlantBlock &block,
                                                         const std::function<bool(kinetra::Vec2)> &ground) {
    const auto start =
        whole(static_cast<double>(flow_.plants_at_start) * static_cast<double>(quanta_per_unit));
    std::int64_t plants = 0, grains = 0;
    for (std::size_t index = 0; index < block.plants.size(); ++index) {
        if (!ground(block.plants.center(block.plants.cell(index))))
            continue;
        block.ground.values()[index] = 1;
        block.plants.values()[index] = start;
        block.plant_grains.values()[index] = static_cast<std::int32_t>(start / quanta_per_grain_);
        block.soil.values()[index] = flow_.soil_at_start;
        plants += start;
        grains += start / quanta_per_grain_ + flow_.soil_at_start;
        ledger_.plants += start;
        ledger_.plant_grains += start / quanta_per_grain_;
        ledger_.soil += flow_.soil_at_start;
    }
    return {plants, grains};
}

Plants::Place Plants::place_of(kinetra::Vec2 point) const {
    if (square_size_ > 0) {
        const auto square = kinetra::grid_cell(point, square_size_);
        const auto found = squares_.find({square.column, square.row});
        if (found == squares_.end())
            throw std::logic_error("A point of the open world on a square with no plants");
        const auto &cells = blocks_[found->second].plants;
        const auto box = cells.bounds();
        // grid_cell() puts a point on a square's far edge in the next square: clamp into this one.
        const kinetra::Vec2 inside{std::clamp(point.x, box.min.x, box.max.x),
                                   std::clamp(point.y, box.min.y, box.max.y)};
        return {found->second, cells.index(*cells.cell_of(inside))};
    }
    const auto &cells = blocks_.front().plants;
    const auto box = cells.bounds();
    const kinetra::Vec2 inside{std::clamp(point.x, box.min.x, box.max.x),
                               std::clamp(point.y, box.min.y, box.max.y)};
    return {0, cells.index(*cells.cell_of(inside))};
}

bool Plants::covers(kinetra::Vec2 point, float margin) const {
    if (square_size_ > 0) {
        const auto *block = square(kinetra::grid_cell(point, square_size_));
        return block && block->plants.bounds().expanded({-margin, -margin}).overlaps({point, point});
    }
    return blocks_.front().plants.bounds().expanded({-margin, -margin}).overlaps({point, point});
}

bool Plants::can_bear(const PlantBlock &block, std::size_t index) const {
    // Smoke stops fruit, except on a field.
    const auto marks = block.marks.values()[index];
    const bool smothered = (marks & PlantMark::smoke) != 0 && (marks & PlantMark::field) == 0;
    return block.ground.values()[index] != 0 && !smothered &&
           block.fruit.values()[index] < flow_.fruit_per_cell &&
           block.plants.values()[index] >= fruit_quanta_ &&
           block.plant_grains.values()[index] >= fruit_grains_;
}

std::optional<kinetra::Vec2> Plants::bear_on(PlantBlock &block, std::size_t index, const Fits &fits) {
    const auto center = block.plants.center(block.plants.cell(index));
    const float reach = flow_.cell_size / 2 - food_radius_;
    for (int attempt = 0; attempt < bearing_tries; ++attempt) {
        const kinetra::Vec2 point{kinetra::uniform_between(random_, center.x - reach, center.x + reach),
                                  kinetra::uniform_between(random_, center.y - reach, center.y + reach)};
        if (!fits(point))
            continue;
        block.plants.values()[index] -= fruit_quanta_;
        block.plant_grains.values()[index] -= fruit_grains_;
        ++block.fruit.values()[index];
        ledger_.plants -= fruit_quanta_;
        ledger_.fruit += fruit_quanta_;
        ledger_.plant_grains -= fruit_grains_;
        ledger_.fruit_grains += fruit_grains_;
        return point;
    }
    return std::nullopt;
}

std::optional<kinetra::Vec2> Plants::bear_anywhere(const Fits &fits) {
    std::size_t cells = 0;
    for (const auto &block : blocks_)
        cells += block.plants.size();
    if (cells == 0)
        return std::nullopt;
    for (int attempt = 0; attempt < cell_tries; ++attempt) {
        auto index = static_cast<std::size_t>(kinetra::uniform_index(random_, static_cast<int>(cells)));
        auto block = blocks_.begin();
        while (index >= block->plants.size()) {
            index -= block->plants.size();
            ++block;
        }
        if (!can_bear(*block, index))
            continue;
        if (const auto point = bear_on(*block, index, fits))
            return point;
    }
    return std::nullopt;
}

void Plants::update_cell(PlantBlock &block, std::size_t index, const Fits &fits) {
    auto &plants = block.plants.values()[index];
    auto &grains = block.plant_grains.values()[index];
    auto &soil = block.soil.values()[index];
    auto &litter = block.litter.values()[index];
    auto &litter_grains = block.litter_grains.values()[index];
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
    if (block.ground.values()[index] == 0) {
        // Plants that spread onto rock or wall die there.
        litter += plants;
        litter_grains += grains;
        ledger_.plants -= plants;
        ledger_.litter += plants;
        ledger_.died += plants;
        ledger_.plant_grains -= grains;
        ledger_.litter_grains += grains;
        plants = 0;
        grains = 0;
        return;
    }
    // The rock weathers into the soil; smoke and the rain on bare soil take it away.
    soil += weathering_;
    ledger_.soil += weathering_;
    ledger_.weathered += weathering_;
    const auto marks = block.marks.values()[index];
    std::int32_t lost = 0;
    if ((marks & PlantMark::smoke) != 0)
        lost += std::min(flow_.smoke_loss, soil);
    const double cover = static_cast<double>(flow_.bare_cover) * static_cast<double>(quanta_per_unit);
    if (static_cast<double>(plants) < cover)
        lost += static_cast<std::int32_t>(
            whole_up(static_cast<double>(flow_.erosion_rate) * static_cast<double>(soil - lost) *
                         (1.0 - static_cast<double>(plants) / cover),
                     soil - lost));
    soil -= lost;
    ledger_.soil -= lost;
    ledger_.lost_grains += lost;
    // A sown field grows faster, and faster again by its engine; a drought slows only the
    // wild plants.
    double tended = wild_growth_;
    if ((marks & PlantMark::sown) != 0)
        tended = static_cast<double>(flow_.field_growth) * ((marks & PlantMark::engine) != 0 ? 2.0 : 1.0);
    // Growth takes no more grains than the soil holds: the plants after it make at most
    // what their grains and the soil's make.
    const auto room = (static_cast<std::int64_t>(grains) + soil) * quanta_per_grain_ - plants;
    const auto grown = std::clamp(whole(tended * growth(flow_, star_, plants, capacity_, soil)),
                                  std::int64_t{0}, std::max(room, std::int64_t{0}));
    const auto burnt = whole(respiration(flow_, star_, plants));
    auto died = whole(dieback(flow_, plants));
    if ((marks & PlantMark::smoke) != 0)
        died += whole(static_cast<double>(flow_.smoke_dieback) * static_cast<double>(plants));
    plants += grown - burnt - died;
    litter += died;
    ledger_.light += grown;
    ledger_.plants += grown - burnt - died;
    ledger_.heat += burnt;
    ledger_.litter += died;
    ledger_.respired += burnt;
    ledger_.died += died;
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
    if (!can_bear(block, index))
        return;
    const double chance = bearing(flow_, plants, capacity_);
    if (budget_ > 0)
        chances_ += chance;
    if (static_cast<double>(kinetra::uniform_unit(random_)) < fruit_share_ * chance)
        if (const auto point = bear_on(block, index, fits))
            born_.push_back(*point);
}

const std::vector<kinetra::Vec2> &Plants::update(std::uint64_t tick, const Fits &fits) {
    born_.clear();
    star_ = star_at(flow_, tick, ticks_per_second_);
    const auto parts = static_cast<std::size_t>(ticks_per_second_);
    // The open world's budget of fruit holds from the chances of the second before.
    if (budget_ > 0 && tick % parts == 0) {
        fruit_share_ = chances_ > budget_ ? budget_ / chances_ : 1.0;
        chances_ = 0;
    }
    // Every cell weathers in the second its update falls in, so the rate holds exactly over time.
    const std::uint64_t whole_seconds = tick / parts;
    const auto second = static_cast<double>(whole_seconds);
    const double rate = flow_.weathering;
    weathering_ = static_cast<std::int32_t>(whole((second + 1) * rate) - whole(second * rate));
    const kinetra::SpreadShare share{flow_.spread_numerator, flow_.spread_denominator};
    const auto update_slice = [&](PlantBlock &block, kinetra::CellSlice slice) {
        for (std::size_t index = slice.first; index < slice.first + slice.count; ++index)
            update_cell(block, index, fits);
        kinetra::spread(block.plants, share, slice, &spread_scratch_);
        kinetra::spread(block.plant_grains, share, slice, &grain_scratch_);
    };
    if (square_size_ > 0) {
        // The open world's blocks take their second whole, each at its own tick: a block's
        // cells cost the same, but its spread and its setup once a second instead of every tick.
        for (auto number = static_cast<std::size_t>(tick % parts); number < blocks_.size(); number += parts)
            if (blocks_[number].awake)
                update_slice(blocks_[number], blocks_[number].plants.all());
        return born_;
    }
    auto &block = blocks_.front();
    update_slice(block, block.plants.slice(parts, static_cast<std::size_t>(tick % parts)));
    return born_;
}

void Plants::sow(kinetra::GridCell cell, std::int64_t quanta) {
    if (quanta < 0)
        throw std::invalid_argument("Plants cannot be sown in a negative amount");
    blocks_.front().plants.at(cell) += quanta;
    ledger_.imported += quanta;
    ledger_.plants += quanta;
}

void Plants::eat_fruit(kinetra::Vec2 point, std::int32_t kept) {
    if (kept < 0 || kept > fruit_grains_)
        throw std::invalid_argument("A creature keeps between none and all of a piece's grains");
    const auto place = place_of(point);
    auto &count = blocks_[place.block].fruit.values()[place.index];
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
    const auto place = place_of(point);
    blocks_[place.block].soil.values()[place.index] += grains;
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
    const auto place = place_of(point);
    ++blocks_[place.block].fruit.values()[place.index];
    ledger_.imported += fruit_quanta_;
    ledger_.fruit += fruit_quanta_;
    ledger_.grains_arrived += fruit_grains_;
    ledger_.fruit_grains += fruit_grains_;
}

void Plants::book_body(float before, float after, double source, bool imported, Level level) {
    const double change = static_cast<double>(after) - static_cast<double>(before);
    const auto at = static_cast<std::size_t>(level);
    ledger_.bodies += change;
    if (imported)
        ledger_.body_imported += source;
    else if (source > 0)
        ledger_.intake.at(at) += source;
    ledger_.body_heat += source - change;
    ledger_.level_heat.at(at) += source - change;
    ledger_.body_flowed += std::abs(source) + std::abs(change);
}

void Plants::book_death(float energy, std::int32_t grains, kinetra::Vec2 point, Level level) {
    // A float times a power of two is exact in double; the litter takes the whole quanta.
    const auto quanta = whole(static_cast<double>(energy) * static_cast<double>(quanta_per_unit));
    const auto place = place_of(point);
    blocks_[place.block].litter.values()[place.index] += quanta;
    blocks_[place.block].litter_grains.values()[place.index] += grains;
    ledger_.returned += quanta;
    ledger_.level_returned.at(static_cast<std::size_t>(level)) += quanta;
    ledger_.litter += quanta;
    ledger_.body_grains -= grains;
    ledger_.litter_grains += grains;
    book_body(energy, 0, -static_cast<double>(quanta) / static_cast<double>(quanta_per_unit), false, level);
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
    sums.plants = sums.plant_grains = sums.soil = sums.litter = sums.litter_grains = 0;
    for (const auto &block : blocks_) {
        sums.plants += sum(block.plants);
        sums.plant_grains += sum(block.plant_grains);
        sums.soil += sum(block.soil);
        sums.litter += sum(block.litter);
        sums.litter_grains += sum(block.litter_grains);
    }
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
