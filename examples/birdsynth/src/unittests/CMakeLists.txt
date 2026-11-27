cmake_minimum_required(VERSION 3.21)

set(CMAKE_CXX_STANDARD 20)

set(BIRDSYNTH_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../..")

file(
    GLOB BIRDSYNTH_ENGINE_TEST_SOURCES
    CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*_tests.cpp"
)
# The generator's placeholder test (a deliberate failure, needs the JUCE StubImpl).
list(
    FILTER BIRDSYNTH_ENGINE_TEST_SOURCES
    EXCLUDE
    REGEX ".*/StubImpl_tests\\.cpp$"
)
# Script tests need Lua and build in their own target.
set(BIRDSYNTH_SCRIPT_TEST_SOURCES ${BIRDSYNTH_ENGINE_TEST_SOURCES})
list(
    FILTER BIRDSYNTH_SCRIPT_TEST_SOURCES
    INCLUDE
    REGEX
        ".*/(BirdScript[A-Za-z]*|BirdLuaSpec|BirdTalk|BirdPlayer|BirdPresetBaseline|BirdsynthImpl)_tests\\.cpp$"
)
list(
    FILTER BIRDSYNTH_ENGINE_TEST_SOURCES
    EXCLUDE
    REGEX
        ".*/(BirdScript[A-Za-z]*|BirdLuaSpec|BirdTalk|BirdPlayer|BirdPresetBaseline|BirdsynthImpl)_tests\\.cpp$"
)

if(BIRDSYNTH_ENGINE_TEST_SOURCES)
    add_executable(BirdsynthEngineTests ${BIRDSYNTH_ENGINE_TEST_SOURCES})
    target_include_directories(
        BirdsynthEngineTests
        PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
    )
    target_link_libraries(BirdsynthEngineTests PRIVATE gmock gtest_main)
    add_test(NAME BirdsynthEngineTests COMMAND BirdsynthEngineTests)
    set_target_properties(
        BirdsynthEngineTests
        PROPERTIES FOLDER "Examples/birdsynth/tests"
    )
endif()

include("${BIRDSYNTH_DIR}/cmake/BirdsynthLua.cmake")

if(BIRDSYNTH_SCRIPT_TEST_SOURCES)
    add_executable(BirdsynthScriptTests ${BIRDSYNTH_SCRIPT_TEST_SOURCES})
    target_include_directories(
        BirdsynthScriptTests
        PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
    )
    target_compile_definitions(
        BirdsynthScriptTests
        PRIVATE
            BIRDSYNTH_BASE_SCRIPTS_DIR="${BIRDSYNTH_DIR}/base-scripts"
            BIRDSYNTH_BASELINE_FILE="${CMAKE_CURRENT_SOURCE_DIR}/baseline/presets.txt"
    )
    target_link_libraries(
        BirdsynthScriptTests
        PRIVATE birdsynth_lua gmock gtest_main
    )
    add_test(NAME BirdsynthScriptTests COMMAND BirdsynthScriptTests)
    set_target_properties(
        BirdsynthScriptTests
        PROPERTIES FOLDER "Examples/birdsynth/tests"
    )
endif()

add_executable(BirdRenderCli BirdRenderCli.cpp)
target_include_directories(
    BirdRenderCli
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
)
target_compile_definitions(
    BirdRenderCli
    PRIVATE BIRDSYNTH_BASE_SCRIPTS_DIR="${BIRDSYNTH_DIR}/base-scripts"
)
target_link_libraries(BirdRenderCli PRIVATE birdsynth_lua)
set_target_properties(
    BirdRenderCli
    PROPERTIES FOLDER "Examples/birdsynth/tests"
)
