#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <gtest/gtest.h>
#include <limits>
#include <numbers>
#include <span>
#include <vector>

#include "Parameters/OctaveGlide.h"
#include "SamplerateConverter/UpDownSampler.h"

namespace AbacDsp::Test
{

namespace
{

constexpr size_t kMaxBlock{512};
constexpr size_t kFrame{16};
constexpr size_t kWarmup{4000};
constexpr float kToneCyclesPerSample{0.02f};
constexpr float kToneAmplitude{0.5f};
constexpr float kToneRms{kToneAmplitude * 0.70710678f};

class IdentityProcessor
{
  public:
    void processBlock(std::span<const float> source, std::span<float> target) noexcept
    {
        std::ranges::copy(source, target.begin());
    }
};

class GainProcessor
{
  public:
    explicit GainProcessor(const float gain)
        : m_gain(gain)
    {
    }

    void processBlock(std::span<const float> source, std::span<float> target) noexcept
    {
        std::ranges::transform(source, target.begin(), [this](const float in) { return in * m_gain; });
    }

  private:
    float m_gain;
};

class RecordingProcessor
{
  public:
    explicit RecordingProcessor(const size_t expectedSize)
        : m_expectedSize(expectedSize)
    {
    }

    void processBlock(std::span<const float> source, std::span<float> target) noexcept
    {
        ++calls;
        wrongSizeCalls += (source.size() != m_expectedSize || target.size() != m_expectedSize) ? 1 : 0;
        std::ranges::copy(source, target.begin());
    }

    size_t calls{0};
    size_t wrongSizeCalls{0};

  private:
    size_t m_expectedSize;
};

using Identity = UpDownSampler<IdentityProcessor, kFrame>;

[[nodiscard]] std::vector<float> makeSine(const size_t numSamples, const float cyclesPerSample = kToneCyclesPerSample)
{
    std::vector<float> signal(numSamples);
    for (size_t i = 0; i < numSamples; ++i)
    {
        signal[i] =
            kToneAmplitude * std::sin(2.f * std::numbers::pi_v<float> * cyclesPerSample * static_cast<float>(i));
    }
    return signal;
}

template <typename Sut>
[[nodiscard]] std::vector<float> runThrough(Sut& sut, const std::vector<float>& input, const size_t blockSize,
                                            const std::function<float(size_t)>& ratioAtSample)
{
    std::vector<float> output(input.size());
    for (size_t pos = 0; pos < input.size(); pos += blockSize)
    {
        const auto count = std::min(blockSize, input.size() - pos);
        sut.setRatio(ratioAtSample(pos), true);
        sut.processBlock(std::span<const float>{input}.subspan(pos, count),
                         std::span<float>{output}.subspan(pos, count));
    }
    return output;
}

template <typename Sut>
[[nodiscard]] std::vector<float> runThrough(Sut& sut, const std::vector<float>& input, const size_t blockSize,
                                            const float ratio)
{
    return runThrough(sut, input, blockSize, [ratio](size_t) { return ratio; });
}

struct Alignment
{
    int lag;
    float rms;
};

// Finds the integer lag at which b[i + lag] best matches a[i] over [from, from + length).
[[nodiscard]] Alignment alignSignals(const std::vector<float>& a, const std::vector<float>& b, const int maxLag,
                                     const size_t from, const size_t length)
{
    Alignment best{0, std::numeric_limits<float>::max()};
    for (int lag = -maxLag; lag <= maxLag; ++lag)
    {
        double sum{0.0};
        for (size_t i = from; i < from + length; ++i)
        {
            const auto diff = static_cast<double>(b[static_cast<size_t>(static_cast<int>(i) + lag)] - a[i]);
            sum += diff * diff;
        }
        const auto rms = static_cast<float>(std::sqrt(sum / static_cast<double>(length)));
        if (rms < best.rms)
        {
            best = {lag, rms};
        }
    }
    return best;
}

[[nodiscard]] float rmsOf(const std::vector<float>& signal, const size_t from, const size_t length)
{
    double sum{0.0};
    for (size_t i = from; i < from + length; ++i)
    {
        sum += static_cast<double>(signal[i]) * static_cast<double>(signal[i]);
    }
    return static_cast<float>(std::sqrt(sum / static_cast<double>(length)));
}

[[nodiscard]] float maxStep(const std::vector<float>& signal, const size_t from, const size_t to)
{
    float step{0.f};
    for (size_t i = std::max<size_t>(from, 1); i < to; ++i)
    {
        step = std::max(step, std::abs(signal[i] - signal[i - 1]));
    }
    return step;
}

// Worst 256-sample window of the second difference of the test tone from `from` on, against the
// steady tone: 1.0 is clean. Repeated samples raise it without a large sample-to-sample step.
[[nodiscard]] float broadbandRatio(const std::vector<float>& signal, const size_t from)
{
    constexpr size_t kWindow{256};
    const auto omega = 2.f * std::numbers::pi_v<float> * kToneCyclesPerSample;
    const auto steady = kToneAmplitude * omega * omega / std::numbers::sqrt2_v<float>;
    float worst{0.f};
    for (auto start = from; start + kWindow < signal.size(); start += kWindow / 2)
    {
        double sum{0.0};
        for (size_t i = start; i < start + kWindow; ++i)
        {
            const auto d2 = static_cast<double>(signal[i]) - 2.0 * signal[i - 1] + signal[i - 2];
            sum += d2 * d2;
        }
        worst = std::max(worst, static_cast<float>(std::sqrt(sum / static_cast<double>(kWindow))) / steady);
    }
    return worst;
}

// Renders the test tone at 16-sample blocks with the ratio going from `from` to `to` at
// `octavesPerSecond` (0 is a jump) once the first 1.5 s have passed.
[[nodiscard]] std::vector<float> renderRatioChange(Identity& sut, const float from, const float to,
                                                   const float octavesPerSecond)
{
    constexpr size_t kBlock{16};
    constexpr size_t kChangeAt{72000};
    const bool jump = octavesPerSecond <= 0.f;
    OctaveGlide glide(48000.f, from, jump ? 1.f : octavesPerSecond, jump ? 1.f : octavesPerSecond);
    bool changed{false};
    return runThrough(sut, makeSine(192000), kBlock,
                      [&](const size_t pos)
                      {
                          if (!changed && pos >= kChangeAt)
                          {
                              glide.setTarget(to, jump);
                              changed = true;
                          }
                          return glide.getValue(kBlock);
                      });
}

// Same as renderRatioChange(), but the sampler's own glide does the change (or a forced jump).
[[nodiscard]] std::vector<float> renderOwnGlide(Identity& sut, const float from, const float to, const bool force)
{
    constexpr size_t kBlock{16};
    constexpr size_t kChangeAt{72000};
    const auto input = makeSine(192000);
    std::vector<float> output(input.size());
    sut.setRatio(from, true);
    for (size_t pos = 0; pos < input.size(); pos += kBlock)
    {
        if (pos == kChangeAt)
        {
            sut.setRatio(to, force);
        }
        sut.processBlock(std::span<const float>{input}.subspan(pos, kBlock),
                         std::span<float>{output}.subspan(pos, kBlock));
    }
    return output;
}

void runSilent(Identity& sut, const size_t numSamples, const size_t blockSize)
{
    std::vector<float> buffer(blockSize, 0.f);
    for (size_t pos = 0; pos < numSamples; pos += blockSize)
    {
        std::ranges::fill(buffer, 0.f);
        sut.processBlock(buffer, buffer);
    }
}

// Host samples from the start of a Hann pulse, fed into silence, to the peak of the output.
[[nodiscard]] long pulseArrival(Identity& sut)
{
    constexpr size_t kPulseLength{512};
    constexpr size_t kBlock{16};
    std::vector<float> input(8192, 0.f);
    for (size_t i = 0; i < kPulseLength; ++i)
    {
        const auto phase = static_cast<float>(i) / static_cast<float>(kPulseLength);
        input[i] = 0.5f - 0.5f * std::cos(2.f * std::numbers::pi_v<float> * phase);
    }
    std::vector<float> output(input.size());
    for (size_t pos = 0; pos < input.size(); pos += kBlock)
    {
        sut.processBlock(std::span<const float>{input}.subspan(pos, kBlock),
                         std::span<float>{output}.subspan(pos, kBlock));
    }
    return std::distance(output.begin(), std::ranges::max_element(output));
}

[[nodiscard]] long freshPulseArrival(const float ratio)
{
    Identity sut(kMaxBlock);
    sut.setRatio(ratio, true);
    runSilent(sut, kWarmup, 16);
    return pulseArrival(sut);
}

// Re-blocker phase and the FIFO's dead-band may differ from a new instance by this much.
constexpr long kArrivalSlack{64};

[[nodiscard]] bool allFinite(const std::vector<float>& signal)
{
    return std::ranges::all_of(signal, [](const float v) { return std::isfinite(v); });
}

}

TEST(UpDownSamplerTest, RatioBoundsAreAccepted)
{
    Identity sut(kMaxBlock);
    sut.setRatio(Identity::kMaxRatio);
    EXPECT_FLOAT_EQ(sut.ratio(), Identity::kMaxRatio);
    sut.setRatio(Identity::kMinRatio);
    EXPECT_FLOAT_EQ(sut.ratio(), Identity::kMinRatio);
}

TEST(UpDownSamplerTest, ForwardsConstructorArgumentsToProcessor)
{
    UpDownSampler<GainProcessor, kFrame> sut(kMaxBlock, 2.f);
    const std::vector<float> dc(8000, 0.25f);
    const auto output = runThrough(sut, dc, 64, 1.f);
    EXPECT_NEAR(output.back(), 0.5f, 0.01f);
}

TEST(UpDownSamplerTest, RatioOneReproducesInputDelayed)
{
    Identity sut(kMaxBlock);
    const auto input = makeSine(20000);
    const auto output = runThrough(sut, input, 64, 1.f);

    const auto alignment = alignSignals(input, output, 600, 2000, 10000);
    EXPECT_GT(alignment.lag, 0);
    EXPECT_LT(alignment.rms, 0.002f) << "lag " << alignment.lag;
}

TEST(UpDownSamplerTest, LatencyDoesNotDependOnBlockSize)
{
    constexpr size_t kImpulseAt{3000};
    for (const float ratio : {0.5f, 1.f, 2.f})
    {
        std::vector<int> latencies;
        for (const size_t blockSize : {size_t{1}, size_t{16}, size_t{64}, size_t{256}, size_t{512}})
        {
            Identity sut(kMaxBlock);
            std::vector<float> input(12000, 0.f);
            input[kImpulseAt] = 1.f;
            const auto output = runThrough(sut, input, blockSize, ratio);
            const auto peak = std::ranges::max_element(output, [](const float a, const float b)
                                                       { return std::abs(a) < std::abs(b); });
            latencies.push_back(static_cast<int>(peak - output.begin()) - static_cast<int>(kImpulseAt));
        }
        const auto [lowest, highest] = std::ranges::minmax(latencies);
        EXPECT_LE(highest - lowest, 1) << "ratio " << ratio;
        EXPECT_LT(highest, 200) << "ratio " << ratio;
    }
}

TEST(UpDownSamplerTest, ResetRestoresTheFreshBehaviour)
{
    const auto input = makeSine(6000);
    Identity fresh(kMaxBlock);
    const auto expected = runThrough(fresh, input, 64, 2.f);

    Identity sut(kMaxBlock);
    static_cast<void>(runThrough(sut, makeSine(3000, 0.05f), 100, 0.5f));
    sut.reset();
    EXPECT_EQ(runThrough(sut, input, 64, 2.f), expected);
}

TEST(UpDownSamplerTest, SourceMayAliasTarget)
{
    Identity separate(kMaxBlock);
    Identity inPlace(kMaxBlock);
    const auto input = makeSine(6000);
    const auto expected = runThrough(separate, input, 100, 2.f);

    auto buffer = input;
    inPlace.setRatio(2.f, true);
    for (size_t pos = 0; pos < buffer.size(); pos += 100)
    {
        const auto count = std::min<size_t>(100, buffer.size() - pos);
        inPlace.processBlock(std::span<const float>{buffer}.subspan(pos, count),
                             std::span<float>{buffer}.subspan(pos, count));
    }
    EXPECT_EQ(buffer, expected);
}

TEST(UpDownSamplerTest, ProcessorSeesExactlyFixedFrameSizeBlocks)
{
    UpDownSampler<RecordingProcessor, kFrame> sut(kMaxBlock, kFrame);
    static_cast<void>(runThrough(sut, makeSine(8000), 100, 2.f));
    EXPECT_GT(sut.processor().calls, 0u);
    EXPECT_EQ(sut.processor().wrongSizeCalls, 0u);
}

TEST(UpDownSamplerTest, FixedFrameSizeOneCallsProcessorPerSample)
{
    UpDownSampler<RecordingProcessor, 1> sut(kMaxBlock, 1);
    const auto output = runThrough(sut, std::vector<float>(8000, 1.f), 100, 2.f);
    EXPECT_GT(sut.processor().calls, 8000u);
    EXPECT_EQ(sut.processor().wrongSizeCalls, 0u);
    EXPECT_NEAR(output.back(), 1.f, 0.01f);
}

class UpDownSamplerRatioTest : public ::testing::TestWithParam<float>
{
};

TEST_P(UpDownSamplerRatioTest, DcPreservedWithoutUnderruns)
{
    Identity sut(kMaxBlock);
    const auto output = runThrough(sut, std::vector<float>(20000, 1.f), 64, GetParam());

    EXPECT_TRUE(allFinite(output));
    for (size_t i = kWarmup; i < output.size(); ++i)
    {
        ASSERT_NEAR(output[i], 1.f, 0.01f) << "at index " << i;
    }
    EXPECT_EQ(sut.underruns(), 0u);
}

TEST_P(UpDownSamplerRatioTest, ToneSurvivesAtItsOwnLevel)
{
    Identity sut(kMaxBlock);
    const auto output = runThrough(sut, makeSine(30000), 64, GetParam());
    EXPECT_NEAR(rmsOf(output, 10000, 16000), kToneRms, kToneRms * 0.02f);
}

TEST_P(UpDownSamplerRatioTest, OutputDoesNotDependOnBlockSize)
{
    Identity reference(kMaxBlock);
    const auto input = makeSine(24000);
    const auto expected = runThrough(reference, input, 64, GetParam());

    for (const size_t blockSize : {size_t{1}, size_t{7}, size_t{100}, size_t{1500}})
    {
        Identity sut(kMaxBlock);
        const auto output = runThrough(sut, input, blockSize, GetParam());
        const auto alignment = alignSignals(expected, output, 700, 6000, 12000);
        EXPECT_LT(alignment.rms, 1e-4f) << "blockSize " << blockSize << " lag " << alignment.lag;
    }
}

INSTANTIATE_TEST_SUITE_P(Ratios, UpDownSamplerRatioTest, ::testing::Values(0.0625f, 0.25f, 0.5f, 1.f, 2.f, 4.f, 16.f));

TEST(UpDownSamplerTest, AbruptRatioJumpsStayBounded)
{
    Identity sut(kMaxBlock);
    constexpr size_t kSegment{12000};
    constexpr size_t kBurstWindow{1500};
    const auto input = makeSine(3 * kSegment);
    const auto output = runThrough(sut, input, 64, [](const size_t pos) { return pos / kSegment == 1 ? 2.f : 0.5f; });

    EXPECT_TRUE(allFinite(output));
    EXPECT_LT(*std::ranges::max_element(output), kToneAmplitude * 1.5f);
    EXPECT_GT(*std::ranges::min_element(output), -kToneAmplitude * 1.5f);
    EXPECT_LT(maxStep(output, kWarmup, output.size()), kToneAmplitude);

    const auto steadyStep = kToneAmplitude * 2.f * std::numbers::pi_v<float> * kToneCyclesPerSample;
    EXPECT_LT(maxStep(output, kWarmup, kSegment), steadyStep * 1.1f);
    EXPECT_LT(maxStep(output, kSegment + kBurstWindow, 2 * kSegment), steadyStep * 1.1f);
    EXPECT_LT(maxStep(output, 2 * kSegment + kBurstWindow, output.size()), steadyStep * 1.1f);
    for (size_t segment = 0; segment < 3; ++segment)
    {
        EXPECT_NEAR(rmsOf(output, (segment + 1) * kSegment - 4000, 4000), kToneRms, kToneRms * 0.03f)
            << "segment " << segment;
    }
}

TEST(UpDownSamplerTest, DownwardGlidesDoNotUnderrunAtSixteenSampleBlocks)
{
    for (const float octavesPerSecond : {1.5f, 6.f, 24.f})
    {
        Identity sut(kMaxBlock);
        const auto output = renderRatioChange(sut, 1.f, 0.25f, octavesPerSecond);

        EXPECT_EQ(sut.underruns(), 0u) << "octaves per second " << octavesPerSecond;
        EXPECT_LT(broadbandRatio(output, 68000), 1.05f) << "octaves per second " << octavesPerSecond;
    }
}

TEST(UpDownSamplerTest, SetRatioGlidesUnlessForced)
{
    Identity sut(kMaxBlock);
    const std::vector<float> silence(16, 0.f);
    std::vector<float> discard(16);
    const auto advance = [&](const size_t numSamples)
    {
        for (size_t done = 0; done < numSamples; done += silence.size())
        {
            sut.processBlock(silence, discard);
        }
    };

    sut.setRatio(0.5f);
    EXPECT_FLOAT_EQ(sut.ratio(), 0.5f);
    advance(8000);
    // Linear in the ratio over the time the octave distance takes: halfway is the midpoint.
    EXPECT_NEAR(sut.currentRatio(), 0.75f, 0.01f);
    advance(8000);
    EXPECT_NEAR(sut.currentRatio(), 0.5f, 1e-3f);

    sut.setRatio(1.f);
    advance(4000);
    EXPECT_NEAR(sut.currentRatio(), 0.75f, 0.01f);

    sut.setRatio(4.f, true);
    EXPECT_FLOAT_EQ(sut.currentRatio(), 4.f);
}

TEST(UpDownSamplerTest, OwnDownwardGlideDoesNotUnderrun)
{
    Identity sut(kMaxBlock);
    const auto output = renderOwnGlide(sut, 1.f, 0.25f, false);

    EXPECT_EQ(sut.underruns(), 0u);
    EXPECT_LT(broadbandRatio(output, 68000), 1.05f);
}

TEST(UpDownSamplerTest, OwnUpwardGlideStaysClean)
{
    Identity sut(kMaxBlock);
    const auto output = renderOwnGlide(sut, 0.25f, 1.f, false);

    EXPECT_EQ(sut.underruns(), 0u);
    EXPECT_LT(broadbandRatio(output, 68000), 1.3f);
}

TEST(UpDownSamplerTest, UpwardGlidesStayClean)
{
    for (const float octavesPerSecond : {1.5f, 6.f})
    {
        Identity sut(kMaxBlock);
        const auto output = renderRatioChange(sut, 0.25f, 1.f, octavesPerSecond);

        EXPECT_EQ(sut.underruns(), 0u) << "octaves per second " << octavesPerSecond;
        EXPECT_LT(broadbandRatio(output, 68000), 1.3f) << "octaves per second " << octavesPerSecond;
    }
}

// The up stage reading the previous chunk's ratio removes the burst a jump used to cause
// through the converters alone (about 6 for 0.25 -> 1 before it).
TEST(UpDownSamplerTest, UpwardJumpThroughTheConvertersAloneIsFarCleanerThanBefore)
{
    for (const auto& [from, to] : {std::pair{0.25f, 1.f}, std::pair{0.5f, 2.f}})
    {
        Identity sut(kMaxBlock);
        const auto output = renderRatioChange(sut, from, to, 0.f);

        EXPECT_LT(broadbandRatio(output, 68000), 1.5f) << from << " -> " << to;
    }
}

TEST(UpDownSamplerTest, SlowSweepThroughOneHasNoDiscontinuity)
{
    Identity sut(kMaxBlock);
    constexpr size_t kLength{40000};
    const auto input = makeSine(kLength);
    const auto ratioAt = [](const size_t pos)
    {
        const auto phase = static_cast<float>(pos) / static_cast<float>(kLength);
        return 1.f + 0.2f * std::sin(2.f * std::numbers::pi_v<float> * 2.f * phase);
    };
    const auto output = runThrough(sut, input, 64, ratioAt);

    EXPECT_TRUE(allFinite(output));
    const auto steadyStep = kToneAmplitude * 2.f * std::numbers::pi_v<float> * kToneCyclesPerSample;
    EXPECT_LT(maxStep(output, kWarmup, output.size()), steadyStep * 1.5f);
    EXPECT_EQ(sut.underruns(), 0u);
}

TEST(UpDownSamplerTest, ExtremeRatioJumpsDoNotBreakTheStream)
{
    Identity sut(kMaxBlock);
    const auto input = makeSine(60000);
    const auto output = runThrough(sut, input, 128,
                                   [](const size_t pos)
                                   {
                                       const auto ratios = std::to_array<float>({16.f, 0.0625f, 1.f, 16.f, 0.0625f});
                                       return ratios[(pos / 12000) % ratios.size()];
                                   });
    EXPECT_TRUE(allFinite(output));
    EXPECT_LT(*std::ranges::max_element(output), kToneAmplitude * 2.f);
}

// A forced jump up beyond a factor of 4 restarts the converters: the new ratio's latency at once.
TEST(UpDownSamplerTest, LargeForcedJumpsUpEndAtTheNewRatiosLatency)
{
    constexpr std::array<std::pair<float, float>, 3> kJumps{{{0.0625f, 16.f}, {1.f, 16.f}, {0.0625f, 1.f}}};
    for (const auto& [from, to] : kJumps)
    {
        Identity sut(kMaxBlock);
        sut.setRatio(from, true);
        runSilent(sut, kWarmup, 512);
        sut.setRatio(to, true);
        runSilent(sut, kWarmup, 512);

        EXPECT_NEAR(pulseArrival(sut), freshPulseArrival(to), kArrivalSlack) << from << " -> " << to;
    }
}

// Jumps down keep converting and may hold extra latency, which the level correction drains.
TEST(UpDownSamplerTest, LargeForcedJumpsDownDrainTheirExtraLatency)
{
    constexpr size_t kDrain{144000};
    constexpr std::array<std::pair<float, float>, 2> kJumps{{{16.f, 0.0625f}, {1.f, 0.0625f}}};
    for (const auto& [from, to] : kJumps)
    {
        Identity sut(kMaxBlock);
        sut.setRatio(from, true);
        runSilent(sut, kWarmup, 512);
        sut.setRatio(to, true);
        runSilent(sut, kDrain, 512);

        EXPECT_NEAR(pulseArrival(sut), freshPulseArrival(to), kArrivalSlack) << from << " -> " << to;
    }
}

// Jumps of up to a factor of 4 keep converting; their surplus must never overrun the output FIFO.
TEST(UpDownSamplerTest, RepeatedForcedJumpsDoNotOverflow)
{
    constexpr size_t kChanges{400};
    constexpr size_t kBlocksPerRatio{3};
    constexpr size_t kDrain{400000};
    Identity sut(kMaxBlock);
    for (size_t change = 0; change < kChanges; ++change)
    {
        sut.setRatio(change % 2 == 0 ? 0.5f : 2.f, true);
        runSilent(sut, kBlocksPerRatio * kMaxBlock, kMaxBlock);
    }
    sut.setRatio(1.f, true);
    runSilent(sut, kDrain, kMaxBlock);

    EXPECT_NEAR(pulseArrival(sut), freshPulseArrival(1.f), kArrivalSlack);
}

// The level control must come to rest after a ratio change, whatever the host block size is.
TEST(UpDownSamplerTest, RatioChangeSettlesAtLargeBlocks)
{
    constexpr size_t kSettle{48000 * 4};
    constexpr size_t kObserve{48000};
    constexpr std::array<std::pair<float, float>, 3> kChanges{{{1.f, 1.1f}, {0.5f, 2.f}, {2.f, 1.f}}};
    for (const size_t blockSize : {size_t{512}, size_t{2048}})
    {
        for (const auto& [from, to] : kChanges)
        {
            Identity sut(blockSize);
            sut.setRatio(from, true);
            runSilent(sut, kWarmup, blockSize);
            sut.setRatio(to, true);
            runSilent(sut, kSettle, blockSize);
            const auto settled = sut.underruns();
            runSilent(sut, kObserve, blockSize);

            EXPECT_EQ(sut.underruns(), settled) << from << " -> " << to << " at block " << blockSize;
        }
    }
}

TEST(UpDownSamplerTest, ForcedJumpsDownOrUpToAFactorOfFourLeaveNoGap)
{
    constexpr size_t kSegment{8000};
    constexpr std::array<float, 6> kRatios{0.25f, 1.f, 4.f, 0.0625f, 0.25f, 1.f};
    Identity sut(kMaxBlock);
    const auto output = runThrough(sut, std::vector<float>(kRatios.size() * kSegment, 1.f), 64,
                                   [&](const size_t pos) { return kRatios[pos / kSegment]; });

    EXPECT_GT(*std::ranges::min_element(output.begin() + kWarmup, output.end()), 0.99f);
}

}
