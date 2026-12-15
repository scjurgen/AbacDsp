#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <span>

#include "Numbers/Random.h"

namespace AbacDsp
{

/// Lamp threshold, lamp depths and the two flank-rate curves of OpticalTremolo.
/// The rates are dB per ms as a function of the current gain in dB, stored as natural logarithms at kKnotDb.
struct OpticalTremoloCurves
{
    static constexpr auto kKnotDb =
        std::to_array<float>({0.f, -1.5f, -3.f, -6.f, -9.f, -12.f, -16.f, -20.f, -24.f, -28.f, -32.f});

    float lampThreshold;
    float edgeDepthDb;
    float peakDepthDb;
    std::array<float, kKnotDb.size()> downLogRate;
    std::array<float, kKnotDb.size()> upLogRate;
};

/// Fitted to the traced vibrato envelope of a blackface Twin Reverb at Intensity full, see documentation/JaysTwin.
inline constexpr OpticalTremoloCurves kTwinReverbTremolo{
    0.611265945f,
    16.9323197f,
    10.0637385f,
    {2.15248036f, 1.70063387f, 1.27968984f, 1.03134172f, 0.860941326f, 0.607126792f, 0.263271649f, 0.193420648f,
     0.149195829f, -0.406899225f, -1.32389684f},
    {-2.213599f, -1.57613739f, -1.07633677f, -0.769676941f, -0.616785285f, -0.474885592f, -0.1113087f, 0.0219729035f,
     -1.39006328f, -2.62361755f, -3.11604809f}};

/**
 * @ingroup modulation
 * @brief Optical (lamp and photocell) amplitude modulator with the flank shapes of a blackface vibrato.
 *
 * A sine LFO lights a lamp above a threshold. While lit, the gain has a target depth in dB below unity; unlit, the
 * target is unity. The gain chases the target at a rate that depends on its current value, one curve for falling and
 * one for rising, so a flank that the next event interrupts continues from where it is.
 *
 * Intensity scales the depths; at 0 the output equals the input bit for bit. Organic variation redraws threshold,
 * flank speed and depth each time the lamp goes out and lets the rate drift slowly; at amount 0 nothing is drawn.
 * Real-time safe, no allocation after construction.
 * @see documentation/JaysTwin/README.md
 */
class OpticalTremolo
{
  public:
    static constexpr float kMinRateHz{3.748f};
    static constexpr float kMaxRateHz{11.68f};

    explicit OpticalTremolo(const float sampleRate, const OpticalTremoloCurves& curves = kTwinReverbTremolo)
        : m_curves(curves)
        , m_stepMs(1000.f / sampleRate)
        , m_sampleRate(sampleRate)
        , m_controlSamples(std::max<size_t>(1, static_cast<size_t>(kControlSeconds * sampleRate)))
        , m_driftDecay(std::exp(-kControlSeconds / kDriftSeconds))
    {
        buildTables();
        setRate(kMinRateHz);
    }

    void setRate(const float hz) noexcept
    {
        m_phaseIncrement = 2.f * std::numbers::pi_v<float> * std::clamp(hz, kMinRateHz, kMaxRateHz) / m_sampleRate;
    }

    void setIntensity(const float intensity) noexcept
    {
        m_intensity = std::clamp(intensity, 0.f, 1.f);
    }

    /// Changing only the amount continues the random sequence; a new seed restarts it. Amount 0 clears the jitter.
    void setOrganic(const float amount, const uint64_t seed = Random::kDefaultSeed) noexcept
    {
        m_amount = std::clamp(amount, 0.f, 1.f);
        if (seed != m_seed)
        {
            m_seed = seed;
            m_random.seed(seed);
        }
        if (m_amount <= 0.f)
        {
            clearOrganic();
        }
    }

    /// Back to the state of a new instance: phase, gain, lamp and the random sequence of the current seed.
    void reset() noexcept
    {
        m_random.seed(m_seed);
        clearOrganic();
        m_sinceControl = 0;
        m_phase = 0.f;
        m_db = 0.f;
        m_wasLit = false;
    }

    /// Advances one sample and returns the gain: one tremolo can modulate several signals.
    [[nodiscard]] float nextGain() noexcept
    {
        advanceDrift();
        const float lfo = std::sin(m_phase);
        m_phase += m_phaseIncrement * m_driftScale;
        constexpr float twoPi = 2.f * std::numbers::pi_v<float>;
        if (m_phase >= twoPi)
        {
            m_phase -= twoPi;
        }
        chaseTarget(lfo);
        return interpolate(m_gain, m_db);
    }

    [[nodiscard]] float step(const float in) noexcept
    {
        return in * nextGain();
    }

    void process(const std::span<float> block) noexcept
    {
        for (float& sample : block)
        {
            sample = step(sample);
        }
    }

  private:
    static constexpr float kControlSeconds{0.001f};
    static constexpr float kDriftSeconds{3.f};
    static constexpr float kThresholdJitter{0.03f};
    static constexpr float kRateJitter{0.05f};
    static constexpr float kDepthJitterDb{0.8f};
    static constexpr float kDriftRelative{0.015f};
    static constexpr float kMaxDeviations{3.f};
    static constexpr float kMinThreshold{0.3f};
    static constexpr float kMaxThreshold{0.97f};
    static constexpr float kTableStepDb{0.1f};
    static constexpr size_t kRateTableSize{321};
    static constexpr size_t kGainTableSize{401};

    struct Cycle
    {
        float thresholdOffset{0.f};
        float rateScale{1.f};
        float depthOffsetDb{0.f};
    };

    void buildTables() noexcept
    {
        for (size_t i = 0; i < kRateTableSize; ++i)
        {
            const float db = -static_cast<float>(i) * kTableStepDb;
            m_down[i] = std::exp(logRateAt(m_curves.downLogRate, db));
            m_up[i] = std::exp(logRateAt(m_curves.upLogRate, db));
        }
        for (size_t i = 0; i < kGainTableSize; ++i)
        {
            m_gain[i] = static_cast<float>(std::pow(10.0, -static_cast<double>(i) * kTableStepDb / 20.0));
        }
    }

    [[nodiscard]] static float logRateAt(const std::array<float, OpticalTremoloCurves::kKnotDb.size()>& logRate,
                                         const float db) noexcept
    {
        constexpr auto& knots = OpticalTremoloCurves::kKnotDb;
        size_t k = 0;
        while (k + 2 < knots.size() && db < knots[k + 1])
        {
            ++k;
        }
        const float fraction = (knots[k] - db) / (knots[k] - knots[k + 1]);
        return logRate[k] + fraction * (logRate[k + 1] - logRate[k]);
    }

    template <size_t N>
    [[nodiscard]] static float interpolate(const std::array<float, N>& table, const float negativeDb) noexcept
    {
        const float position = std::clamp(-negativeDb / kTableStepDb, 0.f, static_cast<float>(N - 1));
        const auto index = std::min(static_cast<size_t>(position), N - 2);
        const float fraction = position - static_cast<float>(index);
        return table[index] + fraction * (table[index + 1] - table[index]);
    }

    [[nodiscard]] float draw() noexcept
    {
        return std::clamp(m_random.gaussian(), -kMaxDeviations, kMaxDeviations);
    }

    [[nodiscard]] float lampDepthDb(const float lfo, const float threshold) const noexcept
    {
        const float lobe = (lfo - threshold) / (1.f - threshold);
        return m_intensity *
               (std::max(0.f, m_curves.edgeDepthDb + m_cycle.depthOffsetDb) + m_curves.peakDepthDb * lobe);
    }

    void chaseTarget(const float lfo) noexcept
    {
        const float threshold =
            std::clamp(m_curves.lampThreshold + m_cycle.thresholdOffset, kMinThreshold, kMaxThreshold);
        const bool lit = lfo > threshold;
        if (m_wasLit && !lit)
        {
            startCycle();
        }
        m_wasLit = lit;
        const float target = lit ? -lampDepthDb(lfo, threshold) : 0.f;
        const float stepMs = m_stepMs * m_cycle.rateScale;
        if (m_db > target)
        {
            m_db = std::max(target, m_db - interpolate(m_down, m_db) * stepMs);
        }
        else
        {
            m_db = std::min(target, m_db + interpolate(m_up, m_db) * stepMs);
        }
    }

    void clearOrganic() noexcept
    {
        m_cycle = Cycle{};
        m_drift = 0.f;
        m_driftScale = 1.f;
    }

    void startCycle() noexcept
    {
        if (m_amount <= 0.f)
        {
            return;
        }
        m_cycle.thresholdOffset = m_amount * kThresholdJitter * draw();
        m_cycle.rateScale = std::exp(m_amount * kRateJitter * draw());
        m_cycle.depthOffsetDb = m_amount * kDepthJitterDb * draw();
    }

    void advanceDrift() noexcept
    {
        if (m_amount <= 0.f || ++m_sinceControl < m_controlSamples)
        {
            return;
        }
        m_sinceControl = 0;
        m_drift = m_driftDecay * m_drift + std::sqrt(1.f - m_driftDecay * m_driftDecay) * draw();
        m_driftScale = 1.f + m_amount * kDriftRelative * m_drift;
    }

    OpticalTremoloCurves m_curves;
    float m_stepMs;
    float m_sampleRate;
    size_t m_controlSamples;
    float m_driftDecay;
    std::array<float, kRateTableSize> m_down{};
    std::array<float, kRateTableSize> m_up{};
    std::array<float, kGainTableSize> m_gain{};
    Random m_random;
    uint64_t m_seed{Random::kDefaultSeed};
    Cycle m_cycle;
    float m_phaseIncrement{0.f};
    float m_intensity{1.f};
    float m_amount{0.f};
    float m_phase{0.f};
    float m_db{0.f};
    float m_drift{0.f};
    float m_driftScale{1.f};
    size_t m_sinceControl{0};
    bool m_wasLit{false};
};

}
