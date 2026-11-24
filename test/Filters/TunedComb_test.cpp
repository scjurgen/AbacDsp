#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdio>
#include <numbers>
#include <tuple>
#include <vector>

#include "gtest/gtest.h"

#include "Filters/TunedComb.h"
#include "Numbers/Random.h"

namespace AbacDsp::Test
{

namespace
{
constexpr float kSampleRate{48000.f};
constexpr double kPi{std::numbers::pi};

TunedComb<> makeComb(const float hz, const float decaySeconds, const bool negative = false)
{
    TunedComb<> comb{kSampleRate};
    comb.setNegative(negative);
    comb.setFrequency(hz);
    comb.setDecay(decaySeconds);
    return comb;
}

double toDb(const double gain)
{
    return 20.0 * std::log10(gain);
}

/// Hann-windowed amplitude of one frequency in a signal (a single DFT bin, scaled to the sine's amplitude).
double toneAmplitude(const std::vector<float>& signal, const double hz)
{
    std::complex<double> sum{0.0, 0.0};
    double windowSum{0.0};
    const size_t n{signal.size()};
    for (size_t i = 0; i < n; ++i)
    {
        const double window{0.5 - 0.5 * std::cos(2.0 * kPi * static_cast<double>(i) / static_cast<double>(n))};
        const double phase{-2.0 * kPi * hz * static_cast<double>(i) / static_cast<double>(kSampleRate)};
        sum += window * static_cast<double>(signal[i]) * std::polar(1.0, phase);
        windowSum += window;
    }
    return 2.0 * std::abs(sum) / windowSum;
}

/// Steady-state gain for a sine of amplitude 0.01: 2 s to settle, then 1 s measured.
double measureSineGain(TunedComb<>& comb, const double hz)
{
    constexpr double amplitude{0.01};
    const auto settle{static_cast<size_t>(2.0 * kSampleRate)};
    const auto measure{static_cast<size_t>(kSampleRate)};
    std::vector<float> out;
    out.reserve(measure);
    for (size_t i = 0; i < settle + measure; ++i)
    {
        const double phase{2.0 * kPi * hz * static_cast<double>(i) / static_cast<double>(kSampleRate)};
        const float y{comb.step(static_cast<float>(amplitude * std::sin(phase)))};
        if (i >= settle)
        {
            out.push_back(y);
        }
    }
    return toneAmplitude(out, hz) / amplitude;
}

/// Frequency of the largest magnitude of the response within a semitone of hz (golden section search).
double responsePeak(const TunedComb<>& comb, const double hz)
{
    double low{hz * std::pow(2.0, -1.0 / 24.0)};
    double high{hz * std::pow(2.0, 1.0 / 24.0)};
    constexpr double ratio{0.6180339887498949};
    for (int i = 0; i < 200; ++i)
    {
        const double a{high - ratio * (high - low)};
        const double b{low + ratio * (high - low)};
        if (std::abs(comb.response(a)) > std::abs(comb.response(b)))
        {
            high = b;
        }
        else
        {
            low = a;
        }
    }
    return 0.5 * (low + high);
}

double cents(const double measured, const double expected)
{
    return 1200.0 * std::log2(measured / expected);
}

/// T60 of the fundamental from the drop between two 50 ms windows of the free decay after a sine at the pitch.
double measureT60(TunedComb<>& comb, const float hz, const float decay)
{
    const auto excite{static_cast<size_t>(kSampleRate)};
    for (size_t n = 0; n < excite; ++n)
    {
        const double phase{2.0 * kPi * hz * static_cast<double>(n) / static_cast<double>(kSampleRate)};
        std::ignore = comb.step(static_cast<float>(0.1 * std::sin(phase)));
    }
    const auto window{static_cast<size_t>(0.05f * kSampleRate)};
    const auto gap{static_cast<size_t>(0.25f * decay * kSampleRate)};
    std::vector<float> first;
    std::vector<float> second;
    for (size_t n = 0; n < window + gap; ++n)
    {
        const float y{comb.step(0.f)};
        if (n < window)
        {
            first.push_back(y);
        }
        if (n >= gap)
        {
            second.push_back(y);
        }
    }
    const double drop{toDb(toneAmplitude(first, hz)) - toDb(toneAmplitude(second, hz))};
    return 60.0 * static_cast<double>(gap) / static_cast<double>(kSampleRate) / drop;
}

constexpr std::array<float, 9> kPitches{32.7032f, 55.f, 110.f, 261.626f, 440.f, 1000.f, 2093.f, 3520.f, 4186.01f};
}

TEST(TunedCombTest, DecayZeroPassesTheInputUnchanged)
{
    for (const bool negative : {false, true})
    {
        TunedComb<> comb{makeComb(440.f, 0.f, negative)};
        Random random{7};
        for (size_t n = 0; n < 10000; ++n)
        {
            const float x{2.f * random.uniform() - 1.f};
            ASSERT_EQ(comb.step(x), x);
        }
    }
}

TEST(TunedCombTest, TheFundamentalLiesOnThePitch)
{
    double worst{0.0};
    for (const float hz : kPitches)
    {
        const TunedComb<> comb{makeComb(hz, 2.f)};
        const double error{cents(responsePeak(comb, hz), hz)};
        worst = std::max(worst, std::abs(error));
        EXPECT_LT(std::abs(error), 0.2) << hz << " Hz";
    }
    std::printf("[ tuning   ] fundamental against the pitch, 32.7 Hz to 4186 Hz: largest %.4f cent\n", worst);
}

TEST(TunedCombTest, InNegativeModeTheFundamentalLiesOnThePitch)
{
    double worst{0.0};
    for (const float hz : kPitches)
    {
        const TunedComb<> comb{makeComb(hz, 2.f, true)};
        const double error{cents(responsePeak(comb, hz), hz)};
        worst = std::max(worst, std::abs(error));
        EXPECT_LT(std::abs(error), 0.2) << hz << " Hz";
    }
    std::printf("[ tuning   ] negative mode, 32.7 Hz to 4186 Hz: largest %.4f cent\n", worst);
}

TEST(TunedCombTest, NegativeModeKeepsTheOddHarmonicsAndCancelsTheEvenOnes)
{
    for (const float hz : {110.f, 440.f})
    {
        const TunedComb<> positive{makeComb(hz, 1.f)};
        const TunedComb<> negative{makeComb(hz, 1.f, true)};
        const auto at = [](const TunedComb<>& comb, const double probe) { return std::abs(comb.response(probe)); };
        // the even harmonics fall into the dips, the odd ones stay peaks (lowered by the damping)
        EXPECT_LT(toDb(at(negative, 2.0 * hz)), toDb(at(negative, hz)) - 25.0) << hz << " Hz";
        EXPECT_LT(toDb(at(negative, 2.0 * hz)), toDb(at(negative, 3.0 * hz)) - 25.0) << hz << " Hz";
        EXPECT_LT(toDb(at(negative, 4.0 * hz)), toDb(at(negative, 3.0 * hz)) - 25.0) << hz << " Hz";
        // the positive comb has a peak on every harmonic and its dips between them
        EXPECT_LT(toDb(at(positive, 1.5 * hz)), toDb(at(positive, 2.0 * hz)) - 25.0) << hz << " Hz";
        std::printf("[ odd      ] %4.0f Hz negative: f %+.1f dB, 2f %+.1f dB, 3f %+.1f dB, 4f %+.1f dB\n", hz,
                    toDb(at(negative, hz)), toDb(at(negative, 2.0 * hz)), toDb(at(negative, 3.0 * hz)),
                    toDb(at(negative, 4.0 * hz)));
    }
}

TEST(TunedCombTest, TheAudioFollowsTheResponse)
{
    for (const bool negative : {false, true})
    {
        for (const float hz : {110.f, 1000.f, 3520.f})
        {
            for (const double probe : {hz * 1.0, hz * 1.5, hz * 2.0, hz * 3.0, hz * 0.37})
            {
                TunedComb<> comb{makeComb(hz, 0.3f, negative)};
                const double measured{measureSineGain(comb, probe)};
                const double expected{std::abs(comb.response(probe))};
                EXPECT_NEAR(toDb(measured), toDb(expected), 0.02)
                    << hz << " Hz comb, probe " << probe << ", negative " << negative;
            }
        }
    }
}

TEST(TunedCombTest, TheFundamentalDecaysInTheSetTime)
{
    for (const bool negative : {false, true})
    {
        for (const float hz : {110.f, 440.f, 1760.f})
        {
            for (const float decay : {0.5f, 2.f})
            {
                TunedComb<> comb{makeComb(hz, decay, negative)};
                const double t60{measureT60(comb, hz, decay)};
                // a decay beyond the longest one is capped there
                const auto expected{static_cast<double>(std::min(decay, comb.longestDecay()))};
                std::printf("[ decay    ] %6.0f Hz, negative %d, set %.1f s, expected %.3f s: measured T60 %.3f s\n",
                            hz, negative, decay, expected, t60);
                EXPECT_NEAR(t60 / expected, 1.0, 0.02) << hz << " Hz, " << decay << " s, negative " << negative;
            }
        }
    }
}

TEST(TunedCombTest, OutputGainLiesHalfwayBetweenPeakAndPowerNormalisation)
{
    TunedComb<> comb{makeComb(220.f, 0.f)};
    // the decay that gives a loop gain of 0.98 at this pitch: g |L| = 10^(-3 / (f T60))
    const auto pole{static_cast<double>(comb.dampingPole())};
    const double lowpass{
        std::abs((1.0 - pole) / (1.0 - pole * std::polar(1.0, -2.0 * kPi * 220.0 / static_cast<double>(kSampleRate))))};
    const double t60{-3.0 / (220.0 * std::log10(0.98 * lowpass))};
    comb.setDecay(static_cast<float>(t60));
    EXPECT_NEAR(comb.loopGain(), 0.98f, 1e-5f);
    const double peakDb{toDb(std::abs(comb.response(responsePeak(comb, 220.0))))};
    // white noise power gain: the mean of |H|² over the band
    double power{0.0};
    constexpr int bins{1 << 16};
    for (int k = 0; k < bins; ++k)
    {
        const double hz{(static_cast<double>(k) + 0.5) / bins * kSampleRate / 2.0};
        power += std::norm(comb.response(hz));
    }
    const double noiseDb{10.0 * std::log10(power / bins)};
    std::printf("[ gain     ] g 0.98: peak %+.2f dB, white noise %+.2f dB\n", peakDb, noiseDb);
    const float g{comb.loopGain()};
    EXPECT_FLOAT_EQ(comb.outputGain(), std::sqrt((1.f - g) * std::sqrt(1.f - g * g)));
    // the peak of the fundamental is s / (1 - g |L(f)|), +10 dB for a loop magnitude of exactly 0.98
    EXPECT_NEAR(peakDb, toDb(static_cast<double>(comb.outputGain()) / (1.0 - static_cast<double>(g) * lowpass)), 0.02);
    EXPECT_NEAR(peakDb, 10.0, 0.5);
    // between the peak-normalised undamped comb (10 log10((1 - g) / (1 + g)) = -19.95 dB) and the power-normalised
    // one (0 dB), lowered by the damping
    EXPECT_GT(noiseDb, -19.95);
    EXPECT_LT(noiseDb, -10.0);
}

TEST(TunedCombTest, TheDampingLosesTheSameAtEveryPitchAndCapsTheDecay)
{
    for (const float hz : {32.7032f, 110.f, 440.f, 1760.f, 4186.01f})
    {
        const TunedComb<> comb{makeComb(hz, 1e6f)};
        const double w{2.0 * kPi * hz / static_cast<double>(kSampleRate)};
        const auto p{static_cast<double>(comb.dampingPole())};
        const double magnitude{std::abs((1.0 - p) / (1.0 - p * std::polar(1.0, -w)))};
        if (p < static_cast<double>(TunedComb<>::kMaxDampingPole))
        {
            EXPECT_NEAR(magnitude, TunedComb<>::kFundamentalLoss, 1e-5) << hz << " Hz";
        }
        else
        {
            EXPECT_GT(magnitude, TunedComb<>::kFundamentalLoss) << hz << " Hz";
        }
        EXPECT_FLOAT_EQ(comb.loopGain(), TunedComb<>::kMaxLoopGain);
        std::printf("[ damping  ] %7.1f Hz: pole %.4f, longest decay %.2f s\n", hz, p,
                    static_cast<double>(comb.longestDecay()));
    }
    EXPECT_GT(makeComb(1150.f, 1.f).longestDecay(), 4.f);
    EXPECT_NEAR(makeComb(4186.01f, 1.f).longestDecay(), 1.1f, 0.05f);
}

TEST(TunedCombTest, NegativeModeHalvesTheLongestDecay)
{
    for (const float hz : {32.7032f, 440.f, 4186.01f})
    {
        const TunedComb<> positive{makeComb(hz, 1e6f)};
        const TunedComb<> negative{makeComb(hz, 1e6f, true)};
        EXPECT_FLOAT_EQ(negative.dampingPole(), positive.dampingPole()) << hz << " Hz";
        EXPECT_FLOAT_EQ(negative.loopGain(), TunedComb<>::kMaxLoopGain) << hz << " Hz";
        EXPECT_NEAR(negative.longestDecay() / positive.longestDecay(), 0.5f, 1e-5f) << hz << " Hz";
    }
}

TEST(TunedCombTest, FrequencyIsClampedAndExtremesStayFinite)
{
    for (const bool negative : {false, true})
    {
        const float periods{negative ? 0.5f : 1.f};
        TunedComb<> comb{makeComb(1.f, 1000.f, negative)};
        EXPECT_NEAR(comb.frequency(), periods * kSampleRate / 4093.f, 1e-3f);
        comb.setFrequency(30000.f);
        EXPECT_NEAR(comb.frequency(), periods * kSampleRate / 4.f, 1e-3f);
        EXPECT_LE(comb.loopGain(), TunedComb<>::kMaxLoopGain);
        Random random{3};
        float largest{0.f};
        for (const float hz : {11.f, 32.7f, 4186.f, 12000.f})
        {
            comb.setFrequency(hz);
            for (size_t n = 0; n < 5 * static_cast<size_t>(kSampleRate); ++n)
            {
                const float y{comb.step(2.f * random.uniform() - 1.f)};
                ASSERT_TRUE(std::isfinite(y));
                largest = std::max(largest, std::abs(y));
            }
        }
        std::printf("[ extremes ] negative %d, white noise of peak 1, longest decay: largest output %.2f\n", negative,
                    static_cast<double>(largest));
        EXPECT_LT(largest, 100.f);
    }
}

TEST(TunedCombTest, ResetSilencesTheRinging)
{
    for (const bool negative : {false, true})
    {
        TunedComb<> comb{makeComb(440.f, 3.f, negative)};
        std::ignore = comb.step(1.f);
        for (size_t n = 0; n < 1000; ++n)
        {
            std::ignore = comb.step(0.f);
        }
        comb.reset();
        for (size_t n = 0; n < 5000; ++n)
        {
            ASSERT_EQ(comb.step(0.f), 0.f);
        }
    }
}

}
