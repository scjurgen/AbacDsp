// Pitch shifter verification with synthetic, band limited periodic signals (sine, saw, square).
// Metrics on a steady state segment of the output:
//  - pitch error in cents against the expected shifted fundamental
//  - harmonic SNR: power within +-3 bins of the expected harmonics vs. everything else
//  - level change in dB against the input

#include <array>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <gtest/gtest.h>
#include <new>
#include <numbers>
#include <numeric>
#include <random>

#include "PitchShifterMeasure.h"

using namespace PitchShifterMeasure;

namespace
{

std::atomic<std::size_t> allocations{0};

struct Case
{
    khans::Quality quality;
    Wave wave;
    double f0;
    double semitones;
    double minSnrDb; // 0: measurement only, the harmonics are closer than the FFT can resolve
};

class PitchShiftCase : public ::testing::TestWithParam<Case>
{
};

std::vector<float> noise(const std::size_t count)
{
    std::mt19937 generator{7};
    std::uniform_real_distribution<float> uniform{-0.5F, 0.5F};
    std::vector<float> out(count);
    std::ranges::generate(out, [&] { return uniform(generator); });
    return out;
}

/// The method written out bin by bin: phase and frequency of every bin, a synthesis phase per bin and a
/// std::polar for each.
template <typename T>
class BinByBinShifter
{
  public:
    BinByBinShifter(const std::size_t hop, const std::size_t frames)
        : m_hop(hop)
        , m_size(hop * frames)
        , m_bins(m_size / 2)
        , m_fft(static_cast<int>(m_size))
        , m_window(khans::hannWindow<T>(m_size))
        , m_history(m_size, T{0})
        , m_previous(m_bins, T{0})
        , m_synthesis(m_bins, T{0})
        , m_overlapAdd(m_size * 5, T{0})
        , m_hops(frames, hop)
        , m_output(hop, T{0})
    {
    }

    const std::vector<T>& process(const float* input, const T semitones)
    {
        constexpr T pi = std::numbers::pi_v<T>;
        const auto wrap = [](const T a) { return a - 2 * pi * std::round(a / (2 * pi)); };
        std::shift_left(m_history.begin(), m_history.end(), static_cast<std::ptrdiff_t>(m_hop));
        std::copy(input, input + m_hop, m_history.end() - static_cast<std::ptrdiff_t>(m_hop));
        auto time = m_fft.valueVector();
        auto spectrum = m_fft.spectrumVector();
        std::ranges::transform(m_history, m_window, time.begin(), std::multiplies<T>());
        m_fft.forward(time.data(), spectrum.data());

        std::vector<T> magnitude(m_bins, T{0});
        std::vector<T> phase(m_bins, T{0});
        std::vector<T> frequency(m_bins, T{0});
        const T binWidth = 2 * pi / static_cast<T>(m_size);
        for (std::size_t k = 1; k < m_bins; ++k)
        {
            magnitude[k] = std::abs(spectrum[k]);
            phase[k] = std::arg(spectrum[k]);
            const T centre = binWidth * static_cast<T>(k);
            const T hop = static_cast<T>(m_hop);
            frequency[k] = centre + wrap(phase[k] - m_previous[k] - centre * hop) / hop;
            m_previous[k] = phase[k];
        }

        const double exactHop = static_cast<double>(m_hop) * std::exp2(static_cast<double>(semitones) / 12.0);
        const double lead = m_fraction;
        m_fraction += exactHop;
        const auto newHop = static_cast<std::size_t>(std::lround(m_fraction));
        m_fraction -= static_cast<double>(newHop);
        const std::size_t distance = m_hops.back();
        m_hops.erase(m_hops.begin());
        m_hops.push_back(newHop);
        const std::size_t offset = std::accumulate(m_hops.begin(), m_hops.end() - 1, std::size_t{0});

        std::vector<std::size_t> peaks;
        for (std::size_t k = 1; k < m_bins; ++k)
        {
            if (magnitude[k] > magnitude[k - 1] && magnitude[k] >= (k + 1 < m_bins ? magnitude[k + 1] : T{0}))
            {
                peaks.push_back(k);
            }
        }
        const std::vector<T> before = m_synthesis;
        std::ranges::fill(spectrum, std::complex<T>{});
        std::size_t k = 1;
        for (std::size_t i = 0; i < peaks.size(); ++i)
        {
            const std::size_t peak = peaks[i];
            const std::size_t last = i + 1 < peaks.size() ? (peak + peaks[i + 1]) / 2 : m_bins - 1;
            const T peakPhase = before[peak] + static_cast<T>(distance) * frequency[peak];
            for (; k <= last; ++k)
            {
                m_synthesis[k] = wrap(peakPhase + phase[k] - phase[peak]);
                if (static_cast<double>(k) * exactHop < static_cast<double>(m_bins * m_hop))
                {
                    spectrum[k] = std::polar(magnitude[k], m_synthesis[k]);
                }
            }
        }
        m_fft.inverse(spectrum.data(), time.data());
        const T scale = static_cast<T>(8.0 * exactHop / (3.0 * static_cast<double>(m_size * m_size)));
        for (std::size_t n = 0; n < m_size; ++n)
        {
            m_overlapAdd[offset + n] += time[n] * m_window[n] * scale;
        }
        const T ratio = static_cast<T>(exactHop / static_cast<double>(m_hop));
        for (std::size_t n = 0; n < m_hop; ++n)
        {
            const T position = static_cast<T>(offset) + static_cast<T>(lead) + static_cast<T>(n) * ratio;
            const auto index = static_cast<std::size_t>(position);
            const T fraction = position - static_cast<T>(index);
            m_output[n] = m_overlapAdd[index] + (m_overlapAdd[index + 1] - m_overlapAdd[index]) * fraction;
        }
        std::shift_left(m_overlapAdd.begin(), m_overlapAdd.end(), static_cast<std::ptrdiff_t>(m_hops.front()));
        std::fill(m_overlapAdd.end() - static_cast<std::ptrdiff_t>(m_hops.front()), m_overlapAdd.end(), T{0});
        return m_output;
    }

  private:
    std::size_t m_hop;
    std::size_t m_size;
    std::size_t m_bins;
    pffft::Fft<T> m_fft;
    std::vector<T> m_window;
    std::vector<T> m_history;
    std::vector<T> m_previous;
    std::vector<T> m_synthesis;
    std::vector<T> m_overlapAdd;
    std::vector<std::size_t> m_hops;
    std::vector<T> m_output;
    double m_fraction{0.0};
};

/// Difference of PSSynthesis to BinByBinShifter in dB while the shift changes
template <typename T>
double againstBinByBin(const std::vector<float>& in, const std::size_t block, const std::size_t frames)
{
    khans::PSAnalysis<T> analysis(block, frames);
    khans::PSSynthesis<T> voice(block, frames);
    BinByBinShifter<T> reference(block, frames);
    const std::size_t blocks = in.size() / block;
    double difference = 0.0;
    double energy = 0.0;
    for (std::size_t b = 0; b < blocks; ++b)
    {
        const T semitones = 3 * b < blocks       ? T{-5}
                            : 3 * b < 2 * blocks ? T{7}
                                                 : T{-24} + static_cast<T>(b % 100) * static_cast<T>(0.48);
        analysis.process(in.data() + b * block);
        voice.process(analysis, semitones);
        const auto& expected = reference.process(in.data() + b * block, semitones);
        for (std::size_t n = 0; n < block; ++n)
        {
            difference += std::pow(static_cast<double>(voice.output()[n] - expected[n]), 2);
            energy += std::pow(static_cast<double>(expected[n]), 2);
        }
    }
    return 10.0 * std::log10(difference / energy + 1e-30);
}

std::vector<float> chord(const std::size_t count)
{
    std::vector<float> out(count, 0.0F);
    for (const double hz : {146.83, 220.0, 369.99})
    {
        const auto saw = makeSignal(Wave::Saw, hz, 8000.0, count);
        std::ranges::transform(out, saw, out.begin(), [](const float a, const float b) { return a + 0.5F * b; });
    }
    return out;
}

} // namespace

void* operator new(const std::size_t size)
{
    ++allocations;
    if (void* p = std::malloc(size == 0 ? 1 : size))
    {
        return p;
    }
    throw std::bad_alloc{};
}

void operator delete(void* p) noexcept
{
    std::free(p);
}

void operator delete(void* p, std::size_t) noexcept
{
    std::free(p);
}

TEST_P(PitchShiftCase, ShiftedFundamentalIsCleanAndAtUnityLevel)
{
    const Case c = GetParam();
    constexpr std::size_t block = 128;
    const auto in = makeSignal(c.wave, c.f0);
    const double inRms = inputRms(in);

    khans::KhansVoice<float> voice(block, c.quality);
    voice.setGaindB(0.0, 0.0);
    const auto out = run<float>(voice, in, static_cast<float>(c.semitones), 0.0F);

    const Measurement m = measure(out, c.f0 * std::exp2(c.semitones / 12.0), inRms);
    std::printf("%-5s %-6s f0=%6.1f shift=%+5.1f  pitch err %+6.2f cent  SNR %5.1f dB  level %+5.2f dB\n",
                name(c.quality), name(c.wave), c.f0, c.semitones, m.centsError, m.snrDb, m.levelDb);

    EXPECT_NEAR(m.levelDb, 0.0, c.minSnrDb > 0.0 ? 1.0 : 3.0);
    if (c.minSnrDb > 0.0)
    {
        EXPECT_NEAR(m.centsError, 0.0, 3.0);
        EXPECT_GT(m.snrDb, c.minSnrDb);
    }
}

static std::vector<Case> allCases()
{
    std::vector<Case> cases;
    for (auto q : {khans::Quality::Low, khans::Quality::Medium, khans::Quality::High})
    {
        for (auto w : {Wave::Sine, Wave::Saw, Wave::Square})
        {
            for (double s : {0.0, 7.0, -5.0, 12.0, -12.0})
            {
                // a saw at 110 Hz has a harmonic every 1.8 (low) to 3 (high) bins: only high resolves it
                const bool resolved = w != Wave::Saw || q == khans::Quality::High;
                cases.push_back({q, w, 110.0, s, resolved ? (w == Wave::Saw ? 25.0 : 35.0) : 0.0});
            }
        }
        // low E string, the hardest case for the frequency resolution
        cases.push_back({q, Wave::Saw, 82.41, 7.0, 0.0});
        cases.push_back({q, Wave::Saw, 82.41, -5.0, 0.0});
    }
    return cases;
}

INSTANTIATE_TEST_SUITE_P(Guitar, PitchShiftCase, ::testing::ValuesIn(allCases()));

TEST(PitchShift, BothVoicesAreIndependent)
{
    constexpr std::size_t block = 128;
    const auto in = makeSignal(Wave::Saw, 110.0);
    const double inRms = inputRms(in);
    khans::KhansVoice<float> voice(block, khans::Quality::High);
    voice.setGaindB(0.0, 0.0);
    std::vector<float> second;
    const auto first = run<float>(voice, in, 7.0F, -12.0F, &second);
    const auto m1 = measure(first, 110.0 * std::exp2(7.0 / 12.0), inRms);
    const auto m2 = measure(second, 110.0 * std::exp2(-12.0 / 12.0), inRms);
    EXPECT_NEAR(m1.centsError, 0.0, 3.0);
    EXPECT_NEAR(m2.centsError, 0.0, 3.0);
    EXPECT_GT(m1.snrDb, 25.0);
    EXPECT_GT(m2.snrDb, 25.0);
}

TEST(PitchShift, DoublePrecisionIsClean)
{
    constexpr std::size_t block = 128;
    const auto in = makeSignal(Wave::Saw, 110.0);
    const double inRms = inputRms(in);
    khans::KhansVoice<double> voice(block, khans::Quality::High);
    voice.setGaindB(0.0, 0.0);
    const auto out = run<double>(voice, in, 7.0, 0.0);
    const auto m = measure(out, 110.0 * std::exp2(7.0 / 12.0), inRms);
    EXPECT_GT(m.snrDb, 25.0);
}

TEST(PitchShift, OutputStaysFiniteAndBoundedForExtremeShifts)
{
    const auto in = makeSignal(Wave::Saw, 110.0, 8000.0, 48000);
    khans::KhansVoice<float> voice(64, khans::Quality::Low);
    voice.setGaindB(0.0, 0.0);
    for (float s : {-40.0F, -24.0F, 24.0F, 40.0F})
    {
        const auto out = run<float>(voice, in, s, s);
        for (float v : out)
        {
            ASSERT_TRUE(std::isfinite(v));
            ASSERT_LT(std::fabs(v), 4.0F);
        }
    }
}

TEST(PitchShift, InvalidFftSizeThrows)
{
    EXPECT_THROW(khans::PSAnalysis<float>(100, 2), std::invalid_argument);
}

TEST(PitchShift, QualityTableMatchesFftSizes)
{
    for (std::size_t block : {64U, 128U, 256U})
    {
        EXPECT_EQ(block * khans::overlapFrames(khans::Quality::Low, block), 768U);
        EXPECT_EQ(block * khans::overlapFrames(khans::Quality::Medium, block), 1024U);
        EXPECT_EQ(block * khans::overlapFrames(khans::Quality::High, block), 1280U);
    }
}

TEST(Gain, RampsLinearlyFromPreviousToTarget)
{
    khans::Gain gain;
    gain.setGaindB(0.0);
    const std::vector<float> in(5, 1.0F);
    std::vector<double> out(5);
    gain.process(in.data(), out.data(), in.size());
    EXPECT_DOUBLE_EQ(out.front(), 0.0);
    EXPECT_DOUBLE_EQ(out[2], 0.5);
    EXPECT_DOUBLE_EQ(out.back(), 1.0);
    gain.process(in.data(), out.data(), in.size());
    EXPECT_DOUBLE_EQ(out.front(), 1.0);
    EXPECT_DOUBLE_EQ(out.back(), 1.0);
}

TEST(Gain, SingleSampleBlockDoesNotDivideByZero)
{
    khans::Gain gain;
    gain.setGaindB(-6.0);
    const float in = 1.0F;
    float out = 0.0F;
    gain.process(&in, &out, 1);
    EXPECT_TRUE(std::isfinite(out));
}

TEST(PitchShift, ProcessDoesNotAllocate)
{
    for (const std::size_t block : {64U, 128U, 256U})
    {
        khans::KhansVoice<float> voice(block, khans::Quality::High);
        voice.setGaindB(0.0, 0.0);
        const auto in = noise(block * 200);
        std::vector<float> out1(block);
        std::vector<float> out2(block);
        const std::size_t before = allocations;
        for (std::size_t pos = 0; pos + block <= in.size(); pos += block)
        {
            voice.process(in.data() + pos, out1.data(), out2.data(), 7.0F, -5.0F);
        }
        EXPECT_EQ(allocations - before, 0U) << "block " << block;
    }
}

TEST(PitchShift, WhatWouldLandAboveNyquistDoesNotFoldBack)
{
    constexpr std::size_t block = 128;
    for (const auto quality : {khans::Quality::Low, khans::Quality::Medium, khans::Quality::High})
    {
        for (const auto [semitones, lowest] : {std::pair{12.0F, 13000.0}, std::pair{24.0F, 7000.0}})
        {
            for (const double hz : {lowest, lowest + 2000.0, 15000.0, 20000.0, 22000.0})
            {
                const auto in = makeSignal(Wave::Sine, hz, sampleRate / 2);
                khans::KhansVoice<float> voice(block, quality);
                voice.setGaindB(0.0, 0.0);
                const auto out = run<float>(voice, in, semitones, 0.0F);
                const double db = 20.0 * std::log10(rms(out, warmUpSamples, measureSize) / inputRms(in) + 1e-30);
                EXPECT_LT(db, -99.0) << name(quality) << ' ' << hz << " Hz shifted " << semitones;
            }
        }
    }
}

TEST(PitchShift, PitchIsExactForEveryShiftAndBlockSize)
{
    const auto in = makeSignal(Wave::Sine, 440.0);
    for (const std::size_t block : {64U, 128U, 256U})
    {
        double worst = 0.0;
        double worstShift = 0.0;
        for (int i = -137; i <= 137; ++i)
        {
            const double semitones = i == -137 ? -24.0 : i == 137 ? 24.0 : 0.175 * i;
            khans::KhansVoice<float> voice(block, khans::Quality::High);
            voice.setGaindB(0.0, 0.0);
            const auto out = run<float>(voice, in, static_cast<float>(semitones), 0.0F);
            const double cents = std::fabs(fittedCents(out, 440.0 * std::exp2(semitones / 12.0)));
            if (cents > worst)
            {
                worst = cents;
                worstShift = semitones;
            }
        }
        std::printf("block %3zu: worst pitch error %.3f cent at %+.3f semitones\n", block, worst, worstShift);
        EXPECT_LT(worst, 0.1) << "block " << block;
    }
}

TEST(PitchShift, SweepingTheShiftKeepsTheLevelAndDoesNotClick)
{
    constexpr std::size_t chunk = 512;
    constexpr double hz = 2000.0; // low frequencies hide a wrong phase advance
    const auto in = makeSignal(Wave::Sine, hz, 8000.0, 48000 * 4);
    for (const std::size_t block : {64U, 128U, 256U})
    {
        khans::KhansVoice<float> voice(block, khans::Quality::High);
        voice.setGaindB(0.0, 0.0);
        std::vector<float> out(in.size(), 0.0F);
        std::vector<float> scratch(block);
        for (std::size_t pos = 0, b = 0; pos + block <= in.size(); pos += block, ++b)
        {
            const double seconds = static_cast<double>(pos) / sampleRate;
            const auto semitones = static_cast<float>(12.0 * std::sin(twoPi * 2.0 * seconds));
            voice.process(in.data() + pos, out.data() + pos, scratch.data(), semitones, 0.0F);
        }
        double lowestDb = 100.0;
        double highestDb = -100.0;
        double step = 0.0;
        for (std::size_t pos = warmUpSamples; pos + chunk <= out.size() - block; pos += chunk)
        {
            const double db = 20.0 * std::log10(rms(out, pos, chunk) / (0.5 / std::sqrt(2.0)) + 1e-30);
            lowestDb = std::min(lowestDb, db);
            highestDb = std::max(highestDb, db);
            for (std::size_t n = pos; n < pos + chunk; ++n)
            {
                step = std::max(step, std::fabs(static_cast<double>(out[n + 1] - out[n])));
            }
        }
        // largest step of the input an octave up
        const double relativeStep = step / (0.5 * twoPi * 2.0 * hz / sampleRate);
        std::printf("block %3zu sweep: level %+.2f to %+.2f dB, step %.2f\n", block, lowestDb, highestDb, relativeStep);
        EXPECT_GT(lowestDb, -1.0) << "block " << block;
        EXPECT_LT(highestDb, 0.5) << "block " << block;
        EXPECT_LT(relativeStep, 1.2) << "block " << block;
    }
}

TEST(PitchShift, SameOutputAsTheMethodWrittenOutBinByBin)
{
    constexpr std::size_t count = 48000 * 3;
    const std::array signals{std::pair{"sine", makeSignal(Wave::Sine, 440.0, 8000.0, count)},
                             std::pair{"chord", chord(count)}, std::pair{"noise", noise(count)}};
    for (const std::size_t block : {64U, 128U, 256U})
    {
        for (const auto quality : {khans::Quality::Low, khans::Quality::High})
        {
            for (const auto& [label, in] : signals)
            {
                const std::size_t frames = khans::overlapFrames(quality, block);
                const double single = againstBinByBin<float>(in, block, frames);
                const double twice = againstBinByBin<double>(in, block, frames);
                std::printf("block %3zu %-4s %-5s against the reference: float %7.1f dB, double %7.1f dB\n", block,
                            name(quality), label, single, twice);
                EXPECT_LT(single, -65.0) << block << ' ' << label;
                EXPECT_LT(twice, -70.0) << block << ' ' << label;
            }
        }
    }
}
