#pragma once

#include <algorithm>
#include <bit>
#include <cstddef>
#include <vector>

#include "Numbers/Interpolation.h"

namespace AbacDsp
{

/**
 * @ingroup delays
 * @brief Delay line with a Hermite fractional read whose delay moves at a bounded rate, like a tape or bucket-brigade
 * delay: a change of the time bends the pitch while it moves, and never clicks.
 *
 * Call read() and then write() once per sample: read() returns the input of getDelaySamples() samples ago (at least
 * kMinDelaySamples, the shortest the interpolation can serve). The delay moves towards its target by at most
 * kMaxSlew samples per sample, so the read speed stays between 1 - kMaxSlew and 1 + kMaxSlew; a jump of d samples takes
 * d / kMaxSlew samples. The buffer is sized in the constructor.
 *
 * @see https://ccrma.stanford.edu/~jos/pasp/Time_Varying_Delay_Effects.html
 */
class GlidingDelayLine
{
  public:
    static constexpr float kMinDelaySamples{2.0f};
    static constexpr float kMaxSlew{0.25f};

    GlidingDelayLine(const float sampleRate, const float maxDelaySeconds)
        : m_maxDelay{std::max(maxDelaySeconds * sampleRate, kMinDelaySamples)}
        , m_ringSize{std::bit_ceil(static_cast<size_t>(m_maxDelay) + kGuardSamples)}
        , m_buffer(2 * m_ringSize, 0.0f)
        , m_current{kMinDelaySamples}
        , m_target{kMinDelaySamples}
    {
    }

    /// The target delay in samples, clamped to the range of the line.
    void setDelaySamples(const float samples) noexcept
    {
        m_target = std::clamp(samples, kMinDelaySamples, m_maxDelay);
    }

    /// Puts the delay on its target at once (no glide) and clears the line.
    void reset() noexcept
    {
        std::ranges::fill(m_buffer, 0.0f);
        m_writePos = 0;
        m_current = m_target;
    }

    [[nodiscard]] float read() noexcept
    {
        const float distance = m_target - m_current;
        m_current += std::clamp(distance, -kMaxSlew, kMaxSlew);
        const auto whole = static_cast<size_t>(m_current);
        const float fraction = m_current - static_cast<float>(whole);
        const size_t first = (m_writePos + 2 * m_ringSize - whole - 2) % m_ringSize;
        return Interpolation::hermite43z(&m_buffer[first], 1.0f - fraction);
    }

    void write(const float in) noexcept
    {
        m_buffer[m_writePos] = in;
        m_buffer[m_writePos + m_ringSize] = in;
        m_writePos = m_writePos + 1 == m_ringSize ? 0 : m_writePos + 1;
    }

    [[nodiscard]] float getDelaySamples() const noexcept
    {
        return m_current;
    }

    [[nodiscard]] float getMaxDelaySamples() const noexcept
    {
        return m_maxDelay;
    }

  private:
    static constexpr size_t kGuardSamples{8};

    float m_maxDelay;
    size_t m_ringSize;
    std::vector<float> m_buffer;
    float m_current;
    float m_target;
    size_t m_writePos{0};
};

} // namespace AbacDsp
