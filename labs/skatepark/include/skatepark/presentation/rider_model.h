#pragma once

#include "skatepark/rider_pose.h"

#include <kinetra/runtime/lit_scene.h>
#include <kinetra/view/eye_camera.h>
#include <kinetra/view/ui/layout.h>

#include <array>
#include <memory>
#include <optional>
#include <vector>

namespace skatepark {

class RiderMotion {
  public:
    explicit RiderMotion(const RiderPose &pose) { put(pose); }

    void put(const RiderPose &pose) { before_ = now_ = pose; }
    void ticked(const RiderPose &pose);
    RiderPose seen(float share) const;

  private:
    RiderPose before_, now_;
};

class RiderModel {
  public:
    RiderModel();

    void show(const RiderPose &pose, float sky, std::vector<kinetra::LitPiece> &pieces) const;

  private:
    using Shape = std::shared_ptr<const kinetra::LitMesh>;
    struct Drawn {
        Shape shape;
        kinetra::Color color;
    };

    Drawn hips_, chest_, head_, helmet_, shoe_;
    std::array<Drawn, 2> arm_, leg_;
};

std::optional<kinetra::ui::Rect> rider_on_screen(const kinetra::EyeCamera &eye, const RiderPose &pose);

}
