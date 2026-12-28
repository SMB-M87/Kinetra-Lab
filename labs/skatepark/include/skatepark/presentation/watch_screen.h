#pragma once

#include "skatepark/presentation/crowd.h"
#include "skatepark/presentation/screen_parts.h"
#include "skatepark/presentation/watch_camera.h"
#include "skatepark/watch_controls.h"

#include <kinetra/runtime/settings_view.h>
#include <kinetra/runtime/ui/frame.h>
#include <kinetra/runtime/ui/status_strip.h>
#include <kinetra/runtime/ui/touch_controls.h>
#include <kinetra/view/ui/layout.h>

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace skatepark {

using WatchTouch = kinetra::ui::TouchControls<WatchAction>;

WatchTouch watch_touch_controls(WatchView view);

inline constexpr std::array watch_buttons{WatchAction::ride, WatchAction::camera, WatchAction::next,
                                          WatchAction::pause};

std::array<ScreenButton, watch_buttons.size()> watch_screen_buttons(bool paused);
kinetra::ui::Rect watch_button_rect(WatchAction action, kinetra::Vec2 viewport);
kinetra::Vec2 watch_frame_times_origin(kinetra::Vec2 viewport);
std::optional<WatchAction> watch_buttons_frame(kinetra::ui::Frame &frame,
                                               const kinetra::SettingsOverlay &settings,
                                               kinetra::Vec2 viewport, bool paused, ScreenWords &words);

struct Watched {
    const Riders *riders{};
    std::optional<std::size_t> chosen{};
    std::size_t number{}, shown{};
    std::optional<std::size_t> room{};
    WatchView view{};
    bool paused{};
    bool explains{};
    std::string notice{};
    kinetra::Device device{};
};

std::string name(WatchView view);
std::vector<kinetra::ui::StatusRow> watch_rows(const kinetra::ui::Theme &theme, const Watched &watched);

std::optional<kinetra::ui::Rect> mark_rect(const kinetra::EyeCamera &eye, const SeenRider &rider);
void mark_frame(kinetra::ui::Frame &frame, const kinetra::EyeCamera &eye, const SeenRider &rider,
                std::size_t number, ScreenWords &words);

}
