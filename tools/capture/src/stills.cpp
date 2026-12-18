#include "capture/stills.h"

#include "capture/png.h"
#include "capture/stage.h"
#include "launcher/stills.h"

#include <kinetra/runtime/engine.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace capture {
namespace {
constexpr std::array<std::string_view, 4> lab_names{"demo", "dotio", "i4sim", "evo"};

/// Adds the cards of `entries` that start a configuration of `choice`, pages' cards included.
void add_cards(const kinetra::LaunchChoice &choice, const std::vector<kinetra::LaunchEntry> &entries,
               launcher::Variant variant, std::vector<StillCard> &cards) {
    for (const auto &entry : entries) {
        if (entry.configuration)
            cards.push_back({launcher::still_name(lab_names[static_cast<std::size_t>(variant)],
                                                  choice.configurations.at(*entry.configuration)),
                             variant, *entry.configuration});
        add_cards(choice, entry.entries, variant, cards);
    }
}

/// How a lab's still is taken: the window is `zoom` times the middle region the still shows,
/// which is twice the still's size, so the box filter keeps edges sharp. The middle region
/// leaves out the lab's own UI, which sits at the window's edges.
struct Framing {
    /// Window size over the middle region's; a multiple of 1/8, so the window has whole pixels.
    float zoom;
    /// What the camera's scale is multiplied by after the start: i4sim fits its floor to the
    /// whole window, and the still shows only the middle region.
    float scale;
    /// Seconds the session runs before the still.
    double seconds;
    /// Whether Space starts the session first: i4sim waits for RUN.
    bool run{};
};

Framing framing(launcher::Variant variant) {
    switch (variant) {
    case launcher::Variant::demo:
        return {2, 1, 5};
    case launcher::Variant::dotio:
        return {2, 1, 20};
    case launcher::Variant::i4sim:
        return {2, 0.55f, 8, true};
    case launcher::Variant::evo:
        return {2, 1, 5};
    }
    throw std::logic_error("No lab has that variant");
}

constexpr int region_width = 2 * still_width, region_height = 2 * still_height;

/// The middle region_width × region_height of the frame the stage's session draws now,
/// scaled down by two with a box filter, as RGB.
std::vector<std::uint8_t> grab(Stage &stage) {
    stage.render();
    const auto &frame = stage.runtime().reader().frame();
    if (frame.width < region_width || frame.height < region_height)
        throw std::runtime_error("kinetra_capture: a still's frame is " + std::to_string(frame.width) +
                                 " x " + std::to_string(frame.height) + " pixels");
    const int left = (frame.width - region_width) / 2, top = (frame.height - region_height) / 2;
    std::vector<std::uint8_t> rgb(static_cast<std::size_t>(still_width) * still_height * 3);
    const auto at = [&frame, left, top](int x, int y, std::size_t channel) {
        return frame.rgba[((static_cast<std::size_t>(top + y) * static_cast<std::size_t>(frame.width)) +
                           static_cast<std::size_t>(left + x)) *
                              4 +
                          channel];
    };
    for (int y = 0; y < still_height; ++y)
        for (int x = 0; x < still_width; ++x)
            for (std::size_t channel = 0; channel < 3; ++channel) {
                const int sum = at(2 * x, 2 * y, channel) + at((2 * x) + 1, 2 * y, channel) +
                                at(2 * x, (2 * y) + 1, channel) + at((2 * x) + 1, (2 * y) + 1, channel);
                rgb[(((static_cast<std::size_t>(y) * still_width) + static_cast<std::size_t>(x)) * 3) +
                    channel] = static_cast<std::uint8_t>((sum + 2) / 4);
            }
    return rgb;
}

/// Starts `card` on `stage` and runs it to the moment its still shows.
void stage_card(Stage &stage, const StillCard &card, const Framing &look) {
    stage.start(card.variant, card.configuration);
    if (look.run)
        stage.press(kinetra::Key::space);
    stage.wait(look.seconds);
    // i4sim fits its floor to the window in the first frame it draws after loading it.
    stage.render();
    stage.runtime().camera.pixels_per_unit *= look.scale;
}
} // namespace

std::vector<StillCard> still_cards() {
    const auto registrations = launcher::applications(capture_options());
    std::vector<StillCard> cards;
    for (std::size_t lab = 0; lab < lab_names.size(); ++lab) {
        const auto &choice = registrations.at(lab).choice;
        add_cards(choice, choice.entries, static_cast<launcher::Variant>(lab), cards);
    }
    return cards;
}

void write_stills(const std::filesystem::path &directory, std::span<const std::string> names) {
    const auto cards = still_cards();
    for (const auto &name : names)
        if (std::none_of(cards.begin(), cards.end(),
                         [&name](const StillCard &card) { return card.name == name; }))
            throw std::invalid_argument("No launcher card has the still " + name);
    std::filesystem::create_directories(directory);
    for (const auto &card : cards) {
        if (!names.empty() && std::find(names.begin(), names.end(), card.name) == names.end())
            continue;
        // One Runtime per still, as per scene in main.cpp; only one may exist at a time.
        auto look = framing(card.variant);
        // At 20 s on the capture seed LEGENDARY's player has just died and starts again where
        // HARD's does, so the two stills were the same frame; at 14 s two enemies close in (#941).
        if (card.name == "dotio-legendary")
            look.seconds = 14;
        kinetra::Runtime runtime("Kinetra capture", static_cast<int>(look.zoom * region_width),
                                 static_cast<int>(look.zoom * region_height));
        runtime.pacer().limit_frames(false);
        runtime.pacer().fix_frame_times(Stage::step_seconds);
        runtime.poll(false);
        Stage stage(runtime, directory, card.name);
        stage_card(stage, card, look);
        write_png(directory / (card.name + ".png"), still_width, still_height, grab(stage));
        std::cout << card.name << ".png\n";
    }
}
} // namespace capture
