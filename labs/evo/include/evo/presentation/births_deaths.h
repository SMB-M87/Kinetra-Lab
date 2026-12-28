#pragma once

#include "evo/application.h"
#include "evo/presentation/births_deaths_look.h"
#include "evo/presentation/statistics.h"

#include <kinetra/simulation/math.h>
#include <kinetra/view/scene_camera.h>

#include <array>
#include <cstddef>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace evo {

LifeEnd life_end(Cause cause);
std::string_view body_card(Cause cause, bool eaten_empty = false);

struct CauseMark {
    kinetra::Vec2 center, right, up;
    float width{};
    kinetra::Vec2 at(kinetra::Vec2 share) const { return center + right * share.x + up * share.y; }
};

struct FallenBody {
    Carcass carcass;
    float radius{};
    kinetra::Vec2 along, side;
    float half_length{}, half_width{};
    float strength{};
    bool eaten_empty{}, detailed{};
    std::optional<CauseMark> mark;

    std::array<kinetra::Vec2, 2> core() const {
        const auto reach = along * (half_length - half_width);
        return {carcass.position - reach, carcass.position + reach};
    }
    kinetra::Vec2 at(kinetra::Vec2 in_radii) const {
        return carcass.position + (along * in_radii.x + side * in_radii.y) * radius;
    }
};
std::vector<FallenBody> fallen_bodies(const Application &application, const kinetra::SceneCamera &eye,
                                      kinetra::Aabb floor);

struct ParentLine {
    kinetra::Vec2 from;
    bool linked{};
};
struct YoungChild {
    kinetra::Vec2 at;
    std::vector<ParentLine> parents;
    std::uint8_t tribe{};
    std::optional<float> ring;
};
std::vector<YoungChild> young_children(const Application &application, kinetra::Aabb floor);

struct Blade {
    kinetra::Vec2 from, to;
    float width{};
};
std::vector<Blade> grass_blades(const World &world, const kinetra::SceneCamera &eye, kinetra::Aabb floor);

}
