#pragma once

#include "skatepark/controls.h"

#include <kinetra/simulation/fingerprint.h>
#include <kinetra/simulation/quaternion.h>
#include <kinetra/simulation/state_text.h>

#include <cstdint>
#include <optional>
#include <string>

namespace skatepark {

enum class Trick { none, kickflip, heelflip, shove_it, grab, grind, count };

struct LandedTrick {
    Trick kind{Trick::none};
    bool backwards{};
    friend bool operator==(const LandedTrick &, const LandedTrick &) = default;
};

std::string name(const LandedTrick &trick);

Trick asked_trick(const RideControls &controls);

enum class TrickEnd { nothing, landed, missed };

struct TrickState {
    LandedTrick now{};
    float seconds{};
    bool same_press{};
    float grind_seconds{};
    bool grind_backwards{};
    LandedTrick last{};
    std::uint64_t landed{};

    bool holds_the_board() const { return now.kind == Trick::grab && same_press; }
    bool stops_turning(const RideControls &controls) const;
    float share() const;
    kinetra::Quaternion board_turn() const;

    bool fly(const RideControls &controls, float air_seconds, float travel);
    bool misses(float help) const;
    TrickEnd touch_down(float help, bool settled);
    void grind(float travel);
    bool leave_the_edge();
    void drop();

    void add_to(kinetra::Fingerprint &print) const;
    void store(kinetra::StateWriter &out) const;
    static TrickState restored(kinetra::StateReader &in);
    friend bool operator==(const TrickState &, const TrickState &) = default;

  private:
    void earn(const LandedTrick &trick);
};

struct RideEvents {
    bool popped{};
    std::optional<float> landing_speed{};
    bool trick_started{};
    bool grind_started{}, grind_ended{};
    bool trick_landed{};
    std::optional<LandedTrick> grind_landed{};
    bool fell{};
};

}
