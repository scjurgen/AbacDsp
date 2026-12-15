#pragma once

#include <cmath>
#include <cstddef>
#include <span>
#include <tuple>
#include <utility>

#include "Modulation/DimensionChorus.h"
#include "Modulation/OpticalTremolo.h"
#include "Parameters/OnePoleSmoother.h"
#include "TwinCircuit.h"
#include "TwinPreamp.h"
#include "TwinSide.h"

/**
 * @brief A Fender Twin Reverb (AB763, vibrato channel) as a stereo amp: one mono preamp, a Dimension-style chorus that
 * makes two signals, and two output sides, each with its own spring tank, power stage and cabinet.
 *
 * in -> compressor -> V2A -> tone stack -> volume + bright -> V2B -> chorus -> left, right. Each side: reverb driver ->
 * spring tank -> V4A, added to its signal, times the tremolo gain (one tremolo for both sides) -> V4B -> phase
 * inverter + 6L6GC -> cabinet -> level. Ratio 1 with makeup 0 dB, Tremolo Intensity 0 and Chorus Depth 0 leave the
 * signal untouched. Real-time safe except the constructor.
 */
class TwinAmp : public TwinCircuit
{
  public:
    explicit TwinAmp(const float sampleRate, const SideVoicing voicing = SideVoicing::Individual)
        : m_preamp{sampleRate}
        , m_chorus{sampleRate}
        , m_tremolo{sampleRate}
        , m_left{sampleRate, AbacDsp::TwinCabinetSide::Left, voicing}
        , m_right{sampleRate, AbacDsp::TwinCabinetSide::Right, voicing}
    {
        m_chorusDepth.setSampleRate(sampleRate);
        m_chorusDepth.setTimeMs(kSmoothingMs);
        setTremoloSpeed(5.0f);
        setTremoloIntensity(0.0f);
        setTremoloOrganic(0.0f);
        setChorusSpeed(5.0f);
        setChorusDepth(0.0f);
        reset();
    }

    void setBass(const float value) noexcept
    {
        m_preamp.setBass(value);
    }

    void setMid(const float value) noexcept
    {
        m_preamp.setMid(value);
    }

    void setTreble(const float value) noexcept
    {
        m_preamp.setTreble(value);
    }

    void setGain(const float value) noexcept
    {
        m_preamp.setGain(value);
    }

    void setBright(const bool on) noexcept
    {
        m_preamp.setBright(on);
    }

    void setCompressorThreshold(const float db) noexcept
    {
        m_preamp.setCompressorThreshold(db);
    }

    void setCompressorRatio(const float ratio) noexcept
    {
        m_preamp.setCompressorRatio(ratio);
    }

    void setCompressorAttack(const float milliseconds) noexcept
    {
        m_preamp.setCompressorAttack(milliseconds);
    }

    void setCompressorRelease(const float milliseconds) noexcept
    {
        m_preamp.setCompressorRelease(milliseconds);
    }

    void setCompressorMakeup(const float db) noexcept
    {
        m_preamp.setCompressorMakeup(db);
    }

    /// Chorus speed knob 0 to 10: geometric between kChorusMinHz and kChorusMaxHz.
    void setChorusSpeed(const float value) noexcept
    {
        m_chorus.setSpeedHz(kChorusMinHz * std::pow(kChorusMaxHz / kChorusMinHz, knob(value)));
    }

    /// Chorus depth knob 0 to 10: 0 is off, 10 swings each tap by kChorusMaxDepthMs.
    void setChorusDepth(const float value) noexcept
    {
        m_chorusDepth.setTarget(knob(value) * kChorusMaxDepthMs);
    }

    /// Tremolo speed knob 0 to 10: geometric between the two measured speeds.
    void setTremoloSpeed(const float value) noexcept
    {
        m_tremolo.setRate(tremoloRateForKnob(value));
    }

    void setTremoloIntensity(const float value) noexcept
    {
        m_tremolo.setIntensity(knob(value));
    }

    /// Variation from cycle to cycle and a slow drift of the speed; 0 plays the measured curves exactly.
    void setTremoloOrganic(const float value) noexcept
    {
        m_tremolo.setOrganic(knob(value));
    }

    void setLevel(const float db) noexcept
    {
        m_left.setLevel(db);
        m_right.setLevel(db);
    }

    void setReverb(const float value) noexcept
    {
        m_left.setReverb(value);
        m_right.setReverb(value);
    }

    void setSpring(const size_t type) noexcept
    {
        m_left.setSpring(type);
        m_right.setSpring(type);
    }

    void setDecay(const float seconds) noexcept
    {
        m_left.setDecay(seconds);
        m_right.setDecay(seconds);
    }

    void setDwell(const float db) noexcept
    {
        m_left.setDwell(db);
        m_right.setDwell(db);
    }

    void setKick(const bool pressed) noexcept
    {
        m_left.setKick(pressed);
        m_right.setKick(pressed);
    }

    void setCabinet(const size_t type) noexcept
    {
        m_left.setCabinet(type);
        m_right.setCabinet(type);
    }

    void setQuality(const size_t value) noexcept
    {
        m_left.setQuality(value);
        m_right.setQuality(value);
    }

    /// Snaps the smoothed knobs to their targets and puts every stage at rest.
    void reset() noexcept
    {
        m_chorusDepth.snapTo(m_chorusDepth.getTarget());
        m_preamp.reset();
        m_chorus.reset();
        m_tremolo.reset();
        m_left.reset();
        m_right.reset();
    }

    /// {left, right} for one mono input sample.
    [[nodiscard]] std::pair<float, float> stepStereo(const float in) noexcept
    {
        const float signal = m_preamp.step(in);
        const float depth = m_chorusDepth.next();
        m_chorus.setDepthMs(depth < kChorusOffMs ? 0.0f : depth);
        const auto [leftSignal, rightSignal] = m_chorus.step(signal);
        const float gain = m_tremolo.nextGain();
        return {m_left.step(leftSignal, gain), m_right.step(rightSignal, gain)};
    }

    void processBlock(const std::span<const float> in, const std::span<float> left,
                      const std::span<float> right) noexcept
    {
        for (size_t i = 0; i < in.size(); ++i)
        {
            std::tie(left[i], right[i]) = stepStereo(in[i]);
        }
    }

    [[nodiscard]] const TwinPreamp& preamp() const noexcept
    {
        return m_preamp;
    }

    [[nodiscard]] const TwinSide& side(const AbacDsp::TwinCabinetSide which) const noexcept
    {
        return which == AbacDsp::TwinCabinetSide::Left ? m_left : m_right;
    }

  private:
    TwinPreamp m_preamp;
    AbacDsp::OnePoleSmoother m_chorusDepth;
    AbacDsp::DimensionChorus m_chorus;
    AbacDsp::OpticalTremolo m_tremolo;
    TwinSide m_left;
    TwinSide m_right;
};
