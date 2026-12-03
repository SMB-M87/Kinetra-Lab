// libFuzzer target for i4sim's blueprint loaders: every input is written to a file and read
// by load_blueprint and load_scenario, and as text by parse_motion_settings. Their contract
// is a std::runtime_error for every invalid input; anything else (a crash, a sanitizer
// report, another exception, a hang) is a finding. Built only with KINETRA_LAB_FUZZ (the
// `fuzz` preset); how to run it is in tests/README.md#blueprint-fuzzing.
#include "i4sim/blueprint/blueprint.h"
#include "i4sim/blueprint/scenario.h"
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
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
/// One file per process: the loaders read paths, and `-jobs` runs several processes at once.
const std::filesystem::path &input_file() {
    static const auto path = std::filesystem::temp_directory_path() /
                             ("kinetra-i4sim-blueprint-fuzz-" + std::to_string(kinetra_fuzz_pid()) + ".json");
    return path;
}
} // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data, std::size_t size) {
    const std::string_view text(reinterpret_cast<const char *>(data), size);
    {
        std::ofstream out(input_file(), std::ios::binary | std::ios::trunc);
        out.write(text.data(), std::streamsize(text.size()));
        if (!out)
            throw std::runtime_error("Cannot write the fuzz input file");
    }
    // Only std::runtime_error is caught: another exception escapes, and libFuzzer reports it.
    try {
        static_cast<void>(i4sim::load_blueprint(input_file()));
    } catch (const std::runtime_error &) {
    }
    try {
        static_cast<void>(i4sim::load_scenario(input_file()));
    } catch (const std::runtime_error &) {
    }
    try {
        static_cast<void>(i4sim::parse_motion_settings(text, "fuzz input"));
    } catch (const std::runtime_error &) {
    }
    return 0;
}
