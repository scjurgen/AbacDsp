#pragma once

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>

#include "BirdAirAbsorption_generated.h"
#include "Filters/Biquad.h"
#include "Filters/OnePoleFilter.h"

/// ISO 9613-1 pure-tone atmospheric absorption coefficient in dB per meter.
[[nodiscard]] inline double isoAbsorptionDbPerM(const double hz, const double temperatureC = 20.0,
                                                const double humidityPct = 70.0, const double pressureKpa = 101.325)
{
    const double t{temperatureC + 273.15};
    const double tRef{293.15};
    const double pa{pressureKpa / 101.325};
    const double c{-6.8346 * std::pow(273.16 / t, 1.261) + 4.6151};
    const double h{humidityPct * std::pow(10.0, c) / pa};
    const double frO{pa * (24.0 + 4.04e4 * h * (0.02 + h) / (0.391 + h))};
    const double frN{pa * std::pow(t / tRef, -0.5) *
                     (9.0 + 280.0 * h * std::exp(-4.170 * (std::pow(t / tRef, -1.0 / 3.0) - 1.0)))};
    const double f2{hz * hz};
    return 8.686 * f2 *
           (1.84e-11 / pa * std::sqrt(t / tRef) +
            std::pow(t / tRef, -2.5) * (0.01275 * std::exp(-2239.1 / t) / (frO + f2 / frO) +
                                        0.1068 * std::exp(-3352.0 / t) / (frN + f2 / frN)));
}

/**
 * Air absorption over a distance of 0 to 200 m at 48 kHz, the rate the plugin runs at internally: one-pole low-pass
 * and high shelf, parameters interpolated from a table fitted to ISO 9613-1 (20 degrees C, 70 % humidity, 500 Hz to
 * 20 kHz down to -40 dB). An approximation: within about 0.3 dB up to 100 m, 3 dB at 200 m. The distance glides
 * (50 ms time constant) and the filter follows it every 16 samples, so it can move while a sound plays.
 * @see ISO 9613-1:1993, Acoustics: Attenuation of sound during propagation outdoors, Part 1
 */
class BirdAirAbsorption
{
  public:
    static constexpr float kMaxDistanceM{kAirAbsorptionTable.back().distanceM};
    static constexpr size_t kUpdateInterval{16};

    BirdAirAbsorption() noexcept
    {
        setDistance(0.f, true);
    }

    void setDistance(const float distanceM, const bool immediately = false) noexcept
    {
        m_target = std::clamp(distanceM, 0.f, kMaxDistanceM);
        if (immediately)
        {
            m_distance = m_target;
            applyDistance();
        }
    }

    void reset() noexcept
    {
        m_lowPass.reset();
        m_shelf.reset();
    }

    [[nodiscard]] float step(const float in) noexcept
    {
        if (++m_count == kUpdateInterval)
        {
            m_count = 0;
            if (std::bit_cast<uint32_t>(m_distance) != std::bit_cast<uint32_t>(m_target))
            {
                m_distance += static_cast<float>(kUpdateInterval) * m_glide * (m_target - m_distance);
                m_distance = std::abs(m_target - m_distance) < 1e-3f ? m_target : m_distance;
                applyDistance();
            }
        }
        if (m_bypass)
        {
            return in;
        }
        return m_shelf.singleStepGeneric(m_lowPass.step(in));
    }

  private:
    void applyDistance() noexcept
    {
        const auto& rows = kAirAbsorptionTable;
        const float step{rows[1].distanceM - rows[0].distanceM};
        const float position{m_distance / step};
        const size_t i{std::min(static_cast<size_t>(position), rows.size() - 2)};
        const float w{position - static_cast<float>(i)};
        const auto& a = rows[i];
        const auto& b = rows[i + 1];
        const auto lerp = [w](const float x, const float y) { return x + (y - x) * w; };
        m_bypass = m_distance <= 0.f;
        m_lowPass.setFeedback(lerp(a.pole, b.pole));
        m_shelf.computeCoefficients(kAirAbsorptionSampleRate, lerp(a.shelfHz, b.shelfHz), lerp(a.shelfQ, b.shelfQ),
                                    lerp(a.shelfGainDb, b.shelfGainDb));
    }

    AbacDsp::OnePoleFilter<AbacDsp::OnePoleFilterCharacteristic::LowPass> m_lowPass{kAirAbsorptionSampleRate};
    AbacDsp::Biquad<AbacDsp::BiquadFilterType::HiShelf> m_shelf{};
    float m_glide{1.f - std::exp(-1.f / (0.05f * kAirAbsorptionSampleRate))};
    float m_distance{0.f};
    float m_target{0.f};
    size_t m_count{0};
    bool m_bypass{true};
};
