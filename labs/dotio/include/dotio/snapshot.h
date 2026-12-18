#pragma once

#include "dotio/application.h"

#include <cstdint>
#include <istream>
#include <memory>
#include <ostream>
#include <string_view>

/// Dotio's snapshot (SMB-M87/Kinetra#426): a run in Kinetra's snapshot contract
/// (`kinetra/simulation/snapshot.h`), stored as its whole state (Application::store()) and
/// restored from it without running again. The run is the Application, not the Simulation
/// alone, because the count to the enemies' next decision lives in its tick.
namespace dotio {

/// The kind and version in the header line of Dotio's snapshot (kinetra::SnapshotHeader).
/// Version 1 is the header line followed by Application::store()'s state, whose world has its
/// own version.
inline constexpr std::string_view snapshot_kind = "dotio";
inline constexpr std::uint32_t snapshot_version = 1;

/// Writes `application` as Dotio's snapshot: the header line with `tick` and the run's
/// fingerprint, then Application::store().
void store_snapshot(std::ostream &out, const Application &application, std::uint64_t tick);
/// The run store_snapshot() wrote. Throws std::runtime_error for another kind or version, for
/// what Application::restored() refuses, and when the restored run's fingerprint is not the
/// stored one.
std::unique_ptr<Application> restored_snapshot(std::istream &in);

} // namespace dotio
