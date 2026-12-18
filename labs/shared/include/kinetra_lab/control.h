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

/// The agent channel's command line, the same in every lab (SMB-M87/Kinetra#425): the flags
/// that open it, and the headless run it drives. The channel itself, its commands and answers,
/// is Kinetra's (kinetra/control/interpreter.h); a lab fills a kinetra::ControlTarget.
namespace kinetra_lab {

/// What the channel's flags asked for.
struct ControlOptions {
    /// `--control-port N`: the port on 127.0.0.1 the run listens on; 0 lets the system choose.
    /// None: no channel, the default.
    std::optional<std::uint16_t> port{};
};

/// The usage text of the channel's flags, for a program's usage line.
inline constexpr std::string_view control_usage = "[--control-port N]";

/// Reads `--control-port N` into `options`: true when `option` is it, false for any other
/// option. Throws std::invalid_argument for a port that is not a whole number up to 65535.
inline bool control_argument(std::string_view option, std::string_view value, ControlOptions &options) {
    if (option != "--control-port")
        return false;
    options.port = number_argument<std::uint16_t>(value, "Invalid control port: " + std::string(value));
    return true;
}

/// The one syntax of `--inspect` and of the channel's `inspect`: `--inspect OBJECT` names one
/// object in the lab's own words (Demo `X,Y`, a home; Dotio `SLOT-GENERATION`; i4sim a mover's
/// id or index; Evo an animal's id), and the channel's `inspect OBJECT` takes the same words, so
/// a trace and a session read the same object.
inline constexpr std::string_view inspect_usage = "--inspect OBJECT";

/// A headless run under the channel on `socket`: until `quit` is true, serves the socket
/// (kinetra::serve) and runs one `frame`, which runs the ticks `time` lets it. The run starts
/// paused, so nothing happens before the agent asks: `step`, `run-to` or `resume`. While nothing
/// is due it waits on the socket instead of spinning.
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

/// The same on a socket it opens on 127.0.0.1 at `port`, after writing `Control port: N` to
/// `out`, so an agent that asked for port 0 learns the one the system chose. Throws
/// std::runtime_error when the port cannot be opened.
inline void run_controlled(std::uint16_t port, kinetra::ControlInterpreter &interpreter,
                           kinetra::TimeControl &time, const bool &quit, const std::function<void()> &frame,
                           std::ostream &out) {
    kinetra::ControlSocket socket(port);
    out << "Control port: " << socket.port() << '\n' << std::flush;
    run_controlled(socket, interpreter, time, quit, frame);
}

} // namespace kinetra_lab
