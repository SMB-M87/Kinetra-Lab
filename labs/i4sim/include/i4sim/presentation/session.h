#pragma once
#include "i4sim/blueprint/blueprint.h"
#include "kinetra_lab/guide.h"
#include "kinetra_lab/session.h"
#include <cstdint>
#include <filesystem>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/runtime/sound.h>
#include <kinetra/view/accessibility.h>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace i4sim {
inline constexpr float initial_zoom = 25;
std::unique_ptr<kinetra_lab::Session> create_session(
    std::uint32_t seed = 42, const std::filesystem::path &directory = default_blueprint_directory(),
    const std::optional<std::filesystem::path> &initial_blueprint = std::nullopt, bool running = false,
    unsigned updates_per_second = 200, std::shared_ptr<kinetra_lab::GuideMemory> guide = nullptr);
struct FloorStart {
    std::string entry{};
    std::optional<Blueprint> run{};
    bool open_file{};
};
std::unique_ptr<kinetra_lab::Session> create_floor_session(const FloorStart &start, std::uint32_t seed,
                                                           const std::filesystem::path &directory,
                                                           unsigned updates_per_second,
                                                           std::shared_ptr<kinetra_lab::GuideMemory> guide);
std::vector<kinetra::SettingsRow> settings_panel_rows(bool &statistics, bool &debug, bool &frame_times,
                                                      kinetra::Accessibility &accessibility,
                                                      kinetra::SoundSettings &sound,
                                                      std::vector<kinetra::ActionRow> my_data = {},
                                                      std::optional<kinetra::ChoiceRow> view = {});
}
