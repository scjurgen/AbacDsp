#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

#include "Dynamics/RmsCompressor.h"
#include "Filters/FenderToneStack.h"
#include "Filters/VolumeBright.h"
#include "NonLinear/TriodeStage.h"
#include "Parameters/OnePoleSmoother.h"
#include "TwinCircuit.h"

/**
 * @brief The mono part of the Twin: compressor and makeup, V2A, tone stack, volume and bright, V2B.
 *
 * Ratio 1 with makeup 0 dB leaves the input untouched. The tone stack and the bright cap are redesigned every
 * kDesignInterval samples while their knobs move. Real-time safe except the constructor.
 */
class TwinPreamp : private TwinCircuit
{
  public:
    struct Stages
    {
        AbacDsp::TriodeStage v2a;
        AbacDsp::TriodeStage v2b;
    };

    explicit TwinPreamp(const float sampleRate)
        : m_stages{AbacDsp::TriodeStage{v2aCircuit(), sampleRate}, AbacDsp::TriodeStage{v2bCircuit(), sampleRate}}
        , m_compressor{sampleRate}
    {
        for (auto* smoother : smoothers())
        {
            smoother->setSampleRate(sampleRate);
            smoother->setTimeMs(kSmoothingMs);
        }
        AbacDsp::ToneStackComponents stack = AbacDsp::kToneStackTwinReverbAB763;
        stack.rSource = plateOutputResistance(v2aCircuit().stage);
        stack.rLoad = kVolumePot;
        m_toneStack.setComponents(stack);
        m_toneStack.setSampleRate(sampleRate);
        m_toneStack.setRampSamples(kDesignInterval);
        m_bright.setSampleRate(sampleRate);
        m_bright.setRampSamples(kDesignInterval);
        setBass(5.0f);
        setMid(5.0f);
        setTreble(5.0f);
        setGain(3.0f);
        setCompressorThreshold(0.0f);
        setCompressorRatio(1.0f);
        setCompressorAttack(20.0f);
        setCompressorRelease(100.0f);
        setCompressorMakeup(0.0f);
        reset();
    }

    void setBass(const float value) noexcept
    {
        m_bass.setTarget(knob(value));
    }

    void setMid(const float value) noexcept
    {
        m_mid.setTarget(knob(value));
    }

    void setTreble(const float value) noexcept
    {
        m_treble.setTarget(knob(value));
    }

    void setGain(const float value) noexcept
    {
        m_gain.setTarget(gainTravel(value));
    }

    void setBright(const bool on) noexcept
    {
        m_brightAmount.setTarget(on ? 1.0f : 0.0f);
    }

    void setCompressorThreshold(const float db) noexcept
    {
        m_compThreshold.setTarget(std::clamp(db, -60.0f, 0.0f));
    }

    /// Ratio 1 to kMaxCompressorRatio, smoothed as its reciprocal: the gain change in dB is linear in it.
    void setCompressorRatio(const float ratio) noexcept
    {
        m_compInverseRatio.setTarget(1.0f / std::clamp(ratio, 1.0f, kMaxCompressorRatio));
    }

    void setCompressorAttack(const float milliseconds) noexcept
    {
        m_compressor.setAttackMs(milliseconds);
    }

    void setCompressorRelease(const float milliseconds) noexcept
    {
        m_compressor.setReleaseMs(milliseconds);
    }

    /// Gain behind the compressor in dB: how hard the compressed signal hits the preamp.
    void setCompressorMakeup(const float db) noexcept
    {
        m_compMakeup.setTarget(std::pow(10.0f, std::clamp(db, 0.0f, 24.0f) / 20.0f));
    }

    /// Snaps the smoothed knobs to their targets, designs the filters for them and puts every stage at rest.
    void reset() noexcept
    {
        for (auto* smoother : smoothers())
        {
            smoother->snapTo(smoother->getTarget());
        }
        design();
        m_bright.setAmount(m_brightAmount.getCurrent());
        m_toneStack.reset();
        m_bright.reset();
        m_compressor.setThresholdDb(m_compThreshold.getCurrent());
        m_compressor.setRatio(1.0f / m_compInverseRatio.getCurrent());
        m_compressor.reset();
        m_stages.v2a.reset();
        m_stages.v2b.reset();
        m_countdown = kDesignInterval;
    }

    /// The mono input through compressor and preamp: V2B's output.
    [[nodiscard]] float step(const float in) noexcept
    {
        advanceDesign();
        m_compressor.setThresholdDb(m_compThreshold.next());
        m_compressor.setRatio(1.0f / m_compInverseRatio.next());
        const float compressed = m_compressor.step(in) * m_compMakeup.next();
        const float v2a = m_stages.v2a.step(compressed * kInputVolts);
        const float wiper = m_bright.step(m_toneStack.step(v2a)) * volumeForTravel(m_gain.getCurrent());
        return m_stages.v2b.step(wiper);
    }

    [[nodiscard]] const Stages& getStages() const noexcept
    {
        return m_stages;
    }

  private:
    [[nodiscard]] std::array<AbacDsp::OnePoleSmoother*, 8> smoothers() noexcept
    {
        return {&m_bass,         &m_mid,           &m_treble,           &m_gain,
                &m_brightAmount, &m_compThreshold, &m_compInverseRatio, &m_compMakeup};
    }

    void design() noexcept
    {
        const float bass = m_bass.getCurrent();
        const float mid = m_mid.getCurrent();
        const float treble = m_treble.getCurrent();
        if (differs(bass, m_designedBass) || differs(mid, m_designedMid) || differs(treble, m_designedTreble))
        {
            m_toneStack.setControls(static_cast<double>(bass), static_cast<double>(mid), static_cast<double>(treble));
            m_designedBass = bass;
            m_designedMid = mid;
            m_designedTreble = treble;
        }
        const float gain = m_gain.getCurrent();
        if (differs(gain, m_designedGain))
        {
            m_bright.setVolume(static_cast<double>(potForTravel(gain)));
            m_designedGain = gain;
        }
    }

    /// Advances the smoothed tone and gain knobs and the bright amount; the filters follow every kDesignInterval.
    void advanceDesign() noexcept
    {
        static_cast<void>(m_bass.next());
        static_cast<void>(m_mid.next());
        static_cast<void>(m_treble.next());
        static_cast<void>(m_gain.next());
        if (--m_countdown == 0)
        {
            m_countdown = kDesignInterval;
            design();
        }
        m_bright.setAmount(m_brightAmount.next());
    }

    Stages m_stages;
    AbacDsp::OnePoleSmoother m_bass;
    AbacDsp::OnePoleSmoother m_mid;
    AbacDsp::OnePoleSmoother m_treble;
    AbacDsp::OnePoleSmoother m_gain;
    AbacDsp::OnePoleSmoother m_brightAmount;
    AbacDsp::OnePoleSmoother m_compThreshold;
    AbacDsp::OnePoleSmoother m_compInverseRatio;
    AbacDsp::OnePoleSmoother m_compMakeup;
    AbacDsp::FenderToneStack m_toneStack;
    AbacDsp::VolumeBright m_bright;
    AbacDsp::RmsCompressor m_compressor;
    size_t m_countdown{kDesignInterval};
    float m_designedBass{-1.0f};
    float m_designedMid{-1.0f};
    float m_designedTreble{-1.0f};
    float m_designedGain{-1.0f};
};
