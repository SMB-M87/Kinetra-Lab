#include "launcher/alone.h"

#include <cstddef>
#include <memory>
#include <stdexcept>
#include <utility>
#include <vector>

namespace launcher {

std::vector<kinetra::ApplicationRegistration> alone(Variant variant, const Options &options,
                                                    std::unique_ptr<kinetra::Session> first) {
    if (!first)
        throw std::invalid_argument("A lab started alone needs its first session");
    attach_log(first.get(), options.log);
    first = with_gif(std::move(first), variant, options);
    auto registrations = applications(options);
    auto own = std::move(registrations.at(static_cast<std::size_t>(variant)));
    auto pending = std::make_shared<std::unique_ptr<kinetra::Session>>(std::move(first));
    auto create = [pending, fresh = std::move(own.create)](kinetra::Camera2D &camera,
                                                           std::size_t configuration) {
        if (*pending)
            return std::move(*pending);
        return fresh(camera, configuration);
    };
    std::vector<kinetra::ApplicationRegistration> result;
    result.push_back({std::move(own.choice), std::move(create), own.theme, std::move(own.preview),
                      std::move(own.refresh)});
    return result;
}

int run_alone(kinetra::Runtime &runtime, Variant variant, const Options &options,
              std::unique_ptr<kinetra::Session> first, int frame_limit) {
    auto initial = selection(variant, options);
    initial.application = 0;
    return kinetra::run_launcher(runtime, alone(variant, options, std::move(first)), initial, frame_limit,
                                 launcher_bindings(options));
}

}
