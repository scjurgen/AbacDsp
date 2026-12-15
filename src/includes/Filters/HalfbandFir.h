#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>

namespace AbacDsp
{

/**
 * @ingroup filters
 * @brief Linear-phase half-band FIR lowpass of Taps taps (Taps = 4 k - 1), cutoff at a quarter of the rate.
 *
 * The centre tap is 1/2 and every second tap besides it is zero, so only the odd offsets from the centre are stored
 * (odd[k] at offsets +-(2 k + 1)). A(w) + A(pi - w) = 1: pass-band and stop-band ripple are equal. The taps are the
 * ideal response sin(pi m / 2) / (pi m) under a Kaiser window, scaled to a DC gain of exactly 1; halfbandAmplitude()
 * checks the attenuation reached.
 * @see https://en.wikipedia.org/wiki/Half-band_filter
 * @see https://en.wikipedia.org/wiki/Kaiser_window
 */
template <size_t Taps>
struct HalfbandKernel
{
    static_assert(Taps % 4 == 3, "a half-band filter with nonzero end taps has 4 k - 1 taps");
    static constexpr size_t kCentre{(Taps - 1) / 2};
    static constexpr size_t kPairs{(Taps + 1) / 4};
    std::array<double, kPairs> odd{};
};

namespace halfband_detail
{
/// Modified Bessel function of the first kind, order 0, by its power series.
[[nodiscard]] inline double besselI0(const double x) noexcept
{
    double sum = 1.0;
    double term = 1.0;
    const double quarter = 0.25 * x * x;
    for (int k = 1; k < 60; ++k)
    {
        term *= quarter / (static_cast<double>(k) * static_cast<double>(k));
        sum += term;
        if (term < 1e-17 * sum)
        {
            break;
        }
    }
    return sum;
}
} // namespace halfband_detail

/// @ingroup filters
/// @brief Kaiser's beta for a stop-band attenuation in dB (A. V. Oppenheim, R. W. Schafer, DTSP, pp. 475-476).
[[nodiscard]] inline double kaiserBeta(const double attenuationDb) noexcept
{
    if (attenuationDb > 50.0)
    {
        return 0.1102 * (attenuationDb - 8.7);
    }
    if (attenuationDb >= 21.0)
    {
        return 0.5842 * std::pow(attenuationDb - 21.0, 0.4) + 0.07886 * (attenuationDb - 21.0);
    }
    return 0.0;
}

/// @ingroup filters
/// @brief Kaiser-windowed half-band kernel for a stop-band attenuation in dB.
template <size_t Taps>
[[nodiscard]] HalfbandKernel<Taps> designHalfband(const double attenuationDb) noexcept
{
    using Kernel = HalfbandKernel<Taps>;
    Kernel kernel{};
    const double beta = kaiserBeta(attenuationDb);
    const double norm = halfband_detail::besselI0(beta);
    const auto half = static_cast<double>(Kernel::kCentre);
    double sum = 0.0;
    for (size_t k = 0; k < Kernel::kPairs; ++k)
    {
        const auto m = static_cast<double>(2 * k + 1);
        const double ratio = m / half;
        const double window = halfband_detail::besselI0(beta * std::sqrt(1.0 - ratio * ratio)) / norm;
        kernel.odd[k] = std::sin(0.5 * std::numbers::pi * m) / (std::numbers::pi * m) * window;
        sum += kernel.odd[k];
    }
    for (auto& tap : kernel.odd)
    {
        tap *= 0.25 / sum;
    }
    return kernel;
}

/// @ingroup filters
/// @brief Zero-phase amplitude A(w) = 1/2 + 2 sum odd[k] cos((2 k + 1) w); the filter itself delays by kCentre.
template <size_t Taps>
[[nodiscard]] double halfbandAmplitude(const HalfbandKernel<Taps>& kernel, const double frequencyHz,
                                       const double sampleRate) noexcept
{
    const double w = 2.0 * std::numbers::pi * frequencyHz / sampleRate;
    double a = 0.5;
    for (size_t k = 0; k < kernel.odd.size(); ++k)
    {
        a += 2.0 * kernel.odd[k] * std::cos(static_cast<double>(2 * k + 1) * w);
    }
    return a;
}

/**
 * @ingroup filters
 * @brief Halves the rate: the half-band lowpass, keeping every second output.
 *
 * Polyphase: only the nonzero taps are computed, kPairs + 1 multiplications per output sample. step() takes two
 * input samples in time order and returns one at half the rate; the delay is kCentre input samples. What lies above
 * the stop edge folds into the pass band attenuated by the stop band. Real-time safe.
 */
template <size_t Taps>
class HalfbandDecimator
{
  public:
    using Kernel = HalfbandKernel<Taps>;

    explicit HalfbandDecimator(const Kernel& kernel) noexcept
    {
        for (size_t k = 0; k < Kernel::kPairs; ++k)
        {
            m_odd[k] = static_cast<float>(kernel.odd[k]);
        }
    }

    [[nodiscard]] float step(const float first, const float second) noexcept
    {
        push(first);
        push(second);
        const float* window = m_buffer.data() + m_pos;
        constexpr size_t c{Kernel::kCentre};
        float y = 0.5f * window[c];
        for (size_t k = 0; k < Kernel::kPairs; ++k)
        {
            y += m_odd[k] * (window[c - (2 * k + 1)] + window[c + (2 * k + 1)]);
        }
        return y;
    }

    void reset() noexcept
    {
        m_buffer.fill(0.0f);
        m_pos = 0;
    }

  private:
    /// Writes twice, so the last Taps samples are contiguous from m_pos (oldest first).
    void push(const float x) noexcept
    {
        m_buffer[m_pos] = x;
        m_buffer[m_pos + Taps] = x;
        m_pos = m_pos + 1 == Taps ? 0 : m_pos + 1;
    }

    std::array<float, Kernel::kPairs> m_odd{};
    std::array<float, 2 * Taps> m_buffer{};
    size_t m_pos{0};
};

/**
 * @ingroup filters
 * @brief Doubles the rate: zeros between the samples, then the half-band lowpass with gain 2.
 *
 * Polyphase: the first output of each pair takes kPairs multiplications, the second is an input sample delayed (the
 * centre tap 2 x 1/2 is the only nonzero tap of its phase). step() takes one sample and gives two in time order; the
 * delay is kCentre samples of the high rate. Real-time safe.
 */
template <size_t Taps>
class HalfbandInterpolator
{
  public:
    using Kernel = HalfbandKernel<Taps>;

    explicit HalfbandInterpolator(const Kernel& kernel) noexcept
    {
        for (size_t k = 0; k < Kernel::kPairs; ++k)
        {
            m_odd[k] = 2.0f * static_cast<float>(kernel.odd[k]);
        }
    }

    void step(const float in, float& first, float& second) noexcept
    {
        m_buffer[m_pos] = in;
        m_buffer[m_pos + kHistory] = in;
        m_pos = m_pos + 1 == kHistory ? 0 : m_pos + 1;
        const float* window = m_buffer.data() + m_pos;
        constexpr size_t c{Kernel::kCentre};
        float y = 0.0f;
        for (size_t k = 0; k < Kernel::kPairs; ++k)
        {
            const size_t q = (c - (2 * k + 1)) / 2;
            y += m_odd[k] * (window[kHistory - 1 - q] + window[kHistory - 1 - (c - q)]);
        }
        first = y;
        second = window[kHistory - 1 - (c - 1) / 2];
    }

    void reset() noexcept
    {
        m_buffer.fill(0.0f);
        m_pos = 0;
    }

  private:
    static constexpr size_t kHistory{Kernel::kCentre + 1};

    std::array<float, Kernel::kPairs> m_odd{};
    std::array<float, 2 * kHistory> m_buffer{};
    size_t m_pos{0};
};

} // namespace AbacDsp
