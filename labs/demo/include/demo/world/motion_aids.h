#pragma once

#include <kinetra/simulation/diagnostic_record.h>
#include <kinetra/simulation/physics.h>
#include <kinetra/simulation/steering.h>

#include <optional>
#include <vector>

namespace demo {

struct SensedBody {
    kinetra::Vec2 center{};
    float radius{};
};

struct EncounterAid {
    float time{};
    kinetra::Vec2 agent{};
    kinetra::Vec2 neighbor{};
    kinetra::Body other{};
};

struct MotionAids {
    kinetra::Vec2 position{};
    kinetra::Vec2 wanted{};
    std::optional<EncounterAid> encounter;
    float range{}, terrain_range{};
    std::vector<SensedBody> sensed;
};

using SteeringRecord = kinetra::DiagnosticRecord<MotionAids, kinetra::SteerForces>;

}
