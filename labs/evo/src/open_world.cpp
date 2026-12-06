#include "evo/open_world.h"

#include <sstream>
#include <string>

namespace evo {

World stored_open_world(const WorldSettings &rules) {
    std::istringstream text{std::string(stored_open_world_text())};
    return World::restored(text, rules);
}

} // namespace evo
