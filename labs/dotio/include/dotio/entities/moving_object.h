#pragma once

#include "dotio/entities/static_object.h"

namespace dotio {
class MovingObject : public StaticObject {
  public:
    explicit MovingObject(kinetra::Vec2 position, float direction, bool active);

    MovingObject();

    void update(float delta);
};
}
