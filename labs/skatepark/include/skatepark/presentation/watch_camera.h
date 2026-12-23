#pragma once

#include "skatepark/park.h"
#include "skatepark/pieces.h"
#include "skatepark/presentation/ride_camera.h"
#include "skatepark/watch_controls.h"

#include <kinetra/simulation/solid_scene.h>
#include <kinetra/view/camera_rig.h>
#include <kinetra/view/eye_camera.h>

#include <optional>

namespace skatepark {

enum class WatchView { drone, free, behind, count };

class WatchCamera {
  public:
    WatchCamera(const Park &park, const ParkScene &place);

    void show(WatchView view);
    void film_another(const Filmed &filmed, bool calm);
    void advance(const std::optional<Filmed> &filmed, const WatchControls &controls, double seconds,
                 bool calm, kinetra::Vec2 viewport);

    WatchView shows() const { return view_; }
    const kinetra::EyeView &view() const { return seen_; }
    kinetra::EyeCamera eye(kinetra::Vec2 viewport) const { return eye_camera(seen_, viewport); }

  private:
    void take_over(const Filmed &filmed, bool calm);
    void drone(const Filmed &filmed, const WatchControls &controls, double seconds, kinetra::Vec2 viewport);
    void fly(const WatchControls &controls, double seconds, kinetra::Vec2 viewport);

    kinetra::SolidScene scene_;
    WatchView view_{WatchView::drone};
    kinetra::OrbitCamera drone_;
    kinetra::FlyCamera flying_;
    RideCamera behind_;
    kinetra::EyeView seen_;
    std::optional<kinetra::Vec3> last_;
    bool fresh_{true}, held_over_{};
};

}
