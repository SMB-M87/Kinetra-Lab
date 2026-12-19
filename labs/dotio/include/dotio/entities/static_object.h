#pragma once

#include <kinetra/simulation/physics.h>

namespace dotio {
class StaticObject {
  public:
    bool is_active;
    kinetra::Body body;

    explicit StaticObject(kinetra::Vec2 position, float direction, bool active);
};
}
