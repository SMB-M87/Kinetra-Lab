#pragma once
#include "launcher/applications.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/session.h>
#include <kinetra/view/color_vision.h>
#include <kinetra/view/synthetic_input.h>
#include <kinetra/view/ui/explain.h>

#include <cstddef>
#include <filesystem>
#include <functional>
#include <initializer_list>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace demo {
class Application;
}
namespace dotio {
class Application;
}
namespace evo {
class Application;
}

namespace capture {
inline constexpr std::uint32_t capture_seed = 42;
inline constexpr unsigned i4sim_updates_per_second = 200;

class Stage {
  public:
    static constexpr int steps_per_second = 60;
    static constexpr double step_seconds = 1.0 / steps_per_second;
    static constexpr int steps_per_frame = 4;
    static constexpr int clip_fps = steps_per_second / steps_per_frame;
    static_assert(steps_per_second % steps_per_frame == 0, "a clip frame is a whole number of steps");
    using FrameScript = std::function<void(int frame)>;

    Stage(kinetra::Runtime &runtime, std::filesystem::path output, std::string scene);
    void set_color_vision(kinetra::ColorVision vision) { vision_ = vision; }
    Stage(const Stage &) = delete;
    Stage &operator=(const Stage &) = delete;

    void start(launcher::Variant variant, std::optional<std::size_t> configuration = std::nullopt);
    void start_dotio();
    dotio::Application &dotio();
    const demo::Application &demo() const;
    evo::Application &evo();
    void start_i4sim(std::string_view blueprint);
    const kinetra::ui::ExplainRegistry &explained() const;
    std::string status();

    void step();
    void steps(int count);
    void wait(double seconds);
    void play(int frames, const FrameScript &script);
    int play_until(int limit, const FrameScript &script, const std::function<bool()> &done);
    void hold(std::initializer_list<kinetra::Key> keys);
    void hold_button(bool down);
    void press(kinetra::Key key);
    void scroll(float notches);
    void toggle_debug_menu();
    void click(kinetra::Vec2 point);
    void point_at(kinetra::Vec2 point);
    void aim(kinetra::Vec2 point) { pointer_ = point; }
    void toggle_setting(std::string_view label);
    void open_settings();
    void click_setting(std::string_view label);
    void click_debug_label(std::string_view label);

    void shot();
    void record(int frames, const FrameScript &script);
    void write_frame() const;

    std::filesystem::path clip_directory() const { return output_ / scene_; }
    kinetra::Vec2 viewport() const { return runtime_.camera.viewport; }
    kinetra::Runtime &runtime() { return runtime_; }
    void render();

  private:
    kinetra::Session &session();
    void advance();
    void advance_frame(const FrameScript &script, int frame);
    void release();
    kinetra::Input state() const;
    kinetra::Vec2 settings_point(std::string_view label) const;
    void save(const std::filesystem::path &path) const;

    kinetra::Runtime &runtime_;
    std::filesystem::path output_;
    std::string scene_;
    std::unique_ptr<kinetra::Session> session_;
    dotio::Application *dotio_{};
    std::size_t settings_actions_{};
    kinetra::SyntheticInput input_;
    kinetra::Vec2 pointer_;
    kinetra::ColorVision vision_{kinetra::ColorVision::normal};
};

launcher::Options capture_options();

std::vector<kinetra::LaunchChoice> launcher_choices();

void run_every_due_tick(kinetra::Session *session);
}
