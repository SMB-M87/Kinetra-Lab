#pragma once

#include "kinetra_lab/arguments.h"

#include <kinetra/control/interpreter.h>
#include <kinetra/control/socket.h>
#include <kinetra/view/time_control.h>

#include <chrono>
#include <cstdint>
#include <functional>
#include <optional>
#include <ostream>
#include <string>
#include <string_view>

namespace kinetra_lab {

struct ControlOptions {
    std::optional<std::uint16_t> port{};
};

inline constexpr std::string_view control_usage = "[--control-port N]";

inline bool control_argument(std::string_view option, std::string_view value, ControlOptions &options) {
    if (option != "--control-port")
        return false;
    options.port = number_argument<std::uint16_t>(value, "Invalid control port: " + std::string(value));
    return true;
}

inline constexpr std::string_view inspect_usage = "--inspect OBJECT";

inline void run_controlled(kinetra::ControlSocket &socket, kinetra::ControlInterpreter &interpreter,
                           kinetra::TimeControl &time, const bool &quit, const std::function<void()> &frame) {
    time.set_paused(true);
    while (!quit) {
        const bool idle = time.paused() && !time.step_pending();
        kinetra::serve(socket, interpreter, std::chrono::milliseconds{idle ? 50 : 0});
        if (quit)
            break;
        frame();
    }
}

inline void run_controlled(std::uint16_t port, kinetra::ControlInterpreter &interpreter,
                           kinetra::TimeControl &time, const bool &quit, const std::function<void()> &frame,
                           std::ostream &out) {
    kinetra::ControlSocket socket(port);
    out << "Control port: " << socket.port() << '\n' << std::flush;
    run_controlled(socket, interpreter, time, quit, frame);
}

}
