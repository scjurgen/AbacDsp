#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <functional>
#include <numbers>

#include "Diffuser/SchroederAllpass.h"
#include "Filters/OnePoleFilter.h"
#include "Filters/TwinCabinet.h"
#include "Filters/VolumeBright.h"
#include "Generators/TankKick.h"
#include "Modulation/OpticalTremolo.h"
#include "NonLinear/KorenTube.h"
#include "NonLinear/PushPullPowerStage.h"
#include "NonLinear/TriodeStage.h"
#include "Reverbs/SpringReverb.h"

/**
 * @brief The constants, component values and pure functions of the Jays Twin (AB763 values, in volts), shared by the
 * preamp, the output sides and the amp. A struct of statics: the classes that need it inherit from it.
 */
struct TwinCircuit
{
    static constexpr float kSmoothingMs{20.0f};
    /// The two sides' tanks have their spring round trips this share shorter and longer, so equal input does not give
    /// equal reverb.
    static constexpr float kTankSpread{0.03f};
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

    /// Tremolo rate in Hz for a speed knob value 0 to 10.
    [[nodiscard]] static float tremoloRateForKnob(const float value) noexcept
    {
        const float ratio = AbacDsp::OpticalTremolo::kMaxRateHz / AbacDsp::OpticalTremolo::kMinRateHz;
        return AbacDsp::OpticalTremolo::kMinRateHz * std::pow(ratio, knob(value));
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

    /// Length in samples of a diffuser stage at a sample rate.
    [[nodiscard]] static size_t diffuserLength(const size_t stage, const float sampleRate) noexcept
    {
        return static_cast<size_t>(
            std::lround(kDiffuserDattorroSamples[stage] * kDiffuserStretch * sampleRate / kDattorroRate));
    }

    /// The tank of a spring type: 0 two springs, 1 three springs, 2 one spring (spread of 7 % in length, 5 % in fC).
    [[nodiscard]] static AbacDsp::SpringReverb::Tank springType(const size_t type, const size_t sections,
                                                                const float roundTripScale = 1.0f) noexcept
    {
        AbacDsp::SpringReverb::Spring first{};
        first.lowSections = sections;
        first.highSections = 0;
        first.roundTripSeconds *= roundTripScale;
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

    [[nodiscard]] static float diffuse(Diffuser& diffuser, const float in) noexcept
    {
        float x = in;
        for (auto& stage : diffuser)
        {
            x = stage.step(x);
        }
        return x;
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
};
