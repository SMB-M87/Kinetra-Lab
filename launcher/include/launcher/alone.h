#pragma once
#include "launcher/applications.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/launcher.h>
#include <kinetra/runtime/session.h>

#include <memory>
#include <vector>

namespace launcher {

std::vector<kinetra::ApplicationRegistration> alone(Variant variant, const Options &options,
                                                    std::unique_ptr<kinetra::Session> first);

int run_alone(kinetra::Runtime &runtime, Variant variant, const Options &options,
              std::unique_ptr<kinetra::Session> first, int frame_limit = 0);

}
