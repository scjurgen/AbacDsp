#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

#include "Filters/BiquadCascade.h"
#include "Filters/HalfbandFir.h"
#include "Filters/TwinCabinet.h"
#include "Generators/TankKick.h"
#include "NonLinear/PushPullPowerStage.h"
#include "NonLinear/TriodeStage.h"
#include "Parameters/OnePoleSmoother.h"
#include "Reverbs/SpringReverb.h"
#include "TwinCircuit.h"

/// Whether the two sides are alike (the fitted cabinet, for reference runs) or each has its own voicing.
enum class SideVoicing
{
    Matched,
    Individual,
};

/**
 * @brief One output side of the stereo Twin: reverb driver, spring tank (High, Econ or Off) with its recovery tube,
 * V4B, phase inverter and 6L6GC power stage, cabinet and level.
 *
 * Takes the signal of its side and the tremolo gain; the gain multiplies the dry signal and the reverb return at V4B's
 * grid. Quality High runs the wet path at the host rate, Econ at half the rate, Off skips it. Real-time safe except the
 * constructor.
 */
class TwinSide : private TwinCircuit
{
  public:
    struct Stages
    {
        AbacDsp::TriodeStage driver;
        AbacDsp::TriodeStage recovery;
        AbacDsp::TriodeStage v4b;
        AbacDsp::PushPullPowerStage power;
    };

    TwinSide(const float sampleRate, const AbacDsp::TwinCabinetSide side, const SideVoicing voicing)
        : m_sampleRate{sampleRate}
        , m_stages{AbacDsp::TriodeStage{driverCircuit(), sampleRate},
                   AbacDsp::TriodeStage{recoveryCircuit(), sampleRate}, AbacDsp::TriodeStage{v4bCircuit(), sampleRate},
                   AbacDsp::PushPullPowerStage{powerCircuit(), sampleRate}}
        , m_inverterDivider{inverterDivider()}
        , m_inverterHighpass{sampleRate, inverterHighpassHz()}
        , m_returnHighpass{sampleRate, returnHighpassHz()}
        , m_spring{sampleRate, kSpringLimits}
        , m_diffuser{makeDiffuser(sampleRate)}
        , m_econSpring{0.5f * sampleRate, kEconSpringLimits}
        , m_econDiffuser{makeDiffuser(0.5f * sampleRate)}
        , m_decimator{AbacDsp::designHalfband<kHalfbandTaps>(kHalfbandAttenuationDb)}
        , m_interpolator{AbacDsp::designHalfband<kHalfbandTaps>(kHalfbandAttenuationDb)}
        , m_kick{sampleRate}
    {
        for (auto* smoother : smoothers())
        {
            smoother->setSampleRate(sampleRate);
            smoother->setTimeMs(kSmoothingMs);
        }
        if (voicing == SideVoicing::Individual)
        {
            m_tankScale = 1.0f + (side == AbacDsp::TwinCabinetSide::Left ? -kTankSpread : kTankSpread);
        }
        for (size_t i = 0; i < AbacDsp::kTwinCabinetTypes; ++i)
        {
            const auto type = static_cast<AbacDsp::TwinCabinetType>(i);
            m_cabinetDesigns[i] = voicing == SideVoicing::Matched ? AbacDsp::designTwinCabinet(type, sampleRate)
                                                                  : AbacDsp::designTwinCabinet(type, side, sampleRate);
            m_outputGains[i] = std::pow(10.0f, kOutputDb[i] / 20.0f);
        }
        AbacDsp::setTwinCabinet(m_cabinet, m_cabinetDesigns[m_cabinetType]);
        m_econTrim = std::pow(10.0f, kEconTrimDb / 20.0f);
        m_spring.setTank(springType(m_springType, kHighSections, m_tankScale));
        m_spring.setDecay(springDecay(m_decaySeconds));
        m_econSpring.setTank(springType(m_springType, kEconSections, m_tankScale));
        m_econSpring.setDecay(springDecay(m_decaySeconds));
        setLevel(0.0f);
        setReverb(2.0f);
        setDwell(0.0f);
        reset();
    }

    void setLevel(const float db) noexcept
    {
        m_level.setTarget(std::pow(10.0f, db / 20.0f));
    }

    /// The 100k linear Reverb pot: knob / 10 is the wiper's share.
    void setReverb(const float value) noexcept
    {
        m_reverb.setTarget(knob(value));
    }

    /// Spring type (two, three, one spring); a new type clears the tank and the diffuser.
    void setSpring(const size_t type) noexcept
    {
        const size_t clamped = std::min(type, kSpringTypes - 1);
        if (clamped != m_springType)
        {
            m_springType = clamped;
            m_spring.setTank(springType(clamped, kHighSections, m_tankScale));
            m_econSpring.setTank(springType(clamped, kEconSections, m_tankScale));
            clearDiffuser();
        }
    }

    /// T60 of the tank at low frequencies in seconds.
    void setDecay(const float seconds) noexcept
    {
        const float clamped = std::clamp(seconds, kMinDecay, kMaxDecay);
        if (differs(clamped, m_decaySeconds))
        {
            m_decaySeconds = clamped;
            m_spring.setDecay(springDecay(clamped));
            m_econSpring.setDecay(springDecay(clamped));
        }
    }

    /// Send level into the driver in dB (0 = the amp).
    void setDwell(const float db) noexcept
    {
        m_dwell.setTarget(std::pow(10.0f, std::clamp(db, kMinDwellDb, kMaxDwellDb) / 20.0f));
    }

    /// A rising edge kicks the tank once; holding the switch or releasing it does nothing.
    void setKick(const bool pressed) noexcept
    {
        if (pressed && !m_kickPressed && m_quality != ReverbQuality::Off)
        {
            m_kick.kick();
        }
        m_kickPressed = pressed;
    }

    /// Cabinet: 0 Jensen, 1 Bludotone. The change clears the cabinet's state at once (a click, accepted).
    void setCabinet(const size_t type) noexcept
    {
        const size_t clamped = std::min(type, AbacDsp::kTwinCabinetTypes - 1);
        if (clamped != m_cabinetType)
        {
            m_cabinetType = clamped;
            AbacDsp::setTwinCabinet(m_cabinet, m_cabinetDesigns[clamped]);
            m_cabinet.reset();
        }
    }

    /// Reverb quality: 0 off, 1 econ, 2 high. A change clears the whole wet path (the tail stops, a click is possible).
    void setQuality(const size_t value) noexcept
    {
        const auto quality = static_cast<ReverbQuality>(std::min(value, kReverbQualities - 1));
        if (quality != m_quality)
        {
            m_quality = quality;
            m_kick.setSampleRate(tankRate());
            resetWet();
        }
    }

    /// Snaps the smoothed knobs to their targets and puts every stage at rest.
    void reset() noexcept
    {
        for (auto* smoother : smoothers())
        {
            smoother->snapTo(smoother->getTarget());
        }
        m_cabinet.reset();
        m_inverterHighpass.reset();
        resetWet();
        m_stages.v4b.reset();
        m_stages.power.reset();
    }

    /// The side's output for its preamp signal (V2B's plate) and the tremolo gain.
    [[nodiscard]] float step(const float signal, const float tremoloGain) noexcept
    {
        const float dwell = m_dwell.next();
        const float reverb = m_reverb.next();
        float wet = 0.0f;
        if (m_quality != ReverbQuality::Off)
        {
            const float driver = m_stages.driver.step(signal * dwell);
            const float returned = tank(driver * kTurnsRatio * kTankGain);
            wet = m_returnHighpass.step(m_stages.recovery.step(returned)) * reverb;
        }
        const float v4b = m_stages.v4b.step((signal + kReturnWeight * wet) * tremoloGain);
        const float grid = m_inverterHighpass.step(v4b * m_inverterDivider);
        const float secondary = m_stages.power.step(grid);
        return m_cabinet.step(secondary) * m_level.next() * m_outputGains[m_cabinetType];
    }

    [[nodiscard]] ReverbQuality getQuality() const noexcept
    {
        return m_quality;
    }

    [[nodiscard]] AbacDsp::TwinCabinetType getCabinetType() const noexcept
    {
        return static_cast<AbacDsp::TwinCabinetType>(m_cabinetType);
    }

    [[nodiscard]] const Stages& getStages() const noexcept
    {
        return m_stages;
    }

    /// The tank of High, at the host rate.
    [[nodiscard]] const AbacDsp::SpringReverb& getSpring() const noexcept
    {
        return m_spring;
    }

    /// The tank of Econ, at half the host rate.
    [[nodiscard]] const AbacDsp::SpringReverb& getEconSpring() const noexcept
    {
        return m_econSpring;
    }

  private:
    void clearDiffuser() noexcept
    {
        for (auto& stage : m_diffuser)
        {
            stage.clear();
        }
        for (auto& stage : m_econDiffuser)
        {
            stage.clear();
        }
    }

    /// Rate of the tank, the diffuser and the kick: half the host rate for Econ.
    [[nodiscard]] float tankRate() const noexcept
    {
        return m_quality == ReverbQuality::Econ ? 0.5f * m_sampleRate : m_sampleRate;
    }

    void resetWet() noexcept
    {
        m_stages.driver.reset();
        clearDiffuser();
        m_kick.reset();
        m_spring.reset();
        m_econSpring.reset();
        m_decimator.reset();
        m_interpolator.reset();
        m_econHeld = 0.0f;
        m_econNext = 0.0f;
        m_econOdd = false;
        m_stages.recovery.reset();
        m_returnHighpass.reset();
    }

    /// The tank's output for its input at the host rate. Econ decimates every second sample, runs the tank once and
    /// hands out the two interpolated samples in turn.
    [[nodiscard]] float tank(const float send) noexcept
    {
        if (m_quality == ReverbQuality::High)
        {
            return m_spring.step(diffuse(m_diffuser, send) + m_kick.next() * kKickVolts);
        }
        if (!m_econOdd)
        {
            m_econOdd = true;
            m_econHeld = send;
            return m_econNext;
        }
        m_econOdd = false;
        const float low = m_decimator.step(m_econHeld, send);
        const float out = m_econTrim * m_econSpring.step(diffuse(m_econDiffuser, low) + m_kick.next() * kKickVolts);
        float first = 0.0f;
        m_interpolator.step(out, first, m_econNext);
        return first;
    }

    [[nodiscard]] std::array<AbacDsp::OnePoleSmoother*, 3> smoothers() noexcept
    {
        return {&m_level, &m_reverb, &m_dwell};
    }

    float m_sampleRate;
    Stages m_stages;
    std::array<float, AbacDsp::kTwinCabinetTypes> m_outputGains{};
    std::array<AbacDsp::TwinCabinetDesign, AbacDsp::kTwinCabinetTypes> m_cabinetDesigns{};
    AbacDsp::OnePoleSmoother m_level;
    AbacDsp::OnePoleSmoother m_reverb;
    AbacDsp::OnePoleSmoother m_dwell;
    float m_inverterDivider;
    Highpass m_inverterHighpass;
    Highpass m_returnHighpass;
    AbacDsp::SpringReverb m_spring;
    Diffuser m_diffuser;
    AbacDsp::SpringReverb m_econSpring;
    Diffuser m_econDiffuser;
    AbacDsp::HalfbandDecimator<kHalfbandTaps> m_decimator;
    AbacDsp::HalfbandInterpolator<kHalfbandTaps> m_interpolator;
    AbacDsp::TankKick m_kick;
    AbacDsp::BiquadCascade<AbacDsp::kTwinCabinetSections> m_cabinet;
    float m_tankScale{1.0f};
    size_t m_springType{0};
    size_t m_cabinetType{0};
    float m_decaySeconds{3.4f};
    ReverbQuality m_quality{ReverbQuality::High};
    float m_econTrim{1.0f};
    float m_econHeld{0.0f};
    float m_econNext{0.0f};
    bool m_econOdd{false};
    bool m_kickPressed{false};
};
