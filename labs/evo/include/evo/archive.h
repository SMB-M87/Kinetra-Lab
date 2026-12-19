#pragma once

#include "evo/world.h"

#include <cstdint>
#include <istream>
#include <ostream>
#include <vector>

namespace evo {

struct Snapshot {
    std::uint32_t seed{};
    std::uint64_t tick{};
    std::vector<Creature> creatures;
};

Snapshot snapshot(const World &world, std::uint32_t seed);

void write(std::ostream &out, const Snapshot &snapshot);

Snapshot read(std::istream &in);

std::vector<Founder> founders(const Snapshot &snapshot);

}
