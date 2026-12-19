#pragma once
#include "dotio/application.h"

#include <kinetra/view/camera.h>

#include <optional>

namespace capture {
dotio::Enemy *dotio_target(dotio::Application &application, const kinetra::Camera2D &camera);

kinetra::Vec2 lead_offset(kinetra::Vec2 offset, kinetra::Vec2 velocity, float bolt_speed);

float dotio_bolt_speed(const dotio::Player &player);

inline constexpr float longest_lead_ticks = 90;

std::optional<kinetra::Vec2> dotio_aim(dotio::Application &application, const kinetra::Camera2D &camera);

bool dotio_recovery_in_view(dotio::Application &application, const kinetra::Camera2D &camera, float margin);
}
