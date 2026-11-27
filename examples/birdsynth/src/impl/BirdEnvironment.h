#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <memory>
#include <numbers>
#include <utility>

#include "BirdReverbCalibration_generated.h"
#include "BirdReverbSettings.h"

/// Constant-power pan as in the Python reference: angle (pan + 1) pi / 4, left cos, right sin.
[[nodiscard]] inline std::pair<float, float> panGains(const float pan) noexcept
{
    const float angle{(std::clamp(pan, -1.f, 1.f) + 1.f) * std::numbers::pi_v<float> / 4.f};
    return {std::cos(angle), std::sin(angle)};
}

/// Wet energy in dB relative to shape 1x, interpolated in the measured table over log Size and log Decay.
[[nodiscard]] inline float reverbShapeEnergyDb(const BirdEnvironment environment, const ReverbShape& shape) noexcept
{
    if (environment == BirdEnvironment::None)
    {
        return 0.f;
    }
    const auto& grid = kReverbEnergyDb[static_cast<size_t>(environment) - 1];
    const float last{static_cast<float>(grid.size() - 1)};
    const auto position = [last](const float factor)
    {
        const float range{std::log2(kReverbCalibrationMaxFactor / kReverbCalibrationMinFactor)};
        return std::clamp(std::log2(factor / kReverbCalibrationMinFactor) / range * last, 0.f, last);
    };
    const float s{position(shape.size)};
    const float d{position(shape.decay)};
    const auto s0 = std::min(static_cast<size_t>(s), grid.size() - 2);
    const auto d0 = std::min(static_cast<size_t>(d), grid.size() - 2);
    const float fs{s - static_cast<float>(s0)};
    const float fd{d - static_cast<float>(d0)};
    const float low{std::lerp(grid[s0][d0], grid[s0][d0 + 1], fd)};
    const float high{std::lerp(grid[s0 + 1][d0], grid[s0 + 1][d0 + 1], fd)};
    return std::lerp(low, high, fs);
}

/**
 * The reverb send of a bird: a 32-line FdnTankGlide set from the environment and a ReverbShape, its even lines to the
 * left and the odd ones to the right (processBlockSplit, no cross-feed), slightly modulated. The Python reference
 * convolves with a synthetic impulse response of unit energy; here the wet gain of every environment is calibrated to
 * unit impulse-response energy at shape 1x when the reverb is built (heap, off the audio thread), and other Size and
 * Decay settings are compensated with the measured table, so the dials change the room, not the level. Tone is not
 * compensated. A change of environment or shape glides the tank sizes and the wet gain (50 ms), so it does not click.
 */
class BirdReverb
{
  public:
    /// About 2 cents peak pitch deviation on the fastest modulated line (FdnTankGlide spreads speeds up to 1.2x).
    static constexpr float kModulationDepth{0.09f};
    static constexpr float kModulationSpeedHz{0.3f};

    explicit BirdReverb(const float sampleRate)
        : m_tank{std::make_unique<Tank>(sampleRate)}
        , m_gainPole{std::exp(-1.f / (0.05f * sampleRate))}
    {
        m_tank->setModulation(kModulationDepth, kModulationSpeedHz);
        for (const auto environment :
             {BirdEnvironment::Open, BirdEnvironment::Forest, BirdEnvironment::ReedBed, BirdEnvironment::Cave})
        {
            m_calibration[static_cast<size_t>(environment)] = calibrate(environment, sampleRate);
        }
    }

    void setEnvironment(const BirdEnvironment environment) noexcept
    {
        m_environment = environment;
        update();
    }

    void setShape(const ReverbShape& shape) noexcept
    {
        m_shape = shape;
        update();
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
    using Tank = BirdReverbTank;

    void update() noexcept
    {
        if (m_environment != BirdEnvironment::None)
        {
            configureBirdReverb(*m_tank, m_environment, m_shape);
        }
        m_targetGain = m_calibration[static_cast<size_t>(m_environment)] *
                       std::pow(10.f, -reverbShapeEnergyDb(m_environment, m_shape) / 20.f);
    }

    [[nodiscard]] static float calibrate(const BirdEnvironment environment, const float sampleRate)
    {
        const auto tank = std::make_unique<Tank>(sampleRate);
        tank->setModulation(0.f, 0.f);
        configureBirdReverb(*tank, environment, ReverbShape{});
        const auto length = static_cast<size_t>(birdReverbImpulseSeconds(environment, ReverbShape{}) * sampleRate);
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
    ReverbShape m_shape{};
    float m_targetGain{0.f};
    float m_gain{0.f};
    float m_gainPole;
};
