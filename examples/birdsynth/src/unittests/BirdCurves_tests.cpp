#include <array>
#include <cmath>
#include <gtest/gtest.h>
#include <vector>

#include "impl/BirdCurves.h"

namespace
{
[[nodiscard]] BirdCurve curveOf(const std::vector<CurvePoint>& points, const CurveShape shape)
{
    const auto curve = BirdCurve::create(points, shape);
    EXPECT_TRUE(curve.has_value());
    return curve.value_or(BirdCurve{});
}

// The crow caw pitch contour, sampled by the Python reference (curves.evaluate_points).
const std::vector<CurvePoint> kCaw{{0.f, 0.29f}, {0.15f, 0.322f}, {0.35f, 0.318f}, {1.f, 0.25f}};
constexpr std::array kTimes{0.f, 0.1f, 0.15f, 0.2f, 0.5f, 0.9f, 1.f};
}

TEST(BirdCurveTest, ConstantHoldsEverywhere)
{
    const BirdCurve curve{0.5f};
    for (const float t : {-1.f, 0.f, 0.3f, 1.f, 2.f})
    {
        EXPECT_FLOAT_EQ(curve.at(t), 0.5f);
    }
}

TEST(BirdCurveTest, LinearEndpointsAndHold)
{
    const auto curve = curveOf({{0.2f, 1.f}, {0.8f, 3.f}}, CurveShape::Linear);
    EXPECT_FLOAT_EQ(curve.at(0.f), 1.f);
    EXPECT_FLOAT_EQ(curve.at(0.5f), 2.f);
    EXPECT_FLOAT_EQ(curve.at(1.f), 3.f);
}

TEST(BirdCurveTest, ExpIsGeometric)
{
    EXPECT_NEAR(curveOf({{0.f, 1.f}, {1.f, 4.f}}, CurveShape::Exp).at(0.5f), 2.f, 1e-6f);
}

TEST(BirdCurveTest, SmoothIsMonotonicWithZeroSlopeAtTheEnds)
{
    const auto curve = curveOf({{0.f, 0.f}, {1.f, 1.f}}, CurveShape::Smooth);
    float previous{curve.at(0.f)};
    for (int i = 1; i <= 1000; ++i)
    {
        const float value{curve.at(static_cast<float>(i) / 1000.f)};
        EXPECT_GE(value, previous - 1e-7f);
        previous = value;
    }
    EXPECT_LT(curve.at(0.001f) - curve.at(0.f), 1e-5f);
}

TEST(BirdCurveTest, StepHoldsUntilTheNextPoint)
{
    const auto curve = curveOf({{0.f, 1.f}, {0.5f, 2.f}}, CurveShape::Step);
    const std::array expected{1.f, 1.f, 2.f, 2.f, 2.f};
    for (size_t i = 0; i < expected.size(); ++i)
    {
        EXPECT_FLOAT_EQ(curve.at(static_cast<float>(i) / 4.f), expected[i]) << "at " << i;
    }
}

TEST(BirdCurveTest, MatchesThePythonReferenceForEveryShape)
{
    const std::array<std::pair<CurveShape, std::array<float, 7>>, 4> expected{{
        {CurveShape::Linear, {0.29f, 0.3113333f, 0.322f, 0.321f, 0.3023077f, 0.2604615f, 0.25f}},
        {CurveShape::Exp, {0.29f, 0.3109591f, 0.322f, 0.3209953f, 0.3008255f, 0.2594269f, 0.25f}},
        {CurveShape::Smooth, {0.29f, 0.314f, 0.322f, 0.3214142f, 0.3094494f, 0.2538945f, 0.25f}},
        {CurveShape::Step, {0.29f, 0.29f, 0.322f, 0.322f, 0.318f, 0.318f, 0.25f}},
    }};
    for (const auto& [shape, values] : expected)
    {
        const auto curve = curveOf(kCaw, shape);
        for (size_t i = 0; i < kTimes.size(); ++i)
        {
            EXPECT_NEAR(curve.at(kTimes[i]), values[i], 2e-6f)
                << "shape " << static_cast<int>(shape) << " at " << kTimes[i];
        }
    }
}

TEST(BirdCurveTest, RejectsWhatThePythonReferenceRejects)
{
    EXPECT_FALSE(BirdCurve::create({}, CurveShape::Linear).has_value());
    const std::array<CurvePoint, 2> decreasing{{{1.f, 0.f}, {0.f, 1.f}}};
    EXPECT_FALSE(BirdCurve::create(decreasing).has_value());
    const std::array<CurvePoint, 2> negative{{{0.f, -1.f}, {1.f, 1.f}}};
    EXPECT_FALSE(BirdCurve::create(negative, CurveShape::Exp).has_value());
    const std::array<CurvePoint, BirdCurve::kMaxPoints + 1> tooMany{};
    EXPECT_FALSE(BirdCurve::create(tooMany).has_value());
}

TEST(BirdCurveTest, SinglePointIsConstant)
{
    const std::array<CurvePoint, 1> single{{{0.4f, 3.f}}};
    const auto curve = BirdCurve::create(single);
    ASSERT_TRUE(curve.has_value());
    EXPECT_FLOAT_EQ(curve->at(0.f), 3.f);
    EXPECT_FLOAT_EQ(curve->at(1.f), 3.f);
    EXPECT_FLOAT_EQ(curve->maxValue(), 3.f);
}

TEST(BirdCurveTest, PeriodicShapesStayWithinUnitRange)
{
    for (const auto shape : {ModShape::Sine, ModShape::Triangle, ModShape::Saw, ModShape::SawDown, ModShape::Square})
    {
        for (int i = 0; i < 1000; ++i)
        {
            const float value{periodic(shape, 3.0 * i / 999.0)};
            EXPECT_LE(value, 1.f + 1e-6f);
            EXPECT_GE(value, -1.f - 1e-6f);
        }
    }
    EXPECT_FLOAT_EQ(periodic(ModShape::Triangle, 0.5), 1.f);
    EXPECT_FLOAT_EQ(periodic(ModShape::Saw, 0.25), -0.5f);
    EXPECT_FLOAT_EQ(periodic(ModShape::SawDown, 0.25), 0.5f);
    EXPECT_FLOAT_EQ(periodic(ModShape::Square, 0.75), -1.f);
    EXPECT_NEAR(periodic(ModShape::Sine, 0.25), 1.f, 1e-6f);
}
