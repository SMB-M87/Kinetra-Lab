#pragma once

#include "skatepark/watch_look.h"

#include <array>
#include <cstddef>
#include <optional>
#include <vector>

namespace skatepark {

struct FrameTook {
    double interval{};
    std::optional<double> work{};
    bool counts{};
};

class RidersByTime {
  public:
    RidersByTime(std::size_t first, std::size_t most);

    void frame(const FrameTook &took);
    void start_over();

    std::size_t riders() const { return riders_of(at_); }
    std::size_t choice() const { return look::rider_choices[at_]; }

  private:
    struct Tried {
        int too_much{};
        double again{};
    };

    std::size_t riders_of(std::size_t at) const;
    void measure_again();
    void judge();
    bool room_for_more();
    void more();
    void fewer(double median);

    std::size_t most_, first_{}, at_{}, came_from_{};
    std::array<Tried, look::rider_choices.size()> tried_{};
    std::vector<double> intervals_, works_;
    double warm_seconds_{}, window_seconds_{}, watched_{}, before_{};
    int late_windows_{}, roomy_windows_{};
    bool descends_{}, rests_{};
};

}
