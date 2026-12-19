include_guard(GLOBAL)
include(FetchContent)
if(CMAKE_VERSION VERSION_LESS 3.24)
    message(FATAL_ERROR "A cross build needs CMake 3.24 or newer (FetchContent OVERRIDE_FIND_PACKAGE)")
endif()

set(KINETRA_LAB_JSON_VERSION 3.12.0)
set(KINETRA_LAB_JSON_SHA256 42f6e95cad6ec532fd372391373363b62a14af6d771056dbfc86160e6dfff7aa)
FetchContent_Declare(nlohmann_json
    URL "https://github.com/nlohmann/json/releases/download/v${KINETRA_LAB_JSON_VERSION}/json.tar.xz"
    URL_HASH SHA256=${KINETRA_LAB_JSON_SHA256}
    DOWNLOAD_EXTRACT_TIMESTAMP ON
    OVERRIDE_FIND_PACKAGE)
FetchContent_MakeAvailable(nlohmann_json)
get_target_property(kinetra_lab_json_includes nlohmann_json INTERFACE_INCLUDE_DIRECTORIES)
set_property(TARGET nlohmann_json APPEND PROPERTY
    INTERFACE_SYSTEM_INCLUDE_DIRECTORIES ${kinetra_lab_json_includes})
