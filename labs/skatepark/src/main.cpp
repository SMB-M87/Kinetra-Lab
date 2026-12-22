#include "kinetra_lab/arguments.h"
#include "kinetra_lab/run_log.h"
#include "kinetra_lab/storage.h"
#include "skatepark/park.h"
#ifdef SKATEPARK_RUNTIME
#include "skatepark/presentation/session.h"

#include <kinetra/runtime/engine.h>
#endif

#include <cstddef>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>

namespace {

void print_parts(const skatepark::Park &park) {
    for (const auto &part : park) {
        std::cout << skatepark::name(part.kind) << ": " << skatepark::name(part.surface) << ", at "
                  << part.place.x << ' ' << part.place.y << ' ' << part.base << ", turn " << part.turn;
        for (const auto &limit : skatepark::size_limits(part.kind))
            std::cout << ", " << skatepark::name(limit.size) << ' ' << part.sizes[limit.size];
        std::cout << '\n';
    }
    std::cout << "Parts: " << park.size() << '\n';
}

}

int main(int argc, char **argv) {
    try {
        const auto arguments = kinetra_lab::utf8_arguments(argc, argv);
        int frames = 0;
        bool parts = false;
        kinetra_lab::LogOptions log_options;
        for (std::size_t i = 1; i < arguments.size(); ++i) {
            const std::string &option = arguments[i];
            if (option == "--parts")
                parts = true;
            else if (option == "--frames" && i + 1 < arguments.size())
                frames = kinetra_lab::number_argument<int>(arguments[++i], "Invalid frame count", 1);
            else if (option == "--data" && i + 1 < arguments.size())
                ++i;
            else if (i + 1 < arguments.size() &&
                     kinetra_lab::log_argument(option, arguments[i + 1], log_options))
                ++i;
            else
                throw std::invalid_argument("Usage: kinetra_skatepark [--parts | --frames N] "
                                            "[--data DIR|memory] " +
                                            std::string(kinetra_lab::log_usage));
        }
        if (parts && frames)
            throw std::invalid_argument("--parts prints without a window: it takes no --frames");
        const auto park = skatepark::reference_park();
        if (parts) {
            print_parts(park);
            return 0;
        }
#ifdef SKATEPARK_RUNTIME
        kinetra_lab::RunLog run_log(log_options, "skatepark", 0, std::cerr);
        run_log.log().info("skatepark.run", "configuration",
                           {{"mode", "window"}, {"parts", park.size()}, {"frames", frames}});
        kinetra::Runtime runtime("Skatepark", kinetra_lab::window_width, kinetra_lab::window_height,
                                 &run_log.log());
        const auto session = skatepark::create_session(park);
        kinetra::run_session(runtime, *session, frames);
        run_log.log().info("skatepark.run", "ended", {});
#else
        throw std::invalid_argument("This build has no window: run --parts");
#endif
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
