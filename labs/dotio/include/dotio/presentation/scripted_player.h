#pragma once
#include "dotio/application.h"

#include <kinetra/view/camera.h>
#include <kinetra/view/input.h>

#include <optional>

namespace dotio {
Enemy *scripted_target(Application &application, const kinetra::Camera2D &camera);

kinetra::Vec2 lead_offset(kinetra::Vec2 offset, kinetra::Vec2 velocity, float bolt_speed);

inline constexpr float longest_lead_ticks = 90;

std::optional<kinetra::Vec2> scripted_aim(Application &application, const kinetra::Camera2D &camera);

bool recovery_in_view(Application &application, const kinetra::Camera2D &camera, float margin);

inline constexpr double scripted_leg_seconds = 1;
inline constexpr double scripted_fire_seconds = 0.45;

kinetra::Key scripted_walk(double seconds);
bool scripted_fire(double seconds);

class ScriptedPlayer {
  public:
    kinetra::Input next(double elapsed, Application &application, const kinetra::Camera2D &camera);

  private:
    double seconds_{};
    std::optional<kinetra::Vec2> pointer_{};
};
}
