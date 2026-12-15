#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>

#include "Analysis/EnvelopeFollower.h"

namespace AbacDsp
{

/**
 * @ingroup dynamics
 * @brief Static curve of a downward compressor with a quadratic soft knee: the gain change in dB
 * (zero or negative) for an input level in dB.
 *
 * With o = level - threshold and s = 1 / ratio - 1: 0 below the knee (o <= -knee / 2), s o above it
 * (o >= knee / 2), and s (o + knee / 2)^2 / (2 knee) inside, which joins both with the same value
 * and slope. A knee of 0 is the hard corner; a ratio below 1 is clamped to 1 (no change).
 * @see https://web.archive.org/web/2022/https://www.eecs.qmul.ac.uk/~josh/documents/2012/GiannoulisMassbergReiss-dynamicrangecompression-JAES2012.pdf
 */
[[nodiscard]] inline float softKneeGainDb(const float levelDb, const float thresholdDb, const float ratio,
                                          const float kneeDb) noexcept
{
    const float slope = 1.0f / std::max(ratio, 1.0f) - 1.0f;
    const float overshoot = levelDb - thresholdDb;
    if (overshoot <= -0.5f * kneeDb)
    {
        return 0.0f;
    }
    if (overshoot >= 0.5f * kneeDb)
    {
        return slope * overshoot;
    }
    const float x = overshoot + 0.5f * kneeDb;
    return slope * x * x / (2.0f * kneeDb);
}

/**
 * @ingroup dynamics
 * @brief Mono feedforward compressor with an RMS detector: attack and release ballistics, soft-knee gain computer,
 * the gain applied to the same sample (no lookahead, no latency).
 *
 * Detector: the mean square of the input in a one-pole of kRmsMs, its root through a PeakEnvelopeFollower
 * (kEnvelopeDbRange, so attack and release are the times to move that many dB), the level in dB through
 * softKneeGainDb() with the fixed knee kKneeDb. The output is quieter than the input by exactly that gain change:
 * makeup is the caller's. The RMS stage keeps low notes from rippling the gain; the attack cannot be faster than
 * about kRmsMs. Threshold and ratio take effect at once: smooth them if they move. At ratio 1 the output equals the
 * input bit for bit. Levels are floored at -120 dB. Real-time safe.
 */
class RmsCompressor
{
  public:
    static constexpr float kKneeDb{6.0f};
    static constexpr float kRmsMs{20.0f};
    static constexpr float kLevelFloor{1e-6f};
    static constexpr size_t kEnvelopeDbRange{12};

    explicit RmsCompressor(const float sampleRate) noexcept
        : m_rmsFactor{std::exp(-1000.0f / (kRmsMs * sampleRate))}
        , m_envelope{sampleRate}
    {
        setAttackMs(10.0f);
        setReleaseMs(100.0f);
    }

    void setThresholdDb(const float thresholdDb) noexcept
    {
        m_thresholdDb = thresholdDb;
    }

    void setRatio(const float ratio) noexcept
    {
        m_ratio = std::max(ratio, 1.0f);
    }

    void setAttackMs(const float milliseconds) noexcept
    {
        m_envelope.setAttackInMsecs(std::max(milliseconds, kMinTimeMs));
    }

    void setReleaseMs(const float milliseconds) noexcept
    {
        m_envelope.setReleaseInMsecs(std::max(milliseconds, kMinTimeMs));
    }

    void reset() noexcept
    {
        m_envelope.reset();
        m_meanSquare = 0.0f;
        m_gainDb = 0.0f;
        m_levelDb = kSilenceDb;
    }

    [[nodiscard]] float step(const float in) noexcept
    {
        m_meanSquare = in * in + m_rmsFactor * (m_meanSquare - in * in);
        const float envelope = m_envelope.step(std::sqrt(m_meanSquare));
        if (m_ratio == 1.0f)
        {
            m_gainDb = 0.0f;
            return in;
        }
        m_levelDb = 20.0f * std::log10(envelope + kLevelFloor);
        m_gainDb = softKneeGainDb(m_levelDb, m_thresholdDb, m_ratio, kKneeDb);
        return in * std::pow(10.0f, m_gainDb / 20.0f);
    }

    /// Gain change of the last sample in dB (zero or negative).
    [[nodiscard]] float getGainDb() const noexcept
    {
        return m_gainDb;
    }

    /// Detector level of the last sample in dB (not updated while the ratio is 1).
    [[nodiscard]] float getLevelDb() const noexcept
    {
        return m_levelDb;
    }

  private:
    static constexpr float kMinTimeMs{0.01f};
    static constexpr float kSilenceDb{-120.0f};

    float m_thresholdDb{0.0f};
    float m_ratio{1.0f};
    float m_rmsFactor;
    float m_meanSquare{0.0f};
    float m_gainDb{0.0f};
    float m_levelDb{kSilenceDb};
    PeakEnvelopeFollower<kEnvelopeDbRange> m_envelope;
};

}
