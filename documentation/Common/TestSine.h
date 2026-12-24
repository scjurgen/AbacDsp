#pragma once

#include <cmath>
#include <numbers>

// Sine source for the explore programs, with a frequency that may change on every sample.
// The phase is a wrapped double: a float that keeps growing loses resolution and adds noise to the tone.
class TestSine
{
  public:
    explicit TestSine(const float sampleRate) noexcept
        : m_sampleRate{sampleRate}
    {
    }

    [[nodiscard]] float next(const float hz) noexcept
    {
        constexpr double twoPi = 2.0 * std::numbers::pi;
        const auto value = static_cast<float>(std::sin(m_phase));
        m_phase = std::fmod(m_phase + twoPi * static_cast<double>(hz) / m_sampleRate, twoPi);
        return value;
    }

  private:
    double m_sampleRate;
    double m_phase{};
};
