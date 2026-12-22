#pragma once

#include <kinetra/runtime/settings_view.h>
#include <kinetra/view/gestures.h>
#include <kinetra/view/input.h>
#include <kinetra/view/ui/layout.h>

#include <memory>
#include <utility>
#include <vector>

namespace kinetra_lab {

class GifPress {
  public:
    void ask() { asked_ = true; }
    [[nodiscard]] bool take() { return std::exchange(asked_, false); }

  private:
    bool asked_{};
};

inline kinetra::GifButton gif_button_for(const std::shared_ptr<GifPress> &press) {
    return press ? kinetra::GifButton::shown : kinetra::GifButton::hidden;
}

class GifToolbar {
  public:
    explicit GifToolbar(std::shared_ptr<GifPress> press) : press_(std::move(press)) {}

    [[nodiscard]] kinetra::GifButton button() const { return gif_button_for(press_); }

    [[nodiscard]] kinetra::SettingsOverlay on(kinetra::SettingsOverlay overlay) const {
        overlay.show_gif_button(button());
        return overlay;
    }

    void follow(const kinetra::SettingsOverlay &settings) const {
        if (press_ && settings.gif_pressed())
            press_->ask();
    }

    [[nodiscard]] static kinetra::Input left_for_game(const kinetra::SettingsOverlay &settings,
                                                      kinetra::Input input, kinetra::ui::Rect neighbor = {}) {
        if (settings.gif_button() == kinetra::GifButton::hidden || settings.visible())
            return input;
        const auto on_button = [&](const kinetra::Finger &finger) {
            const bool tap = finger.farthest <= kinetra::GestureThresholds{}.tap_slop_at(input.density);
            const auto at = tap ? finger.position : finger.start;
            return !neighbor.contains(at) &&
                   kinetra::SettingsOverlay::toolbar_at(at, kinetra::Device::touch, input.density,
                                                        settings.gif_button(), settings.debug_button()) ==
                       kinetra::ToolbarButton::gif;
        };
        std::erase_if(input.fingers, on_button);
        if (settings.pointer_taken())
            input.clicked = input.mouse_down = input.right_clicked = input.right_mouse_down = false;
        return input;
    }

  private:
    std::shared_ptr<GifPress> press_;
};

}
