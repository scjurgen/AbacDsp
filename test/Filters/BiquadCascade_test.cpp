#include <array>
#include <cmath>
#include <numbers>

#include "gtest/gtest.h"

#include "Filters/BiquadCascade.h"
#include "ToneMeasurement.h"

namespace AbacDsp::Test
{
using measure::measureSineGain;
using measure::toDb;

namespace
{
constexpr float kSampleRate{48000.0f};

BiquadSection firstOrderHighpass(const double cornerHz, const double sampleRate)
{
    const double tau = 1.0 / (2.0 * std::numbers::pi * cornerHz);
    return bilinearSection(AnalogSection{0.0, tau, 0.0, 1.0, tau, 0.0}, 2.0 * sampleRate);
}
}

TEST(BiquadCascadeTest, ResponseIsTheProductOfItsSections)
{
    const std::array<BiquadDesign, 3> designs{{{BiquadFilterType::HighPass, 100.0f, 0.9f, 0.0f},
                                               {BiquadFilterType::Peak, 2400.0f, 2.0f, 5.0f},
                                               {BiquadFilterType::LowPass, 5000.0f, 0.8f, 0.0f}}};
    BiquadCascade<4> cascade;
    for (size_t i = 0; i < designs.size(); ++i)
    {
        cascade.setSection(i, designBiquad(designs[i], kSampleRate));
    }
    const BiquadSection highpass = firstOrderHighpass(80.0, kSampleRate);
    cascade.setSection(3, highpass);
    for (const double f : {50.0, 100.0, 1000.0, 2400.0, 6000.0})
    {
        double sumDb = toDb(std::abs(biquadSectionResponse(highpass, f, kSampleRate)));
        for (const BiquadDesign& d : designs)
        {
            sumDb += toDb(std::abs(biquadSectionResponse(designBiquad(d, kSampleRate), f, kSampleRate)));
        }
        EXPECT_NEAR(toDb(std::abs(cascade.response(f, kSampleRate))), sumDb, 1e-9) << f;
        cascade.reset();
        const double measured =
            measureSineGain([&cascade](const float x) { return cascade.step(x); }, f, kSampleRate, 0.1, 0.3, 0.5);
        EXPECT_NEAR(toDb(measured), sumDb, 0.01) << f;
    }
}

TEST(BiquadCascadeTest, DefaultSectionsPassThrough)
{
    BiquadCascade<3> cascade;
    for (int i = 0; i < 100; ++i)
    {
        const float x = 0.01f * static_cast<float>(i) - 0.3f;
        EXPECT_EQ(cascade.step(x), x);
    }
}

TEST(BiquadCascadeTest, SectionsAreReadBackAsSet)
{
    BiquadCascade<2> cascade;
    const BiquadSection section = designBiquad({BiquadFilterType::LowPass, 1000.0f, 0.7f, 0.0f}, kSampleRate);
    cascade.setSection(1, section);
    EXPECT_EQ(cascade.getSection(1).b0, section.b0);
    EXPECT_EQ(cascade.getSection(1).a1, section.a1);
    EXPECT_EQ(cascade.getSection(1).a2, section.a2);
    EXPECT_EQ(cascade.getSection(0).b0, 1.0f);
}

TEST(BiquadCascadeTest, ResetReturnsToTheRestState)
{
    BiquadCascade<2> cascade;
    cascade.setSection(0, designBiquad({BiquadFilterType::LowPass, 300.0f, 2.0f, 0.0f}, kSampleRate));
    cascade.setSection(1, designBiquad({BiquadFilterType::Peak, 900.0f, 4.0f, 9.0f}, kSampleRate));
    for (int i = 0; i < 500; ++i)
    {
        static_cast<void>(cascade.step(i % 7 == 0 ? 1.0f : -0.3f));
    }
    cascade.reset();
    for (int i = 0; i < 100; ++i)
    {
        EXPECT_EQ(cascade.step(0.0f), 0.0f);
    }
}
}
