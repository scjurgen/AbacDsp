cmake_minimum_required(VERSION 3.15)

project(ApproximationsExplore)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(CMAKE_BUILD_TYPE STREQUAL "Release")
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -O3 -DNDEBUG")
endif()

include_directories(../../src/includes)

add_executable(ApproximationsExplore ApproximationsExplore.cpp)
