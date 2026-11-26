#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>

#include "BirdScaling.h"

/**
 * Trachea as a lossy tube closed at the syrinx and open at the larynx: p(t) = s(t) - r LP(p(t - T)), T = 2L / c, with
 * a one-pole loss low-pass (pole exp(-2 pi loss / fs)) in the loop and linear interpolation of the fractional delay.
 * The low-pass delay p / (1 - p) is taken out of the delay line, so resonances stay at (2n - 1) c / 4L. The output is
 * scaled by 1 - r/2. A new length glides to its delay (20 ms time constant) unless the tube was just reset.
 * @see Y. S. Perl, E. M. Arneodo, A. Amador, F. Goller, G. B. Mindlin, "Reconstruction of physiological instructions
 * from Zebra finch song", Phys. Rev. E 84, 051909 (2011)
 */
class TracheaTube
{
  public:
    static constexpr size_t kBufferSize{16384};

    explicit TracheaTube(const float sampleRate) noexcept
        : m_sampleRate{sampleRate}
        , m_glide{1.f - std::exp(-1.f / (0.02f * sampleRate))}
    {
    }

    void configure(const float lengthM, const float reflection, const float lossHz) noexcept
    {
        m_bypass = reflection <= 0.f || lengthM <= 0.f;
        m_reflection = reflection;
        m_gain = 1.f - 0.5f * reflection;
        m_pole = std::exp(-2.f * std::numbers::pi_v<float> * std::min(lossHz, 0.45f * m_sampleRate) / m_sampleRate);
        const float delay{2.f * lengthM / kSpeedOfSound * m_sampleRate - m_pole / (1.f - m_pole)};
        m_targetDelay = std::clamp(delay, 1.f, static_cast<float>(kBufferSize - 2));
        if (m_atRest)
        {
            m_delay = m_targetDelay;
        }
    }

    void reset() noexcept
    {
        m_buffer.fill(0.f);
        m_loss = 0.f;
        m_write = 0;
        m_delay = m_targetDelay;
        m_atRest = true;
    }

    [[nodiscard]] float step(const float in) noexcept
    {
        if (m_bypass)
        {
            return in;
        }
        m_atRest = false;
        m_delay += m_glide * (m_targetDelay - m_delay);
        const auto whole = static_cast<size_t>(m_delay);
        const float frac{m_delay - static_cast<float>(whole)};
        const float delayed{(1.f - frac) * m_buffer[(m_write - whole) & kMask] +
                            frac * m_buffer[(m_write - whole - 1) & kMask]};
        m_loss = (1.f - m_pole) * delayed + m_pole * m_loss;
        const float out{in - m_reflection * m_loss};
        m_buffer[m_write] = out;
        m_write = (m_write + 1) & kMask;
        return m_gain * out;
    }

    [[nodiscard]] static float resonanceHz(const float lengthM, const int n) noexcept
    {
        return static_cast<float>(2 * n - 1) * kSpeedOfSound / (4.f * lengthM);
    }

  private:
    static constexpr size_t kMask{kBufferSize - 1};
    static_assert((kBufferSize & kMask) == 0);

    float m_sampleRate;
    float m_glide;
    std::array<float, kBufferSize> m_buffer{};
    size_t m_write{0};
    float m_delay{1.f};
    float m_targetDelay{1.f};
    float m_pole{0.f};
    float m_loss{0.f};
    float m_reflection{0.f};
    float m_gain{1.f};
    bool m_bypass{true};
    bool m_atRest{true};
};
