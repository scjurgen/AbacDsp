#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <gtest/gtest.h>
#include <new>
#include <string>
#include <string_view>
#include <vector>

#include "AllocationCounter.h"
#include "BirdTestSink.h"
#include "impl/BirdPlayer.h"

// Counts allocations while g_countAllocations is set; Lua itself allocates from its own fixed pool.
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
constexpr size_t kBlock{16};

struct Stereo
{
    std::vector<float> left;
    std::vector<float> right;
};

[[nodiscard]] std::unique_ptr<BirdPlayer> makePlayer(const std::string_view script, const uint64_t seed = 1)
{
    auto player = std::make_unique<BirdPlayer>(kFs, kBlock, seed);
    player->setImportResolver(baseScriptImport);
    EXPECT_TRUE(player->setScript(script)) << player->script().lastError();
    return player;
}

[[nodiscard]] Stereo render(BirdPlayer& player, const double seconds)
{
    Stereo out{};
    const auto total = static_cast<size_t>(seconds * kFs);
    out.left.resize(total);
    out.right.resize(total);
    for (size_t offset = 0; offset < total; offset += kBlock)
    {
        const size_t n{std::min(kBlock, total - offset)};
        player.processBlock(std::span{out.left}.subspan(offset, n), std::span{out.right}.subspan(offset, n));
    }
    return out;
}

[[nodiscard]] float peak(const std::vector<float>& v)
{
    return std::abs(std::ranges::max(v, {}, [](const float x) { return std::abs(x); }));
}

[[nodiscard]] std::string script(const std::string_view name)
{
    return readTextFile(std::filesystem::path{BIRDSYNTH_BASE_SCRIPTS_DIR} / name).value_or("");
}

constexpr std::string_view kSmallBird = R"(import "birdtalk"
DefineBird{ mass_kg = 0.02 }
DefineSyllable("tsip", { duration = 0.05 })
function OnStart() Play(Repeat{ count = 3, interval = 0.2, Syllable("tsip") }) end
)";

constexpr std::string_view kLargeBird = R"(import "birdtalk"
DefineBird{ mass_kg = 2.0 }
DefineSyllable("honk", { duration = 0.2 })
function OnStart() Play(Sequence{ Syllable("honk") }) end
)";
}

TEST(BirdPlayerTest, EveryPresetLoadsAndSings)
{
    size_t presets{0};
    for (const auto& entry : std::filesystem::directory_iterator{BIRDSYNTH_BASE_SCRIPTS_DIR})
    {
        const auto name = entry.path().filename().string();
        if (entry.path().extension() != ".lua" || name == "birdtalk.lua")
        {
            continue;
        }
        ++presets;
        const auto player = makePlayer(script(name));
        player->start();
        const auto out = render(*player, 2.0);
        EXPECT_FALSE(player->script().hasError()) << name << ": " << player->script().lastError();
        EXPECT_GT(peak(out.left), 1e-4f) << name;
        EXPECT_TRUE(std::ranges::all_of(out.left, [](const float v) { return std::isfinite(v); })) << name;
        EXPECT_EQ(player->script().droppedEvents(), 0u) << name;
    }
    EXPECT_EQ(presets, 12u);
}

TEST(BirdPlayerTest, SameSeedSameOutputOtherSeedOther)
{
    const auto run = [](const uint64_t seed)
    {
        const auto player = makePlayer(script("crow-caw.lua"), seed);
        player->start();
        return render(*player, 1.5).left;
    };
    EXPECT_EQ(run(3), run(3));
    EXPECT_NE(run(3), run(4));
}

TEST(BirdPlayerTest, StartRestartsTheRandomStreams)
{
    const auto player = makePlayer(script("crow-caw.lua"), 7);
    player->start();
    const auto first = render(*player, 1.0).left;
    player->stop();
    static_cast<void>(render(*player, 6.0));
    const auto second = makePlayer(script("crow-caw.lua"), 7);
    second->start();
    EXPECT_EQ(render(*second, 1.0).left, first);
}

TEST(BirdPlayerTest, AReloadReachesTheEngineAndDropsTheOldQueue)
{
    const auto player = makePlayer(kSmallBird);
    player->start();
    static_cast<void>(render(*player, 0.05));
    EXPECT_NEAR(player->engine().bird().massKg, 0.02f, 1e-6f);
    ASSERT_TRUE(player->setScript(kLargeBird));
    static_cast<void>(render(*player, 1.0));
    EXPECT_NEAR(player->engine().bird().massKg, 2.f, 1e-6f);
    player->start();
    const auto out = render(*player, 1.0);
    EXPECT_GT(peak(out.left), 1e-4f);
}

TEST(BirdPlayerTest, PlayingAScriptDoesNotAllocate)
{
    const auto player = makePlayer(script("crow-caw.lua"));
    std::vector<float> left(kBlock);
    std::vector<float> right(kBlock);
    player->processBlock(left, right);
    g_allocations = 0;
    g_countAllocations = true;
    player->start();
    float loudest{0.f};
    for (size_t block = 0; block < static_cast<size_t>(3.0 * kFs) / kBlock; ++block)
    {
        player->processBlock(left, right);
        loudest = std::max(loudest, peak(left));
    }
    player->stop();
    g_countAllocations = false;
    EXPECT_EQ(g_allocations.load(), 0u);
    EXPECT_GT(loudest, 1e-4f);
}

TEST(BirdPlayerTest, MassFactorBendsTheActiveBirdOnce)
{
    const auto player = makePlayer(kSmallBird);
    const float timeScale{player->script().program().prepared.params.timeScale};
    player->setMassFactor(4.f);
    EXPECT_TRUE(player->applyMassFactor());
    EXPECT_FALSE(player->applyMassFactor());
    static_cast<void>(render(*player, 0.05));
    EXPECT_NEAR(player->engine().bird().massKg, 0.08f, 1e-6f);
    EXPECT_NEAR(player->script().program().prepared.params.timeScale,
                timeScale * std::pow(4.f, BirdScaling::kTimeExponent), 1e-5f);
}

TEST(BirdPlayerTest, MassFactorKeepsTheQueuedEvents)
{
    const auto plain = makePlayer(kSmallBird);
    plain->start();
    const auto bent = makePlayer(kSmallBird);
    bent->start();
    static_cast<void>(render(*plain, 0.1));
    static_cast<void>(render(*bent, 0.1));
    bent->setMassFactor(2.f);
    EXPECT_TRUE(bent->applyMassFactor());
    const auto loud = [](const Stereo& s) { return peak(s.left) > 1e-4f; };
    EXPECT_TRUE(loud(render(*plain, 0.3)));
    EXPECT_TRUE(loud(render(*bent, 0.3)));
    EXPECT_NEAR(bent->engine().bird().massKg, 0.04f, 1e-6f);
}

TEST(BirdPlayerTest, AReloadKeepsTheMassFactor)
{
    const auto player = makePlayer(kSmallBird);
    player->setMassFactor(2.f);
    EXPECT_TRUE(player->applyMassFactor());
    ASSERT_TRUE(player->setScript(kLargeBird));
    EXPECT_FALSE(player->applyMassFactor());
    static_cast<void>(render(*player, 0.05));
    EXPECT_NEAR(player->engine().bird().massKg, 4.f, 1e-5f);
}
