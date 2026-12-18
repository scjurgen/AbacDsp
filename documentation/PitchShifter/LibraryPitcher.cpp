#include "LibraryPitcher.h"

#include "Spectral/PhaseVocoderPitcher.h"

struct LibraryPitcher::Impl
{
    explicit Impl(const float sampleRate)
        : pitcher(sampleRate)
    {
    }
    AbacDsp::PhaseVocoderPitcher pitcher;
};

LibraryPitcher::LibraryPitcher(const float sampleRate)
    : m_impl(std::make_unique<Impl>(sampleRate))
{
}

LibraryPitcher::~LibraryPitcher() = default;

void LibraryPitcher::setPitchRatio(const float ratio) noexcept
{
    m_impl->pitcher.setPitchRatio(ratio);
}

void LibraryPitcher::processBlock(const float* input, float* output, const std::size_t numSamples) noexcept
{
    m_impl->pitcher.processBlock(input, output, numSamples);
}
