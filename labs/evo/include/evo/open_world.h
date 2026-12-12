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

/// The creature code of the hunter founder stored with the open world of this release
/// (evo/code.h), compiled in from `labs/evo/worlds/open.hunter` (#910).
std::string_view stored_open_world_hunter_text();

/// The hunter founder stored with the open world of this release: the hand's HUNTERS releases
/// copies of it there (Application::give_hunter_founder()), so that world needs no school at
/// its start. It is the hunters' pupil of Demo for `open_world_seed`, of reflex brains, as
/// `kinetra_evo --seed 4 --hold-hunter FILE` stores it, and keeps Demo's tribe; a code keeps
/// its brain to within half a scale step per gene (evo::decode). It is no founder of the
/// stored world, so no hunter rescue starts from it. Throws std::runtime_error when the
/// stored code is damaged or holds no hunter.
Founder stored_open_world_hunter();

/// Tops up each school to eight living grazers before a release stores its advanced world.
/// Takes graduates in stored class order, cycling if needed. Returns the number that walked
/// in. Throws std::runtime_error if a school in need has no graduates or the world cannot
/// fit all the arrivals. Use after advancing the world; ordinary play and saves omit it.
std::size_t admit_release_graduates(World &world);

} // namespace evo
