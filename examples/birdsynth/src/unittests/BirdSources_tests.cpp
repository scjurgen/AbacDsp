#include <algorithm>
#include <cmath>
#include <gtest/gtest.h>
#include <vector>

#include "impl/BirdSources.h"

namespace
{
constexpr float kFs{192000.f};

[[nodiscard]] BirdContext context(const float massKg = 0.5f)
{
    BirdSpec spec{};
    spec.massKg = massKg;
    spec.syrinx.turbulence = 0.f;
    BirdContext ctx{};
    ctx.bird = resolveBird(spec);
    ctx.internalRate = kFs;
    return ctx;
}

[[nodiscard]] SyllableSpec tone(const float pitch = 1.f, const float duration = 0.3f)
{
    SyllableSpec spec{};
    spec.duration = duration;
    spec.common.pitch = BirdCurve{pitch};
    spec.common.effort = BirdCurve{1.f};
    spec.common.tonality = BirdCurve{0.95f};
    return spec;
}

struct Rendered
{
    std::vector<float> signal;
    std::vector<float> oec;
    std::vector<float> gape;
};

template <typename Source>
[[nodiscard]] Rendered drain(Source& source)
{
    Rendered r{};
    while (source.active())
    {
        const auto s = source.step();
        r.signal.push_back(s.signal);
        r.oec.push_back(s.oecHz);
        r.gape.push_back(s.gape);
    }
    return r;
}

[[nodiscard]] Rendered sing(const SyllableSpec& spec, const BirdContext& ctx, const ElementModifiers& mods = {},
                            const uint64_t seed = 1)
{
    const SyrinxPeaks peaks{kFs};
    SyllableSource source{kFs};
    source.start(spec, ctx, mods, peaks, seed);
    return drain(source);
}

[[nodiscard]] double rms(const std::vector<float>& x, const size_t from = 0, size_t to = 0)
{
    to = to == 0 ? x.size() : to;
    double sum{0.0};
    for (size_t i = from; i < to; ++i)
    {
        sum += static_cast<double>(x[i]) * x[i];
    }
    return std::sqrt(sum / static_cast<double>(to - from));
}

[[nodiscard]] double autocorrelation(const std::vector<float>& x, const size_t lag)
{
    double sum{0.0};
    for (size_t i = 0; i + lag < x.size(); ++i)
    {
        sum += static_cast<double>(x[i]) * x[i + lag];
    }
    return sum / static_cast<double>(x.size() - lag);
}

// Period by the autocorrelation peak at the 40th period (searched within 0.4 periods), divided by 40.
[[nodiscard]] double measuredF0(const std::vector<float>& x, const double f0)
{
    const double period{kFs / f0};
    const double around{40.0 * period};
    size_t best{static_cast<size_t>(around - 0.4 * period)};
    for (auto lag = best; lag <= static_cast<size_t>(around + 0.4 * period); ++lag)
    {
        best = autocorrelation(x, lag) > autocorrelation(x, best) ? lag : best;
    }
    return 40.0 * kFs / static_cast<double>(best);
}

[[nodiscard]] std::vector<float> middle(const std::vector<float>& x)
{
    return {x.begin() + static_cast<std::ptrdiff_t>(x.size() / 4),
            x.begin() + static_cast<std::ptrdiff_t>(3 * x.size() / 4)};
}
}

TEST(SyllableSourceTest, LengthFollowsDurationTimeScaleAndModifier)
{
    const auto ctx = context();
    const auto r = sing(tone(1.f, 0.2f), ctx, {1.f, 1.f, 1.5f, 1.f});
    EXPECT_EQ(r.signal.size(), static_cast<size_t>(std::lround(0.2 * ctx.bird.timeScale * 1.5 * kFs)));
    auto seconds = tone(1.f, 0.2f);
    seconds.timeUnit = BirdUnit::Absolute;
    EXPECT_EQ(sing(seconds, ctx).signal.size(), static_cast<size_t>(std::lround(0.2 * kFs)));
}

TEST(SyllableSourceTest, PitchIsTheCurveTimesTheBaseFrequencyAndTheModifier)
{
    const auto ctx = context();
    for (const float semitones : {0.f, 3.f, -5.f})
    {
        const float mult{std::exp2(semitones / 12.f)};
        const auto r = sing(tone(0.5f), ctx, {mult, 1.f, 1.f, 1.f});
        const double expected{0.5 * ctx.bird.baseFrequencyHz * mult};
        EXPECT_NEAR(measuredF0(middle(r.signal), expected), expected, 0.01 * expected) << semitones;
        EXPECT_NEAR(r.oec[r.oec.size() / 2], expected, 1e-3 * expected);
    }
}

TEST(SyllableSourceTest, AbsolutePitchIgnoresTheBaseFrequency)
{
    auto spec = tone(700.f);
    spec.common.pitchUnit = BirdUnit::Absolute;
    EXPECT_NEAR(measuredF0(middle(sing(spec, context()).signal), 700.0), 700.0, 7.0);
}

TEST(SyllableSourceTest, EffortModifierLowersTheLevel)
{
    const auto ctx = context();
    EXPECT_LT(rms(sing(tone(), ctx, {1.f, 0.5f, 1.f, 1.f}).signal), 0.7 * rms(sing(tone(), ctx).signal));
}

// As in Python the syllable's gain_db is applied twice: element gain and default gain of every half.
TEST(SyllableSourceTest, SyllableGainCountsTwice)
{
    const auto ctx = context();
    auto loud = tone();
    loud.gainDb = 6.f;
    loud.common.gainDb = 6.f;
    const auto a = sing(tone(), ctx);
    const auto b = sing(loud, ctx);
    EXPECT_NEAR(rms(b.signal) / rms(a.signal), std::pow(10.0, 12.0 / 20.0), 1e-3);
}

TEST(SyllableSourceTest, OecTrackFollowsPitchOrStaysFixed)
{
    auto ctx = context();
    ctx.bird.oecRatio = 1.5f;
    const auto tracked = sing(tone(0.8f), ctx);
    EXPECT_NEAR(tracked.oec[100], 1.5f * 0.8f * ctx.bird.baseFrequencyHz, 1e-2f);
    ctx.bird.oecTracksPitch = false;
    ctx.bird.oecHz = 777.f;
    EXPECT_FLOAT_EQ(sing(tone(0.8f), ctx).oec[100], 777.f);
}

TEST(SyllableSourceTest, GapeTracksPitchOrFollowsItsCurveOrTheBird)
{
    auto ctx = context();
    const auto r = sing(tone(2.f), ctx);
    EXPECT_NEAR(r.gape[100], std::clamp(0.35f + 0.45f * std::log2(2.f), 0.05f, 1.f), 1e-5f);
    auto curved = tone();
    curved.gape = BirdCurve{0.42f};
    EXPECT_FLOAT_EQ(sing(curved, ctx).gape[100], 0.42f);
    ctx.bird.gapeTracksPitch = false;
    ctx.bird.gape = 0.66f;
    EXPECT_FLOAT_EQ(sing(tone(), ctx).gape[100], 0.66f);
}

TEST(SyllableSourceTest, FrequencyModulationMovesThePitchByItsDepth)
{
    auto spec = tone();
    spec.common.fm = ModulationSpec{20.f, 2.f, ModShape::Sine, 0.f};
    const auto ctx = context();
    const auto r = sing(spec, ctx);
    const auto [lo, hi] = std::ranges::minmax(r.oec);
    EXPECT_NEAR(hi / lo, std::exp2(4.f / 12.f), 0.01f);
}

TEST(SyllableSourceTest, AmplitudeModulationLowersTheLevel)
{
    auto spec = tone();
    spec.common.am = ModulationSpec{25.f, 0.8f, ModShape::Sine, 0.f};
    const auto ctx = context();
    EXPECT_LT(rms(sing(spec, ctx).signal), 0.8 * rms(sing(tone(), ctx).signal));
}

TEST(SyllableSourceTest, TwoHalvesTheLouderOneDrivesTheTracks)
{
    auto spec = tone();
    VoiceSpec low{};
    low.pitch = BirdCurve{0.6f};
    low.gainDb = -12.f;
    VoiceSpec high{};
    high.pitch = BirdCurve{1.4f};
    spec.voices.push(low);
    spec.voices.push(high);
    const auto ctx = context();
    const auto r = sing(spec, ctx);
    EXPECT_NEAR(r.oec[r.oec.size() / 2], 1.4f * ctx.bird.baseFrequencyHz, 0.1f);
}

TEST(SyllableSourceTest, TurbulenceAddsNoiseScaledByItsAmount)
{
    auto ctx = context();
    const auto clean = sing(tone(), ctx);
    std::vector<double> added;
    for (const float amount : {0.05f, 0.2f})
    {
        auto spec = tone();
        spec.turbulence = amount;
        const auto noisy = sing(spec, ctx);
        std::vector<float> difference(noisy.signal.size());
        std::ranges::transform(noisy.signal, clean.signal, difference.begin(), std::minus{});
        added.push_back(rms(difference));
    }
    EXPECT_GT(added[0], 1e-4);
    EXPECT_NEAR(added[1] / added[0], 4.0, 0.4);
}

TEST(SyllableSourceTest, NyquistGuardClampsThePitch)
{
    const auto ctx = context();
    const auto r = sing(tone(50.f), ctx);
    EXPECT_FLOAT_EQ(*std::ranges::max_element(r.oec), 0.45f * ctx.outputRate);
}

TEST(SyllableSourceTest, SameSeedSameSoundOtherSeedOther)
{
    auto spec = tone();
    spec.turbulence = 0.1f;
    spec.common.roughness = 0.2f;
    const auto ctx = context();
    EXPECT_EQ(sing(spec, ctx, {}, 3).signal, sing(spec, ctx, {}, 3).signal);
    EXPECT_NE(sing(spec, ctx, {}, 3).signal, sing(spec, ctx, {}, 4).signal);
}

class BandPassNoiseTest : public ::testing::TestWithParam<std::pair<float, float>>
{
};

TEST_P(BandPassNoiseTest, HasUnitRms)
{
    const auto [center, bandwidth] = GetParam();
    AbacDsp::Random random{5};
    BandPassNoise noise;
    noise.configure(kFs, center, bandwidth, random);
    std::vector<float> x(static_cast<size_t>(2.f * kFs));
    std::ranges::generate(x, [&]() { return noise.step(random); });
    EXPECT_NEAR(rms(x), 1.0, 0.05);
}

INSTANTIATE_TEST_SUITE_P(Bands, BandPassNoiseTest,
                         ::testing::Values(std::pair{1600.f, 3.f}, std::pair{150.f, 2.f}, std::pair{12000.f, 3.5f},
                                           std::pair{80000.f, 0.1f}));

TEST(NoiseSourceTest, LevelGapeAndOecFollowTheKind)
{
    const auto ctx = context();
    NoiseSpec spec{};
    spec.kind = NoiseKind::Breath;
    spec.duration = 0.5f;
    spec.timeUnit = BirdUnit::Absolute;
    spec.effort = BirdCurve{1.f};
    NoiseSource source{kFs};
    source.start(spec, ctx, {}, 9);
    const auto r = drain(source);
    EXPECT_EQ(r.signal.size(), static_cast<size_t>(0.5f * kFs));
    EXPECT_NEAR(rms(r.signal), 0.5 * 0.08, 0.004);
    EXPECT_FLOAT_EQ(r.gape[10], 0.3f);
    EXPECT_FLOAT_EQ(r.oec[10], ctx.bird.oecHz);
}

TEST(NoiseSourceTest, HissFluttersAroundItsLevel)
{
    NoiseSpec spec{};
    spec.duration = 1.f;
    spec.timeUnit = BirdUnit::Absolute;
    spec.effort = BirdCurve{1.f};
    spec.level = 0.4f;
    NoiseSource source{kFs};
    source.start(spec, context(), {}, 2);
    EXPECT_NEAR(rms(drain(source).signal), 0.5 * 0.4, 0.015);
}

TEST(SourceBankTest, StealsTheOldestBeyondFourAndTheNewestWritesTheTracks)
{
    const auto ctx = context();
    SourceBank bank{kFs};
    for (int i = 0; i < 5; ++i)
    {
        auto spec = tone(0.5f + 0.1f * static_cast<float>(i));
        bank.startSyllable(spec, ctx, {}, static_cast<uint64_t>(i));
        EXPECT_LE(bank.soundingCount(), SourceBank::kMaxSources);
    }
    EXPECT_EQ(bank.soundingCount(), SourceBank::kMaxSources);
    const auto s = bank.step();
    ASSERT_TRUE(s.tracks.has_value());
    EXPECT_NEAR(s.tracks->oecHz, 0.9f * ctx.bird.baseFrequencyHz, 0.5f);
}

TEST(SourceBankTest, StolenElementFadesWithoutAJump)
{
    const auto ctx = context();
    SourceBank bank{kFs};
    for (int i = 0; i < 4; ++i)
    {
        bank.startSyllable(tone(), ctx, {}, static_cast<uint64_t>(i));
    }
    float previous{0.f};
    float steady{0.f};
    for (int i = 0; i < 20000; ++i)
    {
        const float y{bank.step().signal};
        steady = std::max(steady, std::abs(y - previous));
        previous = y;
    }
    SyllableSpec quiet = tone();
    quiet.common.effort = BirdCurve{0.f};
    bank.startSyllable(quiet, ctx, {}, 99);
    float worst{0.f};
    for (int i = 0; i < 2000; ++i)
    {
        const float y{bank.step().signal};
        worst = std::max(worst, std::abs(y - previous));
        previous = y;
    }
    EXPECT_LT(worst, 1.1f * steady);
}

TEST(SourceBankTest, NothingSoundingMeansNoTracks)
{
    SourceBank bank{kFs};
    EXPECT_FALSE(bank.step().tracks.has_value());
    EXPECT_FLOAT_EQ(bank.step().signal, 0.f);
}

TEST(ControlTracksTest, HoldsTheOecAndRestsTheGapeInGaps)
{
    auto ctx = context();
    ControlTracks tracks{kFs};
    tracks.configure(ctx.bird);
    tracks.reset();
    for (int i = 0; i < 100000; ++i)
    {
        static_cast<void>(tracks.step(SourceSample{0.f, 2000.f, 0.9f}));
    }
    std::array<float, 2> values{};
    for (int i = 0; i < 100000; ++i)
    {
        values = tracks.step(std::nullopt);
    }
    EXPECT_NEAR(values[0], 2000.f, 1e-2f);
    EXPECT_NEAR(values[1], ctx.bird.restGape, 1e-4f);
}

// Two cascaded one-poles: the step response is 1 - e^(-x) (1 + x) after x time constants.
TEST(ControlTracksTest, SmoothingIsTwoCascadedOnePoles)
{
    auto ctx = context(0.02f);
    ControlTracks tracks{kFs};
    tracks.configure(ctx.bird);
    tracks.reset();
    const auto tau = static_cast<size_t>(0.008f * kFs);
    std::array<float, 2> values{};
    for (size_t i = 0; i < 2 * tau; ++i)
    {
        values = tracks.step(SourceSample{0.f, ctx.bird.oecHz, 1.f});
    }
    const float rest{ctx.bird.restGape};
    const float expected{rest + (1.f - rest) * (1.f - std::exp(-2.f) * 3.f)};
    EXPECT_NEAR(values[1], expected, 2e-3f);
}
