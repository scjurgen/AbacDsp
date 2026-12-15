#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <functional>
#include <numbers>
#include <span>
#include <utility>

#include "Diffuser/SchroederAllpass.h"
#include "Dynamics/RmsCompressor.h"
#include "Filters/BiquadCascade.h"
#include "Filters/FenderToneStack.h"
#include "Filters/HalfbandFir.h"
#include "Filters/OnePoleFilter.h"
#include "Filters/TwinCabinet.h"
#include "Filters/VolumeBright.h"
#include "Generators/TankKick.h"
#include "Modulation/DimensionChorus.h"
#include "Modulation/OpticalTremolo.h"
#include "NonLinear/KorenTube.h"
#include "NonLinear/PushPullPowerStage.h"
#include "NonLinear/TriodeStage.h"
#include "Parameters/OnePoleSmoother.h"
#include "Reverbs/SpringReverb.h"

/**
 * @brief A Fender Twin Reverb (AB763, vibrato channel) for guitar: compressor, tube stages, tone stack, bright cap,
 * optical tremolo, spring reverb with kick, 2x12 cabinet, Dimension-style chorus.
 *
 * in -> compressor + makeup -> V2A -> tone stack -> volume + bright -> V2B -> tremolo -> V4B -> phase inverter +
 * 6L6GC push-pull -> cabinet -> level -> chorus (stereo). V2B also feeds the reverb: dwell -> V3 driver -> diffuser ->
 * SpringReverb (+ TankKick) -> V4A recovery -> Reverb pot -> V4B grid, where it meets the dry signal ahead of the
 * tremolo. Everything up to the cabinet is in volts with the AB763 component values. Ratio 1 with makeup 0 dB, Tremolo
 * Intensity 0 and Chorus Depth 0 leave the signal untouched. Quality High runs the wet path at the host rate, Econ at
 * half the rate, Off skips it. Real-time safe except the constructor.
 */
class TwinAmp
{
  public:
    static constexpr float kSmoothingMs{20.0f};
    static constexpr size_t kDesignInterval{16};
    static constexpr float kInputVolts{1.0f};
    static constexpr float kPotAtGainZero{0.5f / 9.0f};
    static constexpr float kElevenGain{1.5f};
    static constexpr float kMaxGain{11.0f};
    /// Output trim per cabinet (Jensen, Bludotone): the defaults at Reverb 0 as loud as the dry input.
    static constexpr std::array<float, AbacDsp::kTwinCabinetTypes> kOutputDb{-42.3f, -43.0f};

    enum class ReverbQuality : size_t
    {
        Off = 0,
        Econ = 1,
        High = 2,
    };
    static constexpr size_t kReverbQualities{3};
    static constexpr size_t kHighSections{100};
    static constexpr size_t kEconSections{50};
    static constexpr size_t kHalfbandTaps{23};
    static constexpr double kHalfbandAttenuationDb{90.0};
    /// Econ's tank output against High's, measured so that both sit at the same Reverb level.
    static constexpr float kEconTrimDb{-0.8f};

    static constexpr size_t kSpringTypes{3};
    static constexpr float kMinDecay{1.2f};
    static constexpr float kMaxDecay{4.0f};
    static constexpr float kMinDwellDb{-24.0f};
    static constexpr float kMaxDwellDb{12.0f};
    /// Tank output volts per volt on the transformer's secondary, not published for any tank: set by listening.
    static constexpr float kTankGain{0.00309f};

    /// J. Dattorro, "Effect Design, Part 1", JAES 1997, figure 1: the input diffusers (lengths in samples at 29761
    /// Hz, gains), lengths times kDiffuserStretch.
    static constexpr size_t kDiffuserStages{4};
    static constexpr float kDattorroRate{29761.0f};
    static constexpr std::array<float, kDiffuserStages> kDiffuserDattorroSamples{142.0f, 107.0f, 379.0f, 277.0f};
    static constexpr std::array<float, kDiffuserStages> kDiffuserGains{0.75f, 0.75f, 0.625f, 0.625f};
    static constexpr float kDiffuserStretch{2.0f};

    static constexpr float kMaxCompressorRatio{20.0f};
    static constexpr float kChorusMinHz{0.1f};
    static constexpr float kChorusMaxHz{4.0f};
    static constexpr float kChorusMaxDepthMs{3.0f};
    /// Below this smoothed depth the chorus is switched off, so turning Depth to 0 ends in the exact bypass.
    static constexpr float kChorusOffMs{1e-3f};

    /// The driver's largest swing on the transformer's primary, and the full jolt of a kick against it.
    static constexpr float kDriverSwingVolts{361.0f};
    static constexpr float kKickOverDrive{10.0f};

    struct Stages
    {
        AbacDsp::TriodeStage v2a;
        AbacDsp::TriodeStage v2b;
        AbacDsp::TriodeStage driver;
        AbacDsp::TriodeStage recovery;
        AbacDsp::TriodeStage v4b;
        AbacDsp::PushPullPowerStage power;
    };

    explicit TwinAmp(const float sampleRate)
        : m_sampleRate{sampleRate}
        , m_stages{AbacDsp::TriodeStage{v2aCircuit(), sampleRate},
                   AbacDsp::TriodeStage{v2bCircuit(), sampleRate},
                   AbacDsp::TriodeStage{driverCircuit(), sampleRate},
                   AbacDsp::TriodeStage{recoveryCircuit(), sampleRate},
                   AbacDsp::TriodeStage{v4bCircuit(), sampleRate},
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
        , m_tremolo{sampleRate}
        , m_compressor{sampleRate}
        , m_chorus{sampleRate}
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
        for (size_t i = 0; i < AbacDsp::kTwinCabinetTypes; ++i)
        {
            m_cabinetDesigns[i] = AbacDsp::designTwinCabinet(static_cast<AbacDsp::TwinCabinetType>(i), sampleRate);
            m_outputGains[i] = std::pow(10.0f, kOutputDb[i] / 20.0f);
        }
        AbacDsp::setTwinCabinet(m_cabinet, m_cabinetDesigns[m_cabinetType]);
        m_econTrim = std::pow(10.0f, kEconTrimDb / 20.0f);
        m_spring.setTank(springType(m_springType, kHighSections));
        m_spring.setDecay(springDecay(m_decaySeconds));
        m_econSpring.setTank(springType(m_springType, kEconSections));
        m_econSpring.setDecay(springDecay(m_decaySeconds));
        setBass(5.0f);
        setMid(5.0f);
        setTreble(5.0f);
        setGain(3.0f);
        setLevel(0.0f);
        setReverb(2.0f);
        setDwell(0.0f);
        setTremoloSpeed(5.0f);
        setTremoloIntensity(0.0f);
        setTremoloOrganic(0.0f);
        setCompressorThreshold(0.0f);
        setCompressorRatio(1.0f);
        setCompressorAttack(20.0f);
        setCompressorRelease(100.0f);
        setCompressorMakeup(0.0f);
        setChorusSpeed(5.0f);
        setChorusDepth(0.0f);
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

    void setLevel(const float db) noexcept
    {
        m_level.setTarget(std::pow(10.0f, db / 20.0f));
    }

    void setBright(const bool on) noexcept
    {
        m_brightAmount.setTarget(on ? 1.0f : 0.0f);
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
            m_spring.setTank(springType(clamped, kHighSections));
            m_econSpring.setTank(springType(clamped, kEconSections));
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

    /// Tremolo rate in Hz for a speed knob value 0 to 10.
    [[nodiscard]] static float tremoloRateForKnob(const float value) noexcept
    {
        const float ratio = AbacDsp::OpticalTremolo::kMaxRateHz / AbacDsp::OpticalTremolo::kMinRateHz;
        return AbacDsp::OpticalTremolo::kMinRateHz * std::pow(ratio, knob(value));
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
        m_cabinet.reset();
        m_tremolo.reset();
        m_compressor.setThresholdDb(m_compThreshold.getCurrent());
        m_compressor.setRatio(1.0f / m_compInverseRatio.getCurrent());
        m_compressor.reset();
        m_chorus.reset();
        m_inverterHighpass.reset();
        resetWet();
        m_stages.v2a.reset();
        m_stages.v2b.reset();
        m_stages.v4b.reset();
        m_stages.power.reset();
        m_countdown = kDesignInterval;
    }

    [[nodiscard]] float step(const float in) noexcept
    {
        advanceDesign();
        m_compressor.setThresholdDb(m_compThreshold.next());
        m_compressor.setRatio(1.0f / m_compInverseRatio.next());
        const float compressed = m_compressor.step(in) * m_compMakeup.next();
        const float v2a = m_stages.v2a.step(compressed * kInputVolts);
        const float wiper = m_bright.step(m_toneStack.step(v2a)) * volumeForTravel(m_gain.getCurrent());
        const float v2b = m_stages.v2b.step(wiper);
        const float dwell = m_dwell.next();
        const float reverb = m_reverb.next();
        float wet = 0.0f;
        if (m_quality != ReverbQuality::Off)
        {
            const float driver = m_stages.driver.step(v2b * dwell);
            const float returned = tank(driver * kTurnsRatio * kTankGain);
            wet = m_returnHighpass.step(m_stages.recovery.step(returned)) * reverb;
        }
        const float v4b = m_stages.v4b.step(m_tremolo.step(v2b + kReturnWeight * wet));
        const float grid = m_inverterHighpass.step(v4b * m_inverterDivider);
        const float secondary = m_stages.power.step(grid);
        return m_cabinet.step(secondary) * m_level.next() * m_outputGains[m_cabinetType];
    }

    /// The amp followed by the chorus: {left, right}.
    [[nodiscard]] std::pair<float, float> stepStereo(const float in) noexcept
    {
        const float mono = step(in);
        const float depth = m_chorusDepth.next();
        m_chorus.setDepthMs(depth < kChorusOffMs ? 0.0f : depth);
        return m_chorus.step(mono);
    }

    void processBlock(const std::span<const float> in, const std::span<float> out) noexcept
    {
        for (size_t i = 0; i < in.size(); ++i)
        {
            out[i] = step(in[i]);
        }
    }

    /// Voltage gain of the volume pot (taper, and the drive beyond 10) for a gain knob value 0 to 11.
    [[nodiscard]] static float volumeForGain(const float gain) noexcept
    {
        return volumeForTravel(gainTravel(gain));
    }

    /// Position of the volume pot (0 to 1) for a gain knob value; it ends at 10.
    [[nodiscard]] static float potForGain(const float gain) noexcept
    {
        return potForTravel(gainTravel(gain));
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

    /// Length in samples of a diffuser stage at a sample rate.
    [[nodiscard]] static size_t diffuserLength(const size_t stage, const float sampleRate) noexcept
    {
        return static_cast<size_t>(
            std::lround(kDiffuserDattorroSamples[stage] * kDiffuserStretch * sampleRate / kDattorroRate));
    }

    /// The tank of a spring type: 0 two springs, 1 three springs, 2 one spring (spread of 7 % in length, 5 % in fC).
    [[nodiscard]] static AbacDsp::SpringReverb::Tank springType(const size_t type, const size_t sections) noexcept
    {
        AbacDsp::SpringReverb::Spring first{};
        first.lowSections = sections;
        first.highSections = 0;
        AbacDsp::SpringReverb::Spring longer = first;
        longer.roundTripSeconds = first.roundTripSeconds * 1.07f;
        longer.transitionHz = first.transitionHz * 0.95f;
        AbacDsp::SpringReverb::Spring shorter = first;
        shorter.roundTripSeconds = first.roundTripSeconds * 0.93f;
        shorter.transitionHz = first.transitionHz * 1.05f;
        AbacDsp::SpringReverb::Tank tank{};
        tank.springs = {first, longer, shorter, first};
        tank.springCount = type == 0 ? 2 : (type == 1 ? 3 : 1);
        return tank;
    }

    /// Decay of the tank: T60 at low frequencies, the papers' undamped fC, the wide-band series 1.3 times longer.
    [[nodiscard]] static AbacDsp::SpringReverb::Decay springDecay(const float seconds) noexcept
    {
        return {seconds, 1.0f, 1.3f};
    }

    static constexpr double kVolumePot{1e6};
    static constexpr double kMixResistor{220e3};
    static constexpr double kMixShare{0.5};
    static constexpr double kInverterGridLeak{1e6};
    static constexpr double kInverterCap{1e-9};
    static constexpr double kPreampSupply{410.0};
    static constexpr double kWiperResistanceAtSeven{200e3};
    static constexpr double kScreenSupply{458.0};
    static constexpr double kSendCap{1.0 / (1.0 / 22e-9 + 1.0 / 500e-12)};
    static constexpr double kDriverGridLeak{1e6};
    static constexpr double kReverbPrimary{25e3};
    static constexpr double kTankOutput{2250.0};
    static constexpr double kRecoveryGridLeak{220e3};
    static constexpr double kReturnCap{3e-9};
    static constexpr double kReverbPot{100e3};
    static constexpr double kReverbAttenuation{470e3};

    /// V2A is DC-coupled (1M at the jack, 68k stopper); the 1 F stands for the missing coupling capacitor.
    [[nodiscard]] static AbacDsp::TriodeStageCircuit v2aCircuit() noexcept
    {
        return {
            {AbacDsp::Koren::k12AX7, kPreampSupply, 100e3, 1.5e3, 1, 100e3}, 25e-6, {0.0, 1.0, 1e6, 68e3, 0.0}, 20.0};
    }

    /// V2B hangs on the pot's wiper: a DC path through the pot, no coupling cap, no grid leak beyond the pot.
    [[nodiscard]] static AbacDsp::TriodeStageCircuit v2bCircuit() noexcept
    {
        return {{AbacDsp::Koren::k12AX7, kPreampSupply, 100e3, 820.0, 2, 88e3},
                25e-6,
                {kWiperResistanceAtSeven, 1.0, 1e9, 0.0, 0.0},
                40.0};
    }

    /// One half of V3 with the shared cathode; 1 ohm stands for the unpublished DC resistance of the primary.
    [[nodiscard]] static AbacDsp::TriodeStageCircuit driverCircuit() noexcept
    {
        return {{AbacDsp::Koren::k12AT7, kScreenSupply, 1.0, 2.2e3, 2, 2.0 * kReverbPrimary},
                25e-6,
                {32.2e3, kSendCap, kDriverGridLeak, 0.0, 0.0},
                400.0};
    }

    /// V4A: DC-coupled to the tank's coil, 220k across it; the load is the plate resistor and the pot behind 3 nF.
    [[nodiscard]] static AbacDsp::TriodeStageCircuit recoveryCircuit() noexcept
    {
        return {{AbacDsp::Koren::k12AX7, kPreampSupply, 100e3, 820.0, 2, 1.0 / (1.0 / 100e3 + 1.0 / kReverbPot)},
                25e-6,
                {kTankOutput, 1.0, kRecoveryGridLeak, 0.0, 0.0},
                20.0};
    }

    [[nodiscard]] static AbacDsp::TriodeStageCircuit v4bCircuit() noexcept
    {
        return {{AbacDsp::Koren::k12AX7, kPreampSupply, 100e3, 820.0, 2, 81e3},
                25e-6,
                {3.3e6 + 32.2e3, 22e-9, 149.9e3, 0.0, 0.0},
                400.0};
    }

    [[nodiscard]] static AbacDsp::PushPullPowerStageCircuit powerCircuit() noexcept
    {
        return {{AbacDsp::Koren::k12AT7, 450.0, 82e3, 100e3, 470.0, 22e3, 47.0, 129e3},
                {AbacDsp::Koren::k6L6GC, 460.0, 458.0, -52.0, 2000.0, 4.0, 2},
                0.1e-6,
                220e3,
                1.5e3,
                820.0,
                47.0,
                40.0,
                500.0};
    }

  private:
    /// Secondary volts per primary volt of the 125A20B (25k:8 ohm).
    static constexpr float kTurnsRatio{0.01788854f};
    /// V4B's source resistance over the return's 470k: the wiper's weight against V2B's plate at the grid node.
    static constexpr float kReturnWeight{static_cast<float>((3.3e6 + 32.2e3) / kReverbAttenuation)};
    static constexpr AbacDsp::SpringReverb::Limits kSpringLimits{0.1f, 4000.0f, kHighSections, 0};
    static constexpr AbacDsp::SpringReverb::Limits kEconSpringLimits{0.1f, 4000.0f, kEconSections, 0};
    /// A full jolt at the tank's input.
    static constexpr float kKickVolts{kKickOverDrive * kDriverSwingVolts * kTurnsRatio * kTankGain};
    /// Longest diffuser stage at 48 kHz with a margin (1223 samples); the buffers scale with the rate.
    static constexpr size_t kDiffuserMax48kHz{1280};
    static constexpr size_t kDiffuserBlock{16};
    using DiffuserStage = AbacDsp::SchroederAllPassSoftTransition<kDiffuserMax48kHz, kDiffuserBlock>;
    using Diffuser = std::array<DiffuserStage, kDiffuserStages>;
    using Highpass = AbacDsp::OnePoleFilter<AbacDsp::OnePoleFilterCharacteristic::HighPass>;

    [[nodiscard]] static Diffuser makeDiffuser(const float sampleRate)
    {
        Diffuser diffuser{DiffuserStage{sampleRate}, DiffuserStage{sampleRate}, DiffuserStage{sampleRate},
                          DiffuserStage{sampleRate}};
        for (size_t i = 0; i < kDiffuserStages; ++i)
        {
            diffuser[i].setSize(diffuserLength(i, sampleRate), true);
            diffuser[i].setGain(kDiffuserGains[i]);
        }
        return diffuser;
    }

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

    [[nodiscard]] static float diffuse(Diffuser& diffuser, const float in) noexcept
    {
        float x = in;
        for (auto& stage : diffuser)
        {
            x = stage.step(x);
        }
        return x;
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

    /// Plate resistance in parallel with the plate resistor, at the stage's operating point.
    [[nodiscard]] static double plateOutputResistance(const AbacDsp::Koren::CommonCathode& stage)
    {
        const auto op = AbacDsp::Koren::operatingPoint(stage);
        const double rp = AbacDsp::Koren::plateResistance(stage.tube, op.plate - op.cathode, -op.cathode);
        return 1.0 / (1.0 / rp + 1.0 / stage.plateResistor);
    }

    [[nodiscard]] static double inverterSourceResistance()
    {
        return (kMixResistor + plateOutputResistance(v4bCircuit().stage)) / 2.0;
    }

    /// Volts at the inverter grid per volt at V4B's plate.
    [[nodiscard]] static float inverterDivider()
    {
        return static_cast<float>(kMixShare * kInverterGridLeak / (kInverterGridLeak + inverterSourceResistance()));
    }

    [[nodiscard]] static float inverterHighpassHz()
    {
        return static_cast<float>(
            1.0 / (2.0 * std::numbers::pi * (kInverterGridLeak + inverterSourceResistance()) * kInverterCap));
    }

    /// Corner of the 3 nF into the Reverb pot behind V4A's plate.
    [[nodiscard]] static float returnHighpassHz()
    {
        return static_cast<float>(1.0 / (2.0 * std::numbers::pi *
                                         (plateOutputResistance(recoveryCircuit().stage) + kReverbPot) * kReturnCap));
    }

    /// Gain knob value 0 to 11 as travel 0 to 1.1 (1 at 10).
    [[nodiscard]] static float gainTravel(const float value) noexcept
    {
        return std::clamp(value, 0.0f, kMaxGain) / 10.0f;
    }

    [[nodiscard]] static float potForTravel(const float travel) noexcept
    {
        return kPotAtGainZero + (1.0f - kPotAtGainZero) * std::min(travel, 1.0f);
    }

    [[nodiscard]] static float volumeForTravel(const float travel) noexcept
    {
        const auto taper = static_cast<float>(AbacDsp::audioTaper(static_cast<double>(potForTravel(travel))));
        const float beyondTen = std::max(travel - 1.0f, 0.0f) * 10.0f;
        return taper * std::pow(kElevenGain, beyondTen);
    }

    [[nodiscard]] static bool differs(const float a, const float b) noexcept
    {
        return !std::equal_to<float>{}(a, b);
    }

    /// Knob value 0 to 10 as travel 0 to 1.
    [[nodiscard]] static float knob(const float value) noexcept
    {
        return std::clamp(value, 0.0f, 10.0f) / 10.0f;
    }

    [[nodiscard]] std::array<AbacDsp::OnePoleSmoother*, 12> smoothers() noexcept
    {
        return {&m_bass,         &m_mid,    &m_treble,         &m_gain,        &m_level,       &m_brightAmount,
                &m_reverb,       &m_dwell,  &m_compThreshold,  &m_compInverseRatio, &m_compMakeup, &m_chorusDepth};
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

    float m_sampleRate;
    Stages m_stages;
    std::array<float, AbacDsp::kTwinCabinetTypes> m_outputGains{};
    std::array<AbacDsp::TwinCabinetDesign, AbacDsp::kTwinCabinetTypes> m_cabinetDesigns{};

    AbacDsp::OnePoleSmoother m_bass;
    AbacDsp::OnePoleSmoother m_mid;
    AbacDsp::OnePoleSmoother m_treble;
    AbacDsp::OnePoleSmoother m_gain;
    AbacDsp::OnePoleSmoother m_level;
    AbacDsp::OnePoleSmoother m_brightAmount;
    AbacDsp::OnePoleSmoother m_reverb;
    AbacDsp::OnePoleSmoother m_dwell;
    AbacDsp::OnePoleSmoother m_compThreshold;
    AbacDsp::OnePoleSmoother m_compInverseRatio;
    AbacDsp::OnePoleSmoother m_compMakeup;
    AbacDsp::OnePoleSmoother m_chorusDepth;

    AbacDsp::FenderToneStack m_toneStack;
    AbacDsp::VolumeBright m_bright;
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
    AbacDsp::OpticalTremolo m_tremolo;
    AbacDsp::RmsCompressor m_compressor;
    AbacDsp::DimensionChorus m_chorus;
    AbacDsp::BiquadCascade<AbacDsp::kTwinCabinetSections> m_cabinet;

    size_t m_springType{0};
    size_t m_cabinetType{0};
    float m_decaySeconds{3.4f};
    ReverbQuality m_quality{ReverbQuality::High};
    float m_econTrim{1.0f};
    float m_econHeld{0.0f};
    float m_econNext{0.0f};
    bool m_econOdd{false};
    bool m_kickPressed{false};
    size_t m_countdown{kDesignInterval};
    float m_designedBass{-1.0f};
    float m_designedMid{-1.0f};
    float m_designedTreble{-1.0f};
    float m_designedGain{-1.0f};
};
