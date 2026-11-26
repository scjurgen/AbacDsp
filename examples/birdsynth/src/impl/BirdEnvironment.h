#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <memory>
#include <numbers>
#include <utility>

#include "Reverbs/FdnTankGlide.h"

enum class BirdEnvironment
{
    None,
    Open,
    Forest,
    ReedBed,
    Cave
};

/// FDN settings standing in for the Python impulse responses (mid-band RT60, high-band damping, room size).
struct ReverbSettings
{
    float decayMs{0.f};
    float dampingHz{6000.f};
    float minSizeM{2.f};
    float maxSizeM{6.f};
};

[[nodiscard]] inline constexpr ReverbSettings reverbSettings(const BirdEnvironment environment) noexcept
{
    switch (environment)
    {
        case BirdEnvironment::None:
            return {};
        case BirdEnvironment::Open:
            return {200.f, 3000.f, 2.f, 6.f};
        case BirdEnvironment::Forest:
            return {1100.f, 3000.f, 6.f, 20.f};
        case BirdEnvironment::ReedBed:
            return {450.f, 3000.f, 3.f, 10.f};
        case BirdEnvironment::Cave:
            return {2600.f, 6000.f, 10.f, 30.f};
    }
    return {};
}

/// Constant-power pan as in the Python reference: angle (pan + 1) pi / 4, left cos, right sin.
[[nodiscard]] inline std::pair<float, float> panGains(const float pan) noexcept
{
    const float angle{(std::clamp(pan, -1.f, 1.f) + 1.f) * std::numbers::pi_v<float> / 4.f};
    return {std::cos(angle), std::sin(angle)};
}

/**
 * The reverb send of a bird: a 16-line FdnTankGlide per environment setting, its even lines to the left and the odd
 * ones to the right (processBlockSplit, no cross-feed). The Python reference convolves with a synthetic impulse response of unit energy; here the wet
 * gain of every environment is calibrated to unit impulse-response energy when the reverb is built (heap, off the
 * audio thread). A change of environment glides the tank sizes and the wet gain (50 ms), so it does not click.
 */
class BirdReverb
{
  public:
    explicit BirdReverb(const float sampleRate)
        : m_tank{std::make_unique<Tank>(sampleRate)}
        , m_gainPole{std::exp(-1.f / (0.05f * sampleRate))}
    {
        m_tank->setModulation(0.f, 0.f);
        for (const auto environment :
             {BirdEnvironment::Open, BirdEnvironment::Forest, BirdEnvironment::ReedBed, BirdEnvironment::Cave})
        {
            m_calibration[static_cast<size_t>(environment)] = calibrate(environment, sampleRate);
        }
    }

    void setEnvironment(const BirdEnvironment environment) noexcept
    {
        m_environment = environment;
        if (environment != BirdEnvironment::None)
        {
            configure(*m_tank, environment);
        }
        m_targetGain = m_calibration[static_cast<size_t>(environment)];
    }

    [[nodiscard]] BirdEnvironment environment() const noexcept
    {
        return m_environment;
    }

    /// Wet left and right for one dry sample.
    [[nodiscard]] std::pair<float, float> step(const float in) noexcept
    {
        m_gain = m_targetGain + m_gainPole * (m_gain - m_targetGain);
        if (m_environment == BirdEnvironment::None && m_gain < 1e-6f)
        {
            return {0.f, 0.f};
        }
        float left{0.f};
        float right{0.f};
        m_tank->processBlockSplit(&in, &left, &right);
        return {m_gain * left, m_gain * right};
    }

  private:
    /// Block size 1: one sample per call, so the host block size does not matter.
    using Tank = AbacDsp::FdnTankGlide<8192, 16, 1>;

    static void configure(Tank& tank, const BirdEnvironment environment) noexcept
    {
        const auto settings = reverbSettings(environment);
        tank.setMinSize(settings.minSizeM);
        tank.setMaxSize(settings.maxSizeM);
        tank.setDecay(settings.decayMs);
        tank.setDamping(settings.dampingHz);
    }

    [[nodiscard]] static float calibrate(const BirdEnvironment environment, const float sampleRate)
    {
        const auto tank = std::make_unique<Tank>(sampleRate);
        tank->setModulation(0.f, 0.f);
        configure(*tank, environment);
        const auto length = static_cast<size_t>(3.f * reverbSettings(environment).decayMs / 1000.f * sampleRate);
        double energy{0.0};
        for (size_t i = 0; i < length; ++i)
        {
            const float in{i == 0 ? 1.f : 0.f};
            float left{0.f};
            float right{0.f};
            tank->processBlockSplit(&in, &left, &right);
            energy += static_cast<double>(left) * static_cast<double>(left);
        }
        return static_cast<float>(1.0 / std::sqrt(std::max(energy, 1e-12)));
    }

    std::unique_ptr<Tank> m_tank;
    std::array<float, 5> m_calibration{};
    BirdEnvironment m_environment{BirdEnvironment::None};
    float m_targetGain{0.f};
    float m_gain{0.f};
    float m_gainPole;
};
