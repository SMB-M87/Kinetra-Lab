#pragma once
#include "i4sim/simulation/detail/goals.h"
#include "i4sim/simulation/detail/shuttle.h"

#include <cstddef>
#include <optional>
#include <span>
#include <vector>

namespace i4sim::detail {
class Production;

Vec2 start_place(const Mover &mover);
bool heads_for_parking(const Mover &mover, const PerTickSettings &motion);

void take_parking(Goals &goals, std::size_t mover, std::span<const Vec2> next_work);
Vec2 waiting_place(Goals &goals, std::size_t mover, Vec2 target);
void leave_shut_parking(Goals &goals, const Production &production, const Shuttle &shuttle = {});

bool hand_over_parking(Fleet &fleet, std::span<const Vec2> places);
void return_to_start_places(Goals &goals);
std::vector<Vec2> parking_after_change(const Fleet &fleet, std::span<const std::optional<Vec2>> kept);
}
