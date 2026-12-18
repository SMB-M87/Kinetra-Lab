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
    // The launcher's own starts attach the log in applications(); the first session is the caller's.
    attach_log(first.get(), options.log);
    auto registrations = applications(options);
    auto own = std::move(registrations.at(static_cast<std::size_t>(variant)));
    // The factory is copied by std::function, so the first session is shared, and handed out once.
    auto pending = std::make_shared<std::unique_ptr<kinetra::Session>>(std::move(first));
    auto create = [pending, fresh = std::move(own.create)](kinetra::Camera2D &camera,
                                                           std::size_t configuration) {
        if (*pending)
            return std::move(*pending);
        return fresh(camera, configuration);
    };
    std::vector<kinetra::ApplicationRegistration> result;
    // Every field of the registration, Demo's refresh of a person's scenes included (#919).
    result.push_back({std::move(own.choice), std::move(create), own.theme, std::move(own.preview),
                      std::move(own.refresh)});
    return result;
}

int run_alone(kinetra::Runtime &runtime, Variant variant, const Options &options,
              std::unique_ptr<kinetra::Session> first, int frame_limit) {
    // The only registration is index 0; the configuration is the variant's own.
    auto initial = selection(variant, options);
    initial.application = 0;
    return kinetra::run_launcher(runtime, alone(variant, options, std::move(first)), initial, frame_limit,
                                 bindings);
}

} // namespace launcher
