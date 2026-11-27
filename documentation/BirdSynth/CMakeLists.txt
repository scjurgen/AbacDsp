cmake_minimum_required(VERSION 3.15)

project(BirdSynthExplore)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(CMAKE_BUILD_TYPE STREQUAL "Release")
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -O3 -DNDEBUG")
endif()

include_directories(../../src/includes)

add_executable(SyrinxCalibrate SyrinxCalibrate.cpp)
add_executable(ReverbCalibrate ReverbCalibrate.cpp)
target_include_directories(
    ReverbCalibrate
    PRIVATE ../../examples/birdsynth/src/impl
)
add_executable(SyrinxExplore SyrinxExplore.cpp)
target_include_directories(SyrinxExplore PRIVATE ../../3rdparty/AudioFile)
add_executable(TractExplore TractExplore.cpp)
target_include_directories(
    TractExplore
    PRIVATE ../../examples/birdsynth/src/impl
)
add_executable(SourcesExplore SourcesExplore.cpp)
target_include_directories(
    SourcesExplore
    PRIVATE ../../examples/birdsynth/src/impl
)
add_executable(EngineExplore EngineExplore.cpp)
target_include_directories(
    EngineExplore
    PRIVATE ../../examples/birdsynth/src/impl
)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()
