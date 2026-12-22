cmake_minimum_required(VERSION 3.10)
# One version for every package (CPack, Info.plist, Windows .rc). Release tags
# are vX.Y.Z; android/app/build.gradle has its own copy for the APK.
project(NepaliCardGame VERSION 1.1.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

enable_testing()  # #40/#36: ctest runs core, transport tests + a simulator smoke run
find_package(Threads REQUIRED)

# Winsock is needed by every target that touches the socket layer (#48).
if(WIN32)
    link_libraries(ws2_32)
endif()

# Brand icons live once at the repo root (assets/icons/) and are shared by all
# platforms; no copies are kept inside each target.
get_filename_component(NEPALI_REPO_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
set(NEPALI_ICON_ROOT "${NEPALI_REPO_ROOT}/assets/icons")

# Sound pack: bake every WAV/OGG into a header in the build tree so the HTTP
# server and the native client can play them from memory on every platform
# (including the single binary and an Android APK). No downloads at build time.
find_package(Python3 QUIET COMPONENTS Interpreter)
set(NEPALI_GENERATED_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
if(Python3_Interpreter_FOUND AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/ui/sounds")
    file(MAKE_DIRECTORY "${NEPALI_GENERATED_DIR}")
    execute_process(
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/embed_sounds.py"
                "${CMAKE_CURRENT_SOURCE_DIR}/ui/sounds"
                "${NEPALI_GENERATED_DIR}/embedded_sounds.h"
        RESULT_VARIABLE embed_result OUTPUT_VARIABLE embed_out ERROR_VARIABLE embed_err)
    if(NOT embed_result EQUAL 0)
        message(WARNING "sound embedding failed: ${embed_err}")
    endif()
endif()

# #28: the raylib client is opt-in. core/net and all tests stay GL-free; the
# vendored raylib (third_party/raylib, pinned tag 6.2) is only compiled when
# this option is on. No downloads at configure/build time.
option(NEPALI_BUILD_RAYLIB "Build the native raylib client (#28)" OFF)

# Layering (roadmap #27): client -> net -> core.
# core must never include socket or raylib headers; it is plain game rules.

# Vendored dependency, exposed only to targets that link it.
add_library(nlohmann_json INTERFACE)
target_include_directories(nlohmann_json INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/third_party)

# core: pure game rules (card, deck, GameSession, AI). No sockets, no raylib,
# no UI. Link only this target in unit tests and on Android later.
add_library(nepali_core STATIC
    core/game_core.cpp)
target_include_directories(nepali_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/core)
target_link_libraries(nepali_core PUBLIC nlohmann_json)

# net: today's HTTP/WebSocket bridge (plus settings/audio/scene helpers it
# still owns). Depends on core; later this becomes TCP + Transport/discovery.
add_library(nepali_net STATIC
    net/game_server.cpp
    net/game_room.cpp
    net/tcp_transport.cpp
    net/client_transport.cpp
    net/host_address.cpp
    net/settings_store.cpp)
target_include_directories(nepali_net PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/net
    ${NEPALI_GENERATED_DIR})
target_link_libraries(nepali_net PUBLIC nepali_core nlohmann_json Threads::Threads)

# client: HTTP/WebSocket host bootstrap; the native UI lives in client_rl (#28).
add_executable(nepali_card_game
    client/main.cpp)
target_include_directories(nepali_card_game PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/sim)
target_link_libraries(nepali_card_game PRIVATE nepali_net nepali_core)

# #29: tiny console native client — exercises the length-prefixed-JSON TCP
# link against a host started with `--tcp-port N`, without a UI.
add_executable(nepali_tcp_client
    client/tcp_client_main.cpp)
target_link_libraries(nepali_tcp_client PRIVATE nepali_net nepali_core)

# #28: native raylib client. Built from the vendored tag-6.2 sources, but only
# when explicitly requested — the server, tests and simulator must not depend
# on X11/OpenGL. `client_rl/` uses the same net/core seam as the TCP client.
if(NEPALI_BUILD_RAYLIB)
    set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(BUILD_GAMES OFF CACHE BOOL "" FORCE)
    add_subdirectory(third_party/raylib EXCLUDE_FROM_ALL)

    if(WIN32)
        # raylib.h and the Win32 headers both define Rectangle/CloseWindow/
        # ShowCursor/DrawText. Our targets (tests included) only need the
        # raylib versions; raylib's own sources are configured above and keep
        # their own platform defines.
        add_compile_definitions(NOGDI NOUSER NOMINMAX WIN32_LEAN_AND_MEAN)
    endif()

    add_executable(nepali_rl_client
        client_rl/main.cpp
        client_rl/app.cpp
        client_rl/client_state.cpp
        client_rl/coach.cpp
        client_rl/i18n.cpp
        client_rl/text_atlas.cpp
        client_rl/card_view.cpp
        client_rl/sound.cpp
        client_rl/px_bridge.cpp
        client_rl/px_hits.cpp
        client_rl/px_text_bridge.cpp)
    target_include_directories(nepali_rl_client PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/client_rl
        ${CMAKE_CURRENT_SOURCE_DIR}/client_rl/px
        ${CMAKE_CURRENT_SOURCE_DIR}/third_party/raylib/src/external)
    target_link_libraries(nepali_rl_client PRIVATE nepali_net nepali_core nepali_px raylib)

    # Pixel-faithful UI port (px_port snapshot). Kept as a separate static lib so
    # the demo and, later, the client share one copy of the rasteriser. Nothing
    # here changes the client yet — P0 only builds and verifies the reference.
    add_library(nepali_px STATIC
        client_rl/px/px_core.cpp
        client_rl/px/px_cards.cpp
        client_rl/px/px_ui.cpp)
    target_include_directories(nepali_px PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/client_rl/px
        ${CMAKE_CURRENT_SOURCE_DIR}/net
        ${CMAKE_CURRENT_SOURCE_DIR}/third_party/raylib/src/external)
    target_link_libraries(nepali_px PUBLIC raylib)

    add_executable(nepali_pixel_demo client_rl/px/pixel_demo.cpp)
    target_link_libraries(nepali_pixel_demo PRIVATE nepali_px)

    # #23: headless render of the lobby in both languages and both host modes.
    add_executable(nepali_px_lobby_demo
        client_rl/px/lobby_demo.cpp
        client_rl/i18n.cpp
        client_rl/text_atlas.cpp
        client_rl/px_text_bridge.cpp)
    target_include_directories(nepali_px_lobby_demo PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/client_rl
        ${CMAKE_CURRENT_SOURCE_DIR}/client_rl/px
        ${CMAKE_CURRENT_SOURCE_DIR}/third_party/raylib/src)
    target_link_libraries(nepali_px_lobby_demo PRIVATE nepali_px)

    # #12: headless render of Home with the host QR card.
    add_executable(nepali_px_home_demo
        client_rl/px/home_demo.cpp
        client_rl/i18n.cpp
        client_rl/text_atlas.cpp
        client_rl/px_text_bridge.cpp)
    target_include_directories(nepali_px_home_demo PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/client_rl
        ${CMAKE_CURRENT_SOURCE_DIR}/client_rl/px
        ${CMAKE_CURRENT_SOURCE_DIR}/third_party/raylib/src)
    target_link_libraries(nepali_px_home_demo PRIVATE nepali_px)

    # #19: headless render of the bilingual game-log overlay.
    add_executable(nepali_px_log_demo
        client_rl/px/log_demo.cpp
        client_rl/i18n.cpp
        client_rl/text_atlas.cpp
        client_rl/px_text_bridge.cpp)
    target_include_directories(nepali_px_log_demo PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/client_rl
        ${CMAKE_CURRENT_SOURCE_DIR}/client_rl/px
        ${CMAKE_CURRENT_SOURCE_DIR}/third_party/raylib/src)
    target_link_libraries(nepali_px_log_demo PRIVATE nepali_px)

    # #38: headless check that px UI text uses the shaped atlas for Nepali.
    add_executable(nepali_px_i18n_demo
        client_rl/px/i18n_demo.cpp
        client_rl/i18n.cpp
        client_rl/text_atlas.cpp
        client_rl/px_text_bridge.cpp)
    target_include_directories(nepali_px_i18n_demo PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/client_rl
        ${CMAKE_CURRENT_SOURCE_DIR}/client_rl/px
        ${CMAKE_CURRENT_SOURCE_DIR}/third_party/raylib/src)
    target_link_libraries(nepali_px_i18n_demo PRIVATE nepali_px)

    # #9: headless render of the bilingual how-to scene to PNG.
    add_executable(nepali_px_howto_demo
        client_rl/px/howto_demo.cpp
        client_rl/i18n.cpp
        client_rl/text_atlas.cpp
        client_rl/px_text_bridge.cpp)
    target_include_directories(nepali_px_howto_demo PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/client_rl
        ${CMAKE_CURRENT_SOURCE_DIR}/client_rl/px
        ${CMAKE_CURRENT_SOURCE_DIR}/third_party/raylib/src)
    target_link_libraries(nepali_px_howto_demo PRIVATE nepali_px)

    # P1: the bridge is testable against real replayed GameRoom events. It
    # needs raylib only because px_ui.hpp includes the rasteriser headers.
    add_executable(nepali_px_bridge_tests
        tests/test_px_bridge.cpp
        client_rl/client_state.cpp
        client_rl/card_view.cpp
        client_rl/px_bridge.cpp)
    target_include_directories(nepali_px_bridge_tests PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/client_rl
        ${CMAKE_CURRENT_SOURCE_DIR}/client_rl/px
        ${CMAKE_CURRENT_SOURCE_DIR}/third_party/raylib/src)
    target_link_libraries(nepali_px_bridge_tests PRIVATE
        nepali_px nepali_net nepali_core)
    add_test(NAME px_bridge_tests COMMAND nepali_px_bridge_tests)

    add_executable(nepali_coach_tests
        tests/test_coach.cpp
        client_rl/client_state.cpp
        client_rl/coach.cpp
        client_rl/i18n.cpp)
    target_include_directories(nepali_coach_tests PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/client_rl
        ${CMAKE_CURRENT_SOURCE_DIR}/third_party/raylib/src)
    target_link_libraries(nepali_coach_tests PRIVATE nepali_net nepali_core)
    add_test(NAME coach_tests COMMAND nepali_coach_tests)

    add_executable(nepali_px_hits_tests
        tests/test_px_hits.cpp
        client_rl/client_state.cpp
        client_rl/i18n.cpp
        client_rl/px_bridge.cpp
        client_rl/px_hits.cpp)
    target_include_directories(nepali_px_hits_tests PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/client_rl
        ${CMAKE_CURRENT_SOURCE_DIR}/client_rl/px
        ${CMAKE_CURRENT_SOURCE_DIR}/third_party/raylib/src)
    target_link_libraries(nepali_px_hits_tests PRIVATE
        nepali_px nepali_net nepali_core)
    add_test(NAME px_hits_tests COMMAND nepali_px_hits_tests)

    if(WIN32)
        # Windows exe icon + version resource: app.rc.in references app.ico in
        # the same build directory. Cross builds without a resource compiler
        # can turn this off; the release CI (MSVC) keeps it on.
        option(NEPALI_WINDOWS_ICON "Embed the Windows .rc icon" ON)
        if(NEPALI_WINDOWS_ICON)
            configure_file("${NEPALI_ICON_ROOT}/windows/app.ico"
                           "${CMAKE_CURRENT_BINARY_DIR}/app.ico" COPYONLY)
            # PROJECT_VERSION is substituted into VERSIONINFO.
            configure_file("${NEPALI_ICON_ROOT}/windows/app.rc.in"
                           "${CMAKE_CURRENT_BINARY_DIR}/app.rc")
            target_sources(nepali_rl_client PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/app.rc")
        endif()
        # GUI subsystem: no console window behind the game. The app defines
        # main(), not WinMain, so MSVC must keep the CRT entry point.
        # (CMake 3.10 has no target_link_options, hence LINK_FLAGS.)
        set_target_properties(nepali_rl_client PROPERTIES WIN32_EXECUTABLE TRUE)
        if(MSVC)
            set_property(TARGET nepali_rl_client APPEND_STRING
                         PROPERTY LINK_FLAGS " /ENTRY:mainCRTStartup")
        endif()
    endif()
endif()

# #40: headless AI-vs-AI simulator (header-only driver + CLI).
add_executable(nepali_sim
    sim/sim_main.cpp)
target_include_directories(nepali_sim PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/sim)
target_link_libraries(nepali_sim PRIVATE nepali_core)

# #40: unit tests link only core — no sockets, no UI, no server.
add_executable(nepali_core_tests
    tests/test_game_core.cpp)
target_include_directories(nepali_core_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/sim)
target_link_libraries(nepali_core_tests PRIVATE nepali_core)
add_test(NAME core_tests COMMAND nepali_core_tests)
add_test(NAME simulate_smoke COMMAND nepali_sim 200)

# #36: transport/host tests link net (room + transports), not just core.
add_executable(nepali_net_tests
    tests/test_transport.cpp)
target_include_directories(nepali_net_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/client_rl)
target_link_libraries(nepali_net_tests PRIVATE nepali_net)
add_test(NAME transport_tests COMMAND nepali_net_tests)

# #12: host address discovery and QR encoding are GL-free and testable alone.
add_executable(nepali_host_qr_tests
    tests/test_host_qr.cpp
    net/host_address.cpp)
target_include_directories(nepali_host_qr_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/net)
target_link_libraries(nepali_host_qr_tests PRIVATE nepali_core)
add_test(NAME host_qr_tests COMMAND nepali_host_qr_tests)

# #29: native TCP client end-to-end tests (real client thread + server codec).
add_executable(nepali_client_transport_tests
    tests/test_client_transport.cpp)
target_link_libraries(nepali_client_transport_tests PRIVATE nepali_net)
add_test(NAME client_transport_tests COMMAND nepali_client_transport_tests)

# #28: the raylib client's protocol state machine is GL-free and testable in
# CI. The rendering layer is never linked into this target.
add_executable(nepali_client_state_tests
    tests/test_client_state.cpp client_rl/client_state.cpp)
target_include_directories(nepali_client_state_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/client_rl)
target_link_libraries(nepali_client_state_tests PRIVATE nepali_net nepali_core)
add_test(NAME client_state_tests COMMAND nepali_client_state_tests)

# #18: the tween engine is header-only and GL-free, so its maths gets its own
# headless test target (no raylib, sockets or window).
add_executable(nepali_anim_tests tests/test_anim.cpp)
target_include_directories(nepali_anim_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/client_rl)
target_link_libraries(nepali_anim_tests PRIVATE nlohmann_json)
add_test(NAME anim_tests COMMAND nepali_anim_tests)

# #47: the particle emitter / integrator and wipe maths are header-only and
# GL-free, so they get a headless target alongside the #18 tween tests.
add_executable(nepali_fx_tests tests/test_fx.cpp)
target_include_directories(nepali_fx_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/client_rl/px)
target_link_libraries(nepali_fx_tests PRIVATE nlohmann_json)
add_test(NAME fx_tests COMMAND nepali_fx_tests)

# #39: AI memory is pure core state, testable without AI turns or a window.
add_executable(nepali_ai_memory_tests tests/test_ai_memory.cpp)
target_include_directories(nepali_ai_memory_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/core)
target_link_libraries(nepali_ai_memory_tests PRIVATE nlohmann_json)
add_test(NAME ai_memory_tests COMMAND nepali_ai_memory_tests)

# Linux desktop integration: hicolor icon + .desktop launcher (#42 prep).
if(UNIX AND NOT APPLE)
    install(FILES "${NEPALI_ICON_ROOT}/linux/np.com.abhishekgaire.TenMahra.desktop"
            DESTINATION share/applications)
    # AppStream metadata: software centres, and the AppImage's metainfo check.
    install(FILES "${NEPALI_ICON_ROOT}/linux/np.com.abhishekgaire.TenMahra.appdata.xml"
            DESTINATION share/metainfo)
    install(DIRECTORY "${NEPALI_ICON_ROOT}/linux/icons/hicolor"
            DESTINATION share/icons)
endif()

# #48: installable desktop client. Windows/Linux keep the flat layout the
# client's executable-relative lookup expects; macOS gets a real .app so
# Finder, Dock and Launchpad treat it as an application.
if(NEPALI_BUILD_RAYLIB)
    include(GNUInstallDirs)
    if(APPLE)
        # The bundle name (OUTPUT_NAME) is what the user sees; the executable
        # inside Contents/MacOS carries the same name.
        set_target_properties(nepali_rl_client PROPERTIES
            MACOSX_BUNDLE TRUE
            OUTPUT_NAME "10 Mahra"
            MACOSX_BUNDLE_BUNDLE_NAME "10 Mahra"
            MACOSX_BUNDLE_GUI_IDENTIFIER "np.com.abhishekgaire.TenMahra"
            MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
            MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
            MACOSX_BUNDLE_ICON_FILE "AppIcon"
            MACOSX_BUNDLE_COPYRIGHT "GPL-3.0-only"
            MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/cmake/Info.plist.in")
        install(TARGETS nepali_rl_client BUNDLE DESTINATION .)
        # app.cpp checks Contents/Resources before ../share (see
        # useInstalledAssetsDir), so the .app needs no C++ change.
        install(DIRECTORY client_rl/assets
                DESTINATION "10 Mahra.app/Contents/Resources/client_rl")
        install(FILES "${NEPALI_ICON_ROOT}/macos/AppIcon.icns"
                DESTINATION "10 Mahra.app/Contents/Resources")
    else()
        install(TARGETS nepali_rl_client RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
        install(DIRECTORY client_rl/assets
                DESTINATION ${CMAKE_INSTALL_DATADIR}/10mahra/client_rl)
    endif()
endif()

# #48: DEB/RPM (and a tarball) through CPack; AppImage is built by
# tools/make_appimage.sh.
set(CPACK_PACKAGE_NAME "10mahra")
set(CPACK_PACKAGE_VENDOR "Abhishek Gaire")
set(CPACK_PACKAGE_CONTACT "Abhishek Gaire")
# The project version is the source of truth; a tagged release can override it:
#   cmake ... -DCPACK_PACKAGE_VERSION="${GITHUB_REF_NAME#v}"
if(NOT CPACK_PACKAGE_VERSION)
    set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
endif()
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Nepali trick-taking card game (10 Mahra)")
set(CPACK_PACKAGE_HOMEPAGE_URL "https://10mahra.abhishekgaire.com.np")
set(CPACK_RESOURCE_FILE_LICENSE "${NEPALI_REPO_ROOT}/LICENSE")
set(CPACK_DEBIAN_PACKAGE_NAME "10mahra")
set(CPACK_DEBIAN_PACKAGE_MAINTAINER "Abhishek Gaire")
set(CPACK_DEBIAN_PACKAGE_SECTION "games")
set(CPACK_DEBIAN_PACKAGE_DEPENDS "libc6, libstdc++6, libgl1, libx11-6")
if(CMAKE_SYSTEM_PROCESSOR MATCHES "aarch64|arm64")
    set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE "arm64")
else()
    set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE "amd64")
endif()
set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
if(UNIX AND NOT APPLE)
    # Refresh the desktop/icon caches after dpkg installs or removes the game.
    set(CPACK_DEBIAN_PACKAGE_CONTROL_EXTRA
        "${CMAKE_CURRENT_SOURCE_DIR}/packaging/debian/postinst;${CMAKE_CURRENT_SOURCE_DIR}/packaging/debian/postrm")
endif()
set(CPACK_RPM_PACKAGE_NAME "10mahra")
set(CPACK_RPM_PACKAGE_LICENSE "GPLv3")
set(CPACK_RPM_PACKAGE_GROUP "Amusements/Games")
# Windows installers: NSIS .exe and WiX .msi. The GitHub runner ships WiX 3.14
# but windows-2025 no longer ships NSIS, so CI installs it.
if(WIN32)
    # The WiX generator only converts .txt licenses to RTF; LICENSE has no
    # extension, so hand it a .txt copy.
    configure_file("${NEPALI_REPO_ROOT}/LICENSE" "${CMAKE_BINARY_DIR}/LICENSE.txt" COPYONLY)
    set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_BINARY_DIR}/LICENSE.txt")
    set(CPACK_PACKAGE_EXECUTABLES "nepali_rl_client" "10 Mahra")
    set(CPACK_NSIS_DISPLAY_NAME "10 Mahra")
    set(CPACK_NSIS_PACKAGE_NAME "10 Mahra")
    set(CPACK_NSIS_MUI_ICON "${NEPALI_ICON_ROOT}/windows/app.ico")
    set(CPACK_NSIS_INSTALLED_ICON_NAME "bin\\\\nepali_rl_client.exe")
    set(CPACK_NSIS_ENABLE_UNINSTALL_BEFORE_INSTALL ON)
    set(CPACK_CREATE_DESKTOP_LINKS "10 Mahra")
    set(CPACK_WIX_UPGRADE_GUID "2E4C16EB-FF34-4C72-990B-C1D8BB5D39DD")
    set(CPACK_WIX_PRODUCT_ICON "${NEPALI_ICON_ROOT}/windows/app.ico")
    set(CPACK_WIX_PROGRAM_MENU_FOLDER "10 Mahra")
    set(CPACK_WIX_ARCHITECTURE "x64")
endif()
set(CPACK_GENERATOR "TGZ;DEB;RPM")
include(CPack)

# The binary falls back to ui/game.html on disk, so no embed step is required.
