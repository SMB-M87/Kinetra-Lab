#pragma once

#include "evo/bonds.h"
#include "evo/world.h"

#include <cstdint>
#include <optional>
#include <vector>

namespace evo {

bool kin(const Creature &one, const Creature &other);
float mutual_familiarity(const Creature &one, const Creature &other);
bool bonded(const Creature &one, const Creature &other, const BondSettings &settings);

struct Relations {
    struct Parent {
        std::uint32_t id{};
        bool lives{};
        bool operator==(const Parent &) const = default;
    };
    bool acquainted{};
    std::optional<Acquaintance> partner;
    std::vector<Parent> parents;
    std::vector<std::uint32_t> children;
    std::vector<Acquaintance> known;
};
Relations relations_of(const World &world, const Creature &creature);

enum class LinkKind : std::uint8_t { family, known, bond };

struct Link {
    std::uint32_t from{}, to{};
    LinkKind kind{LinkKind::known};
    float familiarity{};
    bool own{};
    bool operator==(const Link &) const = default;
};
std::vector<Link> links_shown(const World &world, const Creature *followed, bool everybody);

std::size_t bond_count(const World &world);

}
