#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>

#include "BirdDefinition.h"
#include "Filters/Biquad.h"
#include "Numbers/Random.h"

/// Center (times the base frequency), bandwidth (octaves) and level of the noise kinds hiss, breath, turbulent.
struct NoiseKindDefaults
{
    float center{1.f};
    float bandwidthOct{1.f};
    float level{1.f};
    float gape{0.5f};
};

[[nodiscard]] inline constexpr NoiseKindDefaults noiseKindDefaults(const NoiseKind kind) noexcept
{
    switch (kind)
    {
        case NoiseKind::Hiss:
            return {2.f, 3.5f, 0.5f, 0.7f};
        case NoiseKind::Breath:
            return {0.8f, 3.f, 0.08f, 0.3f};
        case NoiseKind::Turbulent:
            return {1.2f, 2.f, 0.3f, 0.5f};
    }
    return {};
}

/**
 * Gaussian noise band-limited between center 2^(-bw/2) and center 2^(bw/2), at unit RMS. The band edges are clamped
 * as in the Python reference (5 Hz, 0.9 Nyquist, at least 5 % wide). The band-pass is a second-order Butterworth
 * high-pass times a low-pass (12 dB per octave per skirt, as the Python fourth-order band-pass); its gain comes from
 * the energy of its impulse response, computed by configure(), which also runs 512 samples in so the noise starts
 * settled. configure() costs up to about 2^17 filter steps for very low edges; call it when an element starts.
 */
class BandPassNoise
{
  public:
    void configure(const float sampleRate, const float centerHz, const float bandwidthOct,
                   AbacDsp::Random& random) noexcept
    {
        const float nyquist{0.5f * sampleRate};
        const float lo{std::max(centerHz * std::exp2(-0.5f * bandwidthOct), 5.f)};
        float hi{std::min(centerHz * std::exp2(0.5f * bandwidthOct), 0.9f * nyquist)};
        if (hi <= lo * 1.05f)
        {
            hi = std::min(lo * 1.5f, 0.95f * nyquist);
        }
        constexpr float butterworthQ{1.f / std::numbers::sqrt2_v<float>};
        m_highPass.computeCoefficients(sampleRate, lo, butterworthQ, 0.f);
        m_lowPass.computeCoefficients(sampleRate, hi, butterworthQ, 0.f);
        m_scale = 1.f / std::sqrt(impulseEnergy());
        m_highPass.reset();
        m_lowPass.reset();
        for (int i = 0; i < 512; ++i)
        {
            static_cast<void>(step(random));
        }
    }

    [[nodiscard]] float step(AbacDsp::Random& random) noexcept
    {
        return m_scale * m_lowPass.singleStepLowPass(m_highPass.singleStepHighPass(random.gaussian()));
    }

  private:
    [[nodiscard]] float impulseEnergy() noexcept
    {
        m_highPass.reset();
        m_lowPass.reset();
        double energy{0.0};
        double recent{0.0};
        for (size_t i = 0; i < (1u << 17); ++i)
        {
            const auto h =
                static_cast<double>(m_lowPass.singleStepLowPass(m_highPass.singleStepHighPass(i == 0 ? 1.f : 0.f)));
            energy += h * h;
            recent += h * h;
            if (i % 1024 == 1023)
            {
                if (recent < 1e-12 * energy)
                {
                    break;
                }
                recent = 0.0;
            }
        }
        return static_cast<float>(std::max(energy, 1e-30));
    }

    AbacDsp::Biquad<AbacDsp::BiquadFilterType::HighPass> m_highPass{};
    AbacDsp::Biquad<AbacDsp::BiquadFilterType::LowPass> m_lowPass{};
    float m_scale{1.f};
};
