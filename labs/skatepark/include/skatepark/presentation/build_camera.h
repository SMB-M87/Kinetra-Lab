#pragma once

#include <kinetra/simulation/math.h>
#include <kinetra/simulation/solid_scene.h>
#include <kinetra/view/camera_rig.h>
#include <kinetra/view/eye_camera.h>

#include <optional>

namespace skatepark {

class BuildCamera {
  public:
    BuildCamera();

    void enter(const kinetra::SolidScene &scene, const kinetra::EyeView &from, kinetra::Vec2 at, bool calm);
    void advance(const kinetra::SolidScene &scene, double seconds, kinetra::Vec2 viewport);

    void look_at(kinetra::Vec2 at) { at_ = at; }
    kinetra::Vec2 looks_at() const { return at_; }
    void turn_on();
    void next_distance();
    void zoom(float steps) { orbit_.zoom(steps); }

    kinetra::Vec2 on_floor(kinetra::Vec2 direction) const;
    std::optional<kinetra::Vec2> dragged(kinetra::Vec2 from, kinetra::Vec2 to, float height,
                                         kinetra::Vec2 viewport) const;
    kinetra::EyeCamera eye(kinetra::Vec2 viewport) const;

  private:
    kinetra::Vec3 point(const kinetra::SolidScene &scene) const;

    kinetra::OrbitCamera orbit_;
    kinetra::Vec2 at_{};
};

}
