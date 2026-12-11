# nlohmann_json for a cross build that cannot use the host's package: the Windows cross build
# (WindowsDependencies.cmake) and the web build (the root CMakeLists.txt), whose toolchains
# search only their own sysroot. The official json.tar.xz release, pinned by version and
# SHA-256, downloaded once per build directory.

include_guard(GLOBAL)
include(FetchContent)
if(CMAKE_VERSION VERSION_LESS 3.24)
    message(FATAL_ERROR "A cross build needs CMake 3.24 or newer (FetchContent OVERRIDE_FIND_PACKAGE)")
endif()

set(KINETRA_LAB_JSON_VERSION 3.12.0)
# GitHub publishes no digest for this asset; computed from the downloaded release.
set(KINETRA_LAB_JSON_SHA256 42f6e95cad6ec532fd372391373363b62a14af6d771056dbfc86160e6dfff7aa)
# OVERRIDE_FIND_PACKAGE lets i4sim's find_package(nlohmann_json 3.11) use this copy.
FetchContent_Declare(nlohmann_json
    URL "https://github.com/nlohmann/json/releases/download/v${KINETRA_LAB_JSON_VERSION}/json.tar.xz"
    URL_HASH SHA256=${KINETRA_LAB_JSON_SHA256}
    DOWNLOAD_EXTRACT_TIMESTAMP ON
    OVERRIDE_FIND_PACKAGE)
FetchContent_MakeAvailable(nlohmann_json)
# A system include, as the host's package is: Lab's warnings, as errors, are for Lab's code,
# and Clang (the web build) warns inside this copy's serializer.
get_target_property(kinetra_lab_json_includes nlohmann_json INTERFACE_INCLUDE_DIRECTORIES)
set_property(TARGET nlohmann_json APPEND PROPERTY
    INTERFACE_SYSTEM_INCLUDE_DIRECTORIES ${kinetra_lab_json_includes})
