#pragma once
#include "capture/stage.h"
#include "capture/tour/canvas.h"
#include "capture/tour/narration.h"
#include "capture/tour/pointer_path.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/launcher.h>
#include <kinetra/runtime/settings_view.h>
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
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace demo {
class Application;
}
namespace evo {
class Application;
class World;
struct Creature;
}

namespace capture {
using FrameSink = std::function<void(const Canvas &)>;

inline constexpr int tour_width = 1920, tour_height = 1080, tour_frames_per_second = 60;

class Tour {
  public:
    Tour(kinetra::Runtime &runtime, FrameSink sink, std::uint32_t seed = capture_seed);
    Tour(const Tour &) = delete;
    Tour &operator=(const Tour &) = delete;

    void frame();
    void wait(double seconds);
    void pause(double shortest = 0.25, double longest = 0.5);
    void play(double seconds, const std::function<void(int frame)> &before);
    void fade_in(double seconds);
    void fade_out(double seconds);

    kinetra::Vec2 pointer() const { return pointer_; }
    void move_to(kinetra::Vec2 point);
    void aim_at(kinetra::Vec2 point);
    void press_mouse(bool down);
    void click();
    void right_click();
    void click_at(kinetra::Vec2 point);
    void click_on(const std::function<kinetra::Vec2()> &target, double longest = 3);
    void scroll(int notches);

    void hold(std::initializer_list<kinetra::Key> keys, double seconds);
    void tap(std::initializer_list<kinetra::Key> keys) { hold(keys, 0.14); }
    void set_held(std::initializer_list<kinetra::Key> keys);

    void caption(std::string text);
    void title(std::string text, double seconds);
    void term(std::string text, double seconds = 7);
    void slide(std::string heading);
    void slide_line(std::string text);
    void end_slide();

    void chapter(std::string title, std::string summary, Audience audience = Audience::everyone);
    void keep_corner_free(float pixels) { corner_inset_ = pixels; }
    void say(std::string text);
    void listen();
    bool speaking() const { return frames_ < narration_.voice_free(); }
    long frames() const { return frames_; }
    Transcript transcript() const { return narration_.finish(frames_); }
    Transcript partial_transcript() const { return narration_.partial(frames_); }

    bool in_menu() const { return host_.session() == nullptr; }
    const kinetra::LaunchMenu &menu() const { return menu_; }
    bool finished() const { return finished_; }
    kinetra_lab::Session &session();
    kinetra::Vec2 viewport() const { return runtime_.camera.viewport; }
    const kinetra::Camera2D &camera() const { return runtime_.camera; }
    kinetra::MenuLayout menu_layout(std::size_t cards) const;
    void click_menu_card(std::size_t slot, std::size_t cards);
    void click_menu_page(bool forward, std::size_t cards);
    void click_listed_card(std::size_t card, std::size_t cards);
    void click_menu_button(kinetra::FooterButton button, std::size_t cards);

    void toggle_debug_menu();
    void click_row(std::string_view label);
    void step_row(std::string_view label, bool up, int times = 1);

    void open_settings(std::size_t sim_lines, std::size_t debug_lines, std::size_t actions = 0);
    void click_setting(std::string_view label);
    void click_settings_action(float x);

  private:
    void click_menu_point(kinetra::Vec2 target, std::optional<std::size_t> card);
    struct Ring {
        kinetra::Vec2 center;
        double age{};
        kinetra::Color color;
    };
    struct PanelMirror;

    static constexpr std::size_t key_count = static_cast<std::size_t>(kinetra::Key::count);

    void step(const kinetra::Input &input);
    kinetra::Input state() const;
    void read_frame();
    void draw_overlays();
    void press_button(bool right);

    struct SlideLine {
        std::string text;
        double strength{};
    };

    void draw_slide();
    void draw_chapter_card();

    kinetra::Runtime &runtime_;
    FrameSink sink_;
    kinetra::SessionHost host_;
    kinetra::LaunchMenu menu_;
    kinetra::ScreenFade fade_;
    std::mt19937 random_;
    bool finished_{};
    long frames_{};
    Narration narration_{tour_frames_per_second};

    kinetra::SyntheticInput input_;
    kinetra::Vec2 pointer_;

    Canvas scene_, canvas_;
    std::string caption_, shown_caption_, title_, term_;
    double caption_strength_{}, title_remaining_{}, title_strength_{}, term_remaining_{}, term_strength_{};
    std::string chapter_title_;
    bool chapter_for_programmers_{};
    float corner_inset_{};
    double card_remaining_{}, card_strength_{};
    bool slide_shown_{};
    double slide_strength_{};
    std::string slide_heading_;
    std::vector<SlideLine> slide_lines_;
    std::array<float, key_count> key_glow_{};
    float wheel_glow_{};
    bool wheel_up_{};
    std::vector<Ring> rings_;
    float brightness_{1};
    std::shared_ptr<PanelMirror> panel_;
};

const demo::Application &demo_application(Tour &tour);
kinetra::Vec2 nearest_demo_agent(Tour &tour, kinetra::Vec2 near);

std::span<const std::string_view> tour_parts();

const evo::Application &evo_application(Tour &tour);

std::optional<std::uint32_t>
lasting_evo_creature(const evo::World &world, float seconds,
                     const std::function<std::optional<float>(const evo::Creature &)> &rank);

void require_tour_parts(std::span<const std::string> names);

void play_tour(Tour &tour, std::span<const std::string> parts = {});
}
