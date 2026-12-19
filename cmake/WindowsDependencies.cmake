include_guard(GLOBAL)
include(FetchContent)
if(CMAKE_VERSION VERSION_LESS 3.24)
    message(FATAL_ERROR "The Windows cross build needs CMake 3.24 or newer (FetchContent OVERRIDE_FIND_PACKAGE)")
endif()

set(KINETRA_LAB_SDL2_VERSION 2.32.10)
set(KINETRA_LAB_SDL2_SHA256 83a5d74012311edc3c0d40ea6faecbe57ad692aa033fa5dc273cc937e3938ff2)

include(${CMAKE_CURRENT_LIST_DIR}/FetchJson.cmake)

if(NOT KINETRA_LAB_BUILD_RUNTIME)
    return()
endif()
if(NOT SDL2_DIR)
    FetchContent_Declare(kinetra_lab_sdl2_mingw
        URL "https://github.com/libsdl-org/SDL/releases/download/release-${KINETRA_LAB_SDL2_VERSION}/SDL2-devel-${KINETRA_LAB_SDL2_VERSION}-mingw.tar.gz"
        URL_HASH SHA256=${KINETRA_LAB_SDL2_SHA256}
        DOWNLOAD_EXTRACT_TIMESTAMP ON)
    FetchContent_MakeAvailable(kinetra_lab_sdl2_mingw)
    set(SDL2_DIR "${kinetra_lab_sdl2_mingw_SOURCE_DIR}/cmake" CACHE PATH "SDL2 MinGW development package" FORCE)
endif()
find_package(SDL2 REQUIRED)
get_filename_component(sdl2_include_root "${SDL2_INCLUDE_DIR}" DIRECTORY)
set_property(TARGET SDL2::SDL2 APPEND PROPERTY INTERFACE_INCLUDE_DIRECTORIES "${sdl2_include_root}")

get_target_property(sdl2_dll SDL2::SDL2 IMPORTED_LOCATION)
file(COPY "${sdl2_dll}" DESTINATION "${CMAKE_BINARY_DIR}")
