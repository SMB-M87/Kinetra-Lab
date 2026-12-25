#pragma once

#include "dotio/application.h"

#include <cstdint>
#include <istream>
#include <memory>
#include <ostream>
#include <string_view>

namespace dotio {

inline constexpr std::string_view snapshot_kind = "dotio";
inline constexpr std::uint32_t snapshot_version = 3;

void store_snapshot(std::ostream &out, const Application &application, std::uint64_t tick);
std::unique_ptr<Application> restored_snapshot(std::istream &in);

}
