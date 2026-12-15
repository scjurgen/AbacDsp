#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "gtest/gtest.h"

#include "Filters/TwinCabinet.h"
#include "ToneMeasurement.h"

namespace AbacDsp::Test
{
using measure::jaysTwinDocumentation;
using measure::measureSineGain;
using measure::toDb;

namespace
{
using Cabinet = BiquadCascade<kTwinCabinetSections>;

struct Case
{
    TwinCabinetType type;
    std::string_view name;
    std::string_view target;
    /// The fit numbers of documentation/JaysTwin/fit_cabinet.py, rounded up.
    double rmsTo8k;
    double worstTo8k;
    double rmsTo16k;
};

constexpr std::array<Case, kTwinCabinetTypes> kCases{{
    {TwinCabinetType::Jensen, "Jensen", "fm3_jensen.csv", 0.95, 4.8, 1.65},
    {TwinCabinetType::Bludotone, "Bludotone", "fm3_bludotone.csv", 1.10, 4.4, 1.15},
}};

std::vector<std::pair<double, double>> readTarget(const std::string_view name)
{
    std::ifstream file{jaysTwinDocumentation(name)};
    std::vector<std::pair<double, double>> curve;
    std::string line;
    while (std::getline(file, line))
    {
        if (line.empty() || line.front() == '#')
        {
            continue;
        }
        std::istringstream fields{line};
        double f = 0.0;
        double db = 0.0;
        fields >> f >> db;
        curve.emplace_back(f, db);
    }
    return curve;
}

Cabinet cabinetAt(const TwinCabinetType type, const float sampleRate)
{
    Cabinet cabinet;
    setTwinCabinet(cabinet, designTwinCabinet(type, sampleRate));
    return cabinet;
}

double cabinetDb(const Cabinet& cabinet, const double f, const double sampleRate)
{
    return toDb(std::abs(cabinet.response(f, sampleRate)));
}

/// Mean of the target in dB from 500 Hz to 2 kHz, where the fit's level puts the chain at 0 dB.
double passbandOf(const std::vector<std::pair<double, double>>& target)
{
    double sum = 0.0;
    size_t points = 0;
    for (const auto& [f, db] : target)
    {
        if (f >= 500.0 && f <= 2000.0)
        {
            sum += db;
            ++points;
        }
    }
    return sum / static_cast<double>(points);
}
}

TEST(TwinCabinetTest, EachTableFitsItsTarget)
{
    for (const Case& c : kCases)
    {
        const auto target = readTarget(c.target);
        ASSERT_EQ(target.size(), 57u) << c.name;
        const Cabinet cabinet = cabinetAt(c.type, 48000.0f);
        const double passband = passbandOf(target);
        double sum8 = 0.0;
        double sum16 = 0.0;
        double worst8 = 0.0;
        size_t n8 = 0;
        size_t n16 = 0;
        for (const auto& [f, db] : target)
        {
            if (f < 34.6)
            {
                continue;
            }
            const double e = cabinetDb(cabinet, f, 48000.0) + passband - db;
            sum16 += e * e;
            ++n16;
            if (f <= 8080.0)
            {
                sum8 += e * e;
                worst8 = std::max(worst8, std::abs(e));
                ++n8;
            }
        }
        EXPECT_LT(std::sqrt(sum8 / static_cast<double>(n8)), c.rmsTo8k) << c.name;
        EXPECT_LT(worst8, c.worstTo8k) << c.name;
        EXPECT_LT(std::sqrt(sum16 / static_cast<double>(n16)), c.rmsTo16k) << c.name;
    }
}

TEST(TwinCabinetTest, NoSubsonicBoostAndFallsAboveTheData)
{
    for (const Case& c : kCases)
    {
        const Cabinet cabinet = cabinetAt(c.type, 48000.0f);
        double passband = 0.0;
        for (int k = -6; k <= 6; ++k)
        {
            passband += cabinetDb(cabinet, 1000.0 * std::pow(2.0, k / 6.0), 48000.0) / 13.0;
        }
        EXPECT_NEAR(passband, 0.0, 0.2) << c.name;
        for (const double f : {5.0, 10.0, 15.0, 20.0})
        {
            EXPECT_LT(cabinetDb(cabinet, f, 48000.0), -10.0) << c.name << " " << f;
        }
        for (const double f : {17000.0, 19000.0, 23000.0})
        {
            EXPECT_LT(cabinetDb(cabinet, f, 48000.0), -35.0) << c.name << " " << f;
        }
    }
}

TEST(TwinCabinetTest, RunningCascadeMatchesItsResponse)
{
    for (const Case& c : kCases)
    {
        Cabinet cabinet = cabinetAt(c.type, 48000.0f);
        for (const double f : {60.0, 115.0, 350.0, 1600.0, 5000.0})
        {
            cabinet.reset();
            const double measured =
                measureSineGain([&cabinet](const float x) { return cabinet.step(x); }, f, 48000.0, 0.1, 0.5, 0.5);
            EXPECT_NEAR(toDb(measured), cabinetDb(cabinet, f, 48000.0), 0.01) << c.name << " " << f;
        }
    }
}

TEST(TwinCabinetTest, SwitchingExchangesTheWholeChain)
{
    Cabinet cabinet = cabinetAt(TwinCabinetType::Jensen, 48000.0f);
    const Cabinet bludotone = cabinetAt(TwinCabinetType::Bludotone, 48000.0f);
    setTwinCabinet(cabinet, designTwinCabinet(TwinCabinetType::Bludotone, 48000.0f));
    for (const double f : {40.0, 115.0, 800.0, 6800.0, 12000.0})
    {
        EXPECT_DOUBLE_EQ(cabinetDb(cabinet, f, 48000.0), cabinetDb(bludotone, f, 48000.0)) << f;
    }
    const Cabinet jensen = cabinetAt(TwinCabinetType::Jensen, 48000.0f);
    EXPECT_GT(cabinetDb(jensen, 40.0, 48000.0) - cabinetDb(bludotone, 40.0, 48000.0), 10.0);
    EXPECT_GT(cabinetDb(bludotone, 10000.0, 48000.0) - cabinetDb(jensen, 10000.0, 48000.0), 5.0);
}

TEST(TwinCabinetTest, OtherRatesKeepTheShapeBelowSixKilohertz)
{
    for (const Case& c : kCases)
    {
        const Cabinet at48 = cabinetAt(c.type, 48000.0f);
        for (const float fs : {44100.0f, 96000.0f})
        {
            const Cabinet other = cabinetAt(c.type, fs);
            double worst = 0.0;
            for (double f = 30.0; f <= 6000.0; f *= 1.05)
            {
                worst = std::max(worst,
                                 std::abs(cabinetDb(other, f, static_cast<double>(fs)) - cabinetDb(at48, f, 48000.0)));
            }
            EXPECT_LT(worst, 1.0) << c.name << " " << fs;
        }
    }
}

TEST(TwinCabinetTest, TheFitsPutTheChainAtZeroDbThroughTheirLevel)
{
    for (const Case& c : kCases)
    {
        const TwinCabinetFit& fit = twinCabinetFit(c.type);
        const TwinCabinetDesign design = designTwinCabinet(c.type, 48000.0f);
        Cabinet withLevel;
        setTwinCabinet(withLevel, design);
        Cabinet withoutLevel;
        for (size_t i = 0; i < kTwinCabinetSections; ++i)
        {
            withoutLevel.setSection(i, designBiquad(fit.sections[i], 48000.0f));
        }
        EXPECT_NEAR(cabinetDb(withLevel, 1000.0, 48000.0) - cabinetDb(withoutLevel, 1000.0, 48000.0),
                    static_cast<double>(fit.levelDb), 1e-4)
            << c.name;
    }
}

namespace
{
struct SideSpread
{
    double rmsDifference;
    double worstDifference;
    double worstMeanVersusFit;
    double passbandDifference;
};

SideSpread measureSides(const TwinCabinetType type)
{
    Cabinet left;
    setTwinCabinet(left, designTwinCabinet(type, TwinCabinetSide::Left, 48000.0f));
    Cabinet right;
    setTwinCabinet(right, designTwinCabinet(type, TwinCabinetSide::Right, 48000.0f));
    const Cabinet centre = cabinetAt(type, 48000.0f);
    SideSpread spread{};
    double sum = 0.0;
    size_t points = 0;
    double passbandLeft = 0.0;
    double passbandRight = 0.0;
    double passbandCentre = 0.0;
    size_t passbandPoints = 0;
    for (double f = 35.0; f <= 8000.0; f *= 1.02)
    {
        const double l = cabinetDb(left, f, 48000.0);
        const double r = cabinetDb(right, f, 48000.0);
        const double c = cabinetDb(centre, f, 48000.0);
        sum += (l - r) * (l - r);
        ++points;
        spread.worstDifference = std::max(spread.worstDifference, std::abs(l - r));
        spread.worstMeanVersusFit = std::max(spread.worstMeanVersusFit, std::abs(0.5 * (l + r) - c));
        if (f >= 500.0 && f <= 2000.0)
        {
            passbandLeft += l;
            passbandRight += r;
            passbandCentre += c;
            ++passbandPoints;
        }
    }
    spread.rmsDifference = std::sqrt(sum / static_cast<double>(points));
    spread.passbandDifference = std::max(std::abs(passbandLeft - passbandCentre), std::abs(passbandRight - passbandCentre)) /
                                static_cast<double>(passbandPoints);
    return spread;
}
}

TEST(TwinCabinetTest, TheTwoSidesDifferSlightly)
{
    for (const Case& c : kCases)
    {
        const SideSpread spread = measureSides(c.type);
        EXPECT_GT(spread.rmsDifference, 0.2) << c.name;
        EXPECT_LT(spread.rmsDifference, 0.8) << c.name;
        EXPECT_LT(spread.worstDifference, 2.5) << c.name;
    }
}

TEST(TwinCabinetTest, TheMeanOfBothSidesIsTheFit)
{
    for (const Case& c : kCases)
    {
        const SideSpread spread = measureSides(c.type);
        EXPECT_LT(spread.worstMeanVersusFit, 0.3) << c.name;
        EXPECT_LT(spread.passbandDifference, 0.02) << c.name;
    }
}

TEST(TwinCabinetTest, TheSidesKeepTheCornersOfTheFit)
{
    for (const Case& c : kCases)
    {
        Cabinet left;
        setTwinCabinet(left, designTwinCabinet(c.type, TwinCabinetSide::Left, 48000.0f));
        const Cabinet centre = cabinetAt(c.type, 48000.0f);
        for (const double f : {20.0, 30.0, 12000.0, 20000.0})
        {
            EXPECT_NEAR(cabinetDb(left, f, 48000.0), cabinetDb(centre, f, 48000.0), 0.5) << c.name << " " << f;
        }
    }
}
}
