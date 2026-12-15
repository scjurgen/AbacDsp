#pragma once

#include <cassert>
#include <cmath>
#include <cstdint>
#include <functional>

#include "Analysis/Spectrogram.h"
#include "Audio/AudioBuffer.h"
#include "EffectBase.h"

template <size_t BlockSize>
class StubImpl final : public EffectBase
{
  public:
    explicit StubImpl(const float sampleRate)
        : EffectBase(sampleRate)
    {
    }
    void setBass(const float value)
    {
        m_bass = value;
    }
    void setMid(const float value)
    {
        m_mid = value;
    }
    void setTreble(const float value)
    {
        m_treble = value;
    }
    void setGain(const float value)
    {
        m_gain = value;
    }
    void setLevel(const float value)
    {
        m_level = std::pow(10.f, value / 20.f);
    }
    void setBright(const bool value)
    {
        m_bright = value;
    }
    void setReverb(const float value)
    {
        m_reverb = value;
    }
    void setKick(const bool value)
    {
        m_kick = value;
    }
    void setSpring(const size_t value)
    {
        m_spring = value;
    }
    void setDecay(const float value)
    {
        m_decay = value;
    }
    void setDwell(const float value)
    {
        m_dwell = std::pow(10.f, value / 20.f);
    }
    void setTremoloSpeed(const float value)
    {
        m_tremoloSpeed = value;
    }
    void setTremoloIntensity(const float value)
    {
        m_tremoloIntensity = value;
    }
    void setTremoloOrganic(const float value)
    {
        m_tremoloOrganic = value;
    }
    void setCompressorThreshold(const float value)
    {
        m_compressorThreshold = std::pow(10.f, value / 20.f);
    }
    void setCompressorRatio(const float value)
    {
        m_compressorRatio = value;
    }
    void setCompressorAttack(const float value)
    {
        m_compressorAttack = value;
    }
    void setCompressorRelease(const float value)
    {
        m_compressorRelease = value;
    }
    void setCompressorMakeup(const float value)
    {
        m_compressorMakeup = std::pow(10.f, value / 20.f);
    }
    void setChorusSpeed(const float value)
    {
        m_chorusSpeed = value;
    }
    void setChorusDepth(const float value)
    {
        m_chorusDepth = value;
    }
    void setSlapTime(const float value)
    {
        m_slapTime = value;
    }
    void setSlapMix(const float value)
    {
        m_slapMix = value;
    }
    void setSlapSpread(const float value)
    {
        m_slapSpread = value;
    }
    void setDelayLeft(const float value)
    {
        m_delayLeft = value;
    }
    void setDelayRight(const float value)
    {
        m_delayRight = value;
    }
    void setDelayTone(const float value)
    {
        m_delayTone = value;
    }
    void setDelayMix(const float value)
    {
        m_delayMix = value;
    }
    void setFeedbackLeftToLeft(const float value)
    {
        m_feedbackLeftToLeft = value;
    }
    void setFeedbackRightToLeft(const float value)
    {
        m_feedbackRightToLeft = value;
    }
    void setFeedbackLeftToRight(const float value)
    {
        m_feedbackLeftToRight = value;
    }
    void setFeedbackRightToRight(const float value)
    {
        m_feedbackRightToRight = value;
    }
    void setCabinet(const size_t value)
    {
        m_cabinet = value;
    }
    void setQuality(const size_t value)
    {
        m_quality = value;
    }

    void processBlock(const AbacDsp::AudioBuffer<2, BlockSize>& in, AbacDsp::AudioBuffer<2, BlockSize>& out)
    {
        for (size_t i = 0; i < BlockSize; ++i)
        {
            out(i, 0) = in(i, 0);
            out(i, 1) = in(i, 1);
        }
    }

  private:
    float m_bass{};
    float m_mid{};
    float m_treble{};
    float m_gain{};
    float m_level{};
    bool m_bright{};
    float m_reverb{};
    bool m_kick{};
    size_t m_spring{};
    float m_decay{};
    float m_dwell{};
    float m_tremoloSpeed{};
    float m_tremoloIntensity{};
    float m_tremoloOrganic{};
    float m_compressorThreshold{};
    float m_compressorRatio{};
    float m_compressorAttack{};
    float m_compressorRelease{};
    float m_compressorMakeup{};
    float m_chorusSpeed{};
    float m_chorusDepth{};
    float m_slapTime{};
    float m_slapMix{};
    float m_slapSpread{};
    float m_delayLeft{};
    float m_delayRight{};
    float m_delayTone{};
    float m_delayMix{};
    float m_feedbackLeftToLeft{};
    float m_feedbackRightToLeft{};
    float m_feedbackLeftToRight{};
    float m_feedbackRightToRight{};
    size_t m_cabinet{};
    size_t m_quality{};
};