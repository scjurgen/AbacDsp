#pragma once

// Wraps AbacDsp::PhaseVocoderPitcher in its own translation unit: its global-namespace pffft.h use cannot share a
// translation unit with pffft.hpp, which declares the same C API inside pffft::detail.

#include <cstddef>
#include <memory>

class LibraryPitcher
{
  public:
    explicit LibraryPitcher(float sampleRate);
    ~LibraryPitcher();
    LibraryPitcher(const LibraryPitcher&) = delete;
    LibraryPitcher& operator=(const LibraryPitcher&) = delete;

    void setPitchRatio(float ratio) noexcept;
    void processBlock(const float* input, float* output, std::size_t numSamples) noexcept;

  private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};
