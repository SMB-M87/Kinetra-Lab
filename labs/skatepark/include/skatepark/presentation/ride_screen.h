#pragma once

#include "skatepark/controls.h"
#include "skatepark/park.h"
#include "skatepark/pieces.h"
#include "skatepark/presentation/screen_words.h"
#include "skatepark/rider.h"

#include <kinetra/runtime/settings_view.h>
#include <kinetra/runtime/ui/frame.h>
#include <kinetra/runtime/ui/status_strip.h>
#include <kinetra/runtime/ui/touch_controls.h>
#include <kinetra/view/eye_camera.h>
#include <kinetra/view/ui/layout.h>

#include <array>
#include <optional>
#include <string>
#include <vector>

namespace skatepark {

using TouchControls = kinetra::ui::TouchControls<RideAction>;

TouchControls ride_touch_controls();

inline constexpr std::array screen_actions{RideAction::build, RideAction::watch, RideAction::camera,
                                           RideAction::restart, RideAction::pause};

kinetra::ui::Rect button_rect(RideAction action, kinetra::Vec2 viewport);
kinetra::Vec2 ride_frame_times_origin(kinetra::Vec2 viewport);

std::optional<RideAction> buttons_frame(kinetra::ui::Frame &frame, const kinetra::SettingsOverlay &settings,
                                        kinetra::Vec2 viewport, bool paused, ScreenWords &words);

struct Told {
    float speed{};
    std::string doing{};
    std::string trick{};
    bool trick_is_new{};
    bool paused{};
    bool started{};
    std::string notice{};
    kinetra::Device device{};
};

std::string doing(const Rider &rider);
float told_speed(const Rider &rider);
std::vector<kinetra::ui::StatusRow> status_rows(const kinetra::ui::Theme &theme, const Told &told);

void strip_frame(kinetra::ui::Frame &frame, kinetra::Vec2 viewport, const TouchControls &controls,
                 const std::vector<kinetra::ui::StatusRow> &rows, ScreenWords &words);

std::string card_of(PartKind kind);
void explain_park(kinetra::ui::Frame &frame, const kinetra::EyeCamera &eye, const Park &park,
                  const ParkScene &place);

}
