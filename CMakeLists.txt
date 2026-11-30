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
# Generated moc/rcc files must be findable from sources in sub-folders.
set(CMAKE_INCLUDE_CURRENT_DIR ON)

# 6.4 is the oldest version verified to build (Ubuntu 24.04 distro Qt), see docs/baseline.md.
find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Widgets Multimedia Network Sql Test)

# Everything except main() is built once into a static library and shared by the game,
# the screenshot tool and the tests.
set(APEX_SRC ${CMAKE_CURRENT_SOURCE_DIR}/src)
# apex_sim: the simulation (engine, track, tuning, profile). No Qt GUI, Widgets or Multimedia: it builds and runs
# headless. The profile needs Qt Sql and Qt Network (SQLite and PBKDF2), so this is Core + Sql + Network.
add_library(apex_sim STATIC
    src/engine/GameTypes.h
    src/engine/GameData.h
    src/engine/FixedStepper.h
    src/engine/Tuning.h
    src/engine/FxRandom.h
    src/engine/InputFrame.h
    src/engine/GameData.cpp
    src/engine/GameEngine.h
    src/engine/GameEngine.cpp
    src/engine/Track.h
    src/engine/Track.cpp
    src/engine/RivalAI.h
    src/engine/RivalAI.cpp
    src/engine/RaceRules.cpp
    src/engine/Replay.cpp
    src/engine/ReplayStore.cpp
    src/engine/Achievements.cpp
    src/engine/Championship.cpp
    src/engine/Qualifying.cpp
    src/engine/TyreFuel.cpp
    src/profile/PlayerProfile.h
    src/profile/PlayerProfile.cpp
    src/net/ServerRoomClient.h
    src/net/ServerRoomClient.cpp
    src/net/ServerAccount.h
    src/net/ServerAccount.cpp
)
# data/*.json, embedded in the library as Qt resources (see src/engine/GameData.cpp).
qt_add_resources(apex_sim apex_data PREFIX "/data" BASE ${CMAKE_CURRENT_SOURCE_DIR}/data FILES
    data/cars.json data/engines.json data/economy.json data/tracks.json data/drivers.json data/achievements.json data/feel.json data/tyres.json
    data/keybindings.json)
target_include_directories(apex_sim PUBLIC ${APEX_SRC}/engine ${APEX_SRC}/profile ${APEX_SRC}/net)
target_link_libraries(apex_sim PUBLIC Qt6::Core Qt6::Sql Qt6::Network)
target_link_libraries(apex_sim PRIVATE apex_warnings)

# apex_ui: everything that draws, plays sound, opens windows or talks to other players.
add_library(apex_ui STATIC
    src/render/RasterAssets.h
    src/render/RasterAssets.cpp
    src/render/AssetsCockpit.cpp
    src/render/AssetsDials.cpp
    src/render/AssetsBackdrops.cpp
    src/render/AssetsScenery.cpp
    src/render/AssetsVehicles.cpp
    src/render/RasterRenderer.h
    src/render/RasterRenderer.cpp
    src/render/RoadRenderer.cpp
    src/render/SceneryRenderer.cpp
    src/render/CarRenderer.cpp
    src/render/CockpitRenderer.cpp
    src/render/HudRenderer.cpp
    src/render/PostFx.cpp
    src/ui/GameWindow.h
    src/ui/GameWindow.cpp
    src/ui/InputHandling.cpp
    src/ui/AccountOverlay.cpp
    src/ui/GarageTab.cpp
    src/ui/RankedOnline.h
    src/ui/RankedOnline.cpp
    src/ui/TuningScreen.cpp
    src/ui/MainMenu.cpp
    src/ui/TitleScreen.cpp
    src/ui/PauseMenu.cpp
    src/ui/ReplayViewer.h
    src/ui/ReplayViewer.cpp
    src/ui/QualifyingSession.h
    src/ui/QualifyingSession.cpp
    src/ui/Widgets.cpp
    src/ui/RaceSetupScreen.cpp
    src/ui/KeyBindings.h
    src/ui/KeyBindings.cpp
    src/ui/SettingsScreens.cpp
    src/ui/NetStatus.cpp
    src/ui/HomeMenu.cpp
    src/ui/Onboarding.cpp
    src/ui/ResultsScreen.cpp
    src/ui/Ceremony.cpp
    src/ui/Captions.cpp
    src/ui/Benchmark.cpp
    src/render/FrameProfiler.h
    src/net/SnapshotBuffer.h
    src/net/NetworkManager.h
    src/net/NetworkManager.cpp
    src/audio/AudioSynthesizer.h
    src/audio/AudioSynthesizer.cpp
)
target_include_directories(apex_ui PUBLIC ${APEX_SRC}/render ${APEX_SRC}/ui ${APEX_SRC}/net ${APEX_SRC}/audio)
target_link_libraries(apex_ui PUBLIC apex_sim Qt6::Gui Qt6::Widgets Qt6::Multimedia Qt6::Network)
target_link_libraries(apex_ui PRIVATE apex_warnings)

# Convenience alias used by the game, the tools and most tests.
add_library(apex_core INTERFACE)
target_link_libraries(apex_core INTERFACE apex_ui)

add_executable(ApexVelocity src/main.cpp)
target_link_libraries(ApexVelocity PRIVATE apex_core apex_warnings)

add_executable(capture_screenshots tools/capture_screenshots.cpp)
target_link_libraries(capture_screenshots PRIVATE apex_core apex_warnings)

# --- Tests (run with: ctest --test-dir build --output-on-failure) ---
enable_testing()
add_subdirectory(tests)
