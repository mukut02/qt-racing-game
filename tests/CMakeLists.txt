# apex_add_test(<name> SOURCES <files...>)
#   Builds a Qt Test executable linked against apex_core and registers it with CTest.
#   Each test runs headless with its own throw-away database, so a test can never touch a
#   real player's data (PlayerProfile::databaseFilePath() honours APEX_DB_PATH).
function(apex_add_test name)
    cmake_parse_arguments(ARG "" "" "SOURCES" ${ARGN})
    add_executable(${name} ${ARG_SOURCES})
    target_link_libraries(${name} PRIVATE apex_core Qt6::Test apex_warnings)
    add_test(NAME ${name} COMMAND ${name})
    set(_env "QT_QPA_PLATFORM=offscreen;APEX_DB_PATH=${CMAKE_CURRENT_BINARY_DIR}/${name}.db;APEX_PBKDF2_ITERATIONS=1000")
    if(APEX_SANITIZE)
        # Leak detection on, minus the known third-party libproxy leak (see lsan.supp).
        list(APPEND _env "ASAN_OPTIONS=detect_leaks=1" "LSAN_OPTIONS=suppressions=${CMAKE_CURRENT_SOURCE_DIR}/lsan.supp")
    endif()
    set_tests_properties(${name} PROPERTIES ENVIRONMENT "${_env}" TIMEOUT 60)
endfunction()

apex_add_test(tst_network_auth SOURCES tst_network_auth.cpp)
apex_add_test(tst_profile SOURCES tst_profile.cpp)
apex_add_test(tst_fixed_timestep SOURCES tst_fixed_timestep.cpp)
apex_add_test(tst_track SOURCES tst_track.cpp)
apex_add_test(tst_standings SOURCES tst_standings.cpp)
apex_add_test(tst_physics SOURCES tst_physics.cpp)

# Headless smoke test: runs the screenshot tool and checks its output.
apex_add_test(tst_screenshots SOURCES tst_screenshots.cpp)
target_compile_definitions(tst_screenshots PRIVATE CAPTURE_EXE_PATH="$<TARGET_FILE:capture_screenshots>")
add_dependencies(tst_screenshots capture_screenshots)
set_tests_properties(tst_screenshots PROPERTIES TIMEOUT 180)
apex_add_test(tst_determinism SOURCES tst_determinism.cpp)
apex_add_test(tst_audio_null SOURCES tst_audio_null.cpp)

# Links apex_sim only (no Gui): proves the simulation builds and runs headless.
add_executable(tst_sim_headless tst_sim_headless.cpp)
target_link_libraries(tst_sim_headless PRIVATE apex_sim Qt6::Test apex_warnings)
add_test(NAME tst_sim_headless COMMAND tst_sim_headless)
set_tests_properties(tst_sim_headless PROPERTIES
    ENVIRONMENT "APEX_DB_PATH=${CMAKE_CURRENT_BINARY_DIR}/tst_sim_headless.db;APEX_PBKDF2_ITERATIONS=1000" TIMEOUT 60)

add_executable(tst_gamedata tst_gamedata.cpp)
target_link_libraries(tst_gamedata PRIVATE apex_sim Qt6::Test apex_warnings)
add_test(NAME tst_gamedata COMMAND tst_gamedata)

add_executable(tst_snapshot_buffer tst_snapshot_buffer.cpp)
target_include_directories(tst_snapshot_buffer PRIVATE ${CMAKE_SOURCE_DIR}/src/net)
target_link_libraries(tst_snapshot_buffer PRIVATE Qt6::Core Qt6::Test apex_warnings)
add_test(NAME tst_snapshot_buffer COMMAND tst_snapshot_buffer)
add_executable(tst_collision tst_collision.cpp)
target_link_libraries(tst_collision PRIVATE apex_sim Qt6::Test apex_warnings)
add_test(NAME tst_collision COMMAND tst_collision)
set_tests_properties(tst_collision PROPERTIES ENVIRONMENT "APEX_DB_PATH=${CMAKE_CURRENT_BINARY_DIR}/tst_collision.db;APEX_PBKDF2_ITERATIONS=1000" TIMEOUT 60)
add_executable(tst_rival_ai tst_rival_ai.cpp)
target_link_libraries(tst_rival_ai PRIVATE apex_sim Qt6::Test apex_warnings)
add_test(NAME tst_rival_ai COMMAND tst_rival_ai)
set_tests_properties(tst_rival_ai PROPERTIES ENVIRONMENT "APEX_DB_PATH=${CMAKE_CURRENT_BINARY_DIR}/tst_rival_ai.db;APEX_PBKDF2_ITERATIONS=1000" TIMEOUT 120)
add_executable(tst_slipstream_drift tst_slipstream_drift.cpp)
target_link_libraries(tst_slipstream_drift PRIVATE apex_sim Qt6::Test apex_warnings)
add_test(NAME tst_slipstream_drift COMMAND tst_slipstream_drift)
set_tests_properties(tst_slipstream_drift PROPERTIES ENVIRONMENT "APEX_DB_PATH=${CMAKE_CURRENT_BINARY_DIR}/tst_slipstream_drift.db;APEX_PBKDF2_ITERATIONS=1000" TIMEOUT 60)
add_executable(tst_damage tst_damage.cpp)
target_link_libraries(tst_damage PRIVATE apex_sim Qt6::Test apex_warnings)
add_test(NAME tst_damage COMMAND tst_damage)
set_tests_properties(tst_damage PROPERTIES ENVIRONMENT "APEX_DB_PATH=${CMAKE_CURRENT_BINARY_DIR}/tst_damage.db;APEX_PBKDF2_ITERATIONS=1000" TIMEOUT 60)

# Writes/checks tests/golden/*.csv, the trace that web/js/physics.js is replayed against (plan E9).
add_executable(tst_physics_golden tst_physics_golden.cpp)
target_compile_definitions(tst_physics_golden PRIVATE GOLDEN_DIR="${CMAKE_CURRENT_SOURCE_DIR}/golden")
target_link_libraries(tst_physics_golden PRIVATE apex_sim Qt6::Test apex_warnings)
add_test(NAME tst_physics_golden COMMAND tst_physics_golden)
set_tests_properties(tst_physics_golden PROPERTIES ENVIRONMENT "APEX_DB_PATH=${CMAKE_CURRENT_BINARY_DIR}/tst_physics_golden.db;APEX_PBKDF2_ITERATIONS=1000" TIMEOUT 60)
add_executable(tst_penalties tst_penalties.cpp)
target_link_libraries(tst_penalties PRIVATE apex_sim Qt6::Test apex_warnings)
add_test(NAME tst_penalties COMMAND tst_penalties)
set_tests_properties(tst_penalties PROPERTIES ENVIRONMENT "APEX_DB_PATH=${CMAKE_CURRENT_BINARY_DIR}/tst_penalties.db;APEX_PBKDF2_ITERATIONS=1000" TIMEOUT 60)
