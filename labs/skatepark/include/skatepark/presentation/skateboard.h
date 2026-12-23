#pragma once

#include <kinetra/runtime/lit_scene.h>
#include <kinetra/simulation/rolling_body.h>

#include <array>
#include <memory>
#include <vector>

namespace skatepark {

struct SeenBoard {
    kinetra::Pose pose{};
    kinetra::Vec3 velocity{};
    std::array<float, kinetra::RollingState::axle_count> axle_lean{};
    float wheel_turn{};

    kinetra::Vec3 middle() const;
};

class BoardMotion {
  public:
    explicit BoardMotion(const kinetra::RollingState &board) { put(board); }

    void put(const kinetra::RollingState &board);
    void ticked(const kinetra::RollingState &board, float seconds);
    SeenBoard seen(float share) const;

  private:
    SeenBoard before_, now_;
};

class SkateboardModel {
  public:
    SkateboardModel();

    void show(const SeenBoard &board, float sky, std::vector<kinetra::LitPiece> &pieces) const;
    void show_shadow(const kinetra::SolidScene &scene, const SeenBoard &board,
                     std::vector<kinetra::LitPiece> &pieces) const;

  private:
    using Shape = std::shared_ptr<const kinetra::LitMesh>;
    Shape grip_, plies_, underside_, truck_, hanger_, bushing_, wheel_, hub_;
    std::vector<Shape> shadow_;
};

}
