#pragma once

#include "evo/world.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace evo {

enum class Rung : std::uint8_t { child, camp, fire, hut, field, across, cart, mine };
inline constexpr std::size_t rung_count = 8;
inline constexpr std::array<Rung, rung_count> all_rungs{Rung::child, Rung::camp,   Rung::fire, Rung::hut,
                                                        Rung::field, Rung::across, Rung::cart, Rung::mine};

std::span<const Rung> rungs_of(Habitat habitat);
std::vector<Rung> card_rungs_of(Habitat habitat);

std::string_view rung_name(Rung rung);

std::optional<Rung> rung_of(const Event &event);

struct Reached {
    std::optional<std::uint64_t> tick{};
    std::optional<std::uint32_t> generation{};
    bool operator==(const Reached &) const = default;
};

class Ladder {
  public:
    void observe(const World &world);
    const std::optional<Reached> &reached(Rung rung) const {
        return reached_[static_cast<std::size_t>(rung)];
    }
    std::optional<Rung> next() const;
    std::span<const Rung> rungs() const { return rungs_of(habitat_); }
    void clear() { *this = {}; }

  private:
    std::array<std::optional<Reached>, rung_count> reached_{};
    bool observed_{};
    std::size_t chronicle_read_{};
    std::uint64_t tick_{};
    std::uint32_t front_{};
    Habitat habitat_{Habitat::meadow};
};

}
