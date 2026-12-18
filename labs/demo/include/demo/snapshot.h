#pragma once

#include "demo/simulation.h"

#include <cstdint>
#include <istream>
#include <ostream>
#include <string_view>

/// Demo's snapshot (SMB-M87/Kinetra#426): a simulation in Kinetra's snapshot contract
/// (`kinetra/simulation/snapshot.h`), stored as its whole state (Simulation::store()) and
/// restored from it without running again.
namespace demo {

/// The kind and version in the header line of Demo's snapshot (kinetra::SnapshotHeader).
/// Version 1 is the header line followed by Simulation::store()'s state, which has its own
/// version.
inline constexpr std::string_view snapshot_kind = "demo";
inline constexpr std::uint32_t snapshot_version = 1;

/// Writes `simulation` as Demo's snapshot: the header line with `tick` and the simulation's
/// fingerprint, then Simulation::store().
void store_snapshot(std::ostream &out, const Simulation &simulation, std::uint64_t tick);
/// The simulation store_snapshot() wrote. Throws std::runtime_error for another kind or
/// version, for what Simulation::restored() refuses, and when the restored simulation's
/// fingerprint is not the stored one.
Simulation restored_snapshot(std::istream &in);

} // namespace demo
