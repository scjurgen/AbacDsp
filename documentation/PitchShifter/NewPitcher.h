#pragma once

// Wraps AbacDsp::PhaseVocoderPitchShifter in its own translation unit: it uses pffft.h, which cannot share a
// translation unit with pffft.hpp.

#include <cstddef>
#include <memory>

class NewPitcher
{
  public:
    NewPitcher(std::size_t fftSize, std::size_t hop, std::size_t hopPhase = 0);
    ~NewPitcher();
    NewPitcher(const NewPitcher&) = delete;
    NewPitcher& operator=(const NewPitcher&) = delete;

    void setSemitones(float semitones) noexcept;
    void processBlock(const float* input, float* output, std::size_t numSamples) noexcept;

  private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};
