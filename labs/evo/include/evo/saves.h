#pragma once

#include "evo/world.h"

#include <kinetra_lab/storage.h>

#include <cstdint>
#include <string>

/// Evo's large entries in the run's store (kinetra_lab::Store): saved generations (`--save`
/// without a directory) and saved worlds (`--save-world` without a file), under `evo/` and
/// within kinetra_lab::budgets::evo(), the oldest removed first. Bytes as Evo writes them to a
/// file (evo/archive.h, World::store), not a kinetra_lab::Document. Links kinetra_lab_storage:
/// for composition roots and tests, never for the logic.
namespace evo::saves {

/// The entry of a generation of seed `seed` at `seconds` of a run started at `stamp`
/// (kinetra_lab::time_stamp): `evo/generations/<stamp>-seed<seed>-<seconds>s.evo`, the seconds
/// padded so that a run's generations sort by age.
[[nodiscard]] std::string generation_name(const std::string &stamp, std::uint32_t seed,
                                          std::uint64_t seconds);
/// The entry of a world stored at tick `ticks` of a run started at `stamp`:
/// `evo/worlds/<stamp>-tick<ticks>.world`, the ticks padded to 12 digits. Generations and worlds
/// share one budget, whose age order is by file name, so both begin it with the stamp.
[[nodiscard]] std::string world_name(const std::string &stamp, std::uint64_t ticks);

/// Two runs started in the same UTC second with the same seed, saving into one store, name their
/// entries alike, and the later write replaces the earlier.

/// Stores the creatures of `world` (evo::snapshot) as generation_name(); the name, or empty
/// when the generation is larger than the budget or the store has no room for it.
std::string save_generation(kinetra_lab::Store &store, const World &world, const std::string &stamp,
                            std::uint64_t seconds);
/// Stores `world` whole (World::store) as world_name(); the name, or empty as above.
std::string save_world(kinetra_lab::Store &store, const World &world, const std::string &stamp);

} // namespace evo::saves
