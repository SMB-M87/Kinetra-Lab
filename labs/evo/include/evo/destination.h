#pragma once

#include "evo/application.h"
#include "evo/newcomer.h"
#include "evo/world.h"

#include <kinetra_lab/storage.h>

#include <optional>
#include <string>
#include <string_view>

namespace evo {

struct Destination {
    World world;
    std::optional<Founder> hunter;
    std::string entry;
};

Destination open_world_destination(const kinetra_lab::Store *store);

std::optional<std::string> leaving_text(const Application &application);

struct WalkIn {
    std::string refused;
    std::string entry;
};

WalkIn walk_in(Application &application, std::string_view newcomer_text, const kinetra_lab::Store *store);

}
