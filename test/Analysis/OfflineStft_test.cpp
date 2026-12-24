#include <algorithm>
#include <cmath>
#include <gtest/gtest.h>
#include <numbers>
#include <vector>

#include "Analysis/OfflineStft.h"

namespace AbacDsp::Test
{
namespace
{
constexpr float sampleRate{48000.f};
constexpr size_t fftLength{1024};
constexpr float binHz{sampleRate / static_cast<float>(fftLength)};

std::vector<float> sine(const size_t length, const float hz, const float amplitude)
{
    std::vector<float> signal(length);
    for (size_t n = 0; n < length; ++n)
    {
        signal[n] = amplitude * std::sin(2.f * std::numbers::pi_v<float> * hz * static_cast<float>(n) / sampleRate);
    }
    return signal;
}

std::vector<float> columnOf(OfflineStft& stft, const size_t column)
{
    std::vector<float> levels(stft.bins());
    stft.computeColumn(column, levels);
    return levels;
}

float loudest(const std::vector<float>& levels)
{
    return *std::ranges::max_element(levels);
}

size_t loudestBin(const std::vector<float>& levels)
{
    return static_cast<size_t>(std::ranges::max_element(levels) - levels.begin());
}
} // namespace

TEST(OfflineStft, reportsItsGeometry)
{
    const std::vector<float> signal(4096, 0.f);
    const OfflineStft stft{signal, fftLength, 16};
    EXPECT_EQ(16u, stft.columns());
    EXPECT_EQ(fftLength / 2, stft.bins());
}

TEST(OfflineStft, aFullScaleSineOnABinReadsZeroDbInThatBin)
{
    const auto signal = sine(48000, 40.f * binHz, 1.f);
    OfflineStft stft{signal, fftLength, 10};
    const auto levels = columnOf(stft, 5);
    EXPECT_EQ(40u, loudestBin(levels));
    EXPECT_NEAR(0.f, levels[40], 0.05f);
    EXPECT_NEAR(-6.02f, levels[41], 0.1f);
}

TEST(OfflineStft, twentyDbLessSignalIsTwentyDbLess)
{
    const auto signal = sine(48000, 40.f * binHz, 0.1f);
    OfflineStft stft{signal, fftLength, 10};
    EXPECT_NEAR(-20.f, loudest(columnOf(stft, 5)), 0.05f);
}

TEST(OfflineStft, halfwayBetweenTwoBinsLosesTheHannScalloping)
{
    const auto signal = sine(48000, 40.5f * binHz, 1.f);
    OfflineStft stft{signal, fftLength, 10};
    EXPECT_NEAR(-1.42f, loudest(columnOf(stft, 5)), 0.05f);
}

TEST(OfflineStft, silenceAndAnEmptySignalReadTheSilenceLevel)
{
    const std::vector<float> silence(4096, 0.f);
    OfflineStft quiet{silence, fftLength, 4};
    EXPECT_FLOAT_EQ(OfflineStft::silenceDb, loudest(columnOf(quiet, 1)));
    OfflineStft empty{{}, fftLength, 4};
    EXPECT_FLOAT_EQ(OfflineStft::silenceDb, loudest(columnOf(empty, 3)));
}

TEST(OfflineStft, aClickShowsInTheColumnOfItsTimeOnly)
{
    constexpr size_t columns{64};
    std::vector<float> signal(64 * 4096, 0.f);
    signal[20 * 4096 + 2000] = 1.f;
    OfflineStft stft{signal, fftLength, columns};
    for (size_t column = 0; column < columns; ++column)
    {
        const float level = loudest(columnOf(stft, column));
        if (column == 20)
        {
            EXPECT_GT(level, -60.f);
        }
        else
        {
            EXPECT_FLOAT_EQ(OfflineStft::silenceDb, level) << column;
        }
    }
}

TEST(OfflineStft, aShortSignalRepeatsTheNearestFrameAcrossItsColumns)
{
    std::vector<float> signal(1024, 0.f);
    signal[0] = 1.f;
    constexpr size_t columns{512};
    OfflineStft stft{signal, fftLength, columns};
    const float atStart = loudest(columnOf(stft, 0));
    EXPECT_GT(atStart, -60.f);
    EXPECT_FLOAT_EQ(atStart, loudest(columnOf(stft, 1)));
    EXPECT_FLOAT_EQ(OfflineStft::silenceDb, loudest(columnOf(stft, columns - 1)));
}

TEST(OfflineStft, theOrderOfTheColumnsDoesNotChangeTheirValues)
{
    const auto signal = sine(48000, 1234.f, 0.5f);
    OfflineStft forward{signal, fftLength, 1000};
    OfflineStft backward{signal, fftLength, 1000};
    std::vector<std::vector<float>> ascending;
    for (size_t column = 0; column < 20; ++column)
    {
        ascending.push_back(columnOf(forward, column));
    }
    for (size_t column = 20; column-- > 0;)
    {
        EXPECT_EQ(ascending[column], columnOf(backward, column)) << column;
    }
}

TEST(OfflineStft, theLastColumnSeesTheEndOfTheSignal)
{
    std::vector<float> signal(100000, 0.f);
    signal.back() = 1.f;
    OfflineStft stft{signal, fftLength, 100};
    EXPECT_GT(loudest(columnOf(stft, 99)), -100.f);
}

} // namespace AbacDsp::Test
