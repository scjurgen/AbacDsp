#pragma once

#include <array>
#include <cmath>
#include <cstddef>

#include "Filters/Biquad.h"
#include "Filters/BiquadCascade.h"

namespace AbacDsp
{

/// Sections of a Twin cabinet: both run HighPass, HighPass, four Peak, LowPass, LowPass, so a switch only exchanges
/// coefficients.
inline constexpr size_t kTwinCabinetSections{8};

/// The cabinets of the Jays Twin, in the order of the plugin's Cabinet port.
enum class TwinCabinetType : size_t
{
    Jensen = 0,
    Bludotone = 1,
};

inline constexpr size_t kTwinCabinetTypes{2};

/// A fitted cabinet: its sections and the level that puts the chain at 0 dB on the target's
/// 500 Hz to 2 kHz level.
struct TwinCabinetFit
{
    std::array<BiquadDesign, kTwinCabinetSections> sections;
    float levelDb;
};

/// 2x12 Jensen-type speakers: four FM3 cab IR recordings ("2x12 DOUBLE VERB"), fitted at 48 kHz with
/// documentation/JaysTwin/fit_cabinet.py (fm3_jensen.csv), 0.94 dB rms over 35 Hz to 8 kHz.
inline constexpr TwinCabinetFit kTwinJensen{{{
                                                {BiquadFilterType::HighPass, 47.6f, 1.107f, 0.0f},
                                                {BiquadFilterType::HighPass, 22.3f, 1.406f, 0.0f},
                                                {BiquadFilterType::Peak, 82.6f, 1.456f, 6.46f},
                                                {BiquadFilterType::Peak, 347.4f, 0.933f, 7.22f},
                                                {BiquadFilterType::Peak, 1607.4f, 5.528f, -5.96f},
                                                {BiquadFilterType::Peak, 3860.0f, 0.814f, 8.64f},
                                                {BiquadFilterType::LowPass, 3000.0f, 0.795f, 0.0f},
                                                {BiquadFilterType::LowPass, 16064.6f, 0.500f, 0.0f},
                                            }},
                                            -4.00f};

/// A Bludotone open oval-back 2x12 with two Austin Speaker Works speakers (not a Fender cabinet): four recordings
/// of FM3 cab IRs ("2x12 Bludo ASW 57"), fitted like the Jensen (fm3_bludotone.csv), 1.07 dB rms over 35 Hz to 8 kHz.
inline constexpr TwinCabinetFit kTwinBludotone{{{
                                                   {BiquadFilterType::HighPass, 85.6f, 0.978f, 0.0f},
                                                   {BiquadFilterType::HighPass, 44.0f, 0.606f, 0.0f},
                                                   {BiquadFilterType::Peak, 115.0f, 4.627f, -15.0f},
                                                   {BiquadFilterType::Peak, 155.4f, 1.830f, 14.26f},
                                                   {BiquadFilterType::Peak, 786.9f, 6.841f, 5.30f},
                                                   {BiquadFilterType::Peak, 6834.0f, 5.123f, -14.91f},
                                                   {BiquadFilterType::LowPass, 5251.5f, 1.641f, 0.0f},
                                                   {BiquadFilterType::LowPass, 10898.3f, 0.899f, 0.0f},
                                               }},
                                               -2.06f};

[[nodiscard]] inline const TwinCabinetFit& twinCabinetFit(const TwinCabinetType type) noexcept
{
    return type == TwinCabinetType::Bludotone ? kTwinBludotone : kTwinJensen;
}

/// The sections of a Twin cabinet at a sample rate, with the fit's level folded into the first
/// section's numerator.
using TwinCabinetDesign = std::array<BiquadSection, kTwinCabinetSections>;

[[nodiscard]] inline TwinCabinetDesign designTwinCabinet(const TwinCabinetType type, const float sampleRate)
{
    const TwinCabinetFit& fit = twinCabinetFit(type);
    TwinCabinetDesign design{};
    for (size_t i = 0; i < kTwinCabinetSections; ++i)
    {
        design[i] = designBiquad(fit.sections[i], sampleRate);
    }
    const auto level = static_cast<float>(std::pow(10.0, static_cast<double>(fit.levelDb) / 20.0));
    design[0].b0 *= level;
    design[0].b1 *= level;
    design[0].b2 *= level;
    return design;
}

/// Copies a design into a cascade and keeps its state: reset the cascade after a switch. The fits hold speakers,
/// open back, microphones and room as one response.
inline void setTwinCabinet(BiquadCascade<kTwinCabinetSections>& cascade, const TwinCabinetDesign& design) noexcept
{
    for (size_t i = 0; i < kTwinCabinetSections; ++i)
    {
        cascade.setSection(i, design[i]);
    }
}

} // namespace AbacDsp
