#include <algorithm>
#include <array>
#include <cmath>
#include <gtest/gtest.h>
#include <numbers>
#include <vector>

#include "Analysis/HarmonicSpectrum.h"

namespace AbacDsp::Test
{
namespace
{
constexpr float sampleRate{48000.f};
constexpr size_t fftSize{4096};
using Analyser = HarmonicSpectrum<fftSize, 16, 3>;

struct Partial
{
    double hz{0.0};
    double amplitude{0.0};
};

/// Fills the whole window with the sum of the partials, in blocks of 16 as an audio callback would.
void feed(Analyser& analyser, const std::vector<Partial>& partials)
{
    std::array<float, 16> block{};
    for (size_t start = 0; start < fftSize; start += block.size())
    {
        for (size_t i = 0; i < block.size(); ++i)
        {
            const double t{static_cast<double>(start + i) / sampleRate};
            double sum{0.0};
            for (const auto& [hz, amplitude] : partials)
            {
                sum += amplitude * std::sin(2.0 * std::numbers::pi * hz * t + 0.3);
            }
            block[i] = static_cast<float>(sum);
        }
        analyser.push(block);
    }
}

size_t peakCount(const Analyser::Frame& frame)
{
    return static_cast<size_t>(
        std::ranges::count_if(frame.peaks, [](const HarmonicSpectrumPeak& peak) { return peak.amplitude > 0.f; }));
}
} // namespace

TEST(HarmonicSpectrumTest, SineBetweenBinsReadsItsAmplitude)
{
    Analyser analyser{sampleRate};
    const double hz{analyser.binHz() * 37.5};
    feed(analyser, {{hz, 0.5}});
    const auto frame{analyser.analyse(static_cast<float>(hz))};
    EXPECT_NEAR(frame.harmonics[0], 0.5f, 0.001f);
    for (size_t h = 1; h < frame.harmonics.size(); ++h)
    {
        EXPECT_LT(frame.harmonics[h], 0.005f) << "harmonic " << h + 1;
    }
    EXPECT_EQ(peakCount(frame), 0u);
}

TEST(HarmonicSpectrumTest, SawSeriesReadsOneOverH)
{
    Analyser analyser{sampleRate};
    constexpr double f0{220.0};
    std::vector<Partial> saw;
    for (int h = 1; h <= 30; ++h)
    {
        saw.push_back({f0 * h, 0.6 / h});
    }
    feed(analyser, saw);
    const auto frame{analyser.analyse(static_cast<float>(f0))};
    for (size_t h = 1; h <= frame.harmonics.size(); ++h)
    {
        EXPECT_NEAR(frame.harmonics[h - 1], 0.6f / static_cast<float>(h), 0.002f / static_cast<float>(h))
            << "harmonic " << h;
    }
    EXPECT_EQ(peakCount(frame), 0u) << "harmonics past the tracked count are still on the series";
}

TEST(HarmonicSpectrumTest, InharmonicPartialIsAPeak)
{
    Analyser analyser{sampleRate};
    constexpr double f0{300.0};
    feed(analyser, {{f0, 0.5}, {f0 * 2.0, 0.25}, {f0 * 2.47, 0.2}});
    const auto frame{analyser.analyse(static_cast<float>(f0))};
    ASSERT_EQ(peakCount(frame), 1u);
    EXPECT_NEAR(frame.peaks[0].ratio, 2.47f, 0.002f);
    EXPECT_NEAR(frame.peaks[0].amplitude, 0.2f, 0.005f);
    EXPECT_NEAR(frame.harmonics[1], 0.25f, 0.005f);
    EXPECT_LT(frame.harmonics[2], 0.01f);
}

TEST(HarmonicSpectrumTest, PeaksAreTheLoudestFirst)
{
    Analyser analyser{sampleRate};
    constexpr double f0{200.0};
    feed(analyser, {{f0, 0.4}, {f0 * 1.5, 0.05}, {f0 * 3.6, 0.2}, {f0 * 5.4, 0.1}, {f0 * 7.5, 0.15}});
    const auto frame{analyser.analyse(static_cast<float>(f0))};
    ASSERT_EQ(peakCount(frame), 3u);
    EXPECT_NEAR(frame.peaks[0].ratio, 3.6f, 0.01f);
    EXPECT_NEAR(frame.peaks[1].ratio, 7.5f, 0.01f);
    EXPECT_NEAR(frame.peaks[2].ratio, 5.4f, 0.01f);
}

TEST(HarmonicSpectrumTest, SubharmonicIsInharmonic)
{
    Analyser analyser{sampleRate};
    constexpr double f0{440.0};
    feed(analyser, {{f0, 0.3}, {f0 * 0.5, 0.3}});
    const auto frame{analyser.analyse(static_cast<float>(f0))};
    ASSERT_EQ(peakCount(frame), 1u);
    EXPECT_NEAR(frame.peaks[0].ratio, 0.5f, 0.002f);
}

TEST(HarmonicSpectrumTest, HarmonicsAboveTheLimitReadZero)
{
    Analyser analyser{sampleRate};
    constexpr double f0{2000.0};
    std::vector<Partial> partials;
    for (int h = 1; h <= 11; ++h)
    {
        partials.push_back({f0 * h, 0.05});
    }
    feed(analyser, partials);
    const auto frame{analyser.analyse(static_cast<float>(f0))};
    EXPECT_NEAR(frame.harmonics[10], 0.05f, 0.002f);
    for (size_t h = 12; h <= frame.harmonics.size(); ++h)
    {
        EXPECT_EQ(frame.harmonics[h - 1], 0.f) << "harmonic " << h;
    }
}

TEST(HarmonicSpectrumTest, QuietPartialsBelowTheFloorsAreNoPeaks)
{
    Analyser analyser{sampleRate};
    constexpr double f0{250.0};
    feed(analyser, {{f0, 0.8}, {f0 * 2.5, 0.8 * 0.005}});
    EXPECT_EQ(peakCount(analyser.analyse(static_cast<float>(f0))), 0u) << "under the relative floor";

    Analyser quiet{sampleRate};
    feed(quiet, {{f0, 0.004}, {f0 * 2.5, 0.00005}});
    EXPECT_EQ(peakCount(quiet.analyse(static_cast<float>(f0))), 0u) << "under the absolute floor";
}

TEST(HarmonicSpectrumTest, InvalidFundamentalGivesAnEmptyFrame)
{
    Analyser analyser{sampleRate};
    feed(analyser, {{440.0, 0.5}, {1234.0, 0.5}});
    for (const float f0 : {0.f, -10.f, std::nanf(""), 30000.f})
    {
        const auto frame{analyser.analyse(f0)};
        EXPECT_EQ(frame.harmonics[0], 0.f);
        EXPECT_EQ(peakCount(frame), 0u);
    }
}

TEST(HarmonicSpectrumTest, ResetForgetsTheSignal)
{
    Analyser analyser{sampleRate};
    feed(analyser, {{440.0, 0.5}});
    analyser.reset();
    const auto frame{analyser.analyse(440.f)};
    EXPECT_EQ(frame.harmonics[0], 0.f);
    EXPECT_EQ(peakCount(frame), 0u);
}

TEST(HarmonicSpectrumTest, IsFullOnceAWholeWindowWasPushedSinceTheReset)
{
    Analyser analyser{sampleRate};
    EXPECT_FALSE(analyser.isFull());
    std::array<float, fftSize - 1> almost{};
    analyser.push(almost);
    EXPECT_FALSE(analyser.isFull());
    analyser.push(std::array<float, 1>{});
    EXPECT_TRUE(analyser.isFull());
    analyser.push(almost);
    EXPECT_TRUE(analyser.isFull());
    analyser.reset();
    EXPECT_FALSE(analyser.isFull());
}

namespace
{
constexpr size_t decimation{4};
constexpr size_t decimatedFftSize{512};
constexpr float decimatedCutoff{0.4f * sampleRate / static_cast<float>(decimation)};
using Decimated = HarmonicSpectrum<decimatedFftSize, 16, 3>;

Decimated decimated()
{
    Decimated::Settings settings{};
    settings.decimation = decimation;
    return Decimated{sampleRate, settings};
}

/// Two whole decimated windows, so the lowpass has settled before the analysed one.
void feedDecimated(Decimated& analyser, const std::vector<Partial>& partials)
{
    std::array<float, 16> block{};
    for (size_t start = 0; start < 2 * decimatedFftSize * decimation; start += block.size())
    {
        for (size_t i = 0; i < block.size(); ++i)
        {
            const double t{static_cast<double>(start + i) / sampleRate};
            double sum{0.0};
            for (const auto& [hz, amplitude] : partials)
            {
                sum += amplitude * std::sin(2.0 * std::numbers::pi * hz * t + 0.3);
            }
            block[i] = static_cast<float>(sum);
        }
        analyser.push(block);
    }
}

std::vector<Partial> sawOf(const double f0)
{
    std::vector<Partial> saw;
    for (int h = 1; h * f0 < 0.45 * sampleRate; ++h)
    {
        saw.push_back({f0 * h, 0.6 / h});
    }
    return saw;
}
} // namespace

TEST(HarmonicSpectrumTest, DecimatedBinsAreThoseOfTheReducedRate)
{
    EXPECT_FLOAT_EQ(decimated().binHz(), sampleRate / static_cast<float>(decimation * decimatedFftSize));
}

TEST(HarmonicSpectrumTest, DecimatedSawReadsOneOverHWellBelowTheCutoffAndLessNearIt)
{
    Decimated analyser{decimated()};
    constexpr double f0{220.0};
    feedDecimated(analyser, sawOf(f0));
    const auto frame{analyser.analyse(static_cast<float>(f0))};
    for (size_t h = 1; h <= frame.harmonics.size(); ++h)
    {
        const double hz{f0 * static_cast<double>(h)};
        const double db{20.0 * std::log10(frame.harmonics[h - 1] / (0.6 / static_cast<double>(h)))};
        if (hz <= 0.5 * decimatedCutoff)
        {
            EXPECT_NEAR(db, 0.0, 0.1) << "harmonic " << h;
        }
        else
        {
            EXPECT_LT(db, 0.1) << "harmonic " << h;
            EXPECT_GT(db, -3.5) << "harmonic " << h;
        }
    }
    EXPECT_EQ(peakCount(frame), 0u);
}

TEST(HarmonicSpectrumTest, DecimatedHarmonicsAboveTheCutoffReadZero)
{
    Decimated analyser{decimated()};
    constexpr double f0{450.0};
    feedDecimated(analyser, sawOf(f0));
    const auto frame{analyser.analyse(static_cast<float>(f0))};
    EXPECT_GT(frame.harmonics[9], 0.f) << "4500 Hz";
    for (size_t h = 11; h <= frame.harmonics.size(); ++h)
    {
        EXPECT_EQ(frame.harmonics[h - 1], 0.f) << "harmonic " << h;
    }
}

TEST(HarmonicSpectrumTest, ATonePastTheDecimatedBandIsDampedExactlyAsTheLowpassPredicts)
{
    Decimated analyser{decimated()};
    constexpr double toneHz{10000.0};
    feedDecimated(analyser, {{toneHz, 0.5}});
    const auto frame{analyser.analyse(130.f)};
    float loudest{std::ranges::max(frame.harmonics)};
    for (const auto& peak : frame.peaks)
    {
        loudest = std::max(loudest, peak.amplitude);
    }
    const double warped{std::tan(std::numbers::pi * toneHz / sampleRate) /
                        std::tan(std::numbers::pi * decimatedCutoff / sampleRate)};
    const double butterworthDb{-10.0 * std::log10(1.0 + std::pow(warped, 8.0))};
    EXPECT_NEAR(20.0 * std::log10(loudest / 0.5), butterworthDb, 0.5);
}

TEST(HarmonicSpectrumTest, ADecimatedWindowIsFullAfterFftSizeTimesTheDecimationSamples)
{
    Decimated analyser{decimated()};
    std::vector<float> almost(decimatedFftSize * decimation - 1, 0.f);
    analyser.push(almost);
    EXPECT_FALSE(analyser.isFull());
    analyser.push(std::array<float, 1>{});
    EXPECT_TRUE(analyser.isFull());
}

TEST(HarmonicSpectrumTest, ResetAlsoClearsTheLowpass)
{
    Decimated analyser{decimated()};
    feedDecimated(analyser, {{440.0, 0.9}});
    analyser.reset();
    const std::vector<float> silence(decimatedFftSize * decimation, 0.f);
    analyser.push(silence);
    ASSERT_TRUE(analyser.isFull());
    const auto frame{analyser.analyse(440.f)};
    EXPECT_TRUE(std::ranges::all_of(frame.harmonics, [](const float v) { return v == 0.f; }));
}

TEST(HarmonicSpectrumTest, AnalyseUsesTheNewestWindow)
{
    Analyser analyser{sampleRate};
    feed(analyser, {{440.0, 0.5}});
    feed(analyser, {{440.0, 0.1}});
    EXPECT_NEAR(analyser.analyse(440.f).harmonics[0], 0.1f, 0.001f);
}

} // namespace AbacDsp::Test
