#pragma once

#include "evo/world.h"

#include <kinetra/simulation/log.h>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <span>
#include <string_view>
#include <utility>

namespace evo {

/// Simulated seconds between two observations of the tribes and camps.
inline constexpr double observation_seconds = 60;
/// The side, in world units, of the square cells a tribe's territory is counted in.
inline constexpr float territory_cell = 8;
/// The version of the files an Observatory writes; raised when a field changes meaning or goes.
inline constexpr int observatory_format = 1;

/// Writes what happens in a world to a directory as lines of JSON, to analyse after the run
/// ([issue 634](https://github.com/SMB-M87/Kinetra-Lab/issues/634)):
///
/// - `run.json`: the world's seed, habitat, rules that matter to a reader, and the names of
///   its tribes.
/// - `tribes.jsonl`: every observation_seconds, a line per tribe and role that has lived: how
///   many live, the births, founders that walked in and deaths by cause since the last line,
///   their mean energy, generation and mutation factors, the grazers that know each craft, their diligence,
///   their territory, and the tribe's camps and fires.
/// - `camps.jsonl`: at the same moments, a line per camp: where it stands and what it has.
/// - `events.jsonl`: the chronicle, a line per event as it happens.
/// - `lineage.jsonl`: a line per creature that is born, walks in or dies, and at the start one
///   per creature alive; with ids and parents, so a line of descent can be walked back.
/// - `ledger.jsonl`, only under Ecology::flow (#653): at each observation of the tribes, a line
///   with the star, the stocks of energy (plants, fruit, litter, grazers, hunters) and of
///   grains, the flows since the line before (Flows) and the trophic efficiency of each level,
///   null where the level below took in nothing. `run.json` then names the ecology; a world of
///   pieces writes neither.
///
/// It only reads the world: a world observed is the same world as one that is not. Floats are
/// written as the shortest digits that read back as the same float, so two runs of the same
/// world give the same files on every platform.
class Observatory {
  public:
    /// Opens `directory`, made if missing, and writes `run.json` and the living of `world` as
    /// it stands. `tribes` names the tribes by number, as the census does; a tribe past its
    /// end is named by its number. Throws std::runtime_error when a file cannot be written.
    ///
    /// With a `log` (the run's, which outlives the observatory), every event of the chronicle
    /// also goes there as `evo.observatory` at info, its kind as the message and its tribe, school
    /// and craft as fields, and every observation at debug; the files stay as they are.
    Observatory(const std::filesystem::path &directory, const World &world,
                std::span<const std::string_view> tribes, kinetra::Log *log = nullptr);

    /// Records what the last tick of `world` did; observes the tribes and camps once
    /// observation_seconds have passed since the last observation. Call it after every tick.
    void observe(const World &world);
    /// Observes the tribes and camps as they stand, unless that was just done, and flushes
    /// the files. Throws std::runtime_error when a file could not be written.
    void close(const World &world);

    /// The observations of the tribes and camps written so far.
    std::uint64_t observations() const { return observations_; }

  private:
    /// What happened to a tribe's creatures of one role since its last line.
    struct Changes {
        std::uint64_t births{}, founded{}, starved{}, aged{}, caught{};
    };

    void lineage(const World &world);
    void chronicle(const World &world);
    void observation(const World &world);
    std::string_view tribe_name(std::uint8_t tribe) const;

    std::filesystem::path directory_;
    std::span<const std::string_view> tribes_;
    std::ofstream run_, tribe_lines_, camps_, events_, lineage_, ledger_lines_;
    /// Under flow, the ledger at the last observation, which the next line's flows start from.
    std::optional<Ledger> ledger_at_;
    /// The highest creature id written to the lineage, and the chronicle's events written.
    std::uint32_t last_id_{};
    std::size_t events_written_{};
    /// The world's seconds at the last observation, and how many there were.
    double observed_at_{};
    std::uint64_t observations_{};
    /// Every tribe and role that has lived since the start, with what happened to it since its
    /// last line; it keeps a line in every observation once it has one.
    std::map<std::pair<std::uint8_t, Role>, Changes> changes_;
    /// Pieces of food (a hunter: grazers caught) eaten by every creature of a tribe and role
    /// that has died since the start; a line's `eaten` adds the living's.
    std::map<std::pair<std::uint8_t, Role>, std::uint64_t> eaten_by_dead_;
    /// The run's log, or null.
    kinetra::Log *log_{};
};

} // namespace evo
