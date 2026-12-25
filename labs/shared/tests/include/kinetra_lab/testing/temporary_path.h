#pragma once
#include <atomic>
#include <chrono>
#include <filesystem>
#include <string>

#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif

namespace kinetra_lab::testing {
inline int process_id() {
#ifdef _WIN32
    return _getpid();
#else
    return getpid();
#endif
}

inline std::filesystem::path unique_temporary_path(const std::string &name,
                                                   const std::string &extension = {}) {
    static std::atomic<unsigned> made{0};
    const auto now = std::chrono::steady_clock::now().time_since_epoch().count();
    return std::filesystem::temp_directory_path() /
           (name + "-" + std::to_string(process_id()) + "-" + std::to_string(now) + "-" +
            std::to_string(made.fetch_add(1)) + extension);
}
}
