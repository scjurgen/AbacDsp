#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

#include "Delays/GlidingDelayLine.h"
#include "Delays/SpectralRadiusStabiliser.h"
#include "Filters/OnePoleFilter.h"
#include "Parameters/OnePoleSmoother.h"

namespace AbacDsp
{

/**
 * @ingroup delays
 * @brief Stereo delay with an analog character: two lines with their own times, a tone filter and a saturation in
 * the feedback loop, and a feedback matrix with one amount per path (left to left, right to left, left to right,
 * right to right).
 *
 * Output is the dry signal plus the filtered echoes times the mix; mix 0 passes the input through unchanged. The matrix
 * is stabilised (SpectralRadiusStabiliser): feedback up to 100 % in all paths is allowed and then builds up slightly,
 * bounded by the tanh at the input of each line. A small time change glides like tape (pitch bends, no clicks), a large
 * one is taken at once (GlidingDelayLine). No allocation after the constructor.
 *
 * @see https://en.wikipedia.org/wiki/Delay_%28audio_effect%29
 * @see https://en.wikipedia.org/wiki/Analog_delay
 */
class AnalogStereoDelay
{
  public:
    static constexpr float kMinTimeMs{10.0f};
    static constexpr float kMaxTimeMs{10000.0f};
    static constexpr float kToneMinHz{1500.0f};
    static constexpr float kToneMaxHz{12000.0f};
    static constexpr float kSmoothingMs{20.0f};
    /// The tone filter is retuned when the cutoff has moved by more than this.
    static constexpr float kToneUpdateHz{0.01f};
    /// Keeps the decaying feedback out of the subnormal range.
    static constexpr float kAntiSubnormal{1e-18f};

    explicit AnalogStereoDelay(const float sampleRate)
        : m_sampleRate{sampleRate}
        , m_lines{GlidingDelayLine{sampleRate, 0.001f * kMaxTimeMs}, GlidingDelayLine{sampleRate, 0.001f * kMaxTimeMs}}
        , m_tone{Lowpass{sampleRate, kToneMaxHz}, Lowpass{sampleRate, kToneMaxHz}}
    {
        for (auto* smoother : smoothers())
        {
            smoother->setSampleRate(sampleRate);
            smoother->setTimeMs(kSmoothingMs);
        }
        setTimesMs(250.0f, 250.0f);
        setTone(1.0f);
        setMix(0.0f);
        setFeedback(0.0f, 0.0f, 0.0f, 0.0f);
        reset();
    }

    void setTimesMs(const float leftMilliseconds, const float rightMilliseconds) noexcept
    {
        const auto toSamples = [this](const float milliseconds)
        { return std::clamp(milliseconds, kMinTimeMs, kMaxTimeMs) * 0.001f * m_sampleRate; };
        m_lines[0].setDelaySamples(toSamples(leftMilliseconds));
        m_lines[1].setDelaySamples(toSamples(rightMilliseconds));
    }

    /// Tone 0 to 1: the loop's low-pass runs geometrically from kToneMinHz to kToneMaxHz.
    void setTone(const float tone) noexcept
    {
        m_toneHz.setTarget(kToneMinHz * std::pow(kToneMaxHz / kToneMinHz, std::clamp(tone, 0.0f, 1.0f)));
    }

    void setMix(const float mix) noexcept
    {
        m_mix.setTarget(std::clamp(mix, 0.0f, 1.0f));
    }

    /// Feedback 0 to 1 per path (XY: the echo of line X into the input of line Y), stabilised as a matrix.
    void setFeedback(const float leftToLeft, const float rightToLeft, const float leftToRight,
                     const float rightToRight) noexcept
    {
        const auto limit = [](const float value) { return std::clamp(value, 0.0f, 1.0f); };
        const auto applied = SpectralRadiusStabiliser::stabilise(
            {limit(leftToLeft), limit(rightToRight), limit(leftToRight), limit(rightToLeft)});
        m_leftToLeft.setTarget(applied[SpectralRadiusStabiliser::kL2L]);
        m_rightToLeft.setTarget(applied[SpectralRadiusStabiliser::kR2L]);
        m_leftToRight.setTarget(applied[SpectralRadiusStabiliser::kL2R]);
        m_rightToRight.setTarget(applied[SpectralRadiusStabiliser::kR2R]);
    }

    void reset() noexcept
    {
        for (auto& line : m_lines)
        {
            line.reset();
        }
        for (auto* smoother : smoothers())
        {
            smoother->snapTo(smoother->getTarget());
        }
        applyTone(m_toneHz.getCurrent());
        for (auto& filter : m_tone)
        {
            filter.reset();
        }
    }

    /// {left, right} for the two input signals.
    [[nodiscard]] std::pair<float, float> step(const float left, const float right) noexcept
    {
        const float toneHz = m_toneHz.next();
        const float leftToLeft = m_leftToLeft.next();
        const float rightToLeft = m_rightToLeft.next();
        const float leftToRight = m_leftToRight.next();
        const float rightToRight = m_rightToRight.next();
        const float mix = m_mix.next();
        if (std::abs(toneHz - m_appliedToneHz) > kToneUpdateHz)
        {
            applyTone(toneHz);
        }
        const float echoLeft = m_tone[0].step(m_lines[0].read());
        const float echoRight = m_tone[1].step(m_lines[1].read());
        m_lines[0].write(saturate(left + leftToLeft * echoLeft + rightToLeft * echoRight));
        m_lines[1].write(saturate(right + rightToRight * echoRight + leftToRight * echoLeft));
        if (mix <= 0.0f)
        {
            return {left, right};
        }
        return {left + mix * echoLeft, right + mix * echoRight};
    }

    [[nodiscard]] const GlidingDelayLine& line(const size_t channel) const noexcept
    {
        return m_lines[channel];
    }

  private:
    using Lowpass = OnePoleFilter<OnePoleFilterCharacteristic::LowPass>;

    void applyTone(const float hz) noexcept
    {
        m_appliedToneHz = hz;
        for (auto& filter : m_tone)
        {
            filter.setCutoff(hz);
        }
    }

    [[nodiscard]] static float saturate(const float x) noexcept
    {
        return std::tanh(x) + kAntiSubnormal;
    }

    [[nodiscard]] std::array<OnePoleSmoother*, 6> smoothers() noexcept
    {
        return {&m_toneHz, &m_mix, &m_leftToLeft, &m_rightToLeft, &m_leftToRight, &m_rightToRight};
    }

    float m_sampleRate;
    std::array<GlidingDelayLine, 2> m_lines;
    std::array<Lowpass, 2> m_tone;
    OnePoleSmoother m_toneHz;
    OnePoleSmoother m_mix;
    OnePoleSmoother m_leftToLeft;
    OnePoleSmoother m_rightToLeft;
    OnePoleSmoother m_leftToRight;
    OnePoleSmoother m_rightToRight;
    float m_appliedToneHz{0.0f};
};

} // namespace AbacDsp
