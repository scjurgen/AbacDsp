#pragma once

#include <array>
#include <cstddef>
#include <optional>

#include "PitchShifter.h"

namespace khans
{

class Gain
{
  public:
    void setGaindB(const double gaindB) noexcept
    {
        m_target = std::pow(10.0, gaindB / 20.0);
    }

    template <typename In, typename Out>
    void process(const In* in, Out* out, const std::size_t count) noexcept
    {
        const double step = count > 1 ? (m_target - m_previous) / static_cast<double>(count - 1) : 0.0;
        std::transform(in, in + count, out,
                       [gain = m_previous, step](const In x) mutable
                       {
                           const double y = gain * static_cast<double>(x);
                           gain += step;
                           return static_cast<Out>(y);
                       });
        m_previous = m_target;
    }

  private:
    double m_target{0.0};
    double m_previous{0.0};
};

/// Number of overlapping frames per quality level. The FFT size is blockSize * frames:
/// 768, 1024 and 1280 for the block sizes 64, 128 and 256.
enum class Quality
{
    Low,
    Medium,
    High
};

[[nodiscard]] constexpr std::size_t overlapFrames(const Quality quality, const std::size_t blockSize) noexcept
{
    // columns: block size 64, 128, 256, any other
    constexpr std::array<std::array<std::size_t, 4>, 3> table{{{12, 6, 3, 2}, {16, 8, 4, 2}, {20, 10, 5, 3}}};
    const std::size_t column = blockSize == 64 ? 0 : blockSize == 128 ? 1 : blockSize == 256 ? 2 : 3;
    return table[static_cast<std::size_t>(quality)][column];
}

/// Two pitch shifted voices sharing one analysis.
template <typename T = float>
class KhansVoice
{
  public:
    explicit KhansVoice(const std::size_t blockSize, const Quality quality = Quality::Medium)
        : m_blockSize(blockSize)
        , m_frames(overlapFrames(quality, blockSize))
    {
        m_engine.emplace(m_blockSize, m_frames);
    }

    /// Reallocates when the setup changes, do not call from the audio thread.
    void setQuality(const Quality quality, const std::size_t blockSize)
    {
        const std::size_t frames = overlapFrames(quality, blockSize);
        if (frames != m_frames || blockSize != m_blockSize)
        {
            m_engine.emplace(blockSize, frames);
            m_blockSize = blockSize;
            m_frames = frames;
        }
    }

    void setGaindB(const double voice1dB, const double voice2dB) noexcept
    {
        m_gain1.setGaindB(voice1dB);
        m_gain2.setGaindB(voice2dB);
    }

    /// Process one block of blockSize() samples.
    template <typename In, typename Out>
    void process(const In* in, Out* out1, Out* out2, const T semitones1, const T semitones2)
    {
        m_engine->analysis.process(in);
        m_engine->voice1.process(m_engine->analysis, semitones1);
        m_engine->voice2.process(m_engine->analysis, semitones2);
        m_gain1.process(m_engine->voice1.output().data(), out1, m_blockSize);
        m_gain2.process(m_engine->voice2.output().data(), out2, m_blockSize);
    }

    [[nodiscard]] std::size_t blockSize() const noexcept
    {
        return m_blockSize;
    }
    [[nodiscard]] std::size_t fftSize() const noexcept
    {
        return m_blockSize * m_frames;
    }

  private:
    struct Engine
    {
        Engine(const std::size_t blockSize, const std::size_t frames)
            : analysis(blockSize, frames)
            , voice1(blockSize, frames)
            , voice2(blockSize, frames)
        {
        }
        PSAnalysis<T> analysis;
        PSSynthesis<T> voice1;
        PSSynthesis<T> voice2;
    };

    std::size_t m_blockSize;
    std::size_t m_frames;
    std::optional<Engine> m_engine;
    Gain m_gain1;
    Gain m_gain2;
};

} // namespace khans
