cmake_minimum_required(VERSION 3.21)

set(CMAKE_CXX_STANDARD 20)

set(BIRDSYNTH_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../..")
set(BIRDSYNTH_LUA_DIR "${BIRDSYNTH_DIR}/../../3rdparty/lua")
set(BIRDSYNTH_SOL2_DIR "${BIRDSYNTH_DIR}/../../3rdparty/sol2")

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
        ".*/(BirdScript[A-Za-z]*|BirdLuaSpec|BirdTalk|BirdPlayer)_tests\\.cpp$"
)
list(
    FILTER BIRDSYNTH_ENGINE_TEST_SOURCES
    EXCLUDE
    REGEX
        ".*/(BirdScript[A-Za-z]*|BirdLuaSpec|BirdTalk|BirdPlayer)_tests\\.cpp$"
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

# Lua compiled as C++, as in the plugin: lua_error then unwinds like a C++ exception.
if(NOT TARGET birdsynth_lua)
    file(GLOB BIRDSYNTH_LUA_SOURCES "${BIRDSYNTH_LUA_DIR}/*.c")
    list(
        FILTER BIRDSYNTH_LUA_SOURCES
        EXCLUDE
        REGEX ".*/(lua|luac|onelua|ltests)\\.c$"
    )
    set_source_files_properties(
        ${BIRDSYNTH_LUA_SOURCES}
        PROPERTIES LANGUAGE CXX
    )
    add_library(birdsynth_lua STATIC ${BIRDSYNTH_LUA_SOURCES})
    target_include_directories(
        birdsynth_lua
        SYSTEM
        PUBLIC "${BIRDSYNTH_LUA_DIR}" "${BIRDSYNTH_SOL2_DIR}/include"
    )
    target_compile_definitions(birdsynth_lua PUBLIC SOL_USING_CXX_LUA=1)
    if(APPLE)
        target_compile_definitions(birdsynth_lua PUBLIC LUA_USE_MACOSX)
    elseif(UNIX)
        target_compile_definitions(birdsynth_lua PUBLIC LUA_USE_LINUX)
    elseif(WIN32)
        target_compile_definitions(birdsynth_lua PUBLIC LUA_USE_WINDOWS)
    endif()
    set_target_properties(
        birdsynth_lua
        PROPERTIES FOLDER "Examples/birdsynth/tests"
    )
endif()

if(BIRDSYNTH_SCRIPT_TEST_SOURCES)
    add_executable(BirdsynthScriptTests ${BIRDSYNTH_SCRIPT_TEST_SOURCES})
    target_include_directories(
        BirdsynthScriptTests
        PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/.."
    )
    target_compile_definitions(
        BirdsynthScriptTests
        PRIVATE BIRDSYNTH_BASE_SCRIPTS_DIR="${BIRDSYNTH_DIR}/base-scripts"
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
