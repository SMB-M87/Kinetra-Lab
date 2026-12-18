#pragma once

#include "i4sim/simulation/simulation.h"

#include <cstdint>
#include <istream>
#include <ostream>
#include <string_view>

/// i4sim's snapshot (SMB-M87/Kinetra#426): a simulation in Kinetra's snapshot contract
/// (`kinetra/simulation/snapshot.h`), stored as its blueprint, seed and journal
/// (Simulation::store()) and restored by running that journal again.
namespace i4sim {

/// The kind and version in the header line of i4sim's snapshot (kinetra::SnapshotHeader).
/// Version 1 is the header line followed by Simulation::store()'s journal, which has its own
/// version.
inline constexpr std::string_view snapshot_kind = "i4sim";
inline constexpr std::uint32_t snapshot_version = 1;

/// Writes `simulation` as i4sim's snapshot: the header line with its tick and fingerprint, then
/// Simulation::store().
void store_snapshot(std::ostream &out, const Simulation &simulation);
/// The simulation store_snapshot() wrote. Throws std::runtime_error for another kind or version,
/// for what Simulation::restored() refuses, and when the restored simulation's fingerprint is
/// not the stored one.
Simulation restored_snapshot(std::istream &in);

} // namespace i4sim
