#pragma once

#include "skatepark/look.h"
#include "skatepark/picture_detail.h"

#include <kinetra/runtime/lit_scene.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/view/actions.h>

#include <string>
#include <vector>

namespace skatepark {

enum class ShadowDetail { full, half, off, count };

struct Appearance {
    look::Hour hour{look::Hour::afternoon};
    ShadowDetail shadows{ShadowDetail::full};
    bool fine_grain{true};
    PictureDetail detail{};
    bool chosen_for_device{};

    void suit(kinetra::Device device);
};

kinetra::Daylight daylight(look::Hour hour);
kinetra::Shadows shadows(ShadowDetail detail);
kinetra::Resolution resolution(DetailLevel level);
std::string detail_notice(const PictureDetail &detail);
void dress(kinetra::LitScene &scene, const Appearance &appearance);
std::vector<kinetra::SettingsRow> appearance_rows(Appearance &appearance);

}
