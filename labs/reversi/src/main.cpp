#include "kinetra_lab/arguments.h"
#include "kinetra_lab/guide.h"
#include "kinetra_lab/run_log.h"
#include "kinetra_lab/storage.h"
#include "launcher/alone.h"
#include "reversi/match.h"
#include "reversi/opponents.h"
#include "reversi/presentation/ladder_file.h"
#include "reversi/presentation/session.h"

#include <kinetra/runtime/engine.h>

#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <iostream>
#include <optional>
#include <random>
#include <stdexcept>
#include <string>
#include <string_view>

int main(int argc, char **argv) {
    try {
        const auto arguments = kinetra_lab::utf8_arguments(argc, argv);
        int frames = 0;
        std::optional<std::uint32_t> seed;
        std::optional<std::string> data;
        std::optional<reversi::Side> color;
        auto opponent = reversi::Opponent::random;
        kinetra_lab::LogOptions log_options;
        for (std::size_t i = 1; i < arguments.size(); ++i) {
            const std::string_view option = arguments[i];
            if (i + 1 >= arguments.size())
                throw std::invalid_argument("Missing argument for " + std::string(option));
            const std::string_view value = arguments[++i];
            if (option == "--frames")
                frames = kinetra_lab::number_argument<int>(value, "Invalid frame count", 1);
            else if (option == "--seed")
                seed = kinetra_lab::number_argument<std::uint32_t>(value, "Invalid seed");
            else if (option == "--opponent")
                opponent = reversi::opponent_named(value);
            else if (option == "--color")
                color = reversi::side_named(value);
            else if (option == "--data")
                data = std::string(value);
            else if (!kinetra_lab::log_argument(option, value, log_options))
                throw std::invalid_argument("Usage: kinetra_reversi [--opponent random|greedy|minimax-2|"
                                            "alpha-beta-4|strategist|solver] [--color black|white] "
                                            "[--seed N] [--data DIR|memory] "
                                            "[--frames N] " +
                                            std::string(kinetra_lab::log_usage));
        }
        const auto store = kinetra_lab::run_store(data);
        const reversi::MatchSettings match{.seed = seed ? *seed : std::random_device{}(),
                                           .opponent = opponent,
                                           .human = color.value_or(reversi::saved_color(*store))};
        const std::string name(reversi::card_of(match.opponent).name);
        kinetra_lab::RunLog run_log(log_options, "reversi", match.seed, std::cerr);
        run_log.log().info("reversi.run", "configuration",
                           {{"mode", "window"},
                            {"opponent", name},
                            {"color", std::string(reversi::side_key(match.human))},
                            {"frames", frames}});
        kinetra::Runtime runtime("Reversi", kinetra_lab::window_width, kinetra_lab::window_height,
                                 &run_log.log());
        std::cout << "Game seed: " << match.seed << '\n';
        const launcher::Options options{.seed = match.seed,
                                        .reversi_opponent = opponent,
                                        .guide = kinetra_lab::window_guide_memory(store, "reversi"),
                                        .store = store,
                                        .log = &run_log.log()};
        run_log.log().info("reversi.session", "started", {{"name", name}, {"seed", match.seed}});
        launcher::run_alone(runtime, launcher::Variant::reversi, options,
                            reversi::create_session(match, options.guide), frames);
    } catch (const std::exception &error) {
        std::cerr << "Reversi: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
