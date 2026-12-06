#pragma once
// The open world of the release: one world, kept in the repository as a file, that every
// release lets live on for a while and stores again (issue 575).
#include "evo/world.h"

#include <cstddef>
#include <string_view>

namespace evo {

/// The stored open world of this release, as World::store() wrote it. It is compiled in from
/// `labs/evo/worlds/open.world`, so a program has it without a file beside it.
std::string_view stored_open_world_text();

/// The open world of this release, restored to live on under `rules`: the world the stored
/// schools' graduates founded on `open_world_seed`, as it stood when the release stored it.
/// Its habitat, its extents, settling and tools are its own, as World::restored() says.
/// Throws as World::restored() does when `rules` are invalid.
World stored_open_world(const WorldSettings &rules = {});

/// Tops up each school to eight living grazers before a release stores its advanced world.
/// Takes graduates in stored class order, cycling if needed. Returns the number that walked
/// in. Throws std::runtime_error if a school in need has no graduates or the world cannot
/// fit all the arrivals. Use after advancing the world; ordinary play and saves omit it.
std::size_t admit_release_graduates(World &world);

} // namespace evo
