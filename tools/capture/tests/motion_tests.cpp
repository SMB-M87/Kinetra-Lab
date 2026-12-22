#include "capture/scenes/scenes.h"
#include "capture/stage.h"
#include "capture/tour/canvas.h"
#include "capture/tour/tour.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/launcher.h>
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
