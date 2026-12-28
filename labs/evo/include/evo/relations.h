#pragma once

#include "evo/bonds.h"
#include "evo/world.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace evo {

struct ParentIds {
    std::array<std::uint32_t, 2> ids{};
    std::size_t count{};
    const std::uint32_t *begin() const { return ids.data(); }
    const std::uint32_t *end() const { return ids.data() + count; }
};
ParentIds parents_of(const Creature &creature);
bool is_parent_of(std::uint32_t id, const Creature &child);

bool kin(const Creature &one, const Creature &other);
float mutual_familiarity(const Creature &one, const Creature &other);
bool bonded(const Creature &one, const Creature &other, const BondSettings &settings);

Preferences traits_seen(const Creature &by, const Creature &other);
float attraction(const Creature &by, const Creature &other);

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
const Creature *partner_of(const World &world, const Creature &creature);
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
std::size_t of_two_parents(const World &world);

}
