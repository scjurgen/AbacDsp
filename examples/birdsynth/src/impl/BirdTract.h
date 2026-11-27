#pragma once

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <span>

#include "BirdScaling.h"
#include "Filters/Biquad.h"
#include "Filters/SvfMultiMode.h"
#include "TracheaTube.h"

/// Clamps to [1 Hz, 0.49 fs] as the Python reference's SVF does, then sets the coefficients.
inline void setSvf(AbacDsp::SvfMultiMode& svf, const float sampleRate, const float hz, const float q) noexcept
{
    svf.computeCoefficients(std::clamp(hz, 1.f, 0.49f * sampleRate), q);
}

/**
 * Oropharyngeal-esophageal cavity: a band-pass normalized to unity gain at its center, mixed with the dry signal.
 * Songbirds tune it to the fundamental, doves and owls keep it fixed and low.
 * @see T. Riede, R. A. Suthers, N. H. Fletcher, W. E. Blevins, "Songbirds tune their vocal tract to the fundamental
 * frequency of their song", PNAS 103, 5543-5546 (2006)
 */
class OecResonator
{
  public:
    explicit OecResonator(const float sampleRate) noexcept
        : m_sampleRate{sampleRate}
        , m_svf{sampleRate}
    {
    }

    void configure(const float q, const float mix) noexcept
    {
        m_q = std::max(q, 0.01f);
        m_mix = mix;
        m_lastCenter = -1.f;
    }

    void reset() noexcept
    {
        m_svf.reset();
    }

    [[nodiscard]] float step(const float in, const float centerHz) noexcept
    {
        if (m_mix <= 0.f)
        {
            return in;
        }
        if (std::bit_cast<uint32_t>(centerHz) != std::bit_cast<uint32_t>(m_lastCenter))
        {
            setSvf(m_svf, m_sampleRate, centerHz, m_q);
            m_lastCenter = centerHz;
        }
        const float band{m_svf.step(in).band / m_q};
        return (1.f - m_mix) * in + m_mix * band;
    }

  private:
    float m_sampleRate;
    AbacDsp::SvfMultiMode m_svf;
    float m_q{2.5f};
    float m_mix{0.f};
    float m_lastCenter{-1.f};
};

/**
 * Fixed vocal tract resonances as a parallel bank of second-order peaks (scipy.signal.iirpeak: unity gain at the
 * center), each weighted by its gain; the valleys between formants fall as deep as the bandwidths allow. Formants at
 * or above 0.45 fs are skipped; without any formant the input passes unchanged.
 * @see N. H. Fletcher, T. Riede, R. A. Suthers, "Model for vocalization by a bird with distensible vocal cavity and
 * open beak", J. Acoust. Soc. Am. 119, 1005-1011 (2006)
 */
class FormantBank
{
  public:
    static constexpr size_t kMaxFormants{BirdSpec::kMaxFormants};

    void configure(const std::span<const Formant> formants, const float sampleRate) noexcept
    {
        m_count = 0;
        for (const auto& f : formants)
        {
            if (f.hz >= 0.45f * sampleRate || m_count == kMaxFormants)
            {
                continue;
            }
            const double w0{2.0 * std::numbers::pi * static_cast<double>(f.hz) / static_cast<double>(sampleRate)};
            const double gain{1.0 / (1.0 + std::tan(0.5 * w0 / static_cast<double>(f.q)))};
            auto& peak = m_peaks[m_count];
            peak.setCoefficients(static_cast<float>(1.0 - gain), 0.f, static_cast<float>(gain - 1.0),
                                 static_cast<float>(-2.0 * gain * std::cos(w0)), static_cast<float>(2.0 * gain - 1.0));
            m_gains[m_count] = std::pow(10.f, f.gainDb / 20.f);
            ++m_count;
        }
    }

    void reset() noexcept
    {
        for (auto& peak : m_peaks)
        {
            peak.reset();
        }
    }

    [[nodiscard]] float step(const float in) noexcept
    {
        if (m_count == 0)
        {
            return in;
        }
        float out{0.f};
        for (size_t i = 0; i < m_count; ++i)
        {
            out += m_gains[i] * m_peaks[i].singleStepGeneric(in);
        }
        return out;
    }

  private:
    std::array<AbacDsp::Biquad<AbacDsp::BiquadFilterType::FreeCoefficients>, kMaxFormants> m_peaks{};
    std::array<float, kMaxFormants> m_gains{};
    size_t m_count{0};
};

/**
 * Beak: a low-pass (Q 0.9) whose cutoff rises with the gape from 0.3 to 3.3 times the beak resonance, plus a mixed-in
 * radiation high-pass (Q 0.5) at c / (2 pi a) for an opening radius a, doubled, as the 6 dB per octave rise of a small
 * radiator below ka = 1.
 * @see W. J. Hoese, J. Podos, N. C. Boetticher, S. Nowicki, "Vocal tract function in birdsong production:
 * experimental manipulation of beak movements", J. Exp. Biol. 203, 1845-1855 (2000)
 */
class BeakRadiator
{
  public:
    explicit BeakRadiator(const float sampleRate) noexcept
        : m_sampleRate{sampleRate}
        , m_lowPass{sampleRate}
        , m_radiation{sampleRate}
    {
    }

    [[nodiscard]] static float cutoffHz(const float gape, const float resonanceHz) noexcept
    {
        const float g{std::clamp(gape, 0.f, 1.f)};
        return resonanceHz * (0.3f + 3.f * g * std::sqrt(g));
    }

    void configure(const float resonanceHz, const float radiation, const float openingRadiusM) noexcept
    {
        m_resonanceHz = resonanceHz;
        m_radiationMix = radiation;
        setSvf(m_radiation, m_sampleRate,
               kSpeedOfSound / (2.f * std::numbers::pi_v<float> * std::max(openingRadiusM, 1e-4f)), 0.5f);
        m_lastGape = -1.f;
    }

    void reset() noexcept
    {
        m_lowPass.reset();
        m_radiation.reset();
    }

    [[nodiscard]] float step(const float in, const float gape) noexcept
    {
        if (std::bit_cast<uint32_t>(gape) != std::bit_cast<uint32_t>(m_lastGape))
        {
            setSvf(m_lowPass, m_sampleRate, cutoffHz(gape, m_resonanceHz), 0.9f);
            m_lastGape = gape;
        }
        const float y{m_lowPass.step(in).low};
        if (m_radiationMix <= 0.f)
        {
            return y;
        }
        return (1.f - m_radiationMix) * y + m_radiationMix * 2.f * m_radiation.step(y).high;
    }

  private:
    float m_sampleRate;
    AbacDsp::SvfMultiMode m_lowPass;
    AbacDsp::SvfMultiMode m_radiation;
    float m_resonanceHz{7000.f};
    float m_radiationMix{0.f};
    float m_lastGape{-1.f};
};

/**
 * The vocal tract shared by every source of one bird: trachea, OEC, formant bank, beak, in the order of the Python
 * reference. The OEC center and the gape are per-sample controls. configure() takes effect at once except for the
 * trachea length, which glides.
 */
class BirdTract
{
  public:
    explicit BirdTract(const float sampleRate) noexcept
        : m_sampleRate{sampleRate}
        , m_trachea{sampleRate}
        , m_oec{sampleRate}
        , m_beak{sampleRate}
    {
    }

    void configure(const BirdParams& bird) noexcept
    {
        m_trachea.configure(bird.tracheaLengthM, bird.tracheaReflection, bird.tracheaLossHz);
        m_oec.configure(bird.oecQ, bird.oecMix);
        m_formants.configure(bird.formants.items(), m_sampleRate);
        m_beak.configure(bird.beakResonanceHz, bird.radiation, 0.15f * bird.beakLengthM);
    }

    void reset() noexcept
    {
        m_trachea.reset();
        m_oec.reset();
        m_formants.reset();
        m_beak.reset();
    }

    [[nodiscard]] float step(const float in, const float oecHz, const float gape) noexcept
    {
        return m_beak.step(m_formants.step(m_oec.step(m_trachea.step(in), oecHz)), gape);
    }

  private:
    float m_sampleRate;
    TracheaTube m_trachea;
    OecResonator m_oec;
    FormantBank m_formants;
    BeakRadiator m_beak;
};
