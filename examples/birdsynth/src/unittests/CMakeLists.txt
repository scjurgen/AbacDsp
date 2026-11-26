cmake_minimum_required(VERSION 3.21)

set(CMAKE_CXX_STANDARD 20)

file(
    GLOB BIRDSYNTH_ENGINE_TEST_SOURCES
    CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*_tests.cpp"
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
