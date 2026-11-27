#pragma once

#include <cmath>
#include <optional>

#include "BirdDefinition.h"

inline constexpr float kSpeedOfSound{343.f};

/**
 * Body-size scaling: every size-dependent bird parameter from the body mass M (kg), each one overridable.
 * Base frequency f = 4 kHz (M / 20 g)^-0.4 (Fletcher 2004); trachea L = 16.77 M^0.394 cm (Hinds and Calder 1971)
 * times an elongation (Fitch 1999). Assumptions, tuned by ear: time scale (M / 20 g)^0.2, beak length
 * 12 mm (M / 20 g)^(1/3), beak keratin modes 5 kHz (12 mm / l)^0.5. Beak resonance c / 4l (quarter wave).
 */
struct BirdScaling
{
    static constexpr float kReferenceMassKg{0.02f};
    static constexpr float kReferenceFrequencyHz{4000.f};
    static constexpr float kFrequencyExponent{-0.4f};
    static constexpr float kTimeExponent{0.2f};
    static constexpr float kTracheaCoeffM{0.1677f};
    static constexpr float kTracheaExponent{0.394f};
    static constexpr float kBeakReferenceLengthM{0.012f};

    [[nodiscard]] static float baseFrequency(const float massKg, const float exponent = kFrequencyExponent,
                                             const float referenceMassKg = kReferenceMassKg,
                                             const float referenceFrequencyHz = kReferenceFrequencyHz) noexcept
    {
        return referenceFrequencyHz * std::pow(massKg / referenceMassKg, exponent);
    }

    [[nodiscard]] static float timeScale(const float massKg, const float exponent = kTimeExponent,
                                         const float referenceMassKg = kReferenceMassKg) noexcept
    {
        return std::pow(massKg / referenceMassKg, exponent);
    }

    [[nodiscard]] static float tracheaLength(const float massKg, const float elongation = 1.f) noexcept
    {
        return kTracheaCoeffM * std::pow(massKg, kTracheaExponent) * elongation;
    }

    [[nodiscard]] static float beakLength(const float massKg, const float referenceMassKg = kReferenceMassKg) noexcept
    {
        return kBeakReferenceLengthM * std::cbrt(massKg / referenceMassKg);
    }
};

struct Formant
{
    float hz{1000.f};
    float q{5.f};
    float gainDb{0.f};
};

/// A bird with every parameter resolved; frequencies in Hz.
struct BirdParams
{
    float massKg{BirdScaling::kReferenceMassKg};
    float baseFrequencyHz{BirdScaling::kReferenceFrequencyHz};
    float timeScale{1.f};
    BirdSpec::Syrinx syrinx{};
    float tracheaLengthM{0.036f};
    float tracheaReflection{0.6f};
    float tracheaLossHz{8000.f};
    float oecHz{4000.f};
    float oecQ{2.5f};
    float oecMix{0.7f};
    bool oecTracksPitch{true};
    float oecRatio{1.f};
    BoundedList<Formant, BirdSpec::kMaxFormants> formants{};
    BoundedList<EqPoint, BirdSpec::kMaxEqPoints> eq{};
    float beakLengthM{0.012f};
    float beakResonanceHz{7000.f};
    float gape{0.5f};
    float restGape{0.1f};
    bool gapeTracksPitch{true};
    float radiation{0.5f};
    float beakModeHz{5000.f};
    float pouchHz{0.f};
    float trimDb{0.f};
};

/// Resolves spec; pitchUnit is the score default for formants and eq points without their own unit.
[[nodiscard]] inline BirdParams resolveBird(const BirdSpec& spec,
                                            const BirdUnit pitchUnit = BirdUnit::Relative) noexcept
{
    const auto& sc = spec.scaling;
    const float mass{spec.massKg};
    const float refMass{sc.referenceMassKg.value_or(BirdScaling::kReferenceMassKg)};
    BirdParams b{};
    b.massKg = mass;
    b.baseFrequencyHz = spec.baseFrequencyHz.value_or(
        BirdScaling::baseFrequency(mass, sc.frequencyExponent.value_or(BirdScaling::kFrequencyExponent), refMass,
                                   sc.referenceFrequencyHz.value_or(BirdScaling::kReferenceFrequencyHz)));
    b.timeScale = spec.timeScale.value_or(
        BirdScaling::timeScale(mass, sc.timeExponent.value_or(BirdScaling::kTimeExponent), refMass));
    const float fBase{b.baseFrequencyHz};
    const auto scaleOf = [fBase](const BirdUnit unit) { return unit == BirdUnit::Relative ? fBase : 1.f; };

    b.syrinx = spec.syrinx;
    const auto& tract = spec.tract;
    b.tracheaLengthM = tract.tracheaLengthM.value_or(BirdScaling::tracheaLength(mass, tract.elongation));
    b.tracheaReflection = tract.reflection;
    b.tracheaLossHz = tract.lossHz.value_or(2.f * fBase + 4000.f);
    b.oecHz = tract.oec.hz.value_or(fBase);
    b.oecQ = tract.oec.q;
    b.oecMix = tract.oec.mix;
    b.oecTracksPitch = tract.oec.tracksPitch;
    b.oecRatio = tract.oec.ratio;
    for (const auto& f : tract.formants.items())
    {
        b.formants.push({f.freq * scaleOf(f.unit.value_or(pitchUnit)), f.q, f.gainDb});
    }
    const float eqScale{scaleOf(tract.eqUnit.value_or(pitchUnit))};
    for (const auto& p : tract.eq.items())
    {
        b.eq.push({p.freq * eqScale, p.db});
    }

    const auto& beak = spec.beak;
    b.beakLengthM = beak.lengthM.value_or(BirdScaling::beakLength(mass, refMass));
    b.beakResonanceHz = beak.resonanceHz.value_or(kSpeedOfSound / (4.f * b.beakLengthM));
    b.gape = beak.gape;
    b.restGape = beak.restGape;
    b.gapeTracksPitch = beak.gapeTracksPitch;
    b.radiation = beak.radiation;
    b.beakModeHz = beak.modeHz.value_or(5000.f * std::sqrt(BirdScaling::kBeakReferenceLengthM / b.beakLengthM));
    b.pouchHz = beak.pouchHz;
    b.trimDb = spec.trimDb;
    return b;
}

/// The bird with factor times its mass; explicit size overrides follow the power law they replace.
[[nodiscard]] inline BirdSpec bendBirdSpec(BirdSpec spec, const float factor) noexcept
{
    const auto bend = [factor](std::optional<float>& value, const float exponent)
    {
        if (value)
        {
            *value *= std::pow(factor, exponent);
        }
    };
    spec.massKg *= factor;
    bend(spec.baseFrequencyHz, spec.scaling.frequencyExponent.value_or(BirdScaling::kFrequencyExponent));
    bend(spec.timeScale, spec.scaling.timeExponent.value_or(BirdScaling::kTimeExponent));
    bend(spec.tract.tracheaLengthM, BirdScaling::kTracheaExponent);
    bend(spec.beak.lengthM, 1.f / 3.f);
    bend(spec.beak.resonanceHz, -1.f / 3.f);
    bend(spec.beak.modeHz, -1.f / 6.f);
    return spec;
}
