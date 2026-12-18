// Tests of the shared guide (kinetra_lab/guide.h) with a window: the guide draws in the theme the
// Runtime holds (Runtime::theme()), the theme a lab sets with Runtime::set_theme().
// Sound cues (kinetra_lab/sound.h) hand the run's settings to the Runtime's audio.
#include "kinetra_lab/guide.h"
#include "kinetra_lab/sound.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/sound.h>
#include <kinetra/view/camera.h>
#include <kinetra/view/input.h>

#include <doctest/doctest.h>

#include <memory>
#include <vector>

namespace {
namespace ui = kinetra::ui;
using kinetra_lab::Guide;
using kinetra_lab::GuideMemory;

/// A catalog with the cards the guide names.
ui::CardCatalog test_cards() {
    std::vector<ui::ExplainCard> cards;
    for (const char *id : {"t.help"})
        cards.push_back(
            {.id = id, .title = id, .what = "What it is.", .why = {}, .try_this = {}, .source = {}});
    return ui::CardCatalog{std::move(cards)};
}
} // namespace

TEST_CASE("the guide lays out and draws in the runtime's theme, and keeps it in a frame without one") {
    kinetra::Runtime runtime("Kinetra guide theme", 320, 240);
    REQUIRE(runtime.poll());
    ui::Theme theme = ui::default_theme();
    theme.metrics.corner_radius = 9;
    theme.colors.surface = {0.2f, 0.6f, 0.2f, 1};
    REQUIRE(theme.metrics.corner_radius != ui::default_theme().metrics.corner_radius);
    runtime.set_theme(theme);
    Guide guide{test_cards(), std::make_shared<GuideMemory>(), "t.help"};
    std::vector<float> radii; // the corner radius of every frame the guide hands its screen
    const auto screen = [&](ui::Frame &frame) { radii.push_back(frame.theme().metrics.corner_radius); };
    runtime.begin({0, 0, 0, 1});
    guide.frame({}, runtime.camera, 1.0 / 60, &runtime, false, screen);
    runtime.end();
    guide.frame({}, runtime.camera, 1.0 / 60, nullptr, false, screen);
    REQUIRE(radii.size() == 2);
    CHECK_MESSAGE(radii[0] == theme.metrics.corner_radius,
                  "a frame with a runtime is in the runtime's theme");
    CHECK_MESSAGE(radii[1] == theme.metrics.corner_radius,
                  "a frame without a runtime keeps the theme of the last drawn one");
}

TEST_CASE("sound cues hand the run's UI-sound switch to the Runtime's audio both ways") {
    // The launcher's own click reads Runtime::audio().settings().ui (SMB-M87/Kinetra#417), so the
    // value a lab's run holds reaches the audio, off as well as on.
    kinetra::Runtime runtime("Kinetra UI sound switch", 320, 240);
    const auto settings = std::make_shared<kinetra::SoundSettings>();
    kinetra_lab::SoundCues cues(settings);
    settings->ui = true;
    cues.flush(runtime);
    REQUIRE(runtime.audio().settings().ui);
    settings->ui = false;
    cues.flush(runtime);
    CHECK_FALSE_MESSAGE(runtime.audio().settings().ui,
                        "a run that switches UI sounds off silences the launcher too");
    CHECK(runtime.audio().settings().on);
    CHECK(runtime.audio().settings().volume == doctest::Approx(0.3f));

    // A launcher preview's silent queue leaves the runtime's switch as it is.
    const auto preview = std::make_shared<kinetra::SoundSettings>();
    preview->ui = true;
    kinetra_lab::SoundCues silent(preview, true);
    silent.click_if(true);
    silent.flush(runtime);
    CHECK_FALSE(runtime.audio().settings().ui);
    CHECK(silent.pending().empty());
}

TEST_CASE("sound cues apply the run's settings to the Runtime's audio and empty their queue") {
    kinetra::Runtime runtime("Kinetra sound cues", 320, 240);
    const auto settings = std::make_shared<kinetra::SoundSettings>();
    settings->ui = true;
    kinetra_lab::SoundCues cues(settings);
    cues.click_if(true);
    cues.flush(runtime);
    CHECK(cues.pending().empty());
    CHECK(runtime.audio().settings().on);
    CHECK_MESSAGE(runtime.audio().settings().ui, "flush() applies the UI-sound switch too");
    CHECK(runtime.audio().settings().volume == doctest::Approx(0.3f));
    // The SOUND row switches the shared value; the next render applies it.
    settings->on = false;
    cues.click_if(true);
    cues.flush(runtime);
    CHECK_FALSE(runtime.audio().settings().on);
    CHECK(cues.pending().empty());
}
