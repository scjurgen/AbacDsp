#include <gtest/gtest.h>
#include <vector>

#include "Analysis/WaveformOverview.h"

namespace AbacDsp::Test
{

TEST(WaveformOverview, columnsCoverTheSignalWithoutGapOrOverlap)
{
    EXPECT_EQ(0u, columnStart(0, 10, 3));
    EXPECT_EQ(3u, columnStart(1, 10, 3));
    EXPECT_EQ(6u, columnStart(2, 10, 3));
    EXPECT_EQ(10u, columnStart(3, 10, 3));
}

TEST(WaveformOverview, eachColumnHoldsTheExtremesOfItsSamples)
{
    const std::vector<float> signal{0.1f, -0.2f, 0.5f, 0.4f, -0.9f, -0.3f};
    const auto overview = waveformOverview(signal, 3);
    ASSERT_EQ(3u, overview.size());
    EXPECT_FLOAT_EQ(-0.2f, overview[0].min);
    EXPECT_FLOAT_EQ(0.1f, overview[0].max);
    EXPECT_FLOAT_EQ(0.4f, overview[1].min);
    EXPECT_FLOAT_EQ(0.5f, overview[1].max);
    EXPECT_FLOAT_EQ(-0.9f, overview[2].min);
    EXPECT_FLOAT_EQ(-0.3f, overview[2].max);
}

TEST(WaveformOverview, aSingleSampleSpikeSurvivesAnyColumnCount)
{
    std::vector<float> signal(10000, 0.f);
    signal[7321] = 1.f;
    for (const size_t columns : {1u, 7u, 100u, 4096u})
    {
        float highest{0.f};
        for (const auto& range : waveformOverview(signal, columns))
        {
            highest = std::max(highest, range.max);
        }
        EXPECT_FLOAT_EQ(1.f, highest) << columns;
    }
}

TEST(WaveformOverview, withMoreColumnsThanSamplesNeighboursRepeatASample)
{
    const std::vector<float> signal{-0.5f, 0.5f};
    const auto overview = waveformOverview(signal, 4);
    ASSERT_EQ(4u, overview.size());
    EXPECT_FLOAT_EQ(-0.5f, overview[0].max);
    EXPECT_FLOAT_EQ(-0.5f, overview[1].max);
    EXPECT_FLOAT_EQ(0.5f, overview[2].min);
    EXPECT_FLOAT_EQ(0.5f, overview[3].min);
}

TEST(WaveformOverview, anEmptySignalGivesSilentColumns)
{
    const auto overview = waveformOverview({}, 3);
    ASSERT_EQ(3u, overview.size());
    EXPECT_FLOAT_EQ(0.f, overview[2].min);
    EXPECT_FLOAT_EQ(0.f, overview[2].max);
}

} // namespace AbacDsp::Test
