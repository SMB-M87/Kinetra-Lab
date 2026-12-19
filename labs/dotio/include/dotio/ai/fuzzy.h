#pragma once

namespace dotio {
enum class Distance { close, average, far };
enum class Fear { anxious, neutral, warrior };
enum class Ammo { full, midway, empty };

class Fuzzy {
  public:
    static bool evaluate(float distance, float fear, float ammo);
    static float spawn_rate(float nearby_load);

  private:
    static float triangle(float x, float a, float b, float c);
    static float trapezoid(float x, float a, float b, float c, float d);
    static float classify_distance(float distance, Distance &result);
    static float classify_fear(float fear, Fear &result);
    static float classify_ammo(int ammo, Ammo &result);
};
}
