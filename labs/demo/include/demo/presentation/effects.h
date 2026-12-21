#pragma once

#include "demo/application.h"
#include <kinetra/view/motion.h>
#include <kinetra/view/particles.h>
#include <kinetra/view/ui/theme.h>

#include <cstdint>

namespace demo {

struct Effects {
    kinetra::ParticleField sparks;
    kinetra::Shake shake;
    std::uint64_t seen{};

    explicit Effects(std::uint32_t seed);
    void advance(double elapsed, const Application &application, const kinetra::ui::Motion &motion);
};

}
