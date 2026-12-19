#pragma once
#include <filesystem>
#include <string>
#include <string_view>

namespace i4sim::test {
inline std::filesystem::path blueprint_directory() {
    return KINETRA_I4SIM_BLUEPRINT_SOURCE_DIR;
}
inline std::filesystem::path fixture_blueprint(std::string_view name) {
    return std::filesystem::path(KINETRA_I4SIM_TEST_FIXTURE_DIR) / (std::string(name) + ".json");
}
inline std::filesystem::path showcase_blueprint(std::string_view name) {
    return blueprint_directory() / "showcase" / (std::string(name) + ".json");
}
}
