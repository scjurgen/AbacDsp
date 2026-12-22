#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <iostream>
#include <numbers>
#include <string>
#include <string_view>

#include "Modulation/Flutter.h"
#include "Numbers/Approximation.h"
#include "Numbers/FastTrig.h"

namespace
{

using Approximation::DomainMinusOneToOne;
using Approximation::DomainMinusPiHalfToPiHalf;
using Approximation::DomainMinusPiToPi;

using Evaluate = float (*)(float) noexcept;

enum class Target
{
    Sine,
    Cosine
};

/// Operations per call as written in the source; subtractions count as additions.
struct Cost
{
    int constants;
    int multiplications;
    int additions;
    std::string_view other;
};

struct Routine
{
    std::string_view name;
    Target target;
    Cost cost;
    double halfRange;
    Evaluate radians;
    Evaluate normalised;
};

/// One figure: `evaluate` takes inputs in ±inputRange, each standing for the angle scale * input.
struct Curve
{
    std::string name;
    Evaluate evaluate;
    double inputRange;
    double scale;
};

constexpr double kHalfPi = 0.5 * std::numbers::pi;
constexpr double kPi = std::numbers::pi;
constexpr int kCurveSteps = 4000;
constexpr int kErrorSteps = 2'000'000;

constexpr Cost kFastSinCosCost{13, 12, 11, "1 abs;1 compare;2 select;1 copysign;1 negate"};

float fastSinCosSine(const float x) noexcept
{
    return AbacDsp::fastSinCos(x).sine;
}

float fastSinCosCosine(const float x) noexcept
{
    return AbacDsp::fastSinCos(x).cosine;
}

constexpr auto kRoutines = std::to_array<Routine>({
    {"remezSinP3",
     Target::Sine,
     {2, 3, 1, ""},
     kHalfPi,
     &Approximation::remezSinP3<DomainMinusPiHalfToPiHalf>,
     &Approximation::remezSinP3<DomainMinusOneToOne>},
    {"remezSinP5",
     Target::Sine,
     {3, 4, 2, ""},
     kHalfPi,
     &Approximation::remezSinP5<DomainMinusPiHalfToPiHalf>,
     &Approximation::remezSinP5<DomainMinusOneToOne>},
    {"remezCosP4",
     Target::Cosine,
     {3, 3, 2, ""},
     kHalfPi,
     &Approximation::remezCosP4<DomainMinusPiHalfToPiHalf>,
     &Approximation::remezCosP4<DomainMinusOneToOne>},
    {"remezCosP6",
     Target::Cosine,
     {4, 4, 3, ""},
     kHalfPi,
     &Approximation::remezCosP6<DomainMinusPiHalfToPiHalf>,
     &Approximation::remezCosP6<DomainMinusOneToOne>},
    {"remezFullSinP5",
     Target::Sine,
     {3, 4, 2, ""},
     kPi,
     &Approximation::remezFullSinP5<DomainMinusPiToPi>,
     &Approximation::remezFullSinP5<DomainMinusOneToOne>},
    {"remezFullSinP7",
     Target::Sine,
     {4, 5, 3, ""},
     kPi,
     &Approximation::remezFullSinP7<DomainMinusPiToPi>,
     &Approximation::remezFullSinP7<DomainMinusOneToOne>},
    {"remezFullSinP9",
     Target::Sine,
     {5, 6, 4, ""},
     kPi,
     &Approximation::remezFullSinP9<DomainMinusPiToPi>,
     &Approximation::remezFullSinP9<DomainMinusOneToOne>},
    {"remezFullCosP6",
     Target::Cosine,
     {4, 4, 3, ""},
     kPi,
     &Approximation::remezFullCosP6<DomainMinusPiToPi>,
     &Approximation::remezFullCosP6<DomainMinusOneToOne>},
    {"remezFullCosP8",
     Target::Cosine,
     {5, 5, 4, ""},
     kPi,
     &Approximation::remezFullCosP8<DomainMinusPiToPi>,
     &Approximation::remezFullCosP8<DomainMinusOneToOne>},
    {"remezFullCosP10",
     Target::Cosine,
     {6, 6, 5, ""},
     kPi,
     &Approximation::remezFullCosP10<DomainMinusPiToPi>,
     &Approximation::remezFullCosP10<DomainMinusOneToOne>},
    {"remezFullCosAbsFoldP4",
     Target::Cosine,
     {5, 4, 4, "1 abs;one constant is 0"},
     kPi,
     &Approximation::remezFullCosAbsFoldP4<DomainMinusPiToPi>,
     &Approximation::remezFullCosAbsFoldP4<DomainMinusOneToOne>},
    {"remezFullCosAbsFoldP6",
     Target::Cosine,
     {7, 6, 6, "1 abs;one constant is 0"},
     kPi,
     &Approximation::remezFullCosAbsFoldP6<DomainMinusPiToPi>,
     &Approximation::remezFullCosAbsFoldP6<DomainMinusOneToOne>},
    {"FlutterLfo_fastCos", Target::Cosine, {3, 4, 2, "1 abs"}, kPi, &AbacDsp::FlutterLfo::fastCos, nullptr},
    {"fastSinCos_sine", Target::Sine, kFastSinCosCost, kPi, &fastSinCosSine, nullptr},
    {"fastSinCos_cosine", Target::Cosine, kFastSinCosCost, kPi, &fastSinCosCosine, nullptr},
});

[[nodiscard]] double ideal(const Target target, const double angle)
{
    return target == Target::Sine ? std::sin(angle) : std::cos(angle);
}

[[nodiscard]] double maxError(const Target target, const Curve& curve)
{
    double worst = 0.0;
    for (int i = 0; i <= kErrorSteps; ++i)
    {
        const auto x = static_cast<float>(curve.inputRange * (2.0 * i / kErrorSteps - 1.0));
        const double reference = ideal(target, curve.scale * static_cast<double>(x));
        worst = std::max(worst, std::abs(static_cast<double>(curve.evaluate(x)) - reference));
    }
    return worst;
}

void writeData(const Routine& routine, const Curve& curve, const double worst, const std::filesystem::path& directory)
{
    std::ofstream out{directory / std::format("{}.txt", curve.name)};
    out << std::format("name {}\nfunction {}\n", curve.name, routine.target == Target::Sine ? "sin" : "cos");
    out << std::format("constants {}\nmultiplications {}\nadditions {}\n", routine.cost.constants,
                       routine.cost.multiplications, routine.cost.additions);
    out << std::format("other {}\nhalfrange {}\nscale {}\n", routine.cost.other, curve.inputRange, curve.scale);
    out << std::format("maxerror {:.2e}\ndata\n", worst);
    for (int i = 0; i <= kCurveSteps; ++i)
    {
        const auto x = static_cast<float>(curve.inputRange * (2.0 * i / kCurveSteps - 1.0));
        const double reference = ideal(routine.target, curve.scale * static_cast<double>(x));
        const auto approximation = static_cast<double>(curve.evaluate(x));
        out << std::format("{} {} {} {}\n", x, reference, approximation, approximation - reference);
    }
}

[[nodiscard]] double measureAndWrite(const Routine& routine, const Curve& curve, const std::filesystem::path& directory)
{
    const double worst = maxError(routine.target, curve);
    writeData(routine, curve, worst, directory);
    return worst;
}

} // namespace

int main(const int argc, const char* const argv[])
{
    if (argc != 2)
    {
        std::cerr << "usage: ApproximationsExplore <output-directory>\n";
        return EXIT_FAILURE;
    }
    const std::filesystem::path directory{argv[1]};
    std::filesystem::create_directories(directory);

    std::cout << "| Routine | Max error, radians | Max error, [-1, 1] |\n|---|---|---|\n";
    for (const auto& routine : kRoutines)
    {
        const Curve radians{std::string{routine.name}, routine.radians, routine.halfRange, 1.0};
        const double worst = measureAndWrite(routine, radians, directory);
        std::string unitError{"-"};
        if (routine.normalised != nullptr)
        {
            const Curve unit{std::format("{}_pm1", routine.name), routine.normalised, 1.0, routine.halfRange};
            unitError = std::format("{:.2e}", measureAndWrite(routine, unit, directory));
        }
        std::cout << std::format("| {} | {:.2e} | {} |\n", routine.name, worst, unitError);
    }
    return EXIT_SUCCESS;
}
