#pragma once

#include <cstddef>

#include "Audio/AudioBuffer.h"
#include "EffectBase.h"
#include "TwinAmp.h"

template <size_t BlockSize>
class JaysTwinImpl final : public EffectBase
{
  public:
    explicit JaysTwinImpl(const float sampleRate)
        : EffectBase(sampleRate)
        , m_amp(sampleRate)
    {
    }

    void setBass(const float value)
    {
        m_amp.setBass(value);
    }

    void setMid(const float value)
    {
        m_amp.setMid(value);
    }

    void setTreble(const float value)
    {
        m_amp.setTreble(value);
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
            const float sample = m_amp.step(0.5f * (in(i, 0) + in(i, 1)));
            out(i, 0) = sample;
            out(i, 1) = sample;
        }
    }

  private:
    TwinAmp m_amp;
};
