#pragma once

#include "skatepark/controls.h"
#include "skatepark/feel.h"
#include "skatepark/park.h"

#include <kinetra/simulation/rolling_body.h>
#include <kinetra/simulation/solid_scene.h>

#include <cstdint>
#include <istream>
#include <ostream>

namespace skatepark {

enum class Stance { riding, crouching, popping, fallen, count };

struct RiderState {
    kinetra::RollingState board{};
    Stance stance{Stance::riding};
    float travel{1};
    float stance_seconds{};
    float push_left{};
    float stopped_seconds{}, backing{}, brace{};
    float still_seconds{}, air_seconds{}, safe_age{};
    kinetra::Pose safe{}, next_safe{};
    bool proven{};
    std::uint64_t ticks{}, falls{}, pops{};

    std::uint64_t fingerprint() const;
    void store(std::ostream &out) const;
    static RiderState restored(std::istream &in);
    friend bool operator==(const RiderState &, const RiderState &) = default;
};

kinetra::Pose standing_at(const kinetra::SolidScene &scene, const Spot &spot);

class Rider {
  public:
    Rider(const kinetra::SolidScene &scene, const Spot &start, float help = feel::help);

    void step(const kinetra::SolidScene &scene, const RideControls &controls);

    const RiderState &state() const { return state_; }
    void state(const RiderState &state);
    bool airborne() const { return state_.board.wheels_touching() == 0; }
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
    void push(const RideControls &controls, kinetra::RollingControls &out);
    void slow_down(const RideControls &controls, kinetra::RollingControls &out);
    bool slope_ahead(const kinetra::SolidScene &scene) const;
    void move_weight(const kinetra::SolidScene &scene, const RideControls &controls, kinetra::RollingControls &out);

    kinetra::RollingBody body_;
    kinetra::Pose start_;
    RiderState state_;
    float help_;
};

}
