#pragma once

#include "skatepark/lines.h"
#include "skatepark/rider.h"

#include <kinetra/simulation/math.h>

#include <optional>
#include <vector>

namespace skatepark {

struct Plan {
    std::optional<Line> line{};
    float aside{};
    bool pop{};
    float pop_before{};
    float speed{};
    float seconds{};
    bool back_off{};
    std::optional<float> wriggle{};
    bool restart{};
    std::vector<kinetra::Vec2> route{};

    bool leg() const { return !line && !wriggle && !restart; }
    bool in_one_go() const { return line && !route.empty(); }
};

class Pilot {
  public:
    Pilot(const Lines &lines, Plan plan)
        : lines_(&lines), plan_(std::move(plan)), stage_(plan_.wriggle ? Stage::wriggle : Stage::back_off) {}

    RideControls steer(const Rider &rider);
    bool crossing() const { return stage_ == Stage::cross; }
    bool finished() const { return stage_ == Stage::finished; }
    const Plan &plan() const { return plan_; }

  private:
    enum class Stage { wriggle, back_off, approach, cross, finished };

    RideControls toward(const Rider &rider, kinetra::Vec2 target) const;
    RideControls approach(const Rider &rider, kinetra::Vec2 place);
    RideControls cross(const Rider &rider, kinetra::Vec2 place);
    void enter(Stage stage);

    const Lines *lines_;
    Plan plan_;
    Stage stage_;
    float first_travel_{}, stage_seconds_{}, slow_seconds_{};
    bool been_over_{}, popped_{};
};

RideControls hold_still(const Rider &rider);

}
