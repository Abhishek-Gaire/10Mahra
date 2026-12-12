# #30: native Android build of the exact desktop client sources.
# Gradle supplies NEPALI_ROOT (the repository root) as a CMake argument.
cmake_minimum_required(VERSION 3.22)
project(nepali_mahra_android C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT DEFINED NEPALI_ROOT OR NEPALI_ROOT STREQUAL "")
    message(FATAL_ERROR "Pass -DNEPALI_ROOT=<repo root> (see android/app/build.gradle)")
endif()

set(NEPALI_SRC "${NEPALI_ROOT}/10Mahra")

# Bake the whole sound pack into the shared library, so the Android client
# needs no file access (APK assets) and plays every sound like desktop does.
find_package(Python3 QUIET COMPONENTS Interpreter)
set(NEPALI_GENERATED_DIR "${CMAKE_BINARY_DIR}/generated")
if(Python3_Interpreter_FOUND AND EXISTS "${NEPALI_SRC}/ui/sounds")
    file(MAKE_DIRECTORY "${NEPALI_GENERATED_DIR}")
    execute_process(
        COMMAND "${Python3_EXECUTABLE}" "${NEPALI_SRC}/tools/embed_sounds.py"
                "${NEPALI_SRC}/ui/sounds" "${NEPALI_GENERATED_DIR}/embedded_sounds.h"
        RESULT_VARIABLE embed_result ERROR_VARIABLE embed_err)
    if(NOT embed_result EQUAL 0)
        message(WARNING "sound embedding failed: ${embed_err}")
    endif()
endif()

# Use the vendored raylib (no downloads) in its Android configuration.
set(PLATFORM "Android" CACHE STRING "Raylib target platform" FORCE)
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_GAMES OFF CACHE BOOL "" FORCE)
# A static raylib archive linked into our shared library must be PIC.
set(WITH_PIC ON CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
add_subdirectory("${NEPALI_SRC}/third_party/raylib" "${CMAKE_BINARY_DIR}/raylib" EXCLUDE_FROM_ALL)

add_library(nepali_game SHARED
    "${NEPALI_SRC}/core/game_core.cpp"
    "${NEPALI_SRC}/net/game_room.cpp"
    "${NEPALI_SRC}/net/host_address.cpp"
    "${NEPALI_SRC}/net/settings_store.cpp"
    "${NEPALI_SRC}/net/tcp_transport.cpp"
    "${NEPALI_SRC}/net/client_transport.cpp"
    "${NEPALI_SRC}/client_rl/main.cpp"
    "${NEPALI_SRC}/client_rl/app.cpp"
    "${NEPALI_SRC}/client_rl/android_bluetooth.cpp"  # #35: JNI callbacks
    "${NEPALI_SRC}/client_rl/client_state.cpp"
    "${NEPALI_SRC}/client_rl/coach.cpp"
    "${NEPALI_SRC}/client_rl/i18n.cpp"
    "${NEPALI_SRC}/client_rl/text_atlas.cpp"
    "${NEPALI_SRC}/client_rl/card_view.cpp"
    "${NEPALI_SRC}/client_rl/sound.cpp"
    "${NEPALI_SRC}/client_rl/px_bridge.cpp"
    "${NEPALI_SRC}/client_rl/px_hits.cpp"
    "${NEPALI_SRC}/client_rl/px_text_bridge.cpp"
    "${NEPALI_SRC}/client_rl/px/px_core.cpp"
    "${NEPALI_SRC}/client_rl/px/px_cards.cpp"
    "${NEPALI_SRC}/client_rl/px/px_ui.cpp"
)

# Android's toolchain may keep its own normal-scope Debug flags, so overriding
# CMAKE_CXX_FLAGS_DEBUG in the cache does not reliably enable optimisation.
# Apply it directly to our CPU-heavy client target while retaining debug symbols.
target_compile_options(nepali_game PRIVATE $<$<CONFIG:Debug>:-O2>)

target_include_directories(nepali_game PRIVATE
    "${NEPALI_SRC}/core"
    "${NEPALI_SRC}/net"
    "${NEPALI_GENERATED_DIR}"
    "${NEPALI_SRC}/client_rl"
    "${NEPALI_SRC}/client_rl/px"
    "${NEPALI_SRC}/third_party"
    "${NEPALI_SRC}/third_party/raylib/src"
    "${NEPALI_SRC}/third_party/raylib/src/external"
    "${ANDROID_NDK}/sources/android/native_app_glue"
)

# Linking raylib propagates PLATFORM_ANDROID and -Wl,--wrap=fopen to this final
# link step. The wrapper makes fopen() read APK assets and write to internal
# storage; our std::fstream files additionally chdir there in App::run().
target_link_libraries(nepali_game PRIVATE raylib)

# raylib is a static archive, so its android_native_app_glue object is only
# pulled in if we force the entry point undefined. NativeActivity dlopen()s
# libnepali_game.so and looks up ANativeActivity_onCreate directly.
target_link_options(nepali_game PRIVATE -u ANativeActivity_onCreate)

find_library(android_log log)
target_link_libraries(nepali_game PRIVATE ${android_log})
