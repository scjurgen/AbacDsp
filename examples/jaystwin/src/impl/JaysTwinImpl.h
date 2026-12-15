#pragma once

#include <array>
#include <cstddef>

#include "Audio/AudioBuffer.h"
#include "Delays/AnalogStereoDelay.h"
#include "Delays/SlapDelay.h"
#include "EffectBase.h"
#include "TwinAmp.h"

template <size_t BlockSize>
class JaysTwinImpl final : public EffectBase
{
  public:
    /// The tone knobs are bipolar (-5 to +5); the amp's pots run 0 to 10.
    static constexpr float kToneCentre{5.0f};
    /// The delay knobs for mix, tone, spread and feedback run 0 to 10; the delays take 0 to 1.
    static constexpr float kKnobMax{10.0f};

    explicit JaysTwinImpl(const float sampleRate)
        : EffectBase(sampleRate)
        , m_amp(sampleRate)
        , m_delay(sampleRate)
        , m_slap(sampleRate)
    {
    }

    void setBass(const float value)
    {
        m_amp.setBass(value + kToneCentre);
    }

    void setMid(const float value)
    {
        m_amp.setMid(value + kToneCentre);
    }

    void setTreble(const float value)
    {
        m_amp.setTreble(value + kToneCentre);
    }

    void setGain(const float value)
    {
        m_amp.setGain(value);
    }

    void setLevel(const float valueDb)
    {
        m_amp.setLevel(valueDb);
    }

    void setBright(const bool on)
    {
        m_amp.setBright(on);
    }

    void setReverb(const float value)
    {
        m_amp.setReverb(value);
    }

    void setSpring(const size_t type)
    {
        m_amp.setSpring(type);
    }

    void setDecay(const float seconds)
    {
        m_amp.setDecay(seconds);
    }

    void setDwell(const float valueDb)
    {
        m_amp.setDwell(valueDb);
    }

    void setTremoloSpeed(const float value)
    {
        m_amp.setTremoloSpeed(value);
    }

    void setTremoloIntensity(const float value)
    {
        m_amp.setTremoloIntensity(value);
    }

    void setTremoloOrganic(const float value)
    {
        m_amp.setTremoloOrganic(value);
    }

    void setCompressorThreshold(const float db)
    {
        m_amp.setCompressorThreshold(db);
    }

    void setCompressorRatio(const float ratio)
    {
        m_amp.setCompressorRatio(ratio);
    }

    void setCompressorAttack(const float milliseconds)
    {
        m_amp.setCompressorAttack(milliseconds);
    }

    void setCompressorRelease(const float milliseconds)
    {
        m_amp.setCompressorRelease(milliseconds);
    }

    void setCompressorMakeup(const float db)
    {
        m_amp.setCompressorMakeup(db);
    }

    void setChorusSpeed(const float value)
    {
        m_amp.setChorusSpeed(value);
    }

    void setChorusDepth(const float value)
    {
        m_amp.setChorusDepth(value);
    }

    void setSlapTime(const float milliseconds)
    {
        m_slap.setTimeMs(milliseconds);
    }

    void setSlapMix(const float value)
    {
        m_slap.setMix(value / kKnobMax);
    }

    void setSlapSpread(const float value)
    {
        m_slap.setSpread(value / kKnobMax);
    }

    void setDelayLeft(const float milliseconds)
    {
        m_delayLeftMs = milliseconds;
        m_delay.setTimesMs(m_delayLeftMs, m_delayRightMs);
    }

    void setDelayRight(const float milliseconds)
    {
        m_delayRightMs = milliseconds;
        m_delay.setTimesMs(m_delayLeftMs, m_delayRightMs);
    }

    void setDelayTone(const float value)
    {
        m_delay.setTone(value / kKnobMax);
    }

    void setDelayMix(const float value)
    {
        m_delay.setMix(value / kKnobMax);
    }

    void setFeedbackLeftToLeft(const float value)
    {
        setFeedbackPath(kLeftToLeft, value);
    }

    void setFeedbackRightToLeft(const float value)
    {
        setFeedbackPath(kRightToLeft, value);
    }

    void setFeedbackLeftToRight(const float value)
    {
        setFeedbackPath(kLeftToRight, value);
    }

    void setFeedbackRightToRight(const float value)
    {
        setFeedbackPath(kRightToRight, value);
    }

    void setKick(const bool pressed)
    {
        m_amp.setKick(pressed);
    }

    void setCabinet(const size_t type)
    {
        m_amp.setCabinet(type);
    }

    void setQuality(const size_t quality)
    {
        m_amp.setQuality(quality);
    }

    void processBlock(const AbacDsp::AudioBuffer<2, BlockSize>& in, AbacDsp::AudioBuffer<2, BlockSize>& out)
    {
        for (size_t i = 0; i < BlockSize; ++i)
        {
            const auto [ampLeft, ampRight] = m_amp.stepStereo(0.5f * (in(i, 0) + in(i, 1)));
            const auto [delayLeft, delayRight] = m_delay.step(ampLeft, ampRight);
            const auto [left, right] = m_slap.step(delayLeft, delayRight);
            out(i, 0) = left;
            out(i, 1) = right;
        }
    }

  private:
    static constexpr size_t kLeftToLeft{0};
    static constexpr size_t kRightToLeft{1};
    static constexpr size_t kLeftToRight{2};
    static constexpr size_t kRightToRight{3};

    void setFeedbackPath(const size_t path, const float value)
    {
        m_feedback[path] = value / kKnobMax;
        m_delay.setFeedback(m_feedback[0], m_feedback[1], m_feedback[2], m_feedback[3]);
    }

    TwinAmp m_amp;
    AbacDsp::AnalogStereoDelay m_delay;
    AbacDsp::SlapDelay m_slap;
    float m_delayLeftMs{AbacDsp::AnalogStereoDelay::kMinTimeMs};
    float m_delayRightMs{AbacDsp::AnalogStereoDelay::kMinTimeMs};
    std::array<float, 4> m_feedback{};
};
