cmake_minimum_required(VERSION 3.15)

project(DelaysExplore)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(CMAKE_BUILD_TYPE STREQUAL "Release")
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -O3 -DNDEBUG")
endif()

include_directories(../../src/includes)
include_directories(../../3rdparty/AudioFile)
include_directories(${CMAKE_CURRENT_SOURCE_DIR})

add_executable(
    VariSpeedTapeDelayExplore
    VariSpeedTapeDelay/VariSpeedTapeDelayExplore.cpp
)
add_executable(WobbleDelayExplore WobbleDelay/WobbleDelayExplore.cpp)
add_executable(MultiTapDelayExplore MultiTapDelay/MultiTapDelayExplore.cpp)
add_executable(AnalogStereoDelayExplore AnalogStereoDelay/AnalogStereoDelayExplore.cpp)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

message(STATUS "Building for architecture: ${CMAKE_SYSTEM_PROCESSOR}")
message(STATUS "Build type: ${CMAKE_BUILD_TYPE}")
