cmake_minimum_required(VERSION 3.15)

project(PitchShifterExplore)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(CMAKE_BUILD_TYPE STREQUAL "Release")
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -O3 -DNDEBUG")
endif()

set(PFFFT_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../3rdparty/pffft)

# float and double transforms, NEON or SSE where the CPU has it
add_library(pitchshifter_pffft STATIC ${PFFFT_DIR}/pffft.c ${PFFFT_DIR}/pffft_double.c ${PFFFT_DIR}/pffft_common.c)
target_include_directories(pitchshifter_pffft SYSTEM PUBLIC ${PFFFT_DIR})
target_compile_definitions(pitchshifter_pffft PUBLIC PFFFT_ENABLE_FLOAT PFFFT_ENABLE_DOUBLE)
if(CMAKE_SYSTEM_PROCESSOR MATCHES "arm64|aarch64")
    target_compile_definitions(pitchshifter_pffft PUBLIC PFFFT_ENABLE_NEON)
elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64|i[3-6]86")
    target_compile_definitions(pitchshifter_pffft PUBLIC PFFFT_ENABLE_SSE)
endif()

include_directories(../../src/includes)
include_directories(../../3rdparty/AudioFile)

set(PITCHSHIFTER_WARNINGS -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion)

add_executable(PitchShifterExplore PitchShifterExplore.cpp)
target_link_libraries(PitchShifterExplore PRIVATE pitchshifter_pffft)
target_compile_options(PitchShifterExplore PRIVATE ${PITCHSHIFTER_WARNINGS})

add_executable(PhaseVocoderPitcherAnalysis PhaseVocoderPitcherAnalysis.cpp LibraryPitcher.cpp)
target_link_libraries(PhaseVocoderPitcherAnalysis PRIVATE pitchshifter_pffft)
target_compile_options(PhaseVocoderPitcherAnalysis PRIVATE ${PITCHSHIFTER_WARNINGS})

add_executable(PitchShifterCompare PitchShifterCompare.cpp LibraryPitcher.cpp NewPitcher.cpp)
target_link_libraries(PitchShifterCompare PRIVATE pitchshifter_pffft)
target_compile_options(PitchShifterCompare PRIVATE ${PITCHSHIFTER_WARNINGS})

add_executable(PitchShifterBench PitchShifterBench.cpp)
target_link_libraries(PitchShifterBench PRIVATE pitchshifter_pffft)
target_compile_options(PitchShifterBench PRIVATE ${PITCHSHIFTER_WARNINGS})

if(TARGET gtest_main)
    add_executable(PitchShifterTests PitchShifterTests.cpp)
    target_link_libraries(PitchShifterTests PRIVATE pitchshifter_pffft gtest_main)
    target_compile_options(PitchShifterTests PRIVATE ${PITCHSHIFTER_WARNINGS})
endif()

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()
