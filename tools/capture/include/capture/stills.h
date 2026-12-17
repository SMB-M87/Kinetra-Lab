#pragma once

#include "launcher/applications.h"

#include <cstddef>
#include <filesystem>
#include <span>
#include <string>
#include <vector>

namespace capture {
/// The size of a launcher still, in pixels: a card's picture slot at a 1080p window.
inline constexpr int still_width = 480, still_height = 270;

/// One card of the launcher that shows a still: the still's name (launcher::still_name()) and
/// the configuration of `variant` the card starts.
struct StillCard {
    std::string name;
    launcher::Variant variant;
    std::size_t configuration;
};

/// Every card of the launcher's lab pages that starts a configuration, in the launcher's
/// order: Demo's scenes, Dotio's difficulties, i4sim's catalog and Evo's worlds.
std::vector<StillCard> still_cards();

/// Renders the still of each card of still_cards() whose name is in `names`, or of every card
/// when `names` is empty, as `<name>.png` in `directory`, which is created if missing: the
/// session at capture_seed, a few seconds in, its world without the lab's own UI, at
/// still_width × still_height. Prints each file's name. Throws std::invalid_argument for a
/// name that no card has.
void write_stills(const std::filesystem::path &directory, std::span<const std::string> names);
} // namespace capture
