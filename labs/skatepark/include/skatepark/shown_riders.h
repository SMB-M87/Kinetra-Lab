#pragma once

#include <cstddef>
#include <optional>
#include <vector>

namespace skatepark {

class ShownRiders {
  public:
    static constexpr double fade_seconds = 0.6, patience_seconds = 3;

    ShownRiders(std::size_t riders, std::size_t shown);

    void advance(std::size_t wanted, std::optional<std::size_t> followed, const std::vector<bool> &in_view,
                 double elapsed);

    std::size_t count() const;
    bool settled(std::size_t wanted) const;
    bool shown(std::size_t rider) const { return riders_.at(rider).shown; }
    float share(std::size_t rider) const { return static_cast<float>(riders_.at(rider).share); }
    std::size_t number(std::size_t rider) const;
    std::size_t next(std::size_t rider) const;
    std::vector<std::size_t> all() const;

  private:
    struct Presence {
        bool shown{};
        double share{};
    };

    std::vector<Presence> riders_;
    double waited_{};
};

}
