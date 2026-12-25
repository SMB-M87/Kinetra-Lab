#pragma once
#include "i4sim/blueprint/blueprint.h"
#include "i4sim/presentation/floor_files.h"

#include <kinetra/runtime/launcher.h>

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace i4sim {
enum class StartCardKind {
    new_floor,
    open_file,
    own,
    broken,
    scene,
    blueprint,
};
struct StartCard {
    StartCardKind kind{};
    std::string name{}, text{};
    std::shared_ptr<const kinetra::RgbaImage> picture{};
    std::optional<FloorFile> floor{};
    std::filesystem::path path{};
};

std::shared_ptr<const kinetra::RgbaImage> floor_picture(const Blueprint &floor);

std::vector<StartCard> own_cards(FloorFiles &files);
StartCard shipped_card(const CatalogCard &card);
std::shared_ptr<const kinetra::RgbaImage> shipped_picture(const StartCard &card);
std::string floor_card_text(const FloorFile &file, FloorTime now);
}
