#pragma once

#include "skatepark/look.h"

#include <kinetra/runtime/lit_scene.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/view/actions.h>

#include <vector>

namespace skatepark {

enum class ShadowDetail { full, half, off, count };

struct Appearance {
    look::Hour hour{look::Hour::afternoon};
    ShadowDetail shadows{ShadowDetail::full};
    bool fine_grain{true};
    bool chosen_for_device{};

    void suit(kinetra::Device device);
};

kinetra::Daylight daylight(look::Hour hour);
kinetra::Shadows shadows(ShadowDetail detail);
void dress(kinetra::LitScene &scene, const Appearance &appearance);
std::vector<kinetra::SettingsRow> appearance_rows(Appearance &appearance);

}
