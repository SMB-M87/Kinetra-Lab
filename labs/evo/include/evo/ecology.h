#pragma once

#include <kinetra/simulation/cell_grid.h>
#include <kinetra/simulation/geometry.h>

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <random>
#include <string_view>
#include <utility>
#include <vector>

namespace evo {

/// Where a world's food comes from (#653, `--ecology`):
/// - `pieces`: food appears from nothing, `food_per_second` pieces at free points or in
///   patches; the rule of every world before.
/// - `flow`: a star lights plants that grow in a layer of cells by light, soil grains and
///   temperature, and bear the pieces as fruit; energy and grains are kept in a ledger.
enum class Ecology : std::uint8_t { pieces, flow };

/// The name of `ecology` as the program's arguments spell it: `pieces` or `flow`.
std::string_view ecology_name(Ecology ecology);
/// The ecology that `name` spells, or nothing for any other word.
std::optional<Ecology> ecology_named(std::string_view name);

/// The levels of the food web above the plants, as the ledger splits the creatures' books
/// (#653 step 3): grazers eat fruit, hunters catch grazers.
enum class Level : std::uint8_t { grazers, hunters };
inline constexpr std::size_t level_count = 2;

/// Energy outside the creatures is counted in whole quanta of 2^-16 units (#653), so that its
/// books balance exactly in integers.
inline constexpr std::int64_t quanta_per_unit = std::int64_t{1} << 16;

/// The rules of the `flow` ecology, in world units, seconds, kelvin, units of energy and whole
/// grains. A rate is per second and per unit (of plants or litter) at the reference
/// temperature; growth, respiration and decay scale with Arrhenius' law
/// `exp(activation (1/reference_temperature - 1/T))`.
struct FlowSettings {
    /// Simulated seconds of one day of the star: light at noon times the larger of zero and the
    /// sine of the day's phase, so the first half of a day, from tick 0, is light and the
    /// second half dark.
    int day_seconds{240};
    /// The temperature follows the light's sine around its mean, an eighth of a day later.
    float mean_temperature{293}, temperature_swing{6};
    /// Arrhenius' E/R, in kelvin, and the temperature at which the rates are as given.
    float activation{6000}, reference_temperature{293};
    /// Edge of a square cell of the plant layer.
    float cell_size{2};
    /// The most plants a cell holds, and what every cell of ground starts with, in units.
    float plant_capacity{20}, plants_at_start{14};
    /// Gross growth at noon of a cell's plants, logistic toward their capacity and limited by
    /// the scarcer of light and soil grains (Liebig): `growth_rate * P (1 - P/K) *
    /// min(light, soil / (soil + soil_half))`.
    float growth_rate{0.14f};
    /// What plants burn into heat, and what of them dies into the litter.
    float respiration_rate{0.004f}, dieback_rate{0.002f};
    /// What of the litter decays into heat, its grains into the soil (rounded up, so it ends).
    float decay_rate{0.02f};
    /// Soil grains every cell of ground starts with, and the soil at which growth is half as
    /// fast as light allows.
    int soil_at_start{40};
    float soil_half{8};
    /// Grains a unit of plants holds; quanta_per_unit must be a whole multiple of it.
    int grains_per_unit{4};
    /// A cell's plants bear a piece of fruit with this chance a second at full capacity (in
    /// proportion below it), while it holds fewer than `fruit_per_cell` pieces.
    float fruit_rate{0.035f};
    int fruit_per_cell{1};
    /// The share of a cell's plants (and their grains) that spreads to its four neighbors once
    /// a second: `spread_numerator / spread_denominator` (kinetra::spread()).
    int spread_numerator{1}, spread_denominator{16};
    /// Grains a body holds at most, and gives a child at its birth (which its parent must hold
    /// to breed, and a founder brings), per unit of its mass, truncated to whole grains.
    float body_grains{12}, birth_grains{8};
    /// The share of a caught grazer's own energy and grains its hunter takes; the rest goes
    /// with the grazer's body into the litter of its cell.
    float catch_share{0.25f};
    /// How much faster than wild ground the plants of a sown field grow (a field that holds
    /// seeds); a field whose engine runs grows twice as fast again.
    float field_growth{2};
    /// Grains a second that a working kiln's smoke takes from the soil of each cell in its
    /// reach, lost to the world.
    int smoke_loss{2};
    /// The share of a cell's plants in a working kiln's smoke that dies into its litter each
    /// second, besides dieback_rate: so the plants thin where the soil runs out.
    float smoke_dieback{0.03f};
    /// Bare soil erodes: a cell whose plants are below `bare_cover` units loses
    /// `erosion_rate * soil * (1 - plants / bare_cover)` grains a second, rounded up, lost.
    float bare_cover{2}, erosion_rate{0.02f};
    /// The open world's plants bear at most this many pieces of fruit a second in all, as the
    /// pieces world grows its food at a rate whatever the land: each second, fruit_rate is
    /// scaled down by the budget over the chances of every cell that could bear in the second
    /// before, where they exceed it. An enclosed world has no budget.
    float open_fruit_budget{19};
    /// Grains a second that every cell of ground gains from the rock beneath it, the same for
    /// every cell and exact over time: in second s, `floor((s + 1) w) - floor(s w)`.
    float weathering{0.01f};
};

/// The books of energy and grains of a world of `flow` (#653), as the world keeps them: every
/// change to a compartment is booked where it happens, and nothing re-sums the cells in a
/// tick. Energy outside the creatures is in quanta (quanta_per_unit), the creatures' in units;
/// grains are whole.
///
/// Energy: `at_start + light + imported + explored + returned + sown == plants + fruit +
/// litter + heat + eaten` exactly, and `eaten / quanta_per_unit + body_imported == bodies +
/// body_heat + (returned + sown) / quanta_per_unit` within rounding, where `eaten` is what
/// fruit passed to bodies, `returned` what dead bodies passed to the litter and `sown` what
/// sowers passed to the plants of their fields. Grains: `soil + plant_grains + fruit_grains +
/// litter_grains + body_grains + lost_grains == grains_at_start + grains_arrived +
/// grains_explored + weathered` exactly.
struct Ledger {
    /// Energy in quanta: the plants' at the start, taken from the light by the plants, arrived
    /// from outside the books (the hand's food), the plants of the open world's squares
    /// revealed after the start, held by plants, fruit and litter, burnt into heat, passed in
    /// fruit to the creatures, passed by dead creatures to the litter, and sown by creatures.
    std::int64_t at_start{}, light{}, imported{}, explored{}, plants{}, fruit{}, litter{}, heat{}, eaten{},
        returned{}, sown{};
    /// Energy in units: held by the living, burnt or lost by them into heat (what a receiver
    /// did not take, metabolism, what of a death was less than a quantum), and arrived with
    /// founders and rescues.
    double bodies{}, body_heat{}, body_imported{};
    /// The sum of the magnitudes of every booking to the bodies, in units: the energy that
    /// flowed through them, against which their rounding is bounded.
    double body_flowed{};
    /// Grains in the soil, the plants, the fruit, the litter and the living; lost to smoke
    /// and erosion; at the start, arrived since (with founders, rescues and the hand's food),
    /// in the open world's squares revealed after the start, and weathered from rock.
    std::int64_t soil{}, plant_grains{}, fruit_grains{}, litter_grains{}, body_grains{}, lost_grains{},
        grains_at_start{}, grains_arrived{}, grains_explored{}, weathered{};
    /// Parts of the flows above, which no equation needs but the flows panel and the
    /// observatory show (#653 step 3), in quanta: what the plants burnt into heat (the rest of
    /// `heat` is the litter's decay), and what of the plants and fruit went into the litter.
    std::int64_t respired{}, died{};
    /// Per Level, in units: the energy its creatures took from a source other than an import
    /// (fruit for grazers, a catch for hunters), and what they burnt or lost into heat (a part
    /// of `body_heat`); in quanta, what its dead passed to the litter (a part of `returned`).
    std::array<double, level_count> intake{}, level_heat{};
    std::array<std::int64_t, level_count> level_returned{};

    /// `at_start + light + imported + explored + returned + sown - (plants + fruit + litter +
    /// heat + eaten)`: zero when balanced.
    std::int64_t energy_error() const {
        return at_start + light + imported + explored + returned + sown -
               (plants + fruit + litter + heat + eaten);
    }
    /// `eaten / quanta_per_unit + body_imported - (bodies + body_heat + (returned + sown) /
    /// quanta_per_unit)`, in units.
    double body_residual() const;
    /// `soil + plant_grains + fruit_grains + litter_grains + body_grains + lost_grains -
    /// (grains_at_start + grains_arrived + grains_explored + weathered)`.
    std::int64_t grain_error() const {
        return soil + plant_grains + fruit_grains + litter_grains + body_grains + lost_grains -
               (grains_at_start + grains_arrived + grains_explored + weathered);
    }
};

/// What flowed through a world of `flow` between two states of its ledger (#653 step 3): what
/// the flows panel draws and the observatory writes for a minute. Energy in units, grains whole.
struct Flows {
    /// Energy the plants took from the light, burnt, and passed with their fruit into the litter.
    double light{}, respired{}, died{};
    /// Energy the litter decayed into heat.
    double decayed{};
    /// Per Level: energy taken in (fruit, catches), burnt into heat, and passed by the dead to
    /// the litter.
    std::array<double, level_count> intake{}, heat{}, returned{};
    /// Energy that arrived from outside the books (the hand's food), in squares revealed, and
    /// that sowers passed to their fields.
    double imported{}, explored{}, sown{};
    /// Grains weathered from rock, and lost to smoke and erosion.
    std::int64_t weathered{}, lost{};

    /// The share of the light the plants took that the grazers took in, and of that the
    /// hunters: the trophic efficiency of each level. Nothing when the level below took none.
    std::optional<double> grazer_efficiency() const;
    std::optional<double> hunter_efficiency() const;
};

/// The flows from `before` to `after`, two ledgers of one world, `before` the earlier.
Flows flows_between(const Ledger &before, const Ledger &after);

/// The star of a world of `flow` at one tick: its light, from 0 at night to 1 at noon, the
/// temperature in kelvin, and the factor its rates are scaled by (Arrhenius).
struct Star {
    float light{}, temperature{}, rate{1};
};

/// The star at tick `tick` of a world of `ticks_per_second` ticks a second: one kinetra::sin
/// for its light and one for its temperature, and one kinetra::exp for its rate.
Star star_at(const FlowSettings &flow, std::uint64_t tick, int ticks_per_second);

/// One block of the plant layer: a grid of cells over a box that hold plants, their grains,
/// soil grains, litter and the number of pieces of fruit on them, and whether each is ground.
/// An enclosed world has one block over its box; the open world one per revealed square of
/// its terrain (OpenTerrain::tile_size), made as the square is revealed.
struct PlantBlock {
    /// The plants of each cell in quanta and their grains, the soil grains, the litter in
    /// quanta and its grains, and the pieces of fruit on it.
    kinetra::CellGrid<std::int64_t> plants, litter;
    kinetra::CellGrid<std::int32_t> plant_grains, soil, litter_grains, fruit;
    /// Whether each cell is ground (1) or rock and wall (0).
    kinetra::CellGrid<std::uint8_t> ground;
    /// The marks of each cell (PlantMark's bits): the settling that changes it this tick.
    kinetra::CellGrid<std::uint8_t> marks;
    /// Whether the block updates: an open world's square sleeps while no creature is near
    /// (Plants::rest()), keeping its state as it stands.
    bool awake{true};

    /// Empty cells of `cell_size` over `box`, none of them ground.
    PlantBlock(kinetra::Aabb box, float cell_size);
};

/// What a Plants holds beyond its settings, as a stored world keeps it (#653 step 3): its
/// blocks with their cells and whether each is awake, the open world's square of each block,
/// the ledger, the fruit budget's state, the counts of sleeps and wakes, and the plants' random
/// stream. The marks are not part of it: the world sets them before every update.
struct PlantsState {
    /// The blocks in the order they were made, their marks clear.
    std::vector<PlantBlock> blocks;
    /// In the open world, the square of each block as (column, row), in the blocks' order;
    /// empty in an enclosed world.
    std::vector<std::pair<int, int>> squares;
    Ledger ledger;
    /// The share of fruit_rate that holds this second, and the chances summed so far in it.
    double fruit_share{1}, chances{};
    std::uint64_t sleeps{}, wakes{};
    std::mt19937 random;
};

/// A disc of the layer that settling changes (#653 step 2b): every cell whose center lies
/// within `radius` of `center` carries `bits`.
struct PlantMark {
    /// A field's cells: smoke stops no fruit there.
    static constexpr std::uint8_t field = 1;
    /// A field that holds seeds: its cells grow `field_growth` times as fast.
    static constexpr std::uint8_t sown = 2;
    /// A field whose engine runs: its cells grow twice as fast again.
    static constexpr std::uint8_t engine = 4;
    /// A working kiln's smoke: no fruit, and the soil loses `smoke_loss` grains a second.
    static constexpr std::uint8_t smoke = 8;

    kinetra::Vec2 center;
    float radius{};
    std::uint8_t bits{};
    bool operator==(const PlantMark &) const = default;
};

/// The plant layer of a world of `flow` (#653): its blocks of cells (PlantBlock), the star of
/// the tick, the plants' own random stream and the ledger. A value type.
///
/// Each cell is updated once a simulated second. In an enclosed world tick t updates slice
/// `t % ticks_per_second` of `ticks_per_second` slices of its block (kinetra::CellGrid::slice()),
/// in row-major order; in the open world tick t updates every awake block whose number is
/// `t % ticks_per_second` modulo it, whole. A second of a cell is growth, respiration, dieback,
/// decay, fruit and spread. Plants spread within a block: its edge keeps the share of a
/// missing neighbor, as the grid's own edge does.
class Plants {
  public:
    /// A layer of `flow` over `box` for a world of `ticks_per_second` whose pieces of food
    /// hold `food_energy` and have `food_radius`, with its stream seeded by `seed`; `ground(center)` tells
    /// whether the cell of that center is ground, where plants grow, or rock or wall, where they die. Every
    /// cell of ground starts with `plants_at_start` and `soil_at_start`, booked as the start.
    Plants(const FlowSettings &flow, kinetra::Aabb box, int ticks_per_second, float food_energy,
           float food_radius, std::uint32_t seed, const std::function<bool(kinetra::Vec2)> &ground);
    /// A layer of `flow` for an open world of squares of `square_size`, as the first
    /// constructor but with no block yet: add_square() makes one per revealed square.
    /// `square_size` must be a whole number of cells (World::validate() checks it).
    Plants(const FlowSettings &flow, float square_size, int ticks_per_second, float food_energy,
           float food_radius, std::uint32_t seed);

    /// A layer of `flow` as `state` holds it, for a world of `ticks_per_second` whose pieces of
    /// food hold `food_energy` and have `food_radius`, at tick `ticks` (whose star it shines
    /// with until the next update): of the open world for a `square_size` above zero, as the
    /// second constructor, else of an enclosed world. Throws std::invalid_argument for a state
    /// that is not of such a layer: no block or more than one for an enclosed world, squares
    /// that are not one per block, twice the same square, or a block whose cells are not of
    /// `flow`'s size.
    Plants(const FlowSettings &flow, float square_size, int ticks_per_second, float food_energy,
           float food_radius, std::uint64_t ticks, PlantsState state);
    /// The layer's state, as the third constructor takes it.
    PlantsState state() const;

    /// Makes the block of the open world's square `square` (rows and columns of
    /// `square_size`, as kinetra::grid_cell() counts them), its cells of ground as
    /// `ground(center)` says, with the plants and soil of the start; booked as the start when
    /// `at_start`, else as explored. Does nothing for a square that has its block. Throws
    /// std::logic_error for a layer of an enclosed world.
    void add_square(kinetra::GridCell square, const std::function<bool(kinetra::Vec2)> &ground,
                    bool at_start);
    /// The open world's squares sleep while no creature is near (#653 step 2b): wakes the
    /// block of every square in `near` (sorted by column, then row, as pairs) and puts every
    /// other to sleep. Returns the squares that fell asleep now, in the order of the blocks:
    /// the world returns the fruit lying on them with return_fruit(). A sleeping block is not
    /// updated and does not catch up the time it slept.
    std::vector<kinetra::GridCell> rest(const std::vector<std::pair<int, int>> &near);
    /// Books a piece of fruit at `point` that goes back into its cell as the square falls
    /// asleep: its energy into the cell's plants up to their capacity and the rest into its
    /// litter, its grains into the soil.
    void return_fruit(kinetra::Vec2 point);
    /// How often a block fell asleep and woke again.
    std::uint64_t sleeps() const { return sleeps_; }
    std::uint64_t wakes() const { return wakes_; }
    /// Marks the cells of `marks` for this tick (PlantMark), clearing the marks of the call
    /// before; a list equal to the one before changes nothing.
    void set_marks(const std::vector<PlantMark> &marks);
    /// Scales the gross growth of the wild plants, those of a cell not sown
    /// (PlantMark::sown), by `factor` from the next update() on: a drought (#694). One by
    /// default and after a drought. Throws std::invalid_argument outside [0, 1].
    void set_wild_growth(double factor);
    /// Books `quanta` a creature at a field of `center` and `radius` sows: they go into the
    /// plants of the field's cells of ground (whose centers lie within the radius, else the
    /// cell of the center), in equal shares with the rest to the first. Returns the quanta
    /// sown: none when no such cell is ground. The creature's own booking (book_body) gives
    /// them as its source. Throws std::invalid_argument for a negative amount.
    std::int64_t sow_field(kinetra::Vec2 center, float radius, std::int64_t quanta);

    /// Where a piece of fruit may lie: `fits(point)` is whether a piece at `point` is clear of
    /// rocks and walls.
    using Fits = std::function<bool(kinetra::Vec2)>;
    /// Advances the star to `tick` and updates that tick's slice. A cell that bears draws a
    /// point in it from the plants' stream, up to `bearing_tries` times, until one `fits`;
    /// returns the pieces of fruit born, which the world adds to its food in this order.
    const std::vector<kinetra::Vec2> &update(std::uint64_t tick, const Fits &fits);
    /// Bears a piece of fruit on a random cell of ground that can, at a point that `fits`: the
    /// world's food at the start. A cell where no drawn point fits is passed over for the next
    /// draw of a cell. Returns where, or nothing when no cell could.
    std::optional<kinetra::Vec2> bear_anywhere(const Fits &fits);

    /// Adds `quanta` of plants to `cell` of the first block from outside the books, as an
    /// import; their grains come from the soil as the cell grows. Throws
    /// std::invalid_argument for a negative amount and std::out_of_range for a cell outside it.
    void sow(kinetra::GridCell cell, std::int64_t quanta);
    /// Books a piece of fruit at `point` eaten by a creature that keeps `kept` of its grains:
    /// its quanta to `eaten`, the kept grains to the bodies and the rest dropped as dung into
    /// the soil of its cell. Throws std::invalid_argument unless `kept` is between zero and
    /// fruit_grains().
    void eat_fruit(kinetra::Vec2 point, std::int32_t kept);
    /// Books `grains` a living creature drops as dung at `point` into the soil of its cell.
    /// Throws std::invalid_argument for a negative amount.
    void drop_dung(kinetra::Vec2 point, std::int32_t grains);
    /// Books `grains` a creature brings from outside the books (a founder, a rescue) as arrived.
    /// Throws std::invalid_argument for a negative amount.
    void import_grains(std::int32_t grains);
    /// Books a piece of food from outside the books (the hand, the rift's cache) at `point`
    /// as fruit: its energy and grains imported.
    void import_fruit(kinetra::Vec2 point);

    /// Books a change of a living creature's energy from `before` to `after`, both as the
    /// float it holds: what it took or gave, with `source` the units it came from (positive)
    /// or went to (negative) other than heat: what of `source` it did not take goes to heat.
    /// `imported` books the source as an import; otherwise it comes from fruit already booked
    /// as eaten, or from (or goes to) another body, whose own booking has the opposite source.
    /// `level` is the creature's, for the ledger's split by level.
    void book_body(float before, float after, double source, bool imported, Level level = Level::grazers);
    /// Books a creature of `energy` and `grains` that dies at `point`: its energy goes to the
    /// litter of its cell in whole quanta, what is less than a quantum (or below zero, for a
    /// starved body) to heat, and its grains to the litter as well.
    void book_death(float energy, std::int32_t grains, kinetra::Vec2 point, Level level = Level::grazers);

    const FlowSettings &flow() const { return flow_; }
    const Star &star() const { return star_; }
    const Ledger &ledger() const { return ledger_; }
    /// The blocks, in the order they were made.
    const std::vector<PlantBlock> &blocks() const { return blocks_; }
    /// A cell's capacity, a piece of fruit and the plants a grain makes, in quanta.
    std::int64_t capacity() const { return capacity_; }
    std::int64_t fruit_quanta() const { return fruit_quanta_; }
    std::int64_t quanta_per_grain() const { return quanta_per_grain_; }
    /// The grains of a piece of fruit.
    std::int32_t fruit_grains() const { return fruit_grains_; }
    /// Whether `point` lies `margin` inside a block's box.
    bool covers(kinetra::Vec2 point, float margin = 0) const;
    /// The block of the open world's square `square`, or nothing (or an enclosed world).
    const PlantBlock *square(kinetra::GridCell square) const;

    /// Writes into `ledger` every compartment re-summed from the cells, `food` (the world's
    /// pieces, as fruit), and `energies` and `grains` (the living's), keeping the flows (light,
    /// imported, explored, returned, sown, heat, eaten, start, arrived, weathered and lost) of
    /// the books: the conservation test's check of them.
    Ledger audited(std::size_t food, const std::vector<float> &energies,
                   const std::vector<std::int32_t> &grains) const;

  private:
    /// A cell of the layer: its block and its index there.
    struct Place {
        std::size_t block{}, index{};
    };
    /// Fills `block`'s cells of ground, as `ground(center)` says, with the plants and soil of
    /// the start, and returns their plants in quanta and their grains (plants' and soil's).
    std::pair<std::int64_t, std::int64_t> seed_block(PlantBlock &block,
                                                     const std::function<bool(kinetra::Vec2)> &ground);
    /// One second of one cell: growth, respiration, dieback, grains, decay and fruit.
    void update_cell(PlantBlock &block, std::size_t index, const Fits &fits);
    /// Bears a piece of fruit on cell `index` of `block` at a point that fits, if one is
    /// drawn; where.
    std::optional<kinetra::Vec2> bear_on(PlantBlock &block, std::size_t index, const Fits &fits);
    /// Whether cell `index` of `block` can bear a piece now: ground, room for one, plants and
    /// grains.
    bool can_bear(const PlantBlock &block, std::size_t index) const;
    /// The cell of `point`: in an enclosed world, of the nearest point of its box. Throws
    /// std::logic_error for a point of the open world on a square with no block.
    Place place_of(kinetra::Vec2 point) const;
    /// Calls `visit(block, index)` for every cell whose center lies within `radius` of
    /// `center`, the blocks in order and each in row-major order.
    template <class Visit> void each_in(kinetra::Vec2 center, float radius, Visit visit);

    FlowSettings flow_;
    int ticks_per_second_{};
    Star star_;
    std::int64_t capacity_{}, fruit_quanta_{}, quanta_per_grain_{};
    std::int32_t fruit_grains_{};
    float food_radius_{};
    /// The open world's square size (zero in an enclosed world), and its blocks by square.
    float square_size_{};
    std::map<std::pair<int, int>, std::size_t> squares_;
    std::vector<PlantBlock> blocks_;
    /// The share of fruit_rate that holds this second, the open world's budget a second (zero
    /// in an enclosed world), and the summed chances of the cells that could bear this second.
    double fruit_share_{1}, budget_{}, chances_{};
    /// The marks of the last set_marks() and the cells they marked.
    std::vector<PlantMark> marks_;
    std::vector<Place> marked_;
    /// The factor of set_wild_growth().
    double wild_growth_{1};
    /// The grains every cell of ground weathers in this tick's second.
    std::int32_t weathering_{};
    std::uint64_t sleeps_{}, wakes_{};
    std::mt19937 random_;
    std::vector<std::int64_t> spread_scratch_;
    std::vector<std::int32_t> grain_scratch_;
    std::vector<kinetra::Vec2> born_;
    Ledger ledger_;
};

} // namespace evo
