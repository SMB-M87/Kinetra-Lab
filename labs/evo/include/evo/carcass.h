#pragma once

#include "evo/genes.h"

#include <kinetra/simulation/math.h>

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace evo {

enum class Role : std::uint8_t;
enum class Cause : std::uint8_t;

struct CarcassSettings {
    bool on{false};
    float seconds{60};
    float fertility{1};

    bool operator==(const CarcassSettings &) const = default;
};

void validate(const CarcassSettings &settings);

struct Carcass {
    std::uint32_t id{};
    std::uint8_t tribe{};
    Role role{};
    Cause cause{};
    kinetra::Vec2 position, facing{1, 0};
    Body body{};
    float grown{1}, shown{1};
    std::uint64_t tick{};
    float laid{}, left{};
};

struct CarcassAccount {
    double laid{}, eaten_by_hunters{}, eaten_by_grazers{}, returned{};

    bool operator==(const CarcassAccount &) const = default;
};

struct CarcassState {
    std::vector<Carcass> lying;
    CarcassAccount account;
};

bool balances(const CarcassState &state);

class Carcasses {
  public:
    Carcasses(const CarcassSettings &settings, int ticks_per_second, CarcassState state = {});

    void lay(const Carcass &carcass);
    float eat(std::size_t index, float most, Role eater);

    struct Returned {
        kinetra::Vec2 position;
        float energy{};
    };
    std::vector<Returned> decay(std::uint64_t tick);

    std::span<const Carcass> lying() const { return state_.lying; }
    const CarcassAccount &account() const { return state_.account; }
    const CarcassState &state() const { return state_; }
    std::uint64_t ticks() const { return seconds_ * per_second_; }

  private:
    std::uint64_t seconds_{}, per_second_{};
    CarcassState state_;
};

}
