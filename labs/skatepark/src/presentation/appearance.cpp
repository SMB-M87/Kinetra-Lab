#include "skatepark/presentation/appearance.h"

#include <cstddef>
#include <string>
#include <utility>

namespace skatepark {
namespace {

template <class Value>
kinetra::ChoiceRow choice(std::string label, std::vector<std::string> options, Value &value) {
    return {.label = std::move(label),
            .options = std::move(options),
            .chosen = [&value] { return static_cast<std::size_t>(value); },
            .choose = [&value](std::size_t option) { value = static_cast<Value>(option); }};
}

}

void Appearance::suit(kinetra::Device device) {
    if (std::exchange(chosen_for_device, chosen_for_device || device != kinetra::Device::none) ||
        device != kinetra::Device::touch)
        return;
    shadows = ShadowDetail::half;
    fine_grain = false;
}

kinetra::Daylight daylight(look::Hour hour) {
    const auto &sky = look::sky(hour);
    return {.toward_sun = sky.toward_sun,
            .sun = sky.sun,
            .sun_strength = sky.sun_strength,
            .zenith = sky.zenith,
            .horizon = sky.horizon,
            .ground = sky.ground,
            .sky_strength = sky.sky_strength,
            .haze = {.begins = look::haze_begins, .full = look::haze_full}};
}

kinetra::Shadows shadows(ShadowDetail detail) {
    switch (detail) {
    case ShadowDetail::half:
        return {.fixed_pixels = look::fixed_shadow_pixels / 2,
                .moving_pixels = look::moving_shadow_pixels / 2};
    case ShadowDetail::off:
        return {.fixed_pixels = 0, .moving_pixels = 0};
    case ShadowDetail::full:
    case ShadowDetail::count:
        break;
    }
    return {.fixed_pixels = look::fixed_shadow_pixels, .moving_pixels = look::moving_shadow_pixels};
}

void dress(kinetra::LitScene &scene, const Appearance &appearance) {
    scene.light = daylight(appearance.hour);
    scene.shadows = shadows(appearance.shadows);
    scene.fine_grain = appearance.fine_grain;
}

std::vector<kinetra::SettingsRow> appearance_rows(Appearance &appearance) {
    return {choice("HOUR", {"08", "12", "17", "20"}, appearance.hour),
            choice("SHADOWS", {"FULL", "HALF", "OFF"}, appearance.shadows),
            kinetra::ToggleRow{"FINE GRAIN", &appearance.fine_grain}};
}

}
