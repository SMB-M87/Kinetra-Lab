#include "i4sim/blueprint/blueprint.h"
#include "i4sim/blueprint/floor_edit.h"
#include "i4sim/blueprint/scenario.h"
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#ifdef _WIN32
#include <process.h>
#define kinetra_fuzz_pid _getpid
#else
#include <unistd.h>
#define kinetra_fuzz_pid getpid
#endif

namespace {
const std::filesystem::path &input_file() {
    static const auto path = std::filesystem::temp_directory_path() /
                             ("kinetra-i4sim-blueprint-fuzz-" + std::to_string(kinetra_fuzz_pid()) + ".json");
    return path;
}

template <typename Load> void rejected_or_loaded(const Load &load) {
    try {
        load();
        // NOLINTNEXTLINE(bugprone-empty-catch)
    } catch (const std::runtime_error &) {
    }
}
}

// NOLINTNEXTLINE(readability-identifier-naming)
extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data, std::size_t size) {
    const std::string_view text(reinterpret_cast<const char *>(data), size);
    {
        std::ofstream out(input_file(), std::ios::binary | std::ios::trunc);
        out.write(text.data(), std::streamsize(text.size()));
        if (!out)
            throw std::runtime_error("Cannot write the fuzz input file");
    }
    rejected_or_loaded([] { static_cast<void>(i4sim::load_blueprint(input_file())); });
    std::optional<i4sim::Blueprint> floor;
    rejected_or_loaded([&] { floor = i4sim::parse_blueprint(text, "fuzz input"); });
    if (floor) {
        if (!(i4sim::parse_blueprint(i4sim::format_blueprint(*floor), "written floor") == *floor))
            throw std::logic_error("A written floor reads back differently");
        static_cast<void>(i4sim::open_floor(*floor));
    }
    rejected_or_loaded([] { static_cast<void>(i4sim::load_scenario(input_file())); });
    rejected_or_loaded([text] { static_cast<void>(i4sim::parse_motion_settings(text, "fuzz input")); });
    return 0;
}
