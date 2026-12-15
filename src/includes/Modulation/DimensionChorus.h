#pragma once

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <utility>
#include <vector>

#include "Filters/OnePoleFilter.h"
#include "Numbers/Interpolation.h"

namespace AbacDsp
{

/**
 * @ingroup modulation
 * @brief Stereo widener in the style of the Roland Dimension D: two slowly moving delays, mono in, stereo out.
 *
 * Tap A (kBaseDelayMs[0]) goes to the left channel, tap B (kBaseDelayMs[1]) inverted to the right, each through a
 * one-pole high-pass and added to the dry signal, so a mono input comes out decorrelated: for noise the channels
 * correlate by about 0.6, the dry part being common. Each tap's delay swings sine-shaped by +-depth around its base; tap B runs at
 * kRateRatio times the speed of tap A and starts a quarter cycle later, so the movement never settles into one
 * repeating pattern. Depth 0 is off: both outputs equal the input bit for bit, and the wet level rises over the
 * first kWetRampDepthMs of depth. Real-time safe except the constructor.
 * @see https://en.wikipedia.org/wiki/Chorus_effect
 */
class DimensionChorus
{
  public:
    static constexpr std::array<float, 2> kBaseDelayMs{9.0f, 14.0f};
    static constexpr float kMaxDepthMs{4.0f};
    static constexpr float kRateRatio{1.3f};
    static constexpr float kHighpassHz{200.0f};
    static constexpr float kWetGainDb{-1.0f};
    static constexpr float kWetRampDepthMs{0.25f};
    static constexpr float kMaxSpeedHz{10.0f};
    static constexpr float kDefaultSpeedHz{0.5f};

    explicit DimensionChorus(const float sampleRate)
        : m_sampleRate{sampleRate}
        , m_ringSize{std::bit_ceil(static_cast<size_t>((kBaseDelayMs[1] + kMaxDepthMs) * 0.001f * sampleRate) +
                                   kGuardSamples)}
        , m_buffer(2 * m_ringSize, 0.0f)
        , m_highpass{{Highpass{sampleRate, kHighpassHz}, Highpass{sampleRate, kHighpassHz}}}
        , m_wetGain{std::pow(10.0f, kWetGainDb / 20.0f)}
    {
        setSpeedHz(kDefaultSpeedHz);
    }

    void setSpeedHz(const float speedHz) noexcept
    {
        m_phaseStep = std::clamp(speedHz, 0.0f, kMaxSpeedHz) / m_sampleRate;
    }

    void setDepthMs(const float depthMs) noexcept
    {
        m_depthMs = std::clamp(depthMs, 0.0f, kMaxDepthMs);
    }

    void reset() noexcept
    {
        std::ranges::fill(m_buffer, 0.0f);
        m_writePos = 0;
        m_phase = {0.0f, kQuarterCycle};
        for (Highpass& filter : m_highpass)
        {
            filter.reset();
        }
    }

    /// Returns {left, right}.
    [[nodiscard]] std::pair<float, float> step(const float in) noexcept
    {
        m_buffer[m_writePos] = in;
        m_buffer[m_writePos + m_ringSize] = in;
        const size_t newest = m_writePos;
        m_writePos = m_writePos + 1 == m_ringSize ? 0 : m_writePos + 1;
        if (m_depthMs == 0.0f)
        {
            return {in, in};
        }
        const float wet = m_wetGain * std::min(1.0f, m_depthMs / kWetRampDepthMs);
        const float tapA = m_highpass[0].step(readTap(newest, 0));
        const float tapB = m_highpass[1].step(readTap(newest, 1));
        advancePhases();
        return {in + wet * tapA, in - wet * tapB};
    }

    /// Delay in ms of the last sample's read of a tap (0 = left, 1 = right), for tests.
    [[nodiscard]] float getTapDelayMs(const size_t tap) const noexcept
    {
        return m_lastDelayMs[tap];
    }

  private:
    using Highpass = OnePoleFilter<OnePoleFilterCharacteristic::HighPass>;
    static constexpr size_t kGuardSamples{8};
    static constexpr float kQuarterCycle{0.25f};

    [[nodiscard]] float readTap(const size_t newest, const size_t tap) noexcept
    {
        const float lfo = std::sin(2.0f * std::numbers::pi_v<float> * m_phase[tap]);
        const float delayMs = kBaseDelayMs[tap] + m_depthMs * lfo;
        m_lastDelayMs[tap] = delayMs;
        const float delaySamples = delayMs * 0.001f * m_sampleRate;
        const auto whole = static_cast<size_t>(delaySamples);
        const float fraction = delaySamples - static_cast<float>(whole);
        const size_t first = (newest + m_ringSize * 2 - whole - 2) % m_ringSize;
        return Interpolation::hermite43z(&m_buffer[first], 1.0f - fraction);
    }

    void advancePhases() noexcept
    {
        m_phase[0] += m_phaseStep;
        m_phase[1] += m_phaseStep * kRateRatio;
        for (float& phase : m_phase)
        {
            phase -= std::floor(phase);
        }
    }

    float m_sampleRate;
    size_t m_ringSize;
    std::vector<float> m_buffer;
    std::array<Highpass, 2> m_highpass;
    float m_wetGain;
    float m_phaseStep{0.0f};
    float m_depthMs{0.0f};
    std::array<float, 2> m_phase{0.0f, kQuarterCycle};
    std::array<float, 2> m_lastDelayMs{kBaseDelayMs};
    size_t m_writePos{0};
};

}
