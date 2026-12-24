#pragma once

#include <cassert>
#include <cmath>

namespace AbacDsp
{

/// @ingroup analysis
/// @brief Hz to mel, 2595 log10(1 + f / 700).
[[nodiscard]] inline float hzToMel(const float hz) noexcept
{
    return 2595.f * std::log10(1.f + hz / 700.f);
}

/// @ingroup analysis
/// @brief Mel to Hz, the inverse of hzToMel().
[[nodiscard]] inline float melToHz(const float mel) noexcept
{
    return 700.f * (std::pow(10.f, mel / 2595.f) - 1.f);
}

/// @ingroup analysis
enum class FrequencyScaleType
{
    Linear,
    Logarithmic, ///< every octave takes the same length; needs a lower limit above 0 Hz
    Mel
};

/**
 * @ingroup analysis
 * @brief A frequency axis: maps the position 0..1 to minHz..maxHz and back, linear, logarithmic or in mel.
 *
 * Both directions are exact inverses up to rounding. Positions and frequencies outside the range are extrapolated
 * along the same curve, not clamped.
 * @see https://en.wikipedia.org/wiki/Mel_scale
 */
class FrequencyScale
{
  public:
    FrequencyScale(const FrequencyScaleType type, const float minHz, const float maxHz) noexcept
        : m_type{type}
        , m_minHz{minHz}
        , m_maxHz{maxHz}
        , m_low{warp(minHz)}
        , m_high{warp(maxHz)}
    {
        assert(maxHz > minHz && minHz >= 0.f);
        assert(type != FrequencyScaleType::Logarithmic || minHz > 0.f);
    }

    [[nodiscard]] float hzAt(const float position) const noexcept
    {
        return unwarp(m_low + position * (m_high - m_low));
    }

    [[nodiscard]] float positionOf(const float hz) const noexcept
    {
        return (warp(hz) - m_low) / (m_high - m_low);
    }

    [[nodiscard]] FrequencyScaleType type() const noexcept
    {
        return m_type;
    }

    [[nodiscard]] float minHz() const noexcept
    {
        return m_minHz;
    }

    [[nodiscard]] float maxHz() const noexcept
    {
        return m_maxHz;
    }

  private:
    [[nodiscard]] float warp(const float hz) const noexcept
    {
        switch (m_type)
        {
            case FrequencyScaleType::Logarithmic:
                return std::log(hz);
            case FrequencyScaleType::Mel:
                return hzToMel(hz);
            case FrequencyScaleType::Linear:
                break;
        }
        return hz;
    }

    [[nodiscard]] float unwarp(const float value) const noexcept
    {
        switch (m_type)
        {
            case FrequencyScaleType::Logarithmic:
                return std::exp(value);
            case FrequencyScaleType::Mel:
                return melToHz(value);
            case FrequencyScaleType::Linear:
                break;
        }
        return value;
    }

    FrequencyScaleType m_type;
    float m_minHz;
    float m_maxHz;
    float m_low;
    float m_high;
};

} // namespace AbacDsp
