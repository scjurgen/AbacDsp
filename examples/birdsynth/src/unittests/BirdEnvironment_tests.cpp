#include <cmath>
#include <gtest/gtest.h>
#include <iostream>
#include <memory>
#include <numbers>
#include <vector>

#include "Filters/Biquad.h"
#include "Reverbs/ModulationDelayNoFeedback.h"
#include "impl/BirdEngine.h"
#include "impl/BirdEnvironment.h"

namespace
{
constexpr float kFs{48000.f};

/// Left wet impulse response of the reverb, after the wet gain has settled.
[[nodiscard]] std::vector<float> impulseResponse(const BirdEnvironment environment, const ReverbShape& shape)
{
    const auto reverb = std::make_unique<BirdReverb>(kFs);
    reverb->setEnvironment(environment);
    reverb->setShape(shape);
    for (size_t i = 0; i < static_cast<size_t>(0.5f * kFs); ++i)
    {
        static_cast<void>(reverb->step(0.f));
    }
    std::vector<float> out(static_cast<size_t>(birdReverbImpulseSeconds(environment, shape) * kFs));
    for (size_t i = 0; i < out.size(); ++i)
    {
        out[i] = reverb->step(i == 0 ? 1.f : 0.f).first;
    }
    return out;
}

[[nodiscard]] double energyDb(const std::vector<float>& x, const size_t from = 0)
{
    double sum{1e-30};
    for (size_t i = from; i < x.size(); ++i)
    {
        sum += static_cast<double>(x[i]) * x[i];
    }
    return 10.0 * std::log10(sum);
}

[[nodiscard]] std::vector<float> bandPassed(std::vector<float> x, const float lowHz, const float highHz)
{
    AbacDsp::Biquad<AbacDsp::BiquadFilterType::HighPass> highPass{};
    AbacDsp::Biquad<AbacDsp::BiquadFilterType::LowPass> lowPass{};
    highPass.computeCoefficients(kFs, lowHz, 0.7071f, 0.f);
    lowPass.computeCoefficients(kFs, highHz, 0.7071f, 0.f);
    for (auto& v : x)
    {
        v = lowPass.singleStepLowPass(highPass.singleStepHighPass(v));
    }
    return x;
}
}

TEST(BirdReverbTest, WetEnergyFollowsTheShape)
{
    for (const auto environment : {BirdEnvironment::Forest, BirdEnvironment::Cave})
    {
        const double unit{energyDb(impulseResponse(environment, {}))};
        EXPECT_NEAR(unit, 0.0, 1.5);
        for (const float factor : {0.25f, 0.5f, 2.f, 4.f})
        {
            EXPECT_NEAR(energyDb(impulseResponse(environment, {.size = factor})), unit, 1.5) << "size " << factor;
            EXPECT_NEAR(energyDb(impulseResponse(environment, {.decay = factor})), unit, 1.5) << "decay " << factor;
        }
    }
}

TEST(BirdReverbTest, WetEnergyAtTheExtremes)
{
    const double unit{energyDb(impulseResponse(BirdEnvironment::Forest, {}))};
    for (const ReverbShape shape :
         {ReverbShape{.size = 0.1f}, ReverbShape{.size = 10.f}, ReverbShape{.decay = 0.1f}, ReverbShape{.decay = 10.f},
          ReverbShape{.size = 10.f, .decay = 0.1f}, ReverbShape{.size = 0.1f, .decay = 10.f}})
    {
        const double db{energyDb(impulseResponse(BirdEnvironment::Forest, shape))};
        std::cout << "forest size " << shape.size << " decay " << shape.decay << ": " << db - unit << " dB\n";
        EXPECT_NEAR(db, unit, 1.5) << "size " << shape.size << " decay " << shape.decay;
    }
}

TEST(BirdReverbTest, ShapeTableIsZeroAtUnitAndClampedOutside)
{
    for (const auto environment :
         {BirdEnvironment::Open, BirdEnvironment::Forest, BirdEnvironment::ReedBed, BirdEnvironment::Cave})
    {
        EXPECT_NEAR(reverbShapeEnergyDb(environment, {}), 0.f, 1e-3f);
        EXPECT_FLOAT_EQ(reverbShapeEnergyDb(environment, {.size = 20.f, .decay = 0.01f}),
                        reverbShapeEnergyDb(environment, {.size = 10.f, .decay = 0.1f}));
    }
    EXPECT_FLOAT_EQ(reverbShapeEnergyDb(BirdEnvironment::None, {.size = 4.f}), 0.f);
}

TEST(BirdReverbTest, ToneChangesTheHighTail)
{
    const auto highTailDb = [](const float octaves)
    {
        const auto band =
            bandPassed(impulseResponse(BirdEnvironment::Forest, {.toneOctaves = octaves}), 4000.f, 8000.f);
        return energyDb(band, static_cast<size_t>(0.1f * kFs));
    };
    const double dark{highTailDb(-3.f)};
    const double bright{highTailDb(3.f)};
    std::cout << "forest 4-8 kHz tail, tone +3 vs -3 oct: " << bright - dark << " dB\n";
    EXPECT_GT(bright - dark, 6.0);
}

// One modulated line with the reverb's settings at the fastest line speed: a slight, not inaudible, pitch bend.
TEST(BirdReverbTest, ModulationBendsThePitchByAboutTwoCents)
{
    constexpr float kToneHz{1000.f};
    constexpr float kFastestLineFactor{1.2f};
    AbacDsp::ModulationDelayNoFeedback<48000> line{kFs};
    line.setChangeSizeMode(AbacDsp::ChangeSizeMode::HARDSWITCH);
    line.setSize(4800);
    line.setModDepth(BirdReverb::kModulationDepth);
    line.setModSpeed(BirdReverb::kModulationSpeedHz * kFastestLineFactor);
    const auto total = static_cast<size_t>(12.f * kFs);
    std::vector<double> crossings{};
    float previous{0.f};
    for (size_t i = 0; i < total; ++i)
    {
        const float in{std::sin(2.f * std::numbers::pi_v<float> * kToneHz * static_cast<float>(i % 48000) / kFs)};
        const float out{line.step(in)};
        if (i > static_cast<size_t>(3.f * kFs) && previous < 0.f && out >= 0.f)
        {
            crossings.push_back(static_cast<double>(i) - static_cast<double>(out) / (out - previous));
        }
        previous = out;
    }
    constexpr size_t kPeriods{20};
    double maxCents{0.0};
    for (size_t i = kPeriods; i < crossings.size(); ++i)
    {
        const double hz{static_cast<double>(kPeriods) * kFs / (crossings[i] - crossings[i - kPeriods])};
        maxCents = std::max(maxCents, std::abs(1200.0 * std::log2(hz / kToneHz)));
    }
    std::cout << "peak modulation pitch deviation: " << maxCents << " cents\n";
    EXPECT_LT(maxCents, 2.2);
    EXPECT_GT(maxCents, 0.5);
}

TEST(BirdDistanceBalanceTest, ReferenceDistanceKeepsTheMix)
{
    const auto [dry, wet] = BirdEngine::distanceBalance(0.3f, BirdEngine::kReferenceDistanceM);
    EXPECT_NEAR(dry, 0.7f, 1e-6f);
    EXPECT_NEAR(wet, 0.3f, 1e-6f);
}

TEST(BirdDistanceBalanceTest, FartherIsWetterAtConstantPower)
{
    const float power{0.7f * 0.7f + 0.3f * 0.3f};
    float previousRatio{0.f};
    for (const float meters : {1.f, 5.f, 10.f, 40.f, 200.f})
    {
        const auto [dry, wet] = BirdEngine::distanceBalance(0.3f, meters);
        EXPECT_NEAR(10.f * std::log10((dry * dry + wet * wet) / power), 0.f, 0.5f) << meters;
        EXPECT_GT(wet / dry, previousRatio) << meters;
        previousRatio = wet / dry;
    }
    const auto [dry, wet] = BirdEngine::distanceBalance(0.3f, 200.f);
    EXPECT_NEAR(20.f * std::log10(wet / dry), 20.f * std::log10(0.3f / (0.7f * 0.05f)), 1e-3f);
}

TEST(BirdDistanceBalanceTest, NoMixStaysDry)
{
    for (const float meters : {0.f, 1.f, 200.f})
    {
        const auto [dry, wet] = BirdEngine::distanceBalance(0.f, meters);
        EXPECT_FLOAT_EQ(dry, 1.f) << meters;
        EXPECT_FLOAT_EQ(wet, 0.f) << meters;
    }
}
