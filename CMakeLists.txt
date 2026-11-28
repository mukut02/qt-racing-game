cmake_minimum_required(VERSION 3.16)
project(ApexVelocityRacing LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Default to a Release build for single-config generators (Ninja, Makefiles).
get_property(_apex_multi_config GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
if(NOT _apex_multi_config AND NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(APEX_SANITIZE "Enable AddressSanitizer and UndefinedBehaviorSanitizer" OFF)

# Warnings (and optional sanitisers) are applied to every target by linking apex_warnings.
# -ffast-math is deliberately not used: it breaks NaN/Inf checks and makes results differ
# between compilers, which the determinism work (plan E5) must avoid.
add_library(apex_warnings INTERFACE)
if(MSVC)
    target_compile_options(apex_warnings INTERFACE /W4)
else()
    target_compile_options(apex_warnings INTERFACE -Wall -Wextra -Wpedantic)
    if(APEX_SANITIZE)
        target_compile_options(apex_warnings INTERFACE -fsanitize=address,undefined -fno-omit-frame-pointer)
        target_link_options(apex_warnings INTERFACE -fsanitize=address,undefined)
    endif()
endif()

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

# 6.4 is the oldest version verified to build (Ubuntu 24.04 distro Qt), see docs/baseline.md.
find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Widgets Multimedia Network Sql)

set(PROJECT_SOURCES
    main.cpp
    GameData.h
    PlayerProfile.h
    PlayerProfile.cpp
    GameWindow.h
    GameWindow.cpp
    GameEngine.h
    GameEngine.cpp
    Track.h
    Track.cpp
    RasterAssets.h
    RasterAssets.cpp
    RasterRenderer.h
    RasterRenderer.cpp
    AudioSynthesizer.h
    AudioSynthesizer.cpp
    NetworkManager.h
    NetworkManager.cpp
)

add_executable(ApexVelocity ${PROJECT_SOURCES})

target_link_libraries(ApexVelocity PRIVATE
    apex_warnings
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Multimedia
    Qt6::Network
    Qt6::Sql
)

add_executable(capture_screenshots
    capture_screenshots.cpp
    GameData.h
    PlayerProfile.h
    PlayerProfile.cpp
    GameWindow.h
    GameWindow.cpp
    GameEngine.h
    GameEngine.cpp
    Track.h
    Track.cpp
    RasterAssets.h
    RasterAssets.cpp
    RasterRenderer.h
    RasterRenderer.cpp
    AudioSynthesizer.h
    AudioSynthesizer.cpp
    NetworkManager.h
    NetworkManager.cpp
)

target_link_libraries(capture_screenshots PRIVATE
    apex_warnings
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Multimedia
    Qt6::Network
    Qt6::Sql
)

add_executable(network_auth_test
    network_auth_test.cpp
    GameData.h
    PlayerProfile.h
    PlayerProfile.cpp
    NetworkManager.h
    NetworkManager.cpp
    GameEngine.h
    GameEngine.cpp
    Track.h
    Track.cpp
    RasterAssets.h
    RasterAssets.cpp
    AudioSynthesizer.h
    AudioSynthesizer.cpp
)

target_link_libraries(network_auth_test PRIVATE
    apex_warnings
    Qt6::Core
    Qt6::Gui
    Qt6::Network
    Qt6::Multimedia
    Qt6::Sql
)

add_executable(apex_relay_server
    apex_relay_server.cpp
)

target_link_libraries(apex_relay_server PRIVATE
    apex_warnings
    Qt6::Core
    Qt6::Network
    Qt6::Sql
)

# --- Tests (run with: ctest --test-dir build) ---
enable_testing()
add_test(NAME network_auth COMMAND network_auth_test)
set_tests_properties(network_auth PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
    TIMEOUT 60)
