#pragma once

#include "skatepark/controls.h"
#include "skatepark/feel.h"
#include "skatepark/park.h"
#include "skatepark/tricks.h"

#include <kinetra/simulation/rolling_body.h>
#include <kinetra/simulation/solid_scene.h>

#include <cstdint>
#include <istream>
#include <optional>
#include <ostream>

namespace skatepark {

enum class Stance { riding, crouching, popping, fallen, count };

struct RiderState {
    kinetra::RollingState board{};
    Stance stance{Stance::riding};
    float travel{1};
    float stance_seconds{};
    float push_left{};
    float stopped_seconds{}, backing{};
    float still_seconds{}, air_seconds{}, safe_age{};
    kinetra::Pose safe{}, next_safe{};
    bool proven{}, slips{};
    std::uint64_t ticks{}, falls{}, pops{};
    TrickState tricks{};

    std::uint64_t fingerprint() const;
    void store(std::ostream &out) const;
    static RiderState restored(std::istream &in);
    friend bool operator==(const RiderState &, const RiderState &) = default;
};

kinetra::Pose standing_at(const kinetra::SolidScene &scene, const Spot &spot);

class Rider {
  public:
    Rider(const kinetra::SolidScene &scene, const Spot &start, float help = feel::help);

    RideEvents step(const kinetra::SolidScene &scene, const RideControls &controls);

    const RiderState &state() const { return state_; }
    void state(const RiderState &state);
    bool airborne() const { return state_.air_seconds > 0; }
    bool grinding() const { return state_.board.sliding(); }
    float speed() const;
    float height() const;

  private:
    void stand_up(const kinetra::Pose &at);
    void fall();
    void lie();
    void notice_ground();
    void remember_safe_place();
    bool fallen_now(kinetra::Vec3 before) const;
    void on_the_ground(const RideControls &controls, kinetra::RollingControls &out);
    void on_an_edge(const RideControls &controls, kinetra::RollingControls &out) const;
    void in_the_air(const RideControls &controls, kinetra::RollingControls &out, RideEvents &events);
    void judge_tricks(const RiderState &before, RideEvents &events);
    void push(const RideControls &controls, kinetra::RollingControls &out);
    void slow_down(const RideControls &controls, kinetra::RollingControls &out);
    struct Edge {
        kinetra::Vec3 away;
        bool above_the_legs;
    };
    std::optional<Edge> meets_an_edge(const kinetra::SolidScene &scene) const;
    void roll_back_from_an_edge(const kinetra::SolidScene &scene, const RideControls &controls);
    void drift_back_in_the_air(const Edge &edge, float slowest);
    bool keeps_sliding() const;
    bool lands_crosswise(const RiderState &before) const;
    kinetra::RollingSettings board_under(const RideControls &controls) const;
    void roll(const kinetra::SolidScene &scene, const kinetra::RollingControls &controls,
              kinetra::RollingSettings board, bool slips);
    void move_weight(const RideControls &controls, kinetra::RollingControls &out);

    kinetra::RollingBody body_;
    kinetra::Pose start_;
    RiderState state_;
    float help_;
};

}
