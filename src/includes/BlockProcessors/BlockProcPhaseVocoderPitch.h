#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <span>
#include <utility>
#include <vector>

#include "BlockProcessorBase.h"
#include "Spectral/PhaseVocoderPitchShifter.h"

namespace AbacDsp::BlockProc
{

/**
 * @ingroup blockprocessors
 * @brief Realtime mono pitch shifter with a dry/wet mix, built on PhaseVocoderPitchShifter.
 *
 * The dry signal is delayed by the shifter's latency (the FFT size), so that it stays in step with the
 * shifted one. That delay also applies with the mix at zero.
 */
template <size_t BlockSize>
class PhaseVocoderPitch final : public BlockProcessorBase<BlockSize>
{
    using Shifter = PhaseVocoderPitchShifter<1>;

  public:
    static constexpr size_t kDefaultFftSize{Shifter::kDefaultFftSize};

    explicit PhaseVocoderPitch(const float /*sampleRate*/, const size_t fftSize = kDefaultFftSize)
        : m_shifter(fftSize)
        , m_dry(fftSize, 0.f)
    {
    }

    PhaseVocoderPitch(const PhaseVocoderPitch&) = delete;
    PhaseVocoderPitch& operator=(const PhaseVocoderPitch&) = delete;
    PhaseVocoderPitch(PhaseVocoderPitch&&) = delete;
    PhaseVocoderPitch& operator=(PhaseVocoderPitch&&) = delete;
    ~PhaseVocoderPitch() override = default;

    void setPitch(const float semitones) noexcept
    {
        m_shifter.setSemitones(0, semitones);
    }

    void setPitchMix(const float value) noexcept
    {
        m_mixPitch = value;
        m_mixPlain = 1.0f - value;
    }

    void process(std::array<float, BlockSize>& blk) noexcept override
    {
        std::array<float, BlockSize> wet{};
        m_shifter.processBlock(blk, {std::span<float>{wet}});

        for (size_t i = 0; i < BlockSize; ++i)
        {
            const float dry = std::exchange(m_dry[m_dryPosition], blk[i]);
            m_dryPosition = m_dryPosition + 1 == m_dry.size() ? 0 : m_dryPosition + 1;
            blk[i] = wet[i] * m_mixPitch + dry * m_mixPlain;
        }
    }

    void reset() noexcept override
    {
        m_shifter.reset();
        std::ranges::fill(m_dry, 0.f);
        m_dryPosition = 0;
    }

  private:
    Shifter m_shifter;
    std::vector<float> m_dry;
    size_t m_dryPosition{0};
    float m_mixPitch{0.5f};
    float m_mixPlain{0.5f};
};

}
