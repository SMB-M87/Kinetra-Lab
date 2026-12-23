#include "skatepark/presentation/appearance.h"

#include <cstddef>
#include <string>
#include <utility>

namespace skatepark {
namespace {

std::vector<std::string> detail_names() {
    return {"FULL", "MID", "LOW"};
}

template <class Value>
kinetra::ChoiceRow choice(const std::string &label, const std::vector<std::string> &options, Value &value) {
    return {.label = label,
            .options = options,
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

kinetra::Resolution resolution(DetailLevel level) {
    switch (level) {
    case DetailLevel::mid:
        return {.scale = look::mid_picture_scale, .samples = look::picture_samples};
    case DetailLevel::low:
        return {.scale = look::low_picture_scale, .samples = look::picture_samples};
    case DetailLevel::full:
    case DetailLevel::count:
        break;
    }
    return {.scale = 1, .samples = look::picture_samples};
}

std::string detail_notice(const PictureDetail &detail) {
    const auto level = detail_names().at(static_cast<std::size_t>(detail.level()));
    switch (detail.notice()) {
    case DetailNotice::lowered:
        return "Slow picture: DETAIL is now " + level;
    case DetailNotice::put_back:
        return "Less was no faster: DETAIL is " + level + " again";
    case DetailNotice::none:
        break;
    }
    return {};
}

void dress(kinetra::LitScene &scene, const Appearance &appearance) {
    scene.light = daylight(appearance.hour);
    scene.shadows = shadows(appearance.shadows);
    scene.resolution = resolution(appearance.detail.level());
    scene.fine_grain = appearance.fine_grain;
}

std::vector<kinetra::SettingsRow> appearance_rows(Appearance &appearance) {
    auto &detail = appearance.detail;
    return {choice("HOUR", {"08", "12", "17", "20"}, appearance.hour),
            kinetra::ChoiceRow{
                .label = "DETAIL",
                .options = detail_names(),
                .chosen = [&detail] { return static_cast<std::size_t>(detail.level()); },
                .choose = [&detail](std::size_t option) { detail.choose(static_cast<DetailLevel>(option)); }},
            choice("SHADOWS", {"FULL", "HALF", "OFF"}, appearance.shadows),
            kinetra::ToggleRow{"FINE GRAIN", &appearance.fine_grain}};
}

}
