#pragma once

#include "evo/world.h"

#include <cstdint>
#include <istream>
#include <ostream>
#include <string_view>

/// Evo's snapshot (SMB-M87/Kinetra#426): a world in Kinetra's snapshot contract
/// (`kinetra/simulation/snapshot.h`), so a fault leaves the whole world behind and a run can be
/// restored at a tick and compared by its fingerprints.
namespace evo {

/// The kind and version in the header line of Evo's snapshot (kinetra::SnapshotHeader). Version
/// 1 is the header line followed by World::store()'s text, which has its own version.
inline constexpr std::string_view snapshot_kind = "evo";
inline constexpr std::uint32_t snapshot_version = 1;

/// Writes `world` as Evo's snapshot: the header line with its tick and fingerprint, then
/// World::store().
void store_snapshot(std::ostream &out, const World &world);
/// The world store_snapshot() wrote, under `rules` as World::restored() takes them. Throws
/// std::runtime_error for another kind or version, for what World::restored() refuses, and
/// when the restored world's fingerprint is not the stored one.
World restored_snapshot(std::istream &in, const WorldSettings &rules);

} // namespace evo
