#pragma once

#include "skatepark/presentation/screen_words.h"

#include <kinetra/runtime/settings_view.h>
#include <kinetra/runtime/ui/frame.h>
#include <kinetra/runtime/ui/status_strip.h>
#include <kinetra/runtime/ui/touch_controls.h>
#include <kinetra/view/input.h>
#include <kinetra/view/ui/layout.h>

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace skatepark {

struct ScreenButton {
    std::string_view label;
    std::string_view card;
    float width;
};

std::vector<kinetra::ui::Rect> button_rects(std::span<const ScreenButton> buttons, kinetra::Vec2 viewport);
kinetra::Vec2 frame_times_origin(std::span<const kinetra::ui::Rect> buttons, kinetra::Vec2 viewport);
std::optional<std::size_t> buttons_frame(kinetra::ui::Frame &frame, const kinetra::SettingsOverlay &settings,
                                         std::span<const ScreenButton> buttons, kinetra::Vec2 viewport,
                                         ScreenWords &words);
bool another_finger_taps_gif(const kinetra::SettingsOverlay &settings, const kinetra::Input &input);

std::string measured(float value, int decimals, std::string_view unit);
std::string speed_text(float metres_per_second);

kinetra::ui::Rect strip_frame(kinetra::ui::Frame &frame, kinetra::Vec2 viewport, kinetra::ui::FreeSpan span,
                              const std::vector<kinetra::ui::StatusRow> &rows, std::string_view card,
                              ScreenWords &words);

}
