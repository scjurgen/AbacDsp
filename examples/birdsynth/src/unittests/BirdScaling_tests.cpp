#include <array>
#include <cmath>
#include <gtest/gtest.h>

#include "impl/BirdScaling.h"

namespace
{
// The crow-caw preset's bird, as far as scaling reads it.
[[nodiscard]] BirdSpec crowSpec()
{
    BirdSpec spec{};
    spec.massKg = 0.5f;
    spec.tract.formants.push({0.6f, std::nullopt, 2.5f, -6.f});
    spec.tract.eq.push({2.537f, 0.f});
    spec.tract.eq.push({9.06f, -13.f});
    return spec;
}
}

TEST(BirdScalingTest, ReferenceBird)
{
    const auto b = resolveBird(BirdSpec{});
    EXPECT_NEAR(b.baseFrequencyHz, 4000.f, 1e-2f);
    EXPECT_NEAR(b.timeScale, 1.f, 1e-6f);
}

// L = 16.77 M^0.394 cm (Hinds and Calder 1971); 12 t gives about 6.8 m.
TEST(BirdScalingTest, HindsCalderTrachea)
{
    EXPECT_NEAR(BirdScaling::tracheaLength(12000.f), 6.78f, 0.0678f);
}

// Ten times the mass lowers the frequency by 10^-0.4 (Fletcher 2004).
TEST(BirdScalingTest, FletcherExponent)
{
    EXPECT_NEAR(BirdScaling::baseFrequency(0.2f) / BirdScaling::baseFrequency(0.02f), std::pow(10.f, -0.4f), 1e-6f);
}

TEST(BirdScalingTest, MonotonicInMass)
{
    constexpr std::array masses{0.001f, 0.01f, 0.1f, 1.f, 10.f, 100.f, 1000.f};
    for (size_t i = 1; i < masses.size(); ++i)
    {
        BirdSpec lighter{};
        lighter.massKg = masses[i - 1];
        BirdSpec heavier{};
        heavier.massKg = masses[i];
        const auto a = resolveBird(lighter);
        const auto b = resolveBird(heavier);
        EXPECT_LT(b.baseFrequencyHz, a.baseFrequencyHz);
        EXPECT_GT(b.timeScale, a.timeScale);
        EXPECT_GT(b.tracheaLengthM, a.tracheaLengthM);
        EXPECT_LT(b.beakModeHz, a.beakModeHz);
    }
}

TEST(BirdScalingTest, OverridesAndBending)
{
    BirdSpec spec{};
    spec.massKg = 100.f;
    spec.baseFrequencyHz = 9000.f;
    spec.scaling.timeExponent = 0.f;
    spec.tract.elongation = 3.f;
    spec.tract.oec.hz = 777.f;
    spec.beak.lengthM = 0.05f;
    const auto b = resolveBird(spec);
    EXPECT_FLOAT_EQ(b.baseFrequencyHz, 9000.f);
    EXPECT_FLOAT_EQ(b.timeScale, 1.f);
    EXPECT_NEAR(b.tracheaLengthM, 3.f * BirdScaling::tracheaLength(100.f), 1e-6f);
    EXPECT_FLOAT_EQ(b.oecHz, 777.f);
    EXPECT_FLOAT_EQ(b.beakLengthM, 0.05f);
}

TEST(BirdScalingTest, RelativeFormantsFollowTheBaseFrequency)
{
    BirdSpec spec{};
    spec.massKg = 2.f;
    spec.tract.formants.push({2.f, std::nullopt, 4.f, 0.f});
    spec.tract.formants.push({3000.f, BirdUnit::Absolute, 5.f, 0.f});
    const auto b = resolveBird(spec);
    EXPECT_NEAR(b.formants.items()[0].hz, 2.f * b.baseFrequencyHz, 1e-3f);
    EXPECT_FLOAT_EQ(b.formants.items()[0].q, 4.f);
    EXPECT_FLOAT_EQ(b.formants.items()[1].hz, 3000.f);
    EXPECT_FLOAT_EQ(resolveBird(spec, BirdUnit::Absolute).formants.items()[0].hz, 2.f);
}

TEST(BirdScalingTest, EqPointsRelativeAndAbsolute)
{
    BirdSpec spec{};
    spec.massKg = 2.f;
    spec.tract.eq.push({2.f, -3.f});
    spec.tract.eq.push({4.f, -9.f});
    const auto b = resolveBird(spec);
    EXPECT_NEAR(b.eq.items()[0].freq, 2.f * b.baseFrequencyHz, 1e-3f);
    EXPECT_NEAR(b.eq.items()[1].freq, 4.f * b.baseFrequencyHz, 1e-3f);
    EXPECT_FLOAT_EQ(b.eq.items()[1].db, -9.f);

    BirdSpec absolute{};
    absolute.tract.eqUnit = BirdUnit::Absolute;
    absolute.tract.eq.push({3000.f, -6.f});
    EXPECT_FLOAT_EQ(resolveBird(absolute).eq.items()[0].freq, 3000.f);
    EXPECT_TRUE(resolveBird(BirdSpec{}).eq.empty());
    EXPECT_FLOAT_EQ(resolveBird(BirdSpec{}).syrinx.roughnessBandwidth, 0.5f);
}

// Values printed by the Python reference (scaling.resolve_bird) for the crow-caw preset and two masses.
TEST(BirdScalingTest, MatchesThePythonReference)
{
    const auto crow = resolveBird(crowSpec());
    EXPECT_NEAR(crow.baseFrequencyHz, 1103.78373f, 1e-3f);
    EXPECT_NEAR(crow.timeScale, 1.90365394f, 1e-5f);
    EXPECT_NEAR(crow.tracheaLengthM, 0.12762250f, 1e-6f);
    EXPECT_NEAR(crow.tracheaLossHz, 6207.56746f, 1e-2f);
    EXPECT_NEAR(crow.oecHz, 1103.78373f, 1e-3f);
    EXPECT_NEAR(crow.beakLengthM, 0.03508821f, 1e-6f);
    EXPECT_NEAR(crow.beakResonanceHz, 2443.84062f, 1e-2f);
    EXPECT_NEAR(crow.beakModeHz, 2924.01774f, 1e-2f);
    EXPECT_NEAR(crow.formants.items()[0].hz, 662.27024f, 1e-3f);
    EXPECT_NEAR(crow.eq.items()[0].freq, 2800.29932f, 1e-2f);
    EXPECT_NEAR(crow.eq.items()[1].freq, 10000.28059f, 1e-2f);

    BirdSpec tiny{};
    tiny.massKg = 0.006f;
    const auto t = resolveBird(tiny);
    EXPECT_NEAR(t.baseFrequencyHz, 6474.57833f, 1e-2f);
    EXPECT_NEAR(t.timeScale, 0.78600309f, 1e-6f);
    EXPECT_NEAR(t.tracheaLengthM, 0.02234213f, 1e-6f);
    EXPECT_NEAR(t.beakModeHz, 6111.05879f, 1e-2f);

    BirdSpec giant{};
    giant.massKg = 400.f;
    const auto g = resolveBird(giant);
    EXPECT_NEAR(g.baseFrequencyHz, 76.14616f, 1e-4f);
    EXPECT_NEAR(g.timeScale, 7.24779664f, 1e-5f);
    EXPECT_NEAR(g.tracheaLengthM, 1.77723435f, 1e-5f);
    EXPECT_NEAR(g.beakModeHz, 959.69155f, 1e-3f);
}

TEST(BirdScalingTest, BendScalesTheMass)
{
    BirdSpec spec{};
    spec.massKg = 0.5f;
    const auto plain = resolveBird(spec);
    const auto bent = resolveBird(bendBirdSpec(spec, 2.f));
    EXPECT_FLOAT_EQ(bent.massKg, 1.f);
    EXPECT_NEAR(bent.baseFrequencyHz / plain.baseFrequencyHz, std::pow(2.f, BirdScaling::kFrequencyExponent), 1e-5f);
    EXPECT_NEAR(bent.timeScale / plain.timeScale, std::pow(2.f, BirdScaling::kTimeExponent), 1e-5f);
    EXPECT_NEAR(bent.tracheaLengthM / plain.tracheaLengthM, std::pow(2.f, BirdScaling::kTracheaExponent), 1e-5f);
    EXPECT_NEAR(bent.beakLengthM / plain.beakLengthM, std::cbrt(2.f), 1e-5f);
}

TEST(BirdScalingTest, BendScalesExplicitOverridesLikeTheirLaw)
{
    BirdSpec spec{};
    spec.massKg = 0.5f;
    spec.baseFrequencyHz = 1000.f;
    spec.timeScale = 2.f;
    spec.tract.tracheaLengthM = 0.4f;
    spec.beak.lengthM = 0.19f;
    spec.beak.resonanceHz = 900.f;
    spec.beak.modeHz = 1700.f;
    const auto bentSpec = bendBirdSpec(spec, 8.f);
    const auto bent = resolveBird(bentSpec);
    EXPECT_NEAR(bent.baseFrequencyHz, 1000.f * std::pow(8.f, BirdScaling::kFrequencyExponent), 1e-2f);
    EXPECT_NEAR(bent.timeScale, 2.f * std::pow(8.f, BirdScaling::kTimeExponent), 1e-5f);
    EXPECT_NEAR(bent.tracheaLengthM, 0.4f * std::pow(8.f, BirdScaling::kTracheaExponent), 1e-5f);
    EXPECT_NEAR(bent.beakLengthM, 0.38f, 1e-5f);
    EXPECT_NEAR(bent.beakResonanceHz, 450.f, 1e-2f);
    EXPECT_NEAR(bent.beakModeHz, 1700.f / std::sqrt(2.f), 1e-2f);
    EXPECT_FLOAT_EQ(resolveBird(bendBirdSpec(spec, 1.f)).baseFrequencyHz, 1000.f);
}
