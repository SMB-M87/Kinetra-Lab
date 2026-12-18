// The agent channel's command line and headless run (kinetra_lab/control.h): `--control-port`,
// and run_controlled() driven by a client over 127.0.0.1, as an agent drives a lab.
#include "kinetra_lab/control.h"

#include <kinetra/control/interpreter.h>
#include <kinetra/control/socket.h>
#include <kinetra/view/time_control.h>

#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace {

#if defined(_WIN32)
using Handle = SOCKET;
using Length = int;
void close_handle(Handle handle) {
    closesocket(handle);
}
struct Winsock {
    Winsock() {
        WSADATA data{};
        WSAStartup(MAKEWORD(2, 2), &data);
    }
    ~Winsock() { WSACleanup(); }
    Winsock(const Winsock &) = delete;
    Winsock &operator=(const Winsock &) = delete;
};
#else
using Handle = int;
using Length = std::size_t;
void close_handle(Handle handle) {
    ::close(handle);
}
struct Winsock {};
#endif

/// A blocking client of 127.0.0.1:`port`, as an agent's script is.
class Client {
  public:
    explicit Client(std::uint16_t port) : handle_(::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP)) {
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_port = htons(port);
        address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        if (::connect(handle_, reinterpret_cast<const sockaddr *>(&address), sizeof address) != 0)
            throw std::runtime_error("no connection");
    }
    ~Client() { close_handle(handle_); }
    Client(const Client &) = delete;
    Client &operator=(const Client &) = delete;

    void send(std::string_view text) const {
        ::send(handle_, text.data(), static_cast<Length>(text.size()), 0);
    }
    /// The next line the run sent; blocks until it comes.
    std::string line() {
        for (;;) {
            if (const auto end = buffer_.find('\n'); end != std::string::npos) {
                auto out = buffer_.substr(0, end);
                buffer_.erase(0, end + 1);
                return out;
            }
            char chunk[1024];
            const auto got = ::recv(handle_, chunk, sizeof chunk, 0);
            if (got <= 0)
                return {};
            buffer_.append(chunk, static_cast<std::size_t>(got));
        }
    }

  private:
    Winsock winsock_;
    Handle handle_;
    std::string buffer_;
};

} // namespace

TEST_CASE("--control-port takes a port up to 65535 and nothing else") {
    kinetra_lab::ControlOptions options;
    CHECK_FALSE(kinetra_lab::control_argument("--log", "x", options));
    CHECK_FALSE(options.port);
    CHECK(kinetra_lab::control_argument("--control-port", "0", options));
    CHECK(options.port == std::uint16_t{0});
    CHECK(kinetra_lab::control_argument("--control-port", "65535", options));
    CHECK(options.port == std::uint16_t{65535});
    CHECK_THROWS_WITH_AS(kinetra_lab::control_argument("--control-port", "65536", options),
                         "Invalid control port: 65536", std::invalid_argument);
    CHECK_THROWS_AS(kinetra_lab::control_argument("--control-port", "-1", options), std::invalid_argument);
    CHECK_THROWS_AS(kinetra_lab::control_argument("--control-port", "port", options), std::invalid_argument);
}

TEST_CASE("a headless run under the channel starts paused, ticks only when asked and ends on quit") {
    kinetra::TimeControl time;
    std::uint64_t ticks = 0;
    bool quit = false;
    kinetra::ControlInterpreter interpreter(
        {.time = &time, .tick = [&] { return ticks; }, .quit = [&] { quit = true; }});
    // One frame: the ticks the time lets it, at most four, as a lab's frame runs them.
    const auto frame = [&] {
        const auto mode = time.mode();
        const std::uint64_t ran = mode == kinetra::RunMode::single_tick ? 1
                                  : mode == kinetra::RunMode::running   ? time.limit(4)
                                                                        : 0;
        ticks += ran;
        if (mode == kinetra::RunMode::running)
            time.ran(ran);
    };
    kinetra::ControlSocket socket(0);
    std::thread run([&] { kinetra_lab::run_controlled(socket, interpreter, time, quit, frame); });
    {
        Client agent(socket.port());
        agent.send("step 2\nrun-to 30\n");
        CHECK(agent.line() == R"({"ok":true,"tick":2,"command":"step","ticks":2})");
        CHECK(agent.line() == R"({"ok":true,"tick":30,"command":"run-to"})");
        agent.send("quit\n");
        CHECK(agent.line() == R"({"ok":true,"tick":30,"command":"quit"})");
    }
    run.join();
    CHECK(ticks == 30);
    CHECK(time.paused());
}

TEST_CASE("--control-port refuses text around the number") {
    kinetra_lab::ControlOptions options;
    for (const char *text : {"", " 80", "80 ", "+80", "0x50", "80.0", "99999999999"}) {
        CAPTURE(text);
        CHECK_THROWS_AS(kinetra_lab::control_argument("--control-port", text, options),
                        std::invalid_argument);
    }
    CHECK_FALSE(options.port);
}

TEST_CASE("a headless run under the channel pauses a running time before its first frame") {
    kinetra::TimeControl time;
    REQUIRE_FALSE(time.paused());
    std::uint64_t ticks = 0;
    bool quit = false;
    kinetra::ControlInterpreter interpreter(
        {.time = &time, .tick = [&] { return ticks; }, .quit = [&] { quit = true; }});
    // Each running frame runs four ticks, so a run that did not start paused shows them.
    const auto frame = [&] {
        if (time.mode() == kinetra::RunMode::running)
            ticks += 4;
    };
    kinetra::ControlSocket socket(0);
    std::thread run([&] { kinetra_lab::run_controlled(socket, interpreter, time, quit, frame); });
    {
        Client agent(socket.port());
        agent.send("quit\n");
        CHECK(agent.line() == R"({"ok":true,"tick":0,"command":"quit"})");
    }
    run.join();
    CHECK(ticks == 0);
}

TEST_CASE("a headless run under the channel runs no frame after quit") {
    kinetra::TimeControl time;
    bool quit = false;
    bool frame_after_quit = false;
    kinetra::ControlInterpreter interpreter(
        {.time = &time, .tick = [] { return std::uint64_t{0}; }, .quit = [&] { quit = true; }});
    kinetra::ControlSocket socket(0);
    std::thread run([&] {
        kinetra_lab::run_controlled(socket, interpreter, time, quit, [&] { frame_after_quit |= quit; });
    });
    {
        Client agent(socket.port());
        agent.send("quit\n");
        CHECK(agent.line() == R"({"ok":true,"tick":0,"command":"quit"})");
    }
    run.join();
    CHECK_FALSE(frame_after_quit);
}
