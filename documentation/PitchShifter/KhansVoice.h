#pragma once

#include "GainClass.h"
#include "PitchShifterClasses.h"

#include <array>
#include <cstddef>
#include <optional>

namespace khans
{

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
        : blockSize_(blockSize)
        , frames_(overlapFrames(quality, blockSize))
    {
        engine_.emplace(blockSize_, frames_);
    }

    /// Reallocates when the setup changes, do not call from the audio thread.
    void setQuality(const Quality quality, const std::size_t blockSize)
    {
        const std::size_t frames = overlapFrames(quality, blockSize);
        if (frames != frames_ || blockSize != blockSize_)
        {
            engine_.emplace(blockSize, frames);
            blockSize_ = blockSize;
            frames_ = frames;
        }
    }

    void setGaindB(const double voice1dB, const double voice2dB) noexcept
    {
        gain1_.setGaindB(voice1dB);
        gain2_.setGaindB(voice2dB);
    }

    /// Process one block of blockSize() samples.
    template <typename In, typename Out>
    void process(const In* in, Out* out1, Out* out2, const T semitones1, const T semitones2)
    {
        engine_->analysis.process(in);
        engine_->voice1.process(engine_->analysis, semitones1);
        engine_->voice2.process(engine_->analysis, semitones2);
        gain1_.process(engine_->voice1.output().data(), out1, blockSize_);
        gain2_.process(engine_->voice2.output().data(), out2, blockSize_);
    }

    [[nodiscard]] std::size_t blockSize() const noexcept { return blockSize_; }
    [[nodiscard]] std::size_t fftSize() const noexcept { return blockSize_ * frames_; }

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

    std::size_t blockSize_;
    std::size_t frames_;
    std::optional<Engine> engine_;
    GainClass gain1_;
    GainClass gain2_;
};

} // namespace khans
