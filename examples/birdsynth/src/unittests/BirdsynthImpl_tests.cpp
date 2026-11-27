#include <algorithm>
#include <chrono>
#include <cmath>
#include <gtest/gtest.h>
#include <string_view>
#include <thread>

#include "AllocationCounter.h"
#include "BirdTestSink.h"
#include "impl/BirdsynthImpl.h"

namespace
{
constexpr float kFs{48000.f};
constexpr size_t kBlock{16};
using Impl = BirdsynthImpl<kBlock>;
using Buffer = AbacDsp::AudioBuffer<2, kBlock>;

struct Peaks
{
    float left{0.f};
    float right{0.f};
};

Peaks render(Impl& impl, const double seconds)
{
    const Buffer in{};
    Buffer out{};
    Peaks peaks{};
    for (size_t block = 0; block < static_cast<size_t>(seconds * kFs) / kBlock; ++block)
    {
        impl.processBlock(in, out);
        for (size_t i = 0; i < kBlock; ++i)
        {
            peaks.left = std::max(peaks.left, std::abs(out(i, 0)));
            peaks.right = std::max(peaks.right, std::abs(out(i, 1)));
        }
    }
    return peaks;
}

[[nodiscard]] std::unique_ptr<Impl> makeImpl(const std::string_view script)
{
    auto impl = std::make_unique<Impl>(kFs);
    impl->setImportResolver(baseScriptImport);
    EXPECT_TRUE(impl->setScript(script)) << impl->scriptError();
    return impl;
}

constexpr float kAudible{1e-4f};

constexpr std::string_view kChirps = R"(import "birdtalk"
DefineBird{ mass_kg = 0.02 }
DefineSyllable("tsip", { duration = 0.05 })
function OnStart() Play(Bouts{ body = Syllable("tsip"), count = { 3, 3 }, interval = 0.2, pause_s = { 0.2, 0.2 } }) end
function OnStop() StopPatterns() end
)";

constexpr std::string_view kSilentBird = R"(DefineBird{ mass_kg = 0.02 }
)";
}

TEST(BirdsynthImplTest, PlaySwitchStartsAndStopsTheScript)
{
    const auto impl = makeImpl(kChirps);
    EXPECT_LT(render(*impl, 0.5).left, kAudible);
    impl->setPlayStop(true);
    EXPECT_GT(render(*impl, 0.5).left, kAudible);
    impl->setPlayStop(false);
    static_cast<void>(render(*impl, 1.0));
    EXPECT_LT(render(*impl, 1.0).left, kAudible);
}

TEST(BirdsynthImplTest, AScriptLoadedWhilePlayingSings)
{
    const auto impl = makeImpl(kSilentBird);
    impl->setPlayStop(true);
    EXPECT_LT(render(*impl, 0.5).left, kAudible);
    ASSERT_TRUE(impl->setScript(kChirps));
    EXPECT_GT(render(*impl, 0.5).left, kAudible);
}

TEST(BirdsynthImplTest, PanAndEnvironmentUseThePluginUnits)
{
    const auto impl = makeImpl(kChirps);
    impl->setEnvironment(0);
    impl->setPan(-100.f);
    impl->setPlayStop(true);
    static_cast<void>(render(*impl, 0.3));
    const auto hardLeft = render(*impl, 0.6);
    EXPECT_GT(hardLeft.left, kAudible);
    EXPECT_LT(hardLeft.right, hardLeft.left * 1e-3f);
}

TEST(BirdsynthImplTest, LevelIsInDecibels)
{
    const auto run = [](const float db)
    {
        const auto impl = makeImpl(kChirps);
        impl->setEnvironment(0);
        impl->setVol(db);
        impl->setPlayStop(true);
        static_cast<void>(render(*impl, 0.3));
        return render(*impl, 0.6).left;
    };
    EXPECT_NEAR(run(-20.f) / run(0.f), 0.1f, 1e-3f);
}

TEST(BirdsynthImplTest, MassKnobReachesTheEngineAndIsClamped)
{
    const auto impl = makeImpl(kChirps);
    impl->setMassFactor(10.f);
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{2};
    while (std::abs(impl->player().engine().bird().massKg - 0.08f) > 1e-6f &&
           std::chrono::steady_clock::now() < deadline)
    {
        static_cast<void>(render(*impl, 0.01));
        std::this_thread::sleep_for(std::chrono::milliseconds{5});
    }
    EXPECT_NEAR(impl->player().engine().bird().massKg, 0.08f, 1e-6f);
}

TEST(BirdsynthImplTest, ParameterChangesWhilePlayingDoNotAllocate)
{
    const auto impl = makeImpl(kChirps);
    static_cast<void>(render(*impl, 0.01));
    g_allocations = 0;
    g_countAllocations = true;
    impl->setPlayStop(true);
    for (size_t step = 0; step < 20; ++step)
    {
        const auto x = static_cast<float>(step);
        impl->setDistance(1.f + 10.f * x);
        impl->setEnvironment(step % 5);
        impl->setReverbMix(5.f * x);
        impl->setReverbSize(0.1f + 0.5f * x);
        impl->setReverbDecay(10.f - 0.4f * x);
        impl->setReverbTone(0.3f * x - 3.f);
        impl->setPan(10.f * x - 100.f);
        impl->setVol(-x);
        impl->setLuaParam1(x);
        impl->setSeed(x);
        static_cast<void>(render(*impl, 0.05));
    }
    impl->setPlayStop(false);
    static_cast<void>(render(*impl, 0.05));
    g_countAllocations = false;
    EXPECT_EQ(g_allocations.load(), 0u);
}
