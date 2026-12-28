#pragma once

#include "evo/world.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace evo {

struct Kin {
    std::uint32_t id{};
    std::uint32_t generation{};
    std::optional<std::size_t> parent{};
    std::optional<std::uint64_t> died{};
    std::optional<std::size_t> second_parent{};
    bool operator==(const Kin &) const = default;
};

class Lineage {
  public:
    void observe(const World &world);
    std::span<const Kin> kin() const { return kin_; }
    std::size_t living() const { return living_; }
    std::size_t most_alive() const { return most_alive_; }
    std::uint32_t generation() const { return generation_; }
    void clear() { *this = {}; }

  private:
    std::optional<std::size_t> place_of(std::uint32_t id) const;
    void bury(const World &world);
    void take_in(const World &world);

    std::vector<Kin> kin_;
    std::uint32_t last_id_{};
    std::size_t living_{}, most_alive_{};
    std::uint32_t generation_{};
    bool begun_{};
};

}
