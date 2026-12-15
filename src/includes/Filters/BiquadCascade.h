#pragma once

#include <array>
#include <complex>
#include <cstddef>

#include "Filters/BilinearTransform.h"
#include "Filters/Biquad.h"
#include "Filters/RampedBiquad.h"

namespace AbacDsp
{

/// @ingroup filters
/// @brief One designed section of a cascade: a cookbook response with its frequency, Q and gain in dB.
struct BiquadDesign
{
    BiquadFilterType type;
    float frequency;
    float q;
    float gainDb;
};

namespace detail
{
class BiquadDesigner : public BiquadCoefficients
{
  public:
    [[nodiscard]] BiquadSection design(const BiquadDesign& d, const float sampleRate)
    {
        coefficients(d.type, sampleRate, d.frequency, d.q, d.gainDb);
        return BiquadSection{b0, b1, b2, a1, a2};
    }
};
} // namespace detail

/// @ingroup filters
/// @brief Coefficients of a designed section at a sample rate.
[[nodiscard]] inline BiquadSection designBiquad(const BiquadDesign& d, const float sampleRate)
{
    return detail::BiquadDesigner{}.design(d, sampleRate);
}

/**
 * @ingroup filters
 * @brief Fixed chain of N biquad sections in series, for a fixed response such as a speaker.
 *
 * Every section runs the generic transposed Direct Form II step, so a chain can mix designed cookbook sections
 * (designBiquad()) with first-order or hand-made ones. The sections are set outside the audio path; the response is
 * the product of the sections. Real-time safe, 2 N floats of state.
 */
template <size_t N>
class BiquadCascade
{
  public:
    void setSection(const size_t index, const BiquadSection& section) noexcept
    {
        m_designs[index] = section;
        m_filters[index].setCoefficients(section.b0, section.b1, section.b2, section.a1, section.a2);
    }

    [[nodiscard]] const BiquadSection& getSection(const size_t index) const noexcept
    {
        return m_designs[index];
    }

    [[nodiscard]] float step(const float in) noexcept
    {
        float x = in;
        for (auto& filter : m_filters)
        {
            x = filter.singleStepGeneric(x);
        }
        return x;
    }

    void reset() noexcept
    {
        for (auto& filter : m_filters)
        {
            filter.reset();
        }
    }

    /// Response of the chain (float coefficients, evaluated in double), for analysis and tests.
    [[nodiscard]] std::complex<double> response(const double frequencyHz, const double sampleRate) const
    {
        std::complex<double> h{1.0, 0.0};
        for (const auto& section : m_designs)
        {
            h *= biquadSectionResponse(section, frequencyHz, sampleRate);
        }
        return h;
    }

  private:
    std::array<Biquad<BiquadFilterType::FreeCoefficients>, N> m_filters{};
    std::array<BiquadSection, N> m_designs{};
};

} // namespace AbacDsp
