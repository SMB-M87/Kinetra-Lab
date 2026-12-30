#include "capture/scenes/film_takes.h"
#include "capture/scenes/scenes.h"
#include "capture/stage.h"
#include "capture/walkthrough/canvas.h"
#include "capture/walkthrough/walkthrough.h"

#include "demo/application.h"
#include "demo/presentation/session.h"
#include "demo/scenario.h"
#include "dotio/application.h"
#include "evo/open_world.h"
#include "evo/scene_run.h"
#include "kinetra_lab/testing/temporary_path.h"
#include "launcher/applications.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/launcher.h>
#include <kinetra/runtime/renderer.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/view/synthetic_input.h>
#include <kinetra/view/ui/theme.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace {
constexpr int width = 1280, height = 800;
constexpr std::size_t sample_stride = 31;
constexpr std::size_t lab_cards = 4, demo_sim_lines = 4, demo_debug_lines = 3;

int frames_in(double seconds) {
    return static_cast<int>(std::ceil(seconds * capture::walkthrough_frames_per_second));
}

struct Shown {
    bool in_menu{};
    float overlay{};
    std::vector<std::uint8_t> samples;
};

struct Recording {
    kinetra::Runtime runtime{"Launcher motion check", width, height};
    std::vector<Shown> shown;
    const capture::Walkthrough *playing{};
    capture::Walkthrough walk{runtime, [this](const capture::Canvas &canvas) { keep(canvas); }};

    explicit Recording(bool calm = false) {
        playing = &walk;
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
        walk.click_menu_card(0);
        walk.wait(0.5);
        walk.click_menu_card(0);
        walk.wait(1);
        REQUIRE_FALSE(walk.in_menu());
        walk.open_settings(demo_sim_lines, demo_debug_lines);
        walk.wait(0.3);
        walk.click_settings_action(kinetra::SettingsOverlay::leave_x);
        walk.wait(1);
        REQUIRE(walk.in_menu());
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

struct Take {
    std::filesystem::path output = kinetra_lab::testing::unique_temporary_path("capture-film-take");
    kinetra::Runtime runtime{"Film take check", 64, 36};
    capture::Stage stage{runtime, output, "scene"};

    explicit Take(const std::string &scene) {
        const std::vector<std::string> name{scene};
        capture::select_scenes(name).at(0)->script(stage);
    }
    explicit Take(const capture::Scene &scene) { scene.script(stage); }
    ~Take() {
        std::error_code ignored;
        std::filesystem::remove_all(output, ignored);
    }
    Take(const Take &) = delete;
    Take &operator=(const Take &) = delete;

    std::string file(const std::string &name) const {
        std::ifstream in(output / "scene" / name, std::ios::binary);
        return {std::istreambuf_iterator<char>(in), {}};
    }
    std::string picture(int number) const { return file(picture_name(number)); }
    int pictures() const {
        int count = 0;
        while (std::filesystem::exists(output / "scene" / picture_name(count + 1)))
            ++count;
        return count;
    }
    static std::string picture_name(int number) {
        std::array<char, 32> name{};
        std::snprintf(name.data(), name.size(), "frame-%04d.png", number);
        return name.data();
    }
};
}

TEST_CASE("the walkthrough fades in the application after the menu, and the menu after the application") {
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

TEST_CASE("the walkthrough's fade is gone after its time, and calm motion has none") {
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

TEST_CASE("the walkthrough shows a card's overlay grow to full strength") {
    Recording recording;
    recording.walk.move_to(recording.walk.menu_layout().card(0).center());
    recording.walk.wait(1);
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
    const double part = static_cast<double>(frames_since_switch) / capture::walkthrough_frames_per_second /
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
    const capture::Walkthrough *playing{};
    capture::Walkthrough walk{runtime, [this](const capture::Canvas &canvas) { keep(canvas); }};

    Watch() { playing = &walk; }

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
        walk.click_menu_card(0);
        walk.wait(0.5);
        walk.click_menu_card(0);
        walk.wait(0.5);
        REQUIRE_FALSE(walk.in_menu());
    }
    void leave_demo() {
        walk.click_settings_action(kinetra::SettingsOverlay::leave_x);
        for (int frame = 0; frame < capture::walkthrough_frames_per_second && !walk.in_menu(); ++frame)
            walk.frame();
        REQUIRE(walk.in_menu());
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
    watch.walk.wait(0.1);
    watch.start_demo();
    watch.walk.open_settings(demo_sim_lines, demo_debug_lines);
    watch.leave_demo();
    watch.walk.wait(0.5);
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
    watch.walk.open_settings(demo_sim_lines, demo_debug_lines);
    watch.walk.click_setting("CALM MODE");
    watch.walk.wait(0.1);
    REQUIRE_FALSE(watch.runtime.theme().motion.flashes);
    watch.fades = false;
    watch.leave_demo();
    watch.walk.wait(0.3);
    CHECK(watch.worst_menu_error() <= 1);
}

TEST_CASE("a switch during a fade starts the fade again") {
    Watch watch;
    watch.start_demo();
    watch.walk.open_settings(demo_sim_lines, demo_debug_lines);
    watch.leave_demo();
    const double one_frame = 1.0 / capture::walkthrough_frames_per_second;
    for (int press = 0; press < 3 && watch.walk.in_menu(); ++press) {
        watch.walk.hold({kinetra::Key::enter}, one_frame);
        if (watch.walk.in_menu())
            watch.walk.frame();
    }
    REQUIRE_FALSE(watch.walk.in_menu());
    std::vector<std::size_t> switches;
    for (std::size_t at = 0; at < watch.frames.size(); ++at)
        if (watch.frames[at].since_switch == 0)
            switches.push_back(at);
    REQUIRE(switches.size() == 3);
    REQUIRE(switches[2] - switches[1] < static_cast<std::size_t>(frames_in(kinetra::screen_fade_seconds)));
    watch.walk.wait(0.5);
    CHECK(watch.frames[switches[2] - 1].scene_brightest > watch.frames[switches[2]].scene_brightest);
    CHECK(watch.frames[switches[2]].scene_brightest == watch.frames[switches[0]].scene_brightest);
    CHECK(watch.frames.back().scene_brightest > watch.frames[switches[2]].scene_brightest);
}

TEST_CASE("the walkthrough's own pointer stays at full strength while the screen fades") {
    Watch watch;
    watch.start_demo();
    const auto at_switch = std::ranges::find(watch.frames, 0L, &Watched::since_switch);
    REQUIRE(at_switch != watch.frames.end());
    CHECK(at_switch->scene_brightest < 128);
    CHECK(at_switch->canvas_brightest == 255);
}

TEST_CASE("the walkthrough starts the listed scene it was asked for, on whichever page its card is") {
    std::vector<std::size_t> pages;
    for (const auto scenario :
         {demo::Scenario::terrain, demo::Scenario::doorway, demo::Scenario::bottleneck}) {
        CAPTURE(demo::scenario_label(scenario));
        Recording recording;
        auto &walk = recording.walk;
        walk.click_menu_card(0);
        walk.wait(0.2);
        REQUIRE(walk.menu().configuring());
        walk.click_listed_card(launcher::demo_card(scenario));
        walk.wait(0.2);
        REQUIRE_FALSE(walk.in_menu());
        const auto *running = dynamic_cast<demo::Session *>(&walk.session());
        REQUIRE(running);
        CHECK(running->application().simulation().scenario() == scenario);
        pages.push_back(launcher::demo_card(scenario) / kinetra::MenuLayout::page_size);
    }
    CHECK_MESSAGE(std::ranges::adjacent_find(pages, std::ranges::not_equal_to{}) != pages.end(),
                  "the scenes are on more than one page");
}

TEST_CASE("the walkthrough refuses a click on what the screen does not show") {
    Recording recording;
    auto &walk = recording.walk;
    walk.wait(0.1);
    CHECK_THROWS_AS(walk.session(), std::logic_error);
    CHECK_THROWS_AS(walk.click_setting("STATISTICS"), std::logic_error);
    CHECK_THROWS_AS(walk.click_settings_action(kinetra::SettingsOverlay::leave_x), std::logic_error);
    CHECK_THROWS_AS(walk.click_menu_button(kinetra::FooterButton::launcher), std::runtime_error);
    walk.click_menu_card(0);
    walk.wait(0.5);
    walk.click_menu_card(0);
    walk.wait(0.5);
    REQUIRE_FALSE(walk.in_menu());
    CHECK_THROWS_AS(walk.click_menu_card(0), std::logic_error);
}

TEST_CASE("Evo's catch clip is a film: thirty pictures a second of the whole scene (#647)") {
    const auto output = kinetra_lab::testing::unique_temporary_path("capture-evo-catch");
    const std::vector<std::string> name{"evo-catch-clip"};
    kinetra::Runtime runtime("Evo catch check", 64, 40);
    capture::Stage stage(runtime, output, "scene");
    capture::select_scenes(name).at(0)->script(stage);
    int frames_per_second = 0;
    std::ifstream(output / "scene" / "framerate") >> frames_per_second;
    CHECK(frames_per_second == 30);
    CHECK(std::filesystem::exists(output / "scene" / "frame-0720.png"));
    CHECK_FALSE(std::filesystem::exists(output / "scene" / "frame-0721.png"));
    std::filesystem::remove_all(output);
}

TEST_CASE(
    "a clip of an Evo scene has a numbered picture for each frame of it, and a scene the world does not "
    "have is refused without one (#647)") {
    const auto output = kinetra_lab::testing::unique_temporary_path("capture-evo-scene");
    kinetra::Runtime runtime("Evo scene check", 320, 200);
    capture::Stage stage(runtime, output, "scene");
    const auto directory = output / "scene";
    CHECK_THROWS_WITH_AS(
        stage.record_scene(evo::stored_open_world(), 1, [](const evo::ListedScene &) { return false; }),
        "Scene scene looks for a scene that this world does not have", std::runtime_error);
    CHECK_FALSE(std::filesystem::exists(directory));
    std::uint64_t steps = 0;
    stage.record_scene(evo::stored_open_world(), 1, [&](const evo::ListedScene &listed) {
        steps = listed.scene.story.told_at + listed.steps - 36000;
        return listed.number == 1;
    });
    const auto pictures = (steps + capture::Stage::steps_per_frame - 1) / capture::Stage::steps_per_frame;
    std::size_t files = 0;
    for (const auto &file : std::filesystem::directory_iterator(directory))
        files += file.path().extension() == ".png";
    CHECK(files == pictures);
    std::array<char, 32> last{};
    std::snprintf(last.data(), last.size(), "frame-%04d.png", static_cast<int>(pictures));
    CHECK(std::filesystem::exists(directory / "frame-0001.png"));
    CHECK(std::filesystem::exists(directory / last.data()));
    std::ifstream rate(directory / "framerate");
    int frames_per_second = 0;
    rate >> frames_per_second;
    CHECK(frames_per_second == capture::Stage::clip_fps);
    rate.close();
    std::filesystem::remove_all(output);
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

TEST_CASE("the film's rush hour is seven seconds of Demo's RUSH HOUR, and it moves (#644)") {
    Take film("film-rush-hour-clip");
    CHECK(film.stage.status().find("| running | RUSH HOUR |") != std::string::npos);
    CHECK(std::stoi(film.file("framerate")) == 30);
    CHECK(film.pictures() == 210);
    CHECK(film.picture(24) != film.picture(160));
}

TEST_CASE("the film's end screen in Dotio is the same last fight as the clip's, twice as smooth (#644)") {
    std::vector<std::string> clip;
    {
        const Take take("dotio-end-screen-clip");
        CHECK(std::stoi(take.file("framerate")) == 15);
        for (int number = 1; number <= take.pictures(); ++number)
            clip.push_back(take.picture(number));
    }
    Take film("film-end-screen-clip");
    CHECK(film.stage.dotio().simulation().round_over() != nullptr);
    CHECK(std::stoi(film.file("framerate")) == 30);
    CHECK(film.pictures() == 240);
    REQUIRE(clip.size() > 60);
    int most = 0;
    for (const int offset : {1, 2}) {
        int same = 0;
        for (int number = 1; number <= static_cast<int>(clip.size()); ++number)
            same += clip[static_cast<std::size_t>(number - 1)] == film.picture(2 * number + offset);
        most = std::max(most, same);
    }
    CHECK(most == static_cast<int>(clip.size()));
}

TEST_CASE("the film's drawn takes run to their end, move, and are the same again (#644)") {
    struct Length {
        std::string_view scene;
        int pictures;
    };
    const std::array lengths{Length{"film-wrong-guess-clip", 510}, Length{"film-chase-clip", 450},
                             Length{"film-closed-machine-clip", 600}, Length{"film-night-clip", 360},
                             Length{"film-left-alone-clip", 480}};
    const auto scenes = capture::film_takes();
    REQUIRE(scenes.size() == lengths.size());
    for (std::size_t at = 0; at < scenes.size(); ++at) {
        CAPTURE(scenes[at].name);
        CHECK(scenes[at].name == lengths[at].scene);
        const auto shown = [&] {
            const Take film(scenes[at]);
            CHECK(std::stoi(film.file("framerate")) == 30);
            CHECK(film.pictures() == lengths[at].pictures);
            return std::array{film.picture(1), film.picture(film.pictures() / 2),
                              film.picture(film.pictures())};
        };
        const auto first = shown();
        CHECK(first.front() != first.back());
        CHECK(shown() == first);
    }
}
