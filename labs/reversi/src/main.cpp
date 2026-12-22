#include "kinetra_lab/arguments.h"
#include "kinetra_lab/guide.h"
#include "kinetra_lab/run_log.h"
#include "kinetra_lab/storage.h"
#include "launcher/alone.h"
#include "reversi/opponents.h"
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
            else if (option == "--data")
                data = std::string(value);
            else if (!kinetra_lab::log_argument(option, value, log_options))
                throw std::invalid_argument("Usage: kinetra_reversi [--seed N] [--data DIR|memory] "
                                            "[--frames N] " +
                                            std::string(kinetra_lab::log_usage));
        }
        const auto store = kinetra_lab::run_store(data);
        const reversi::MatchSettings match{.seed = seed ? *seed : std::random_device{}()};
        const std::string opponent(reversi::card_of(match.opponent).name);
        kinetra_lab::RunLog run_log(log_options, "reversi", match.seed, std::cerr);
        run_log.log().info("reversi.run", "configuration",
                           {{"mode", "window"}, {"opponent", opponent}, {"frames", frames}});
        kinetra::Runtime runtime("Reversi", kinetra_lab::window_width, kinetra_lab::window_height,
                                 &run_log.log());
        std::cout << "Game seed: " << match.seed << '\n';
        const launcher::Options options{.seed = match.seed,
                                        .guide = kinetra_lab::guide_memory(store, "reversi"),
                                        .store = store,
                                        .log = &run_log.log()};
        run_log.log().info("reversi.session", "started", {{"name", opponent}, {"seed", match.seed}});
        launcher::run_alone(runtime, launcher::Variant::reversi, options,
                            reversi::create_session(match, options.guide), frames);
    } catch (const std::exception &error) {
        std::cerr << "Reversi: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
