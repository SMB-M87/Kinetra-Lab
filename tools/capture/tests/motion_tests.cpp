#include "capture/scenes/scenes.h"
#include "capture/stage.h"
#include "capture/tour/canvas.h"
#include "capture/tour/tour.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/launcher.h>
#include <kinetra/runtime/renderer.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/view/synthetic_input.h>
#include <kinetra/view/ui/theme.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace {
constexpr int width = 1280, height = 800;
constexpr std::size_t sample_stride = 31;
constexpr std::size_t lab_cards = 4, demo_sim_lines = 4, demo_debug_lines = 3;

int frames_in(double seconds) {
    return static_cast<int>(std::ceil(seconds * capture::tour_frames_per_second));
}

struct Shown {
    bool in_menu{};
    float overlay{};
    std::vector<std::uint8_t> samples;
};

struct Recording {
    kinetra::Runtime runtime{"Launcher motion check", width, height};
    std::vector<Shown> shown;
    const capture::Tour *playing{};
    capture::Tour tour{runtime, [this](const capture::Canvas &canvas) { keep(canvas); }};

    explicit Recording(bool calm = false) {
        playing = &tour;
        if (calm) {
            auto theme = runtime.theme();
            theme.motion = kinetra::ui::calm_motion;
            runtime.set_theme(theme);
        }
    }
    void keep(const capture::Canvas &canvas) {
        Shown frame{playing->in_menu(), playing->menu().overlay_shown(), {}};
        for (std::size_t at = 0; at < canvas.rgb.size(); at += sample_stride)
            frame.samples.push_back(canvas.rgb[at]);
        shown.push_back(std::move(frame));
    }
    void visit_demo() {
        tour.click_menu_card(0, lab_cards);
        tour.wait(0.5);
        tour.click_menu_card(0, lab_cards);
        tour.wait(1);
        REQUIRE_FALSE(tour.in_menu());
        tour.open_settings(demo_sim_lines, demo_debug_lines);
        tour.wait(0.3);
        tour.click_settings_action(kinetra::SettingsOverlay::leave_x);
        tour.wait(1);
        REQUIRE(tour.in_menu());
    }
};

std::vector<Shown> demo_visit(bool calm) {
    Recording recording(calm);
    recording.visit_demo();
    return std::move(recording.shown);
}

std::vector<std::size_t> switches_of(const std::vector<Shown> &shown) {
    std::vector<std::size_t> found;
    for (std::size_t at = 1; at < shown.size(); ++at)
        if (shown[at].in_menu != shown[at - 1].in_menu)
            found.push_back(at);
    return found;
}

long difference(const Shown &a, const Shown &b) {
    REQUIRE(a.samples.size() == b.samples.size());
    long sum = 0;
    for (std::size_t at = 0; at < a.samples.size(); ++at)
        sum += std::abs(int{a.samples[at]} - int{b.samples[at]});
    return sum;
}
}

TEST_CASE("the tour fades in the application after the menu, and the menu after the application") {
    const auto shown = demo_visit(false);
    const auto switches = switches_of(shown);
    REQUIRE(switches.size() == 2);
    const auto fade = static_cast<std::size_t>(frames_in(kinetra::screen_fade_seconds));
    const long blank = difference(shown.at(switches[0]), shown.at(switches[1]));
    for (const auto at : switches) {
        CAPTURE(at);
        const auto missing = [&](std::size_t after) {
            return difference(shown.at(at + after), shown.at(at + 2 * fade));
        };
        CHECK(blank < missing(0) / 10);
        CHECK(missing(0) > missing(3));
        CHECK(missing(3) > missing(8));
        CHECK(missing(8) > missing(fade));
    }
}

TEST_CASE("the tour's fade is gone after its time, and calm motion has none") {
    const auto moving = demo_visit(false), calm = demo_visit(true);
    const auto switches = switches_of(moving);
    REQUIRE(switches.size() == 2);
    REQUIRE(switches_of(calm) == switches);
    const auto fade = static_cast<std::size_t>(frames_in(kinetra::screen_fade_seconds));
    const auto missing = [&](std::size_t after) {
        return difference(moving.at(switches[0] + after), calm.at(switches[0] + after));
    };
    CHECK(missing(1) > missing(4));
    CHECK(missing(4) > missing(9));
    CHECK(missing(9) > 0);
    CHECK(missing(fade + 1) == 0);
}

TEST_CASE("the tour shows a card's overlay grow to full strength") {
    Recording recording;
    recording.tour.move_to(recording.tour.menu_layout(lab_cards).card(0).center());
    recording.tour.wait(1);
    const auto &shown = recording.shown;
    const auto partial = std::ranges::count_if(
        shown, [](const Shown &frame) { return frame.overlay > 0 && frame.overlay < 1; });
    CHECK(partial >= frames_in(kinetra::card_overlay_seconds) / 2);
    CHECK(shown.back().overlay == 1);
}

TEST_CASE("the launcher still shows its card overlay at full strength") {
    kinetra::Runtime runtime("Launcher still check", width, height);
    const std::vector<std::string> names{"launcher"};
    const auto output = std::filesystem::temp_directory_path() / "kinetra-capture-motion";
    std::filesystem::create_directories(output);
    capture::Stage stage(runtime, output, names.front());
    capture::select_scenes(names).front()->script(stage);
    const auto still = runtime.reader().frame().rgba;

    kinetra::LaunchMenu menu(capture::launcher_choices());
    kinetra::SyntheticInput input;
    input.move_to(menu.layout(stage.viewport()).card(0).center());
    menu.update(input.next_frame(), stage.viewport());
    menu.update(input.next_frame(), stage.viewport());
    REQUIRE(menu.overlay_card());
    menu.draw(runtime);
    const bool full_strength = runtime.reader().frame().rgba == still;
    CHECK(full_strength);
    std::filesystem::remove_all(output);
}

namespace {
using Pixels = std::vector<std::uint8_t>;

float expected_opacity(long frames_since_switch) {
    const double part = static_cast<double>(frames_since_switch) / capture::tour_frames_per_second /
                        kinetra::screen_fade_seconds;
    const double left = 1 - std::min(part, 1.0);
    return static_cast<float>(1 - left * left * left);
}

int brightest(const Pixels &pixels, std::size_t channels) {
    int most = 0;
    for (std::size_t at = 0; at < pixels.size(); at += channels)
        for (std::size_t channel = 0; channel < 3; ++channel)
            most = std::max(most, int{pixels[at + channel]});
    return most;
}

int largest_step(const Pixels &a, const Pixels &b) {
    REQUIRE(a.size() == b.size());
    int most = 0;
    for (std::size_t at = 0; at < a.size(); ++at)
        most = std::max(most, std::abs(int{a[at]} - int{b[at]}));
    return most;
}

struct Watched {
    bool in_menu{};
    std::size_t depth{};
    long since_switch{};
    int scene_brightest{}, canvas_brightest{}, menu_error{};
};

struct Watch {
    kinetra::Runtime runtime{"Launcher fade check", width, height};
    bool fades{true};
    std::vector<Watched> frames;
    std::optional<long> since_switch;
    const capture::Tour *playing{};
    capture::Tour tour{runtime, [this](const capture::Canvas &canvas) { keep(canvas); }};

    Watch() { playing = &tour; }

    void keep(const capture::Canvas &canvas) {
        const bool in_menu = playing->in_menu();
        if (!frames.empty() && frames.back().in_menu != in_menu)
            since_switch = 0;
        else if (since_switch)
            ++*since_switch;
        const Pixels scene = runtime.reader().frame().rgba;
        Watched seen{in_menu,
                     playing->menu().depth(),
                     since_switch.value_or(-1),
                     brightest(scene, 4),
                     brightest(canvas.rgb, 3),
                     0};
        if (in_menu) {
            const float opacity = since_switch && fades ? expected_opacity(*since_switch) : 1.f;
            const kinetra::ScopedOpacity drawn_under(runtime.renderer(), opacity);
            playing->menu().draw(runtime);
            seen.menu_error = largest_step(scene, runtime.reader().frame().rgba);
        }
        frames.push_back(seen);
    }
    void start_demo() {
        tour.click_menu_card(0, lab_cards);
        tour.wait(0.5);
        tour.click_menu_card(0, lab_cards);
        tour.wait(0.5);
        REQUIRE_FALSE(tour.in_menu());
    }
    void leave_demo() {
        tour.click_settings_action(kinetra::SettingsOverlay::leave_x);
        for (int frame = 0; frame < capture::tour_frames_per_second && !tour.in_menu(); ++frame)
            tour.frame();
        REQUIRE(tour.in_menu());
    }
    int worst_menu_error() const {
        int worst = 0;
        for (const auto &frame : frames)
            worst = std::max(worst, frame.menu_error);
        return worst;
    }
};
}

TEST_CASE("every menu frame of a visit is the menu under the launcher's fade, and only a switch fades") {
    Watch watch;
    watch.tour.wait(0.1);
    watch.start_demo();
    watch.tour.open_settings(demo_sim_lines, demo_debug_lines);
    watch.leave_demo();
    watch.tour.wait(0.5);
    CHECK(std::ranges::any_of(watch.frames,
                              [](const Watched &seen) { return seen.in_menu && seen.depth > 0; }));
    CHECK(watch.frames.back().since_switch > frames_in(kinetra::screen_fade_seconds));
    for (std::size_t at = 0; at < watch.frames.size(); ++at) {
        CAPTURE(at);
        CAPTURE(watch.frames[at].since_switch);
        CHECK(watch.frames[at].menu_error <= 1);
    }
}

TEST_CASE("leaving an application in calm mode shows the menu at once") {
    Watch watch;
    watch.start_demo();
    watch.tour.open_settings(demo_sim_lines, demo_debug_lines);
    watch.tour.click_setting("CALM MODE");
    watch.tour.wait(0.1);
    REQUIRE_FALSE(watch.runtime.theme().motion.flashes);
    watch.fades = false;
    watch.leave_demo();
    watch.tour.wait(0.3);
    CHECK(watch.worst_menu_error() <= 1);
}

TEST_CASE("a switch during a fade starts the fade again") {
    Watch watch;
    watch.start_demo();
    watch.tour.open_settings(demo_sim_lines, demo_debug_lines);
    watch.leave_demo();
    const double one_frame = 1.0 / capture::tour_frames_per_second;
    for (int press = 0; press < 3 && watch.tour.in_menu(); ++press) {
        watch.tour.hold({kinetra::Key::enter}, one_frame);
        if (watch.tour.in_menu())
            watch.tour.frame();
    }
    REQUIRE_FALSE(watch.tour.in_menu());
    std::vector<std::size_t> switches;
    for (std::size_t at = 0; at < watch.frames.size(); ++at)
        if (watch.frames[at].since_switch == 0)
            switches.push_back(at);
    REQUIRE(switches.size() == 3);
    REQUIRE(switches[2] - switches[1] < static_cast<std::size_t>(frames_in(kinetra::screen_fade_seconds)));
    watch.tour.wait(0.5);
    CHECK(watch.frames[switches[2] - 1].scene_brightest > watch.frames[switches[2]].scene_brightest);
    CHECK(watch.frames[switches[2]].scene_brightest == watch.frames[switches[0]].scene_brightest);
    CHECK(watch.frames.back().scene_brightest > watch.frames[switches[2]].scene_brightest);
}

TEST_CASE("the tour's own caption and pointer stay at full strength while the screen fades") {
    Watch watch;
    watch.tour.caption("THE CAPTION STAYS");
    watch.start_demo();
    const auto at_switch = std::ranges::find(watch.frames, 0L, &Watched::since_switch);
    REQUIRE(at_switch != watch.frames.end());
    CHECK(at_switch->scene_brightest < 128);
    CHECK(at_switch->canvas_brightest == 255);
}

TEST_CASE("the launcher's page stills show their page at full strength") {
    const std::vector<std::pair<std::string, std::size_t>> stills{
        {"launcher-demo-scenarios", static_cast<std::size_t>(launcher::Variant::demo)},
        {"launcher-difficulty", static_cast<std::size_t>(launcher::Variant::dotio)},
        {"launcher-evo", static_cast<std::size_t>(launcher::Variant::evo)}};
    const auto output = std::filesystem::temp_directory_path() / "kinetra-capture-page-stills";
    for (const auto &[name, card] : stills) {
        CAPTURE(name);
        kinetra::Runtime runtime("Launcher page still check", width, height);
        std::filesystem::create_directories(output);
        capture::Stage stage(runtime, output, name);
        const std::vector<std::string> names{name};
        capture::select_scenes(names).front()->script(stage);
        const Pixels still = runtime.reader().frame().rgba;

        kinetra::LaunchMenu menu(capture::launcher_choices());
        kinetra::SyntheticInput input;
        input.move_to(stage.viewport() - kinetra::Vec2{2, 2});
        menu.update(input.next_frame(), stage.viewport());
        for (std::size_t step = 0; step < lab_cards && menu.selected() != card; ++step)
            menu.update(input.tap(kinetra::Key::right).next_frame(), stage.viewport());
        REQUIRE(menu.selected() == card);
        menu.update(input.tap(kinetra::Key::enter).next_frame(), stage.viewport());
        menu.update(input.next_frame(), stage.viewport());
        REQUIRE(menu.configuring());
        menu.draw(runtime);
        const bool full_strength = runtime.reader().frame().rgba == still;
        CHECK(full_strength);
    }
    std::filesystem::remove_all(output);
}
