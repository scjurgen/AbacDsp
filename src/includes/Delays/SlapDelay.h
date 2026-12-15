#pragma once

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

#include "Delays/GlidingDelayLine.h"
#include "Parameters/OnePoleSmoother.h"

namespace AbacDsp
{

/**
 * @ingroup delays
 * @brief Slap-back echo for a speaker pair: one short delay of the mean of both speakers, placed on one speaker or
 * on both.
 *
 * The sign of the time picks the side: positive time puts the echo on the right speaker, negative on the left.
 * Each speaker crossfades with equal power between its own signal and the echo. The picked side has the full mix, the
 * other side has mix * (1 - spread): spread 0 is a mono slap (both sides alike, only the size of the time counts),
 * spread 1 puts the echo on the picked side only. Mix 0 passes both inputs through unchanged. A change of the time
 * glides (pitch bends), a change of the sign crossfades the side. No allocation after the constructor.
 *
 * @see https://en.wikipedia.org/wiki/Slapback_echo
 */
class SlapDelay
{
  public:
    static constexpr float kMaxTimeMs{250.0f};
    static constexpr float kSmoothingMs{20.0f};

    explicit SlapDelay(const float sampleRate)
        : m_sampleRate{sampleRate}
        , m_line{sampleRate, 0.001f * kMaxTimeMs}
    {
        for (auto* smoother : {&m_mix, &m_spread, &m_side})
        {
            smoother->setSampleRate(sampleRate);
            smoother->setTimeMs(kSmoothingMs);
        }
        setTimeMs(0.0f);
        setMix(0.0f);
        setSpread(1.0f);
        reset();
    }

    /// Signed time in ms: the size is the delay, the sign the side (positive right, negative left).
    void setTimeMs(const float milliseconds) noexcept
    {
        const float clamped = std::clamp(milliseconds, -kMaxTimeMs, kMaxTimeMs);
        m_line.setDelaySamples(std::abs(clamped) * 0.001f * m_sampleRate);
        m_side.setTarget(clamped < 0.0f ? -1.0f : 1.0f);
    }

    void setMix(const float mix) noexcept
    {
        m_mix.setTarget(std::clamp(mix, 0.0f, 1.0f));
    }

    void setSpread(const float spread) noexcept
    {
        m_spread.setTarget(std::clamp(spread, 0.0f, 1.0f));
    }

    void reset() noexcept
    {
        m_line.reset();
        for (auto* smoother : {&m_mix, &m_spread, &m_side})
        {
            smoother->snapTo(smoother->getTarget());
        }
    }

    /// {left, right} for the two speaker signals.
    [[nodiscard]] std::pair<float, float> step(const float left, const float right) noexcept
    {
        const float echo = m_line.read();
        m_line.write(0.5f * (left + right));
        const float mix = m_mix.next();
        const float rightShare = 0.5f * (1.0f + m_side.next());
        const float otherShare = 1.0f - m_spread.next();
        const float rightMix = mix * (rightShare + otherShare * (1.0f - rightShare));
        const float leftMix = mix * ((1.0f - rightShare) + otherShare * rightShare);
        return {crossfade(left, echo, leftMix), crossfade(right, echo, rightMix)};
    }

  private:
    [[nodiscard]] static float crossfade(const float dry, const float echo, const float mix) noexcept
    {
        if (mix <= 0.0f)
        {
            return dry;
        }
        const float angle = 0.5f * std::numbers::pi_v<float> * mix;
        return std::cos(angle) * dry + std::sin(angle) * echo;
    }

    float m_sampleRate;
    GlidingDelayLine m_line;
    OnePoleSmoother m_mix;
    OnePoleSmoother m_spread;
    OnePoleSmoother m_side;
};

} // namespace AbacDsp
