#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>

namespace AbacDsp
{

/**
 * @ingroup generators
 * @brief Labial oscillator normal form of the avian syrinx, with the tonality and effort control mapping.
 *
 * In warped time tau = gamma t: x' = v, v' = -alpha - beta x + x² - x³ - x² v - x v. alpha (air sac pressure) and
 * beta (labial tension) select the dynamics: for beta above about 0.15 the oscillation starts through a Hopf
 * bifurcation (small, almost sinusoidal), below through a saddle-node on the invariant circle (pulsed, rich).
 * Tonality in [0, 1] moves beta from kBetaLow to kBetaHigh; effort moves alpha from kBelow under the onset (effort 0)
 * to kMargin above it (effort 1). measure() finds frequency (cycles per unit tau), mean and amplitudes of the limit
 * cycle, the source of the calibration table. Double throughout: near the saddle-node the period diverges.
 * @see T. Gardner, G. Cecchi, M. Magnasco, R. Laje, G. B. Mindlin, "Simple motor gestures for birdsongs", Phys. Rev.
 * Lett. 87, 208101 (2001), https://doi.org/10.1103/PhysRevLett.87.208101
 * @see G. B. Mindlin, R. Laje, "The Physics of Birdsong", Springer (2005)
 */
class SyrinxNormalForm
{
  public:
    static constexpr double kBetaLow{-0.4};
    static constexpr double kBetaHigh{0.6};
    static constexpr double kEffortOn{0.2};
    static constexpr double kMargin{0.045};
    static constexpr double kBelow{0.1};
    static constexpr double kEffortMax{1.5};

    struct State
    {
        double x{0.0};
        double v{0.0};
    };

    /// Limit cycle at constant alpha and beta; cyclesPerTau is NaN when there is no oscillation.
    struct Oscillation
    {
        double cyclesPerTau{std::numeric_limits<double>::quiet_NaN()};
        double mean{0.0};
        double amplitude{0.0};
        double velocityAmplitude{0.0};
    };

    [[nodiscard]] static constexpr double force(const double x, const double v, const double alpha,
                                                const double beta) noexcept
    {
        return -alpha - beta * x + x * x - x * x * x - x * x * v - x * v;
    }

    [[nodiscard]] static constexpr double betaOf(const double tonality) noexcept
    {
        return kBetaLow + (kBetaHigh - kBetaLow) * tonality;
    }

    /// The 0.005 offset puts the onset slightly above effort kEffortOn, so effort kEffortOn itself is silent.
    [[nodiscard]] static constexpr double alphaOf(const double effort, const double alphaOn) noexcept
    {
        if (effort >= kEffortOn)
        {
            return alphaOn - 0.005 + (kMargin + 0.005) * (effort - kEffortOn) / (1.0 - kEffortOn);
        }
        return alphaOn - 0.005 - kBelow * (kEffortOn - effort) / kEffortOn;
    }

    /// Radiated amplitude: proportional to effort, faded in by a smoothstep from effort 0.2 to 0.75, because on the
    /// saddle-node side the oscillation appears with full amplitude and every onset would click.
    [[nodiscard]] static constexpr double effortLevel(const double effort) noexcept
    {
        const double e{std::clamp(effort, 0.0, kEffortMax)};
        const double s{std::clamp((e - 0.2) / 0.55, 0.0, 1.0)};
        return e * s * s * (3.0 - 2.0 * s);
    }

    static constexpr void rk4Step(State& s, const double alpha, const double beta, const double h) noexcept
    {
        const double k1x{s.v};
        const double k1v{force(s.x, s.v, alpha, beta)};
        const double k2x{s.v + 0.5 * h * k1v};
        const double k2v{force(s.x + 0.5 * h * k1x, s.v + 0.5 * h * k1v, alpha, beta)};
        const double k3x{s.v + 0.5 * h * k2v};
        const double k3v{force(s.x + 0.5 * h * k2x, s.v + 0.5 * h * k2v, alpha, beta)};
        const double k4x{s.v + h * k3v};
        const double k4v{force(s.x + h * k3x, s.v + h * k3v, alpha, beta)};
        s.x += h / 6.0 * (k1x + 2.0 * k2x + 2.0 * k3x + k4x);
        s.v += h / 6.0 * (k1v + 2.0 * k2v + 2.0 * k3v + k4v);
    }

    /// Integrates tauTotal from x = 0.01 and analyses the second half; velocity by central differences of x.
    [[nodiscard]] static Oscillation measure(const double alpha, const double beta, const double h = 0.01,
                                             const double tauTotal = 400.0) noexcept
    {
        const auto steps = static_cast<size_t>(tauTotal / h);
        const TailStats stats{tailStats(alpha, beta, h, steps)};
        if (!stats.finite)
        {
            return {};
        }
        if (stats.max - stats.min < 0.02)
        {
            return {std::numeric_limits<double>::quiet_NaN(), stats.last, 0.0, 0.0};
        }
        Oscillation result{std::numeric_limits<double>::quiet_NaN(), stats.mean, stats.max - stats.min,
                           stats.maxVelocity - stats.minVelocity};
        const double period{meanPeriod(alpha, beta, h, steps, stats.mean)};
        if (std::isfinite(period))
        {
            result.cyclesPerTau = 1.0 / period;
        }
        return result;
    }

    /// Lowest alpha with a limit cycle (peak-to-peak above 0.05), by 24 bisections in [-0.3, 1.5].
    [[nodiscard]] static double onsetAlpha(const double beta) noexcept
    {
        double lo{-0.3};
        double hi{1.5};
        for (int i = 0; i < 24; ++i)
        {
            const double mid{0.5 * (lo + hi)};
            if (measure(mid, beta, 0.01, 300.0).amplitude > 0.05)
            {
                hi = mid;
            }
            else
            {
                lo = mid;
            }
        }
        return hi;
    }

  private:
    struct TailStats
    {
        bool finite{true};
        double mean{0.0};
        double min{std::numeric_limits<double>::max()};
        double max{std::numeric_limits<double>::lowest()};
        double minVelocity{std::numeric_limits<double>::max()};
        double maxVelocity{std::numeric_limits<double>::lowest()};
        double last{0.0};
    };

    /// Calls visit(i, x) after every step; false when x leaves |x| <= 1e3.
    template <typename Visitor>
    static bool simulate(const double alpha, const double beta, const double h, const size_t steps,
                         Visitor&& visit) noexcept
    {
        State s{0.01, 0.0};
        for (size_t i = 0; i < steps; ++i)
        {
            rk4Step(s, alpha, beta, h);
            if (!(std::abs(s.x) <= 1.0e3))
            {
                return false;
            }
            visit(i, s.x);
        }
        return true;
    }

    static TailStats tailStats(const double alpha, const double beta, const double h, const size_t steps) noexcept
    {
        TailStats stats{};
        const size_t first{steps / 2};
        double sum{0.0};
        double previous{0.0};
        double beforePrevious{0.0};
        const auto addVelocity = [&stats](const double velocity) noexcept
        {
            stats.minVelocity = std::min(stats.minVelocity, velocity);
            stats.maxVelocity = std::max(stats.maxVelocity, velocity);
        };
        stats.finite = simulate(alpha, beta, h, steps,
                                [&](const size_t i, const double x) noexcept
                                {
                                    if (i < first)
                                    {
                                        return;
                                    }
                                    const size_t j{i - first};
                                    sum += x;
                                    stats.min = std::min(stats.min, x);
                                    stats.max = std::max(stats.max, x);
                                    if (j == 1)
                                    {
                                        addVelocity((x - previous) / h);
                                    }
                                    else if (j >= 2)
                                    {
                                        addVelocity((x - beforePrevious) / (2.0 * h));
                                    }
                                    beforePrevious = previous;
                                    previous = x;
                                });
        addVelocity((previous - beforePrevious) / h);
        stats.mean = sum / static_cast<double>(steps - first);
        stats.last = previous;
        return stats;
    }

    /// Mean distance of the upward crossings of the mean, linearly interpolated; NaN below three crossings.
    static double meanPeriod(const double alpha, const double beta, const double h, const size_t steps,
                             const double mean) noexcept
    {
        const size_t first{steps / 2};
        double previous{0.0};
        double firstCrossing{0.0};
        double lastCrossing{0.0};
        size_t crossings{0};
        static_cast<void>(simulate(alpha, beta, h, steps,
                                   [&](const size_t i, const double x) noexcept
                                   {
                                       const double m{x - mean};
                                       if (i > first && previous < 0.0 && m >= 0.0)
                                       {
                                           const double crossing{
                                               (static_cast<double>(i - 1 - first) - previous / (m - previous)) * h};
                                           firstCrossing = crossings == 0 ? crossing : firstCrossing;
                                           lastCrossing = crossing;
                                           ++crossings;
                                       }
                                       previous = m;
                                   }));
        if (crossings < 3)
        {
            return std::numeric_limits<double>::quiet_NaN();
        }
        return (lastCrossing - firstCrossing) / static_cast<double>(crossings - 1);
    }
};

}
