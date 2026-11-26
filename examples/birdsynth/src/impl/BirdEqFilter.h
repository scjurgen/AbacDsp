#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <numbers>
#include <numeric>
#include <span>
#include <vector>

#include "BirdDefinition.h"

/**
 * The tract.eq correction curve: dB interpolated linearly over log frequency between the points (Hz, increasing),
 * held beyond the first and last point. Empty means flat.
 */
[[nodiscard]] inline float eqGainDb(const std::span<const EqPoint> points, const float hz) noexcept
{
    if (points.empty())
    {
        return 0.f;
    }
    const float logHz{std::log10(std::max(hz, points.front().freq * 1e-3f))};
    if (logHz <= std::log10(points.front().freq))
    {
        return points.front().db;
    }
    for (size_t i = 1; i < points.size(); ++i)
    {
        const float lo{std::log10(points[i - 1].freq)};
        const float hi{std::log10(points[i].freq)};
        if (logHz <= hi)
        {
            return hi > lo ? points[i - 1].db + (points[i].db - points[i - 1].db) * (logHz - lo) / (hi - lo)
                           : points[i].db;
        }
    }
    return points.back().db;
}

/**
 * Minimum-phase FIR with the magnitude of the eq curve, replacing the zero-phase FFT filter of the Python reference.
 * design() runs off the audio thread (it allocates): log magnitude on a grid 16 times the length, real cepstrum,
 * folded to its causal part, back through exp, truncated with a half-cosine taper over the last eighth. step() is a
 * direct-form convolution over a doubled history, so the dot product reads contiguous memory.
 * @see A. V. Oppenheim, R. W. Schafer, "Discrete-Time Signal Processing", 3rd ed., section 13.9 (cepstrum and
 * minimum phase)
 */
template <size_t NumTaps>
class BirdEqFilter
{
  public:
    using Taps = std::array<float, NumTaps>;

    BirdEqFilter() noexcept
    {
        m_taps[0] = 1.f;
    }

    [[nodiscard]] static Taps design(const std::span<const EqPoint> points, const float sampleRate)
    {
        Taps taps{};
        if (points.empty())
        {
            taps[0] = 1.f;
            return taps;
        }
        const size_t n{16 * NumTaps};
        std::vector<std::complex<double>> spectrum(n);
        for (size_t k = 0; k <= n / 2; ++k)
        {
            const float hz{static_cast<float>(k) * sampleRate / static_cast<float>(n)};
            const double logGain{std::log(10.0) * static_cast<double>(eqGainDb(points, hz)) / 20.0};
            spectrum[k] = logGain;
            spectrum[(n - k) % n] = logGain;
        }
        fft(spectrum, true);
        for (size_t i = 1; i < n; ++i)
        {
            spectrum[i] = {i < n / 2 ? 2.0 * spectrum[i].real() : (i == n / 2 ? spectrum[i].real() : 0.0), 0.0};
        }
        fft(spectrum, false);
        std::ranges::transform(spectrum, spectrum.begin(), [](const std::complex<double>& c) { return std::exp(c); });
        fft(spectrum, true);
        const size_t taper{NumTaps / 8};
        for (size_t i = 0; i < NumTaps; ++i)
        {
            const size_t intoTaper{i + taper >= NumTaps ? i + taper + 1 - NumTaps : 0};
            const double w{
                0.5 + 0.5 * std::cos(std::numbers::pi * static_cast<double>(intoTaper) / static_cast<double>(taper))};
            taps[i] = static_cast<float>(spectrum[i].real() * w);
        }
        return taps;
    }

    void setTaps(const Taps& taps) noexcept
    {
        m_taps = taps;
    }

    void reset() noexcept
    {
        m_history.fill(0.f);
        m_position = 0;
    }

    [[nodiscard]] float step(const float in) noexcept
    {
        m_position = m_position == 0 ? NumTaps - 1 : m_position - 1;
        m_history[m_position] = in;
        m_history[m_position + NumTaps] = in;
        const auto first = m_history.begin() + static_cast<std::ptrdiff_t>(m_position);
        return std::inner_product(m_taps.begin(), m_taps.end(), first, 0.f);
    }

  private:
    /// In-place radix-2 FFT; inverse includes the 1/n scaling. The size must be a power of two.
    static void fft(std::vector<std::complex<double>>& a, const bool inverse)
    {
        const size_t n{a.size()};
        for (size_t i = 1, j = 0; i < n; ++i)
        {
            size_t bit{n >> 1};
            for (; j & bit; bit >>= 1)
            {
                j ^= bit;
            }
            j ^= bit;
            if (i < j)
            {
                std::swap(a[i], a[j]);
            }
        }
        for (size_t len = 2; len <= n; len <<= 1)
        {
            const double angle{2.0 * std::numbers::pi / static_cast<double>(len) * (inverse ? 1.0 : -1.0)};
            const std::complex<double> rotation{std::polar(1.0, angle)};
            for (size_t i = 0; i < n; i += len)
            {
                std::complex<double> w{1.0};
                for (size_t k = 0; k < len / 2; ++k)
                {
                    const auto u = a[i + k];
                    const auto v = a[i + k + len / 2] * w;
                    a[i + k] = u + v;
                    a[i + k + len / 2] = u - v;
                    w *= rotation;
                }
            }
        }
        if (inverse)
        {
            const double scale{1.0 / static_cast<double>(n)};
            std::ranges::transform(a, a.begin(), [scale](const std::complex<double>& c) { return c * scale; });
        }
    }

    Taps m_taps{};
    std::array<float, 2 * NumTaps> m_history{};
    size_t m_position{0};
};
