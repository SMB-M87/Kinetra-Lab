#include "evo/carcass.h"

#include "evo/world.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace evo {
namespace {
double taken_from(Carcass &carcass, float amount) {
    const float before = carcass.left;
    carcass.left = std::max(0.f, before - amount);
    return static_cast<double>(before) - static_cast<double>(carcass.left);
}
}

void validate(const CarcassSettings &settings) {
    constexpr float longest = 86400;
    if (!(settings.seconds >= 1 && settings.seconds <= longest &&
          static_cast<float>(static_cast<int>(settings.seconds)) == settings.seconds &&
          settings.fertility >= 0 && settings.fertility <= 100))
        throw std::invalid_argument("Invalid settings of the carcasses");
}

bool balances(const CarcassState &state) {
    constexpr double error = 1e-6;
    const auto &[laid, by_hunters, by_grazers, returned] = state.account;
    double lying = 0;
    for (const auto &carcass : state.lying)
        lying += static_cast<double>(carcass.left);
    return std::abs(laid - by_hunters - by_grazers - returned - lying) <= error * std::max(1.0, laid);
}

Carcasses::Carcasses(const CarcassSettings &settings, int ticks_per_second, CarcassState state)
    : seconds_(static_cast<std::uint64_t>(settings.seconds)),
      per_second_(static_cast<std::uint64_t>(ticks_per_second)), state_(std::move(state)) {
}

void Carcasses::lay(const Carcass &carcass) {
    state_.lying.push_back(carcass);
    state_.account.laid += static_cast<double>(carcass.laid);
}

float Carcasses::eat(std::size_t index, float most, Role eater) {
    const double taken = taken_from(state_.lying[index], std::max(0.f, most));
    (eater == Role::hunter ? state_.account.eaten_by_hunters : state_.account.eaten_by_grazers) += taken;
    return static_cast<float>(taken);
}

std::vector<Carcasses::Returned> Carcasses::decay(std::uint64_t tick) {
    std::vector<Returned> returned;
    for (auto &carcass : state_.lying) {
        const auto age = tick - carcass.tick;
        if (age == 0 || age % per_second_ != 0)
            continue;
        const auto parts = seconds_ - std::min(seconds_, age / per_second_) + 1;
        const float part = parts == 1 ? carcass.left : carcass.left / static_cast<float>(parts);
        const double taken = taken_from(carcass, part);
        state_.account.returned += taken;
        if (taken > 0)
            returned.push_back({carcass.position, static_cast<float>(taken)});
    }
    std::erase_if(state_.lying, [&](const Carcass &carcass) { return tick - carcass.tick >= ticks(); });
    return returned;
}

}
