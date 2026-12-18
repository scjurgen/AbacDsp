#include <algorithm>
#include <cmath>
#include <numbers>

#include "gtest/gtest.h"

#include "Numbers/FastTrig.h"

namespace AbacDsp::Test
{

TEST(FastTrig, SineAndCosineOverTheCircle)
{
    float worst = 0.f;
    for (int i = -100000; i <= 100000; ++i)
    {
        const auto angle = static_cast<float>(std::numbers::pi * i / 100000.0);
        const auto [sine, cosine] = fastSinCos(angle);
        worst = std::max({worst, std::abs(sine - std::sin(angle)), std::abs(cosine - std::cos(angle))});
    }
    EXPECT_LT(worst, 1e-6f);
}

TEST(FastTrig, ArctangentInEveryQuadrant)
{
    float worst = 0.f;
    for (int i = -20000; i <= 20000; ++i)
    {
        const double angle = std::numbers::pi * i / 20001.0;
        for (const double radius : {1e-12, 1.0, 1e6})
        {
            const auto x = static_cast<float>(radius * std::cos(angle));
            const auto y = static_cast<float>(radius * std::sin(angle));
            worst = std::max(worst, std::abs(fastAtan2(y, x) - std::atan2(y, x)));
        }
    }
    EXPECT_LT(worst, 1e-6f);
    EXPECT_EQ(fastAtan2(0.f, 0.f), 0.f);
}
}
