#include "evo/snapshot.h"

#include <kinetra/simulation/snapshot.h>

#include <stdexcept>
#include <string>

namespace evo {

static_assert(kinetra::Snapshot<World, WorldSettings>);

void store_snapshot(std::ostream &out, const World &world) {
    kinetra::write_snapshot_header(
        out, {std::string(snapshot_kind), snapshot_version, world.ticks(), world.fingerprint()});
    world.store(out);
}

World restored_snapshot(std::istream &in, const WorldSettings &rules) {
    const auto header = kinetra::read_snapshot_header(in, snapshot_kind);
    if (header.version != snapshot_version)
        throw std::runtime_error("Evo snapshot version " + std::to_string(header.version) +
                                 " is not supported, only " + std::to_string(snapshot_version));
    auto world = World::restored(in, rules);
    kinetra::check_restored(header, world);
    return world;
}

} // namespace evo
