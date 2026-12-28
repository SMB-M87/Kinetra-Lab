#pragma once

#include "skatepark/park.h"
#include "skatepark/presentation/ride_camera.h"
#include "skatepark/presentation/rider_model.h"
#include "skatepark/presentation/skateboard.h"
#include "skatepark/rider_pose.h"
#include "skatepark/riders.h"

#include <kinetra/view/eye_camera.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace skatepark {

struct SeenRider {
    SeenBoard board{};
    RiderPose body{};
    float travel{1};

    Filmed filmed() const;
};

class Crowd {
  public:
    Crowd(const Park &park, std::size_t count, std::uint32_t seed);

    void step();

    std::size_t count() const { return shown_.size(); }
    const Riders &riders() const { return riders_; }
    std::vector<SeenRider> seen(float share) const;

  private:
    struct Shown {
        BoardMotion board;
        RiderFigure figure;
        RiderMotion body;
        bool lay{};
    };

    Riders riders_;
    std::vector<Shown> shown_;
};

bool in_view(const kinetra::EyeCamera &eye, const SeenRider &rider);
bool shadow_in_view(const kinetra::EyeCamera &eye, const kinetra::SolidScene &park, const SeenRider &rider,
                    kinetra::Vec3 toward_sun);

std::optional<std::size_t> rider_at(const kinetra::EyeCamera &eye, const kinetra::SolidScene &park,
                                    std::span<const SeenRider> riders, kinetra::Vec2 pixel, float reach);

}
