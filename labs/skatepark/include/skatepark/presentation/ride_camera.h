#pragma once

#include <kinetra/simulation/solid_scene.h>
#include <kinetra/view/camera_rig.h>
#include <kinetra/view/eye_camera.h>

namespace skatepark {

struct Filmed {
    kinetra::Vec3 point{};
    kinetra::Vec3 velocity{};
    kinetra::Vec3 ahead{};
};

float lens_for(float lens, kinetra::Vec2 viewport);
kinetra::EyeCamera eye_camera(const kinetra::EyeView &view, kinetra::Vec2 viewport);

class RideCamera {
  public:
    RideCamera();

    void cut(const kinetra::SolidScene &scene, const Filmed &filmed);
    void advance(const kinetra::SolidScene &scene, const Filmed &filmed, double seconds, bool calm,
                 kinetra::Vec2 viewport);

    const kinetra::EyeView &view() const { return camera_.view(); }
    kinetra::EyeCamera eye(kinetra::Vec2 viewport) const { return eye_camera(view(), viewport); }

  private:
    kinetra::FollowCamera camera_;
    kinetra::Vec3 last_{};
    bool started_{};
};

}
