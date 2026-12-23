#pragma once
#include "capture/stage.h"
#include "capture/walkthrough/canvas.h"
#include "capture/walkthrough/pointer_path.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/launcher.h>
#include <kinetra/view/synthetic_input.h>
#include <kinetra_lab/session.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <memory>
#include <optional>
#include <random>
#include <string_view>
#include <vector>

namespace capture {
using FrameSink = std::function<void(const Canvas &)>;

inline constexpr int walkthrough_frames_per_second = 60;

class Walkthrough {
  public:
    Walkthrough(kinetra::Runtime &runtime, FrameSink sink, std::uint32_t seed = capture_seed);
    Walkthrough(const Walkthrough &) = delete;
    Walkthrough &operator=(const Walkthrough &) = delete;

    void frame();
    void wait(double seconds);
    void pause(double shortest = 0.25, double longest = 0.5);

    void move_to(kinetra::Vec2 point);
    void aim_at(kinetra::Vec2 point);
    void click();
    void click_at(kinetra::Vec2 point);
    void click_on(const std::function<kinetra::Vec2()> &target, double longest = 3);
    void scroll(int notches);

    void hold(std::initializer_list<kinetra::Key> keys, double seconds);
    void tap(std::initializer_list<kinetra::Key> keys) { hold(keys, 0.14); }

    bool in_menu() const { return host_.session() == nullptr; }
    const kinetra::LaunchMenu &menu() const { return menu_; }
    kinetra_lab::Session &session();
    kinetra::Vec2 viewport() const { return runtime_.camera.viewport; }
    const kinetra::Camera2D &camera() const { return runtime_.camera; }
    kinetra::MenuLayout menu_layout() const;
    void click_menu_card(std::size_t slot);
    void click_menu_page(bool forward);
    void click_listed_card(std::size_t card);
    void click_menu_button(kinetra::FooterButton button);

    void toggle_debug_menu();
    void click_row(std::string_view label);
    void step_row(std::string_view label, bool up, int times = 1);

    void open_settings(std::size_t sim_lines, std::size_t debug_lines);
    void click_setting(std::string_view label);
    void click_settings_action(float x);

  private:
    void click_menu_point(kinetra::Vec2 target, std::optional<std::size_t> card);
    struct Ring {
        kinetra::Vec2 center;
        double age{};
    };
    struct PanelMirror;

    static constexpr std::size_t key_count = static_cast<std::size_t>(kinetra::Key::count);

    void step(const kinetra::Input &input);
    void read_frame();
    void draw_overlays();

    kinetra::Runtime &runtime_;
    FrameSink sink_;
    kinetra::SessionHost host_;
    kinetra::LaunchMenu menu_;
    kinetra::ScreenFade fade_;
    std::mt19937 random_;
    bool finished_{};

    kinetra::SyntheticInput input_;
    kinetra::Vec2 pointer_;

    Canvas scene_, canvas_;
    std::array<float, key_count> key_glow_{};
    float wheel_glow_{};
    bool wheel_up_{};
    std::vector<Ring> rings_;
    std::shared_ptr<PanelMirror> panel_;
};
}
