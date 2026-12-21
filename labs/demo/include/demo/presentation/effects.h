#pragma once

#include "demo/application.h"
#include <kinetra/view/motion.h>
#include <kinetra/view/particles.h>
#include <kinetra/view/ui/theme.h>

#include <array>
#include <cstddef>
#include <cstdint>

namespace demo {

struct ActionRing {
    kinetra::Pulse pulse{kinetra::feedback_neutral.pulse_seconds, kinetra::feedback_neutral.pulse_growth,
                         kinetra::feedback_neutral.pulse_ring};
    kinetra::Vec2 at{};
    kinetra::Color color{};
};

struct Effects {
    static constexpr std::size_t ring_count = 4;

    kinetra::ParticleField sparks;
    kinetra::Shake shake;
    std::array<ActionRing, ring_count> rings{};
    std::size_t next_ring{};
    kinetra::Vec2 origin{};
    std::uint64_t seen{};

    explicit Effects(std::uint32_t seed);
    void advance(double elapsed, const Application &application, const kinetra::ui::Motion &motion);

  private:
    void follow_origin(kinetra::Vec2 now);
    void ring(kinetra::Vec2 at, kinetra::Color color);
};

}
