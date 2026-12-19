#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdlib>
#include <memory>
#include <new>
#include <numbers>
#include <numeric>
#include <random>
#include <span>
#include <stdexcept>
#include <vector>

#include "gtest/gtest.h"

#include "Numbers/Interpolation.h"
#include "Spectral/PhaseVocoderPitchShifter.h"
#include "pffft.h"

namespace
{
thread_local bool tCountAllocations{false};
thread_local size_t tAllocations{0};
} // namespace

void* operator new(const std::size_t size)
{
    if (tCountAllocations)
    {
        ++tAllocations;
    }
    if (void* pointer = std::malloc(size == 0 ? 1 : size))
    {
        return pointer;
    }
    throw std::bad_alloc{};
}

void operator delete(void* pointer) noexcept
{
    std::free(pointer);
}

void operator delete(void* pointer, std::size_t) noexcept
{
    std::free(pointer);
}

namespace AbacDsp::Test
{

namespace
{

constexpr double sampleRate{48000.0};
constexpr double twoPi{2.0 * std::numbers::pi};
constexpr size_t hopSize{128};
constexpr size_t measureSize{16384};
constexpr size_t warmUp{24000};
constexpr size_t signalSize{warmUp + measureSize};

struct Config
{
    size_t fftSize;
    size_t hop;
};

[[nodiscard]] std::vector<float> sine(const double hz, const size_t count = signalSize)
{
    std::vector<float> out(count);
    for (size_t n = 0; n < count; ++n)
    {
        out[n] = static_cast<float>(0.5 * std::sin(twoPi * hz * static_cast<double>(n) / sampleRate));
    }
    return out;
}

[[nodiscard]] std::vector<float> noise(const size_t count)
{
    std::mt19937 generator{7};
    std::uniform_real_distribution<float> uniform{-0.5f, 0.5f};
    std::vector<float> out(count);
    std::ranges::generate(out, [&] { return uniform(generator); });
    return out;
}

[[nodiscard]] std::vector<float> chord(const size_t count)
{
    std::vector<float> out(count, 0.f);
    for (const double hz : {146.83, 220.0, 369.99, 1046.5})
    {
        std::ranges::transform(out, sine(hz, count), out.begin(),
                               [](const float a, const float b) { return a + 0.4f * b; });
    }
    return out;
}

[[nodiscard]] double rms(const std::span<const float> x)
{
    const double sum = std::transform_reduce(x.begin(), x.end(), 0.0, std::plus<>(), [](const float v)
                                             { return static_cast<double>(v) * static_cast<double>(v); });
    return std::sqrt(sum / static_cast<double>(x.size()));
}

/// Level of a - b against b in dB
[[nodiscard]] double differenceDb(const std::span<const float> a, const std::span<const float> b)
{
    std::vector<float> difference(a.size());
    std::ranges::transform(a, b, difference.begin(), std::minus<>());
    return 20.0 * std::log10(rms(difference) / rms(b) + 1e-30);
}

[[nodiscard]] std::vector<float> run(PhaseVocoderPitchShifter<1>& shifter, const std::vector<float>& in,
                                     const size_t chunk = 512)
{
    std::vector<float> out(in.size(), 0.f);
    for (size_t pos = 0; pos < in.size(); pos += chunk)
    {
        const size_t count = std::min(chunk, in.size() - pos);
        shifter.processBlock(std::span{in}.subspan(pos, count), {std::span{out}.subspan(pos, count)});
    }
    return out;
}

[[nodiscard]] std::vector<float> shifted(const Config config, const float semitones, const std::vector<float>& in)
{
    PhaseVocoderPitchShifter<1> shifter{config.fftSize, config.hop};
    shifter.setSemitones(0, semitones);
    return run(shifter, in);
}

/// Offset in cents of the strongest sinusoid near wantedHz in the last measureSize samples.
[[nodiscard]] double fittedCents(const std::vector<float>& y, const double wantedHz)
{
    std::vector<double> windowed(measureSize);
    for (size_t i = 0; i < measureSize; ++i)
    {
        const double w = 0.5 * (1.0 - std::cos(twoPi * static_cast<double>(i) / static_cast<double>(measureSize)));
        windowed[i] = static_cast<double>(y[y.size() - measureSize + i]) * w;
    }
    const auto amplitude = [&windowed, wantedHz](const double cents)
    {
        const std::complex<double> step = std::polar(1.0, -twoPi * wantedHz * std::exp2(cents / 1200.0) / sampleRate);
        std::complex<double> turn{1.0, 0.0};
        std::complex<double> sum{};
        for (const double x : windowed)
        {
            sum += x * turn;
            turn *= step;
        }
        return std::abs(sum);
    };
    // coarse scan first: the range spans several sidelobes, the golden section needs a single maximum
    double best = -30.0;
    for (double cents = -30.0; cents <= 30.0; cents += 0.5)
    {
        best = amplitude(cents) > amplitude(best) ? cents : best;
    }
    constexpr double golden = 0.61803398874989485;
    double low = best - 0.5;
    double high = best + 0.5;
    while (high - low > 0.001)
    {
        const double left = high - golden * (high - low);
        const double right = low + golden * (high - low);
        if (amplitude(left) < amplitude(right))
        {
            low = left;
        }
        else
        {
            high = right;
        }
    }
    return 0.5 * (low + high);
}

/// Strongest component away from wantedHz against the one at wantedHz, in dB, over the last measureSize samples.
[[nodiscard]] double spuriousDb(const std::vector<float>& y, const double wantedHz)
{
    const std::unique_ptr<PFFFT_Setup, void (*)(PFFFT_Setup*)> setup{
        pffft_new_setup(static_cast<int>(measureSize), PFFFT_REAL), &pffft_destroy_setup};
    const std::unique_ptr<float, void (*)(void*)> buffer{
        static_cast<float*>(pffft_aligned_malloc(2 * measureSize * sizeof(float))), &pffft_aligned_free};
    float* const time = buffer.get();
    float* const spectrum = buffer.get() + measureSize;
    for (size_t i = 0; i < measureSize; ++i)
    {
        const double w = 0.5 * (1.0 - std::cos(twoPi * static_cast<double>(i) / static_cast<double>(measureSize)));
        time[i] = static_cast<float>(w) * y[y.size() - measureSize + i];
    }
    pffft_transform_ordered(setup.get(), time, spectrum, nullptr, PFFFT_FORWARD);
    const auto wanted = static_cast<size_t>(std::lround(wantedHz * measureSize / sampleRate));
    double peak = 0.0;
    double other = 0.0;
    for (size_t k = 1; k < measureSize / 2; ++k)
    {
        const double power = std::norm(std::complex<double>{spectrum[2 * k], spectrum[2 * k + 1]});
        double& target = k + 20 > wanted && k < wanted + 20 ? peak : other;
        target = std::max(target, power);
    }
    return 10.0 * std::log10(other / peak + 1e-30);
}

/// The method written out bin by bin: phase and frequency of every bin, a synthesis phase per bin.
class BinByBinShifter
{
  public:
    BinByBinShifter(const size_t fftSize, const size_t hop)
        : m_hop(hop)
        , m_size(fftSize)
        , m_bins(fftSize / 2)
        , m_setup(pffft_new_setup(static_cast<int>(fftSize), PFFFT_REAL), &pffft_destroy_setup)
        , m_time(allocate(fftSize))
        , m_spectrum(allocate(fftSize))
        , m_work(allocate(fftSize))
        , m_window(fftSize)
        , m_history(fftSize, 0.f)
        , m_previous(m_bins, 0.f)
        , m_synthesis(m_bins, 0.f)
        , m_overlapAdd(fftSize * 5, 0.f)
        , m_hops(fftSize / hop, hop)
        , m_output(hop, 0.f)
    {
        const float step = static_cast<float>(twoPi) / static_cast<float>(m_size - 1);
        for (size_t n = 0; n < m_size; ++n)
        {
            m_window[n] = 0.5f * (1.f - std::cos(step * static_cast<float>(n)));
        }
    }

    const std::vector<float>& process(const std::span<const float> input, const float semitones)
    {
        analyse(input);
        const double exactHop = static_cast<double>(m_hop) * std::exp2(static_cast<double>(semitones) / 12.0);
        const double lead = m_fraction;
        m_fraction += exactHop;
        const auto newHop = static_cast<size_t>(std::lround(m_fraction));
        m_fraction -= static_cast<double>(newHop);
        const size_t distance = m_hops.back();
        m_hops.erase(m_hops.begin());
        m_hops.push_back(newHop);
        const size_t offset = std::accumulate(m_hops.begin(), m_hops.end() - 1, size_t{0});

        synthesise(static_cast<float>(distance), exactHop);
        add(offset, static_cast<float>(exactHop));
        read(static_cast<float>(offset) + static_cast<float>(lead),
             static_cast<float>(exactHop / static_cast<double>(m_hop)));
        std::shift_left(m_overlapAdd.begin(), m_overlapAdd.end(), static_cast<std::ptrdiff_t>(m_hops.front()));
        std::fill(m_overlapAdd.end() - static_cast<std::ptrdiff_t>(m_hops.front()), m_overlapAdd.end(), 0.f);
        return m_output;
    }

  private:
    using Buffer = std::unique_ptr<float, void (*)(void*)>;

    static Buffer allocate(const size_t count)
    {
        return {static_cast<float*>(pffft_aligned_malloc(count * sizeof(float))), &pffft_aligned_free};
    }

    static float wrap(const float phase)
    {
        constexpr auto turn = static_cast<float>(twoPi);
        return phase - turn * std::round(phase / turn);
    }

    void analyse(const std::span<const float> input)
    {
        std::shift_left(m_history.begin(), m_history.end(), static_cast<std::ptrdiff_t>(m_hop));
        std::ranges::copy(input, m_history.end() - static_cast<std::ptrdiff_t>(m_hop));
        std::transform(m_history.begin(), m_history.end(), m_window.begin(), m_time.get(), std::multiplies<>());
        pffft_transform_ordered(m_setup.get(), m_time.get(), m_spectrum.get(), m_work.get(), PFFFT_FORWARD);
        m_magnitude.assign(m_bins, 0.f);
        m_phase.assign(m_bins, 0.f);
        m_frequency.assign(m_bins, 0.f);
        const float binWidth = static_cast<float>(twoPi) / static_cast<float>(m_size);
        for (size_t k = 1; k < m_bins; ++k)
        {
            const std::complex<float> bin{m_spectrum.get()[2 * k], m_spectrum.get()[2 * k + 1]};
            m_magnitude[k] = std::abs(bin);
            m_phase[k] = std::arg(bin);
            const float centre = binWidth * static_cast<float>(k);
            const auto hop = static_cast<float>(m_hop);
            m_frequency[k] = centre + wrap(m_phase[k] - m_previous[k] - centre * hop) / hop;
            m_previous[k] = m_phase[k];
        }
    }

    void synthesise(const float distance, const double exactHop)
    {
        std::vector<size_t> peaks;
        for (size_t k = 1; k < m_bins; ++k)
        {
            const float right = k + 1 < m_bins ? m_magnitude[k + 1] : 0.f;
            if (m_magnitude[k] > m_magnitude[k - 1] && m_magnitude[k] >= right)
            {
                peaks.push_back(k);
            }
        }
        const std::vector<float> before = m_synthesis;
        std::fill_n(m_spectrum.get(), m_size, 0.f);
        size_t k = 1;
        for (size_t i = 0; i < peaks.size(); ++i)
        {
            const size_t peak = peaks[i];
            const size_t last = i + 1 < peaks.size() ? (peak + peaks[i + 1]) / 2 : m_bins - 1;
            const float peakPhase = before[peak] + distance * m_frequency[peak];
            for (; k <= last; ++k)
            {
                m_synthesis[k] = wrap(peakPhase + m_phase[k] - m_phase[peak]);
                if (static_cast<double>(k) * exactHop < static_cast<double>(m_bins * m_hop))
                {
                    const auto bin = std::polar(m_magnitude[k], m_synthesis[k]);
                    m_spectrum.get()[2 * k] = bin.real();
                    m_spectrum.get()[2 * k + 1] = bin.imag();
                }
            }
        }
        pffft_transform_ordered(m_setup.get(), m_spectrum.get(), m_time.get(), m_work.get(), PFFFT_BACKWARD);
    }

    void add(const size_t offset, const float exactHop)
    {
        const float scale = 8.f * exactHop / (3.f * static_cast<float>(m_size) * static_cast<float>(m_size));
        for (size_t n = 0; n < m_size; ++n)
        {
            m_overlapAdd[offset + n] += m_time.get()[n] * m_window[n] * scale;
        }
    }

    void read(const float start, const float ratio)
    {
        for (size_t n = 0; n < m_hop; ++n)
        {
            const float position = start + static_cast<float>(n) * ratio;
            const auto index = static_cast<size_t>(position);
            const float fraction = position - static_cast<float>(index);
            m_output[n] = Interpolation::lagrange43x(m_overlapAdd.data() + index - 1, fraction);
        }
    }

    size_t m_hop;
    size_t m_size;
    size_t m_bins;
    std::unique_ptr<PFFFT_Setup, void (*)(PFFFT_Setup*)> m_setup;
    Buffer m_time;
    Buffer m_spectrum;
    Buffer m_work;
    std::vector<float> m_window;
    std::vector<float> m_history;
    std::vector<float> m_previous;
    std::vector<float> m_synthesis;
    std::vector<float> m_overlapAdd;
    std::vector<size_t> m_hops;
    std::vector<float> m_output;
    std::vector<float> m_magnitude;
    std::vector<float> m_phase;
    std::vector<float> m_frequency;
    double m_fraction{0.0};
};

} // namespace

TEST(PhaseVocoderPitchShifter, InvalidSetupThrows)
{
    using Shifter = PhaseVocoderPitchShifter<1>;
    EXPECT_THROW((Shifter{1280, 0}), std::invalid_argument);
    EXPECT_THROW((Shifter{1280, 100}), std::invalid_argument);
    EXPECT_THROW((Shifter{896, 128}), std::invalid_argument);       // 7 frames
    EXPECT_THROW((Shifter{1408, 128}), std::invalid_argument);      // not a pffft size
    EXPECT_THROW((Shifter{1280, 128, 128}), std::invalid_argument); // phase past the hop
    EXPECT_NO_THROW((Shifter{1024, 128, 127}));
}

TEST(PhaseVocoderPitchShifter, ResamplingLeavesLittleMirrorTone)
{
    for (const auto [hz, limit] : {std::pair{2000.0, -62.0}, std::pair{4000.0, -60.0}, std::pair{6000.0, -48.0}})
    {
        const auto out = shifted({1280, hopSize}, 7.f, sine(hz));
        EXPECT_LT(spuriousDb(out, hz * std::exp2(7.0 / 12.0)), limit) << hz;
    }
}

TEST(PhaseVocoderPitchShifter, DefaultFftSizeIs1280)
{
    EXPECT_EQ(PhaseVocoderPitchShifter<1>{}.latency(), 1280u);
}

TEST(PhaseVocoderPitchShifter, LatencyIsTheFftSize)
{
    const auto in = chord(signalSize);
    for (const auto config : {Config{1280, 128}, Config{2048, 128}, Config{4096, 512}})
    {
        for (const size_t phase : {size_t{0}, config.hop / 2})
        {
            PhaseVocoderPitchShifter<1> shifter{config.fftSize, config.hop, phase};
            EXPECT_EQ(shifter.latency(), config.fftSize);
            const auto out = run(shifter, in);
            const size_t count = in.size() - warmUp;
            EXPECT_LT(differenceDb(std::span{out}.subspan(warmUp, count),
                                   std::span{in}.subspan(warmUp - config.fftSize, count)),
                      -40.0)
                << config.fftSize << " phase " << phase;
        }
    }
}

TEST(PhaseVocoderPitchShifter, PitchIsExactOverTheWholeRange)
{
    const auto in = sine(440.0);
    for (const auto config : {Config{1280, 128}, Config{2048, 128}, Config{4096, 512}})
    {
        double worst = 0.0;
        for (int i = -34; i <= 34; ++i)
        {
            const double semitones = i == -34 ? -24.0 : i == 34 ? 24.0 : 0.7 * i + 0.175;
            const auto out = shifted(config, static_cast<float>(semitones), in);
            worst = std::max(worst, std::abs(fittedCents(out, 440.0 * std::exp2(semitones / 12.0))));
        }
        EXPECT_LT(worst, 0.1) << config.fftSize;
    }
}

TEST(PhaseVocoderPitchShifter, ShiftIsClampedToTwoOctaves)
{
    const auto in = sine(440.0);
    EXPECT_EQ(shifted({1280, hopSize}, 40.f, in), shifted({1280, hopSize}, 24.f, in));
    EXPECT_EQ(shifted({1280, hopSize}, -40.f, in), shifted({1280, hopSize}, -24.f, in));
}

TEST(PhaseVocoderPitchShifter, WhatWouldLandAboveNyquistDoesNotFoldBack)
{
    for (const auto config : {Config{1280, 128}, Config{2048, 128}})
    {
        for (const auto [semitones, lowest] : {std::pair{12.f, 13000.0}, std::pair{24.f, 7000.0}})
        {
            for (const double hz : {lowest, lowest + 2000.0, 15000.0, 20000.0, 22000.0})
            {
                const auto in = sine(hz, 48000);
                const auto out = shifted(config, semitones, in);
                const double db = 20.0 * std::log10(rms(std::span{out}.subspan(warmUp)) / rms(in) + 1e-30);
                EXPECT_LT(db, -99.0) << config.fftSize << ' ' << hz << " Hz shifted " << semitones;
            }
        }
    }
}

TEST(PhaseVocoderPitchShifter, SweepingTheShiftKeepsTheLevelAndDoesNotClick)
{
    constexpr size_t chunk{512};
    constexpr double hz{2000.0}; // low frequencies hide a wrong phase advance
    const auto in = sine(hz, 48000 * 4);
    for (const size_t fftSize : {1280u, 2048u})
    {
        PhaseVocoderPitchShifter<1> shifter{fftSize, hopSize};
        std::vector<float> out(in.size(), 0.f);
        for (size_t pos = 0; pos + hopSize <= in.size(); pos += hopSize)
        {
            const double seconds = static_cast<double>(pos) / sampleRate;
            shifter.setSemitones(0, static_cast<float>(12.0 * std::sin(twoPi * 2.0 * seconds)));
            shifter.processBlock(std::span{in}.subspan(pos, hopSize), {std::span{out}.subspan(pos, hopSize)});
        }
        double lowestDb = 100.0;
        double highestDb = -100.0;
        double step = 0.0;
        for (size_t pos = warmUp; pos + chunk < out.size() - hopSize; pos += chunk)
        {
            const double db = 20.0 * std::log10(rms(std::span{out}.subspan(pos, chunk)) / rms(in) + 1e-30);
            lowestDb = std::min(lowestDb, db);
            highestDb = std::max(highestDb, db);
            for (size_t n = pos; n < pos + chunk; ++n)
            {
                step = std::max(step, std::abs(static_cast<double>(out[n + 1] - out[n])));
            }
        }
        EXPECT_GT(lowestDb, -1.0) << fftSize;
        EXPECT_LT(highestDb, 0.5) << fftSize;
        EXPECT_LT(step / (0.5 * twoPi * 2.0 * hz / sampleRate), 1.2) << fftSize; // the input an octave up
    }
}

TEST(PhaseVocoderPitchShifter, ProcessingDoesNotAllocate)
{
    PhaseVocoderPitchShifter<2> shifter{2048, hopSize};
    const auto in = noise(hopSize * 200);
    std::vector<float> first(in.size());
    std::vector<float> second(in.size());
    tAllocations = 0;
    tCountAllocations = true;
    shifter.setSemitones(0, 7.f);
    shifter.setSemitones(1, -5.f);
    shifter.processBlock(in, {std::span{first}, std::span{second}});
    shifter.reset();
    tCountAllocations = false;
    EXPECT_EQ(tAllocations, 0u);
}

TEST(PhaseVocoderPitchShifter, OutputDoesNotDependOnTheBlockSize)
{
    const auto in = chord(24000);
    PhaseVocoderPitchShifter<1> reference{1280, hopSize};
    reference.setSemitones(0, 3.3f);
    const auto expected = run(reference, in, in.size());
    for (const size_t chunk : {1u, 16u, 37u, 512u})
    {
        PhaseVocoderPitchShifter<1> shifter{1280, hopSize};
        shifter.setSemitones(0, 3.3f);
        EXPECT_EQ(run(shifter, in, chunk), expected) << chunk;
    }
}

TEST(PhaseVocoderPitchShifter, InputBufferCanBeAnOutput)
{
    const auto in = chord(24000);
    const auto expected = shifted({1280, hopSize}, 5.f, in);
    PhaseVocoderPitchShifter<1> shifter{1280, hopSize};
    shifter.setSemitones(0, 5.f);
    auto buffer = in;
    shifter.processBlock(buffer, {std::span{buffer}});
    EXPECT_EQ(buffer, expected);
}

TEST(PhaseVocoderPitchShifter, ResetRepeatsTheOutput)
{
    const auto in = chord(24000);
    PhaseVocoderPitchShifter<1> shifter{1280, hopSize, 40};
    shifter.setSemitones(0, -7.f);
    const auto first = run(shifter, in, 100);
    shifter.reset();
    EXPECT_EQ(run(shifter, in, 100), first);
}

TEST(PhaseVocoderPitchShifter, VoicesAreIndependent)
{
    const auto in = chord(24000);
    PhaseVocoderPitchShifter<2> shifter{1280, hopSize};
    shifter.setSemitones(0, 7.f);
    shifter.setSemitones(1, -12.f);
    std::vector<float> first(in.size());
    std::vector<float> second(in.size());
    shifter.processBlock(in, {std::span{first}, std::span{second}});
    EXPECT_EQ(first, shifted({1280, hopSize}, 7.f, in));
    EXPECT_EQ(second, shifted({1280, hopSize}, -12.f, in));
}

TEST(PhaseVocoderPitchShifter, SameOutputAsTheMethodWrittenOutBinByBin)
{
    constexpr size_t count{48000};
    for (const auto& in : {sine(440.0, count), chord(count), noise(count)})
    {
        for (const size_t fftSize : {1024u, 2048u})
        {
            PhaseVocoderPitchShifter<1> shifter{fftSize, hopSize};
            BinByBinShifter reference{fftSize, hopSize};
            std::vector<float> out(hopSize);
            std::vector<float> got;
            std::vector<float> expected;
            const size_t hops = count / hopSize;
            for (size_t b = 0; b < hops; ++b)
            {
                const float semitones = 3 * b < hops       ? -5.f
                                        : 3 * b < 2 * hops ? 7.f
                                                           : -24.f + static_cast<float>(b % 100) * 0.48f;
                const auto block = std::span{in}.subspan(b * hopSize, hopSize);
                shifter.setSemitones(0, semitones);
                shifter.processBlock(block, {std::span{out}});
                got.insert(got.end(), out.begin(), out.end());
                const auto& result = reference.process(block, semitones);
                expected.insert(expected.end(), result.begin(), result.end());
            }
            // the shifter emits a hop one hop after it was taken in
            const size_t length = got.size() - hopSize;
            EXPECT_LT(differenceDb(std::span{got}.subspan(hopSize), std::span{expected}.first(length)), -65.0)
                << fftSize;
        }
    }
}

} // namespace AbacDsp::Test
