#pragma once
#include "i4sim/blueprint/blueprint.h"
#include "kinetra_lab/guide.h"
#include "kinetra_lab/session.h"
#include <memory>
#include <optional>

namespace i4sim {
inline constexpr float initial_zoom = 25;
std::unique_ptr<kinetra_lab::Session> create_session(
    std::uint32_t seed = 42, const std::filesystem::path &directory = default_blueprint_directory(),
    const std::optional<std::filesystem::path> &initial_blueprint = std::nullopt, bool running = false,
    unsigned updates_per_second = 200, std::shared_ptr<kinetra_lab::GuideMemory> guide = nullptr);
}
