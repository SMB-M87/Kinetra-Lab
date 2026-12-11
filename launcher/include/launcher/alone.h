#pragma once
#include "launcher/applications.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/launcher.h>
#include <kinetra/runtime/session.h>

#include <memory>
#include <vector>

/// One lab started on its own, by its direct executable (`kinetra_demo`, `kinetra_dotio`,
/// `kinetra_i4sim`, `kinetra_evo`): the launcher's loop with only that lab's registration, so
/// the first button of its settings panel and i4sim's LAUNCHER open its own menu instead of
/// ending the program (SMB-M87/Kinetra-Lab#777).
namespace launcher {

/// `variant`'s registration from applications(`options`) as the only application. Its first
/// start returns `first`, the session the executable built from its command line; every
/// later start creates a fresh session from `options`, as the launcher does. Throws
/// std::invalid_argument when `first` is null.
std::vector<kinetra::ApplicationRegistration> alone(Variant variant, const Options &options,
                                                    std::unique_ptr<kinetra::Session> first);

/// Runs `first` in the loop of kinetra::run_launcher with alone()'s registration and Lab's
/// bindings, starting it at once with selection(`variant`, `options`). A request for the menu
/// or the configurations shows the lab's own page, with the lab as the application list's
/// only entry; EXIT and the window's close button end the run. Zero `frame_limit` means no
/// limit; returns the frames presented. Throws as alone() and kinetra::run_launcher do.
int run_alone(kinetra::Runtime &runtime, Variant variant, const Options &options,
              std::unique_ptr<kinetra::Session> first, int frame_limit = 0);

} // namespace launcher
