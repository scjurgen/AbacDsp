#pragma once

#include <atomic>
#include <cstddef>

// Counted by the operator new of BirdPlayer_tests.cpp, which shares its test binary with every includer.
inline std::atomic<bool> g_countAllocations{false};
inline std::atomic<size_t> g_allocations{0};
