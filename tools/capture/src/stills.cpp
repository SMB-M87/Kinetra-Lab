#include "capture/stills.h"

#include "capture/png.h"
#include "capture/stage.h"
#include "launcher/stills.h"
#include "reversi/match.h"
#include "reversi/opponents.h"
#include "reversi/presentation/layout.h"
#include "reversi/presentation/pace.h"

#include <kinetra/runtime/engine.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string_view>

namespace capture {
namespace {
constexpr std::array<std::string_view, 6> lab_names{"demo", "dotio", "i4sim", "evo", "reversi", "skatepark"};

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

struct Framing {
    float zoom;
    float scale;
    double seconds;
    bool run{};
    std::optional<kinetra::Vec2> middle{};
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
    case launcher::Variant::reversi:
        return {1, 1, 1};
    case launcher::Variant::skatepark:
        return {1, 1, 0};
    }
    throw std::logic_error("No lab has that variant");
}

constexpr int region_width = 2 * still_width, region_height = 2 * still_height;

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

void play_reversi(Stage &stage, reversi::Opponent opponent) {
    constexpr std::size_t moves = 26;
    const auto layout = reversi::layout_for(stage.viewport());
    reversi::Match match({.seed = capture_seed, .opponent = opponent});
    while (match.moves().size() < moves) {
        if (match.turn() == reversi::Turn::opponent) {
            match.play(match.opponent_answer().move);
        } else {
            const auto move = reversi::answer(reversi::Opponent::random, match.position(), capture_seed).move;
            if (!move.is_pass())
                stage.click(layout.square(move.square).center());
            match.play(move);
        }
        stage.wait(reversi::longest_pass_seconds);
    }
    stage.aim(stage.viewport() - kinetra::Vec2{4, 4});
    stage.step();
}

void ride_skatepark(Stage &stage) {
    using kinetra::Key;
    const auto ride = [&stage](double seconds, std::initializer_list<Key> keys) {
        stage.play(static_cast<int>(seconds * Stage::clip_fps), [&](int) { stage.hold(keys); });
    };
    ride(1.0, {Key::w});
    ride(0.3, {Key::d});
    ride(1.2, {Key::w});
    ride(0.25, {Key::space});
    ride(0.3, {});
}

void stage_card(Stage &stage, const StillCard &card, const Framing &look) {
    stage.start(card.variant, card.configuration);
    if (look.run)
        stage.press(kinetra::Key::space);
    if (card.variant == launcher::Variant::reversi)
        play_reversi(stage, static_cast<reversi::Opponent>(card.configuration));
    if (card.variant == launcher::Variant::skatepark && card.configuration == 0)
        ride_skatepark(stage);
    else if (card.variant == launcher::Variant::skatepark)
        stage.wait(6);
    stage.wait(look.seconds);
    stage.render();
    auto &camera = stage.runtime().camera;
    camera.pixels_per_unit *= look.scale;
    camera.position = look.middle.value_or(camera.position);
}
}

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
        auto look = framing(card.variant);
        if (card.name == "dotio-legendary")
            look.seconds = 14;
        if (card.name == "evo-maze")
            look = {.zoom = 2, .scale = 0.4f, .seconds = 40};
        if (card.name == "evo-rift")
            look = {.zoom = 2, .scale = 0.5f, .seconds = 90, .middle = kinetra::Vec2{-84, 2}};
        if (card.name == "evo-river")
            look = {.zoom = 2, .scale = 0.5f, .seconds = 100, .middle = kinetra::Vec2{12, 4}};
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
}
