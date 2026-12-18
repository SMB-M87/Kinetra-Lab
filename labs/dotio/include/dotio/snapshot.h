#pragma once

#include "dotio/application.h"

#include <cstdint>
#include <istream>
#include <memory>
#include <ostream>
#include <string_view>

/// Dotio's snapshot (SMB-M87/Kinetra#426): an application in Kinetra's snapshot contract
/// (`kinetra/simulation/snapshot.h`), stored as its seed, balance and journal
/// (Application::store()) and restored by running that journal again.
namespace dotio {

/// The kind and version in the header line of Dotio's snapshot (kinetra::SnapshotHeader).
/// Version 1 is the header line followed by Application::store()'s journal, which has its own
/// version.
inline constexpr std::string_view snapshot_kind = "dotio";
inline constexpr std::uint32_t snapshot_version = 1;

/// Writes `application` as Dotio's snapshot: the header line with its tick and fingerprint, then
/// Application::store().
void store_snapshot(std::ostream &out, const Application &application);
/// The application store_snapshot() wrote. Throws std::runtime_error for another kind or
/// version, for what Application::restored() refuses, and when the restored application's
/// fingerprint is not the stored one.
std::unique_ptr<Application> restored_snapshot(std::istream &in);

} // namespace dotio
