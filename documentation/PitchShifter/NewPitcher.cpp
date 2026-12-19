#include "NewPitcher.h"

#include "Spectral/PhaseVocoderPitchShifter.h"

struct NewPitcher::Impl
{
    AbacDsp::PhaseVocoderPitchShifter<1> shifter;
};

NewPitcher::NewPitcher(const std::size_t fftSize, const std::size_t hop, const std::size_t hopPhase)
    : m_impl(new Impl{AbacDsp::PhaseVocoderPitchShifter<1>{fftSize, hop, hopPhase}})
{
}

NewPitcher::~NewPitcher() = default;

void NewPitcher::setSemitones(const float semitones) noexcept
{
    m_impl->shifter.setSemitones(0, semitones);
}

void NewPitcher::processBlock(const float* input, float* output, const std::size_t numSamples) noexcept
{
    m_impl->shifter.processBlock({input, numSamples}, {std::span<float>{output, numSamples}});
}
