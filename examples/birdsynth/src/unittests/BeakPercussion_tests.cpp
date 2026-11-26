#include <algorithm>
#include <cmath>
#include <gtest/gtest.h>
#include <vector>

#include "Analysis/FftMisc.h"
#include "impl/BeakPercussion.h"
#include "impl/BirdEventQueue.h"

namespace
{
constexpr float kFs{192000.f};

[[nodiscard]] BirdContext crowContext()
{
    BirdSpec spec{};
    spec.massKg = 0.5f;
    BirdContext ctx{};
    ctx.bird = resolveBird(spec);
    ctx.internalRate = kFs;
    return ctx;
}

[[nodiscard]] BeakSpec train(const int count, const float rate, const float jitter)
{
    BeakSpec spec{};
    spec.kind = BeakKind::Clatter;
    spec.count = count;
    spec.rateStartHz = rate;
    spec.jitter = jitter;
    return spec;
}

[[nodiscard]] std::vector<float> play(const BeakSpec& spec, const BirdContext& ctx, const uint64_t seed = 1)
{
    PercussionSlot slot{kFs};
    slot.start(spec, ctx, {}, seed);
    std::vector<float> out;
    while (slot.active())
    {
        out.push_back(slot.step());
    }
    return out;
}
}

TEST(BeakHitTimesTest, ClatterCountAndRate)
{
    AbacDsp::Random random{1234};
    const auto t = beakHitTimes(train(21, 10.f, 0.f), 1.f, 0.f, random);
    ASSERT_EQ(t.count, 21u);
    for (size_t i = 1; i < t.count; ++i)
    {
        EXPECT_NEAR(t.seconds[i] - t.seconds[i - 1], 0.1f, 1e-5f);
    }
}

TEST(BeakHitTimesTest, DurationOverride)
{
    AbacDsp::Random random{1234};
    auto spec = train(11, 5.f, 0.05f);
    spec.rateEndHz = 20.f;
    const auto t = beakHitTimes(spec, 1.f, 2.f, random);
    EXPECT_FLOAT_EQ(t.seconds[0], 0.f);
    EXPECT_NEAR(t.seconds[t.count - 1], 2.f, 1e-5f);
    for (size_t i = 1; i < t.count; ++i)
    {
        EXPECT_GT(t.seconds[i], t.seconds[i - 1]);
    }
}

TEST(BeakHitTimesTest, TimeScaleSlowsTheTrainAndSingleKindsHitOnce)
{
    AbacDsp::Random random{7};
    const auto slow = beakHitTimes(train(3, 10.f, 0.f), 2.f, 0.f, random);
    EXPECT_NEAR(slow.seconds[1], 0.2f, 1e-5f);
    BeakSpec clap{};
    clap.count = 5;
    EXPECT_EQ(beakHitTimes(clap, 1.f, 0.f, random).count, 1u);
}

TEST(BeakHitTest, SingleHitKindsAreFiniteAndBounded)
{
    const auto ctx = crowContext();
    AbacDsp::Random random{1234};
    std::array<float, BeakHit::kMaxLength> buffer{};
    std::array<float, BeakHit::kMaxContact> contact{};
    for (const auto kind : {BeakKind::Clap, BeakKind::Snap, BeakKind::Click})
    {
        const size_t n{BeakHit::render(buffer, contact, ctx.bird, kind, false, random, 96000.f)};
        const auto params = beakKindParams(kind);
        const float ts{std::sqrt(ctx.bird.timeScale)};
        EXPECT_EQ(n, static_cast<size_t>((6.f * params.decayS * ts + params.burstS * ts) * 96000.f) + 1);
        const auto hit = std::span{buffer}.first(n);
        EXPECT_TRUE(std::ranges::all_of(hit, [](const float v) { return std::isfinite(v); }));
        const float peak{std::ranges::max(hit, {}, [](const float v) { return std::abs(v); })};
        EXPECT_NEAR(std::abs(peak), 0.5f * params.level, 1e-5f);
    }
}

TEST(BeakHitTest, ClapRingsAtTheBeakModeFrequency)
{
    const auto ctx = crowContext();
    AbacDsp::Random random{3};
    std::array<float, BeakHit::kMaxLength> buffer{};
    std::array<float, BeakHit::kMaxContact> contact{};
    const size_t n{BeakHit::render(buffer, contact, ctx.bird, BeakKind::Clap, false, random, kFs)};
    std::vector<double> x(1u << 15, 0.0);
    const size_t skipContact{static_cast<size_t>(0.0006f * std::sqrt(ctx.bird.timeScale) * kFs) + 1};
    std::copy(buffer.begin() + static_cast<std::ptrdiff_t>(skipContact),
              buffer.begin() + static_cast<std::ptrdiff_t>(n), x.begin());
    std::vector<double> magnitude;
    AbacDsp::BasicFFT::realDataToMagnitude<double, AbacDsp::FftRectangularWindow>(x, magnitude);
    const auto peak = std::distance(magnitude.begin(), std::ranges::max_element(magnitude));
    const double peakHz{static_cast<double>(peak) * kFs / static_cast<double>(x.size())};
    EXPECT_NEAR(peakHz, ctx.bird.beakModeHz, 0.12 * ctx.bird.beakModeHz);
}

TEST(PercussionSlotTest, HitsStartAtTheirTimesAndTheSlotEndsAfterTheLast)
{
    const auto ctx = crowContext();
    const auto out = play(train(4, 10.f, 0.f), ctx);
    const auto hitStart = [&](const float seconds)
    {
        const auto i = static_cast<size_t>(seconds * ctx.bird.timeScale * kFs);
        return std::abs(out[i]) > 0.f && std::abs(out[i - 1]) < 1e-3f;
    };
    for (const float t : {0.1f, 0.2f, 0.3f})
    {
        EXPECT_TRUE(hitStart(t)) << t;
    }
    EXPECT_GT(out.size(), static_cast<size_t>(0.3f * ctx.bird.timeScale * kFs));
    EXPECT_LT(out.size(), static_cast<size_t>(0.4f * ctx.bird.timeScale * kFs));
}

TEST(PercussionSlotTest, TrainSecondsIsTheLastHitTheSlotPlays)
{
    const auto ctx = crowContext();
    const auto spec = train(6, 10.f, 0.3f);
    for (const uint64_t seed : {3u, 4u, 5u})
    {
        const float last{beakTrainSeconds(spec, ctx, {}, seed)};
        const auto out = play(spec, ctx, seed);
        const auto i = static_cast<size_t>(last * kFs);
        ASSERT_LT(i, out.size());
        EXPECT_GT(std::abs(out[i]), 0.f) << seed;
        EXPECT_LT(std::abs(out[i - 1]), 1e-3f) << seed;
    }
    EXPECT_NE(beakTrainSeconds(spec, ctx, {}, 3), beakTrainSeconds(spec, ctx, {}, 4));
}

TEST(PercussionSlotTest, TrainSecondsFollowsTheDurationModifier)
{
    const auto ctx = crowContext();
    auto spec = train(6, 10.f, 0.f);
    spec.duration = 0.5f;
    spec.timeUnit = BirdUnit::Absolute;
    ElementModifiers longer{};
    longer.durationMult = 2.f;
    EXPECT_NEAR(beakTrainSeconds(spec, ctx, {}, 1), 0.5f, 1e-5f);
    EXPECT_NEAR(beakTrainSeconds(spec, ctx, longer, 1), 1.f, 1e-5f);
}

TEST(PercussionSlotTest, StrengthListShapesTheTrain)
{
    const auto ctx = crowContext();
    auto spec = train(5, 10.f, 0.f);
    spec.strength.push(0.1f);
    spec.strength.push(1.f);
    const auto out = play(spec, ctx);
    const auto hitPeak = [&](const int hit)
    {
        const auto from = static_cast<size_t>(0.1f * static_cast<float>(hit) * ctx.bird.timeScale * kFs);
        const auto to = from + static_cast<size_t>(0.05f * kFs);
        return std::ranges::max(std::span{out}.subspan(from, to - from), {}, [](const float v) { return std::abs(v); });
    };
    EXPECT_LT(std::abs(hitPeak(0)), 0.3f * std::abs(hitPeak(4)));
}

TEST(PercussionSlotTest, SameSeedSameSound)
{
    const auto ctx = crowContext();
    EXPECT_EQ(play(train(6, 12.f, 0.2f), ctx, 5), play(train(6, 12.f, 0.2f), ctx, 5));
    EXPECT_NE(play(train(6, 12.f, 0.2f), ctx, 5), play(train(6, 12.f, 0.2f), ctx, 6));
}

TEST(PercussionSlotTest, PouchAddsItsResonance)
{
    auto ctx = crowContext();
    ctx.bird.pouchHz = 800.f;
    auto spec = train(3, 10.f, 0.f);
    const auto dry = play(spec, ctx);
    spec.pouch = 0.5f;
    const auto wet = play(spec, ctx);
    ASSERT_GE(wet.size(), dry.size());
    const auto energyNear = [](const std::vector<float>& x, const double hz)
    {
        double re{0.0};
        double im{0.0};
        for (size_t i = 0; i < x.size(); ++i)
        {
            re += x[i] * std::cos(2.0 * std::numbers::pi * hz * static_cast<double>(i) / kFs);
            im += x[i] * std::sin(2.0 * std::numbers::pi * hz * static_cast<double>(i) / kFs);
        }
        return re * re + im * im;
    };
    EXPECT_GT(energyNear(wet, 800.0), 2.0 * energyNear(dry, 800.0));
}

TEST(PercussionBankTest, StealsTheOldestBeyondThree)
{
    const auto ctx = crowContext();
    PercussionBank bank{kFs};
    for (int i = 0; i < 4; ++i)
    {
        bank.start(train(10, 12.f, 0.f), ctx, {}, static_cast<uint64_t>(i));
    }
    EXPECT_EQ(bank.soundingCount(), PercussionBank::kMaxEvents);
    for (int i = 0; i < 1000; ++i)
    {
        ASSERT_TRUE(std::isfinite(bank.step()));
    }
}

TEST(BirdEventQueueTest, KeepsStartOrderAndPushOrderOnTies)
{
    BirdEventQueue<8> queue;
    ASSERT_TRUE(queue.push({300, SyllableRef{0}, {}}));
    ASSERT_TRUE(queue.push({100, SyllableRef{1}, {}}));
    ASSERT_TRUE(queue.push({300, SyllableRef{2}, {}}));
    ASSERT_TRUE(queue.push({200, BeakSpec{}, {}}));
    EXPECT_EQ(queue.nextStart(), 100u);
    EXPECT_FALSE(queue.popDue(100).has_value());
    std::vector<size_t> order;
    while (const auto e = queue.popDue(1000))
    {
        order.push_back(std::holds_alternative<SyllableRef>(e->element) ? std::get<SyllableRef>(e->element).index : 99);
    }
    EXPECT_EQ(order, (std::vector<size_t>{1, 99, 0, 2}));
}

TEST(BirdEventQueueTest, DropsWhenFull)
{
    BirdEventQueue<2> queue;
    EXPECT_TRUE(queue.push({1, NoiseSpec{}, {}}));
    EXPECT_TRUE(queue.push({2, NoiseSpec{}, {}}));
    EXPECT_FALSE(queue.push({3, NoiseSpec{}, {}}));
    EXPECT_EQ(queue.size(), 2u);
    queue.clear();
    EXPECT_EQ(queue.size(), 0u);
    EXPECT_FALSE(queue.nextStart().has_value());
}
