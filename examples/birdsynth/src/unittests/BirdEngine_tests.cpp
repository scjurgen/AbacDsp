#include <atomic>
#include <cmath>
#include <cstdlib>
#include <gtest/gtest.h>
#include <memory>
#include <new>
#include <vector>

#include "impl/BirdEngine.h"

namespace
{
std::atomic<bool> g_countAllocations{false};
std::atomic<size_t> g_allocations{0};
}

// Counts allocations while g_countAllocations is set, to check processBlock() never allocates.
void* operator new(const std::size_t size)
{
    if (g_countAllocations.load())
    {
        ++g_allocations;
    }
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

namespace
{
constexpr float kFs{48000.f};

struct Stereo
{
    std::vector<float> left;
    std::vector<float> right;
};

[[nodiscard]] std::unique_ptr<BirdEngine> makeEngine(const BirdSpec& bird = {}, const uint64_t seed = 1)
{
    auto engine = std::make_unique<BirdEngine>(kFs, 512, seed);
    engine->setBird(prepareBird(bird, BirdUnit::Relative, kFs));
    return engine;
}

[[nodiscard]] Stereo render(BirdEngine& engine, const float seconds, const size_t block = 512)
{
    Stereo out{};
    const auto total = static_cast<size_t>(seconds * kFs);
    out.left.resize(total);
    out.right.resize(total);
    for (size_t offset = 0; offset < total; offset += block)
    {
        const size_t n{std::min(block, total - offset)};
        engine.processBlock(std::span{out.left}.subspan(offset, n), std::span{out.right}.subspan(offset, n));
    }
    return out;
}

[[nodiscard]] NoiseSpec steadyHiss(const float seconds = 0.2f)
{
    NoiseSpec spec{};
    spec.kind = NoiseKind::Hiss;
    spec.duration = seconds;
    spec.timeUnit = BirdUnit::Absolute;
    spec.effort = BirdCurve{1.f};
    return spec;
}

[[nodiscard]] BeakSpec click()
{
    BeakSpec spec{};
    spec.kind = BeakKind::Clap;
    return spec;
}

[[nodiscard]] size_t onset(const std::vector<float>& x, const float threshold = 1e-3f)
{
    const auto it = std::ranges::find_if(x, [threshold](const float v) { return std::abs(v) > threshold; });
    return static_cast<size_t>(std::distance(x.begin(), it));
}

[[nodiscard]] double energy(const std::vector<float>& x, const size_t from, const size_t to)
{
    double sum{0.0};
    for (size_t i = from; i < std::min(to, x.size()); ++i)
    {
        sum += static_cast<double>(x[i]) * x[i];
    }
    return sum;
}

[[nodiscard]] SyllableSpec tone(const float pitch)
{
    SyllableSpec spec{};
    spec.duration = 0.2f;
    spec.timeUnit = BirdUnit::Absolute;
    spec.common.pitch = BirdCurve{pitch};
    spec.common.effort = BirdCurve{1.f};
    spec.common.tonality = BirdCurve{0.95f};
    return spec;
}
}

// Each path has the same onset whatever the host block size; the click shows the converters' latency.
TEST(BirdEngineTest, OnsetsDoNotDependOnTheBlockSize)
{
    for (const bool percussion : {false, true})
    {
        std::vector<size_t> onsets;
        for (const size_t block : {16u, 100u, 512u})
        {
            auto engine = makeEngine();
            EXPECT_TRUE(engine->push({1000, percussion ? BirdElement{click()} : BirdElement{steadyHiss()}, {}}));
            onsets.push_back(onset(render(*engine, 0.1f, block).left));
        }
        EXPECT_EQ(onsets[0], onsets[1]) << (percussion ? "percussion" : "voice");
        EXPECT_EQ(onsets[0], onsets[2]) << (percussion ? "percussion" : "voice");
        if (percussion)
        {
            EXPECT_LT(onsets[0] - 1000, 100u);
        }
    }
}

TEST(BirdEngineTest, EventsStartSampleAccurately)
{
    auto engine = makeEngine();
    ASSERT_TRUE(engine->push({2000, click(), {}}));
    ASSERT_TRUE(engine->push({9777, click(), {}}));
    const auto out = render(*engine, 0.3f, 64);
    const size_t first{onset(out.left)};
    const std::vector<float> later(out.left.begin() + 9000, out.left.end());
    // Within 2 samples: every hit is random, so its first samples cross the threshold a little earlier or later.
    EXPECT_NEAR(static_cast<double>(9000 + onset(later) - first), 7777.0, 2.0);
}

TEST(BirdEngineTest, PercussionBypassesTheEq)
{
    BirdSpec muted{};
    muted.tract.eqUnit = BirdUnit::Absolute;
    muted.tract.eq.push({100.f, -40.f});
    muted.tract.eq.push({20000.f, -40.f});
    double voiceRatio{0.0};
    double percussionRatio{0.0};
    for (const bool percussion : {false, true})
    {
        const BirdElement element{percussion ? BirdElement{click()} : BirdElement{steadyHiss()}};
        auto plain = makeEngine();
        auto quiet = makeEngine(muted);
        ASSERT_TRUE(plain->push({100, element, {}}));
        ASSERT_TRUE(quiet->push({100, element, {}}));
        const double ratio{energy(render(*quiet, 0.3f).left, 0, SIZE_MAX) /
                           energy(render(*plain, 0.3f).left, 0, SIZE_MAX)};
        (percussion ? percussionRatio : voiceRatio) = ratio;
    }
    EXPECT_NEAR(10.0 * std::log10(voiceRatio), -40.0, 1.0);
    EXPECT_NEAR(10.0 * std::log10(percussionRatio), 0.0, 0.1);
}

TEST(BirdEngineTest, PanIsConstantPower)
{
    for (const float pan : {-1.f, 0.f, 1.f})
    {
        auto engine = makeEngine();
        engine->setPan(pan);
        static_cast<void>(render(*engine, 0.05f));
        ASSERT_TRUE(engine->push({engine->position() + 100, steadyHiss(), {}}));
        const auto out = render(*engine, 0.3f);
        const double l{energy(out.left, 0, SIZE_MAX)};
        const double r{energy(out.right, 0, SIZE_MAX)};
        const auto [gl, gr] = panGains(pan);
        EXPECT_NEAR(l / (l + r), static_cast<double>(gl * gl), 1e-3) << pan;
    }
}

TEST(BirdEngineTest, ReverbAddsATailAndNoneHasNone)
{
    auto dry = makeEngine();
    auto wet = makeEngine();
    wet->setEnvironment(BirdEnvironment::Forest);
    wet->setReverbMix(0.5f);
    ASSERT_TRUE(dry->push({100, click(), {}}));
    ASSERT_TRUE(wet->push({100, click(), {}}));
    const auto dryOut = render(*dry, 1.f);
    const auto wetOut = render(*wet, 1.f);
    const auto tail = static_cast<size_t>(0.3f * kFs);
    EXPECT_LT(energy(dryOut.left, tail, SIZE_MAX), 1e-12);
    EXPECT_GT(energy(wetOut.left, tail, SIZE_MAX), 1e-4 * energy(wetOut.left, 0, tail));
    EXPECT_GT(energy(wetOut.right, tail, SIZE_MAX), 1e-4 * energy(wetOut.right, 0, tail));
}

TEST(BirdEngineTest, DistanceTakesTheHighsAway)
{
    const auto highShare = [](const float distance)
    {
        auto engine = makeEngine();
        engine->setDistance(distance);
        static_cast<void>(render(*engine, 0.5f));
        EXPECT_TRUE(engine->push({engine->position(), steadyHiss(0.5f), {}}));
        auto out = render(*engine, 0.5f).left;
        AbacDsp::Biquad<AbacDsp::BiquadFilterType::HighPass> highPass{};
        highPass.computeCoefficients(kFs, 8000.f, 0.7071f, 0.f);
        double total{0.0};
        double high{0.0};
        for (const float v : out)
        {
            const float h{highPass.singleStepHighPass(v)};
            total += static_cast<double>(v) * v;
            high += static_cast<double>(h) * h;
        }
        return high / total;
    };
    EXPECT_LT(highShare(150.f), 0.3 * highShare(0.f));
}

TEST(BirdEngineTest, SameSeedSameOutputOtherSeedOther)
{
    BirdSpec rough{};
    rough.syrinx.roughness = 0.2f;
    const auto run = [&](const uint64_t seed)
    {
        auto engine = makeEngine(rough, seed);
        engine->setSyllable(0, tone(1.f));
        static_cast<void>(engine->push({10, SyllableRef{0}, {}}));
        static_cast<void>(engine->push({20, steadyHiss(), {}}));
        static_cast<void>(engine->push({30, click(), {}}));
        return render(*engine, 0.3f).left;
    };
    EXPECT_EQ(run(4), run(4));
    EXPECT_NE(run(4), run(5));
}

TEST(BirdEngineTest, EventSeedDecidesTheOccurrenceNotTheEngineSeed)
{
    BirdSpec rough{};
    rough.syrinx.roughness = 0.2f;
    const auto run = [&](const uint64_t engineSeed, const uint64_t eventSeed)
    {
        auto engine = makeEngine(rough, engineSeed);
        engine->setSyllable(0, tone(1.f));
        static_cast<void>(engine->push({10, SyllableRef{0}, {}, eventSeed}));
        static_cast<void>(engine->push({20, steadyHiss(), {}, eventSeed + 1}));
        static_cast<void>(engine->push({30, click(), {}, eventSeed + 2}));
        return render(*engine, 0.3f).left;
    };
    EXPECT_EQ(run(4, 100), run(5, 100));
    EXPECT_NE(run(4, 100), run(4, 200));
}

TEST(BirdEngineTest, NewBirdAppliesWhenTheNextElementStarts)
{
    BirdSpec small{};
    small.massKg = 0.02f;
    BirdSpec large{};
    large.massKg = 2.f;
    auto engine = makeEngine(small);
    engine->setSyllable(0, tone(1.f));
    static_cast<void>(render(*engine, 0.01f));
    EXPECT_NEAR(engine->bird().baseFrequencyHz, 4000.f, 1.f);
    ASSERT_TRUE(engine->push({engine->position() + 100, SyllableRef{0}, {}}));
    static_cast<void>(render(*engine, 0.05f));
    engine->setBird(prepareBird(large, BirdUnit::Relative, kFs));
    static_cast<void>(render(*engine, 0.05f));
    EXPECT_NEAR(engine->bird().baseFrequencyHz, 4000.f, 1.f);
    ASSERT_TRUE(engine->push({engine->position() + 1000, SyllableRef{0}, {}}));
    static_cast<void>(render(*engine, 0.03f));
    EXPECT_NEAR(engine->bird().baseFrequencyHz, resolveBird(large).baseFrequencyHz, 1e-2f);
}

TEST(BirdEngineTest, FullQueueRefuses)
{
    auto engine = makeEngine();
    size_t accepted{0};
    for (size_t i = 0; i < 100; ++i)
    {
        accepted += engine->push({1000 + i, click(), {}}) ? 1 : 0;
    }
    EXPECT_EQ(accepted, 64u);
}

TEST(BirdEngineTest, ProcessBlockDoesNotAllocate)
{
    auto engine = makeEngine();
    engine->setSyllable(0, tone(1.f));
    engine->setEnvironment(BirdEnvironment::Cave);
    engine->setDistance(60.f);
    std::vector<float> left(512);
    std::vector<float> right(512);
    engine->processBlock(left, right);
    g_allocations = 0;
    g_countAllocations = true;
    for (size_t block = 0; block < 400; ++block)
    {
        if (block % 40 == 0)
        {
            static_cast<void>(engine->push({engine->position() + 10, SyllableRef{0}, {}}));
            static_cast<void>(engine->push({engine->position() + 20, click(), {}}));
            static_cast<void>(engine->push({engine->position() + 30, steadyHiss(), {}}));
        }
        engine->processBlock(left, right);
    }
    g_countAllocations = false;
    EXPECT_EQ(g_allocations.load(), 0u);
    EXPECT_TRUE(std::ranges::all_of(left, [](const float v) { return std::isfinite(v); }));
}
