#include "i4sim/blueprint/blueprint.h"
#include "i4sim/blueprint/floor_edit.h"
#include "i4sim/testing/floors.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>
#include <system_error>
#ifdef _WIN32
#include <process.h>
#define kinetra_test_pid _getpid
#else
#include <unistd.h>
#define kinetra_test_pid getpid
#endif

using namespace i4sim;

namespace {
std::string file_text(const std::filesystem::path &path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream text;
    text << in.rdbuf();
    return text.str();
}
std::string failure(const std::string &text) {
    try {
        static_cast<void>(parse_blueprint(text, "floor.json"));
    } catch (const std::runtime_error &e) {
        return e.what();
    }
    return "";
}
class FloorFile {
  public:
    explicit FloorFile(const std::string &text)
        : path_(std::filesystem::temp_directory_path() /
                ("kinetra-i4sim-floor-format-" + std::to_string(kinetra_test_pid()) + ".json")) {
        std::ofstream(path_, std::ios::binary) << text;
    }
    FloorFile(const FloorFile &) = delete;
    FloorFile &operator=(const FloorFile &) = delete;
    ~FloorFile() {
        std::error_code ignored;
        std::filesystem::remove(path_, ignored);
    }
    const std::filesystem::path &path() const { return path_; }

  private:
    std::filesystem::path path_;
};
}

TEST_CASE("a floor written and read again is the same floor, for every blueprint") {
    for (const auto &file : test::all_floors()) {
        CAPTURE(file.string());
        const auto floor = load_blueprint(file);
        CHECK(parse_blueprint(file_text(file), "text") == floor);
        const auto text = format_blueprint(floor);
        CHECK(parse_blueprint(text, "written") == floor);
        CHECK(format_blueprint(parse_blueprint(text, "written")) == text);
    }
}

TEST_CASE("a written floor loads as a blueprint file") {
    const auto floor = starting_floor("Shared \"floor\" é");
    const FloorFile file(format_blueprint(floor));
    CHECK(load_blueprint(file.path()) == floor);
}

TEST_CASE("reading a floor from text fails with the loader's rule and message") {
    const auto valid = format_blueprint(starting_floor("valid"));
    const auto with = [&valid](const std::string &from, const std::string &to) {
        const auto at = valid.find(from);
        REQUIRE(at != std::string::npos);
        auto text = valid;
        return text.replace(at, from.size(), to);
    };
    const std::string broken[]{"",
                               "{",
                               "[]",
                               "{}",
                               with("\"valid\"", "\"\""),
                               with("\"Kuka\"", "\"Kukka\""),
                               with("timeCap", "tickCap"),
                               with("\"producerMaxQueue\": 2", "\"producerMaxQueue\": 0"),
                               with("\"X\": 360.0", "\"X\": 99999"),
                               with("\"movers\": [", "\"Movers\": [], \"movers\": [")};
    for (const auto &text : broken) {
        CAPTURE(text.substr(0, 60));
        const FloorFile file(text);
        std::string loaded;
        try {
            static_cast<void>(load_blueprint(file.path()));
        } catch (const std::runtime_error &e) {
            loaded = e.what();
        }
        const auto parsed = failure(text);
        REQUIRE(parsed.starts_with("floor.json: "));
        CHECK(loaded == file.path().string() + parsed.substr(std::string("floor.json").size()));
    }
    CHECK(failure(std::string(std::size_t{8} * 1024 * 1024 + 1, ' ')) ==
          "floor.json: Blueprint exceeds 8 MiB");
}

TEST_CASE("a floor without a time cap stays without one") {
    auto floor = starting_floor("endless");
    floor.time_cap = std::numeric_limits<double>::infinity();
    const auto text = format_blueprint(floor);
    CHECK(text.find("timeCap") == std::string::npos);
    CHECK(parse_blueprint(text, "written") == floor);
}

TEST_CASE("a floor that the file format cannot hold is not written") {
    const auto floor = starting_floor("floor");
    const auto refused = [&floor](const auto &change) {
        auto changed = floor;
        change(changed);
        CHECK_THROWS_AS(static_cast<void>(format_blueprint(changed)), std::runtime_error);
    };
    refused([](Blueprint &b) { b.name.clear(); });
    refused([](Blueprint &b) { b.name = "\xff"; });
    refused([](Blueprint &b) { b.length_scale = 2; });
    refused([](Blueprint &b) { b.origin = {1, 0}; });
    refused([](Blueprint &b) { b.movers[0].id = "west"; });
    refused([](Blueprint &b) { b.movers[0].id = "APM4220_"; });
    refused([](Blueprint &b) { b.movers[1].id = b.movers[0].id; });
    refused([](Blueprint &b) { b.zones.push_back({"", {}, b.cell_size}); });
}
