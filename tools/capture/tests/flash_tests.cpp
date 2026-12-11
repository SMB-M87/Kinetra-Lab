// The flash check of calm mode (SMB-M87/Kinetra-Lab#501): every lab, started as the launcher
// starts it, with CALM MODE clicked on in its settings panel, draws its first seconds without a
// flash. A flash is a rise and a fall of the frame's mean luminance by more than a tenth; more
// than kinetra::calm_flashes_per_second of them in any second fails (WCAG 2.2, success
// criterion 2.3.1). Renders through the capture stage, so it needs a window (headless works).

#include "capture/scenes/scenes.h"
#include "capture/stage.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/view/accessibility.h>
#include <kinetra/view/color_vision.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

namespace {

/// Share of a frame's mean luminance that a change must exceed to count.
constexpr float flash_change = 0.10f;

/// Mean relative luminance of the frame the Runtime read back last (linear sRGB, Rec. 709
/// weights, as WCAG defines it).
float mean_luminance(const kinetra::Runtime &runtime) {
    const auto &frame = runtime.reader().frame();
    const std::size_t count = std::size_t(frame.width) * std::size_t(frame.height);
    REQUIRE(count > 0);
    double sum = 0;
    for (std::size_t pixel = 0; pixel < count; ++pixel) {
        const auto *rgba = frame.rgba.data() + pixel * 4;
        const auto channel = [rgba](int at) {
            return kinetra::to_linear(static_cast<float>(rgba[at]) / 255.f);
        };
        sum += 0.2126 * channel(0) + 0.7152 * channel(1) + 0.0722 * channel(2);
    }
    return static_cast<float>(sum / static_cast<double>(count));
}

/// The most flashes in any `per_second` consecutive frames of `means`: a flash is two changes
/// in turn of the mean by more than flash_change of the brighter frame, so a change counts half.
int busiest_second(const std::vector<float> &means, int per_second) {
    std::vector<int> changed(means.size(), 0);
    for (std::size_t frame = 1; frame < means.size(); ++frame) {
        const float brighter = std::max(means[frame], means[frame - 1]);
        changed[frame] = brighter > 0 && std::abs(means[frame] - means[frame - 1]) > flash_change * brighter;
    }
    int most = 0;
    for (std::size_t start = 0; start < means.size(); ++start) {
        int changes = 0;
        for (std::size_t frame = start; frame < std::min(means.size(), start + std::size_t(per_second));
             ++frame)
            changes += changed[frame];
        most = std::max(most, changes / 2);
    }
    return most;
}

/// Starts `variant` on a stage, clicks CALM MODE on and returns the mean luminance of every
/// step of its first `seconds`.
std::vector<float> calm_frames(launcher::Variant variant, double seconds) {
    kinetra::Runtime runtime("Flash check", 1280, 800);
    capture::Stage stage(runtime, std::filesystem::temp_directory_path(), "flash-check");
    // i4sim opens on its blueprint screen, which has no settings panel: it runs the captured
    // blueprint, as the screenshots do.
    if (variant == launcher::Variant::i4sim)
        stage.start_i4sim(capture::i4sim_capture_blueprint);
    else
        stage.start(variant);
    stage.toggle_setting("CALM MODE");
    std::vector<float> means;
    const int steps = static_cast<int>(std::lround(seconds * capture::Stage::steps_per_second));
    for (int step = 0; step < steps; ++step) {
        stage.step();
        stage.render();
        // The session applied the setting the click turned on (kinetra_lab::apply_accessibility).
        REQUIRE_FALSE(runtime.theme().motion.flashes);
        means.push_back(mean_luminance(runtime));
    }
    return means;
}

} // namespace

TEST_CASE("the busiest second counts a rise and a fall of more than a tenth as one flash") {
    constexpr int rate = 60;
    CHECK(busiest_second(std::vector<float>(std::size_t{2} * rate, .3f), rate) == 0);
    // Ten flashes a second: the mean jumps between two levels every three frames.
    std::vector<float> flicker;
    for (int frame = 0; frame < 2 * rate; ++frame)
        flicker.push_back((frame / 3) % 2 == 0 ? .30f : .20f);
    CHECK(busiest_second(flicker, rate) == 10);
    // A change of a twentieth is no flash, however often.
    std::vector<float> shimmer;
    for (int frame = 0; frame < 2 * rate; ++frame)
        shimmer.push_back(frame % 2 == 0 ? .30f : .29f);
    CHECK(busiest_second(shimmer, rate) == 0);
}

TEST_CASE("no lab flashes in its first seconds under calm mode") {
    for (const auto variant : {launcher::Variant::demo, launcher::Variant::dotio, launcher::Variant::i4sim,
                               launcher::Variant::evo}) {
        CAPTURE(static_cast<int>(variant));
        const auto means = calm_frames(variant, 3);
        CHECK(static_cast<float>(busiest_second(means, capture::Stage::steps_per_second)) <=
              kinetra::calm_flashes_per_second);
    }
}
