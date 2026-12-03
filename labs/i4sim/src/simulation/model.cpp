#include "i4sim/simulation/model.h"

namespace i4sim {
const char *profile_name(SteeringProfile profile) {
    switch (profile) {
    case SteeringProfile::original:
        return "ORIGINAL";
    case SteeringProfile::experimental_rvo:
        return "RVO EXPERIMENT";
    case SteeringProfile::reciprocal:
        return "RECIPROCAL";
    default:
        return "IMPROVED";
    }
}

MoverStatus mover_status(const Mover &m) {
    if (m.operator_held)
        return MoverStatus::held;
    if (m.coordination.corridor_retreating)
        return MoverStatus::corridor_retreat;
    if (m.coordination.passing)
        return MoverStatus::passing_detour;
    if (m.lifecycle == MoverLifecycle::unreachable)
        return MoverStatus::unreachable;
    return m.product ? MoverStatus::allocated : MoverStatus::available;
}
std::span<const Interaction> recipe(ProductKind kind) {
    using enum Interaction;
    static constexpr Interaction personalized[]{place_housing, place_trimmer,    place_lever,
                                                place_card,    personalize_card, remove_assy};
    static constexpr Interaction trimmer[]{place_housing, place_trimmer, place_lever, remove_assy};
    if (kind == ProductKind::personalized)
        return personalized;
    return trimmer;
}
} // namespace i4sim
