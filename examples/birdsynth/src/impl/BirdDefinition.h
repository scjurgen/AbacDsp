#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <span>

#include "BirdCurves.h"
#include "Generators/SyrinxOscillator.h"

/// Fixed-capacity list for definitions that are copied into the audio thread.
template <typename T, size_t N>
class BoundedList
{
  public:
    /// false when full; the item is then dropped.
    bool push(const T& item) noexcept
    {
        if (m_count == N)
        {
            return false;
        }
        m_items[m_count++] = item;
        return true;
    }

    [[nodiscard]] std::span<const T> items() const noexcept
    {
        return {m_items.data(), m_count};
    }

    [[nodiscard]] size_t size() const noexcept
    {
        return m_count;
    }

    [[nodiscard]] bool empty() const noexcept
    {
        return m_count == 0;
    }

    [[nodiscard]] static constexpr size_t capacity() noexcept
    {
        return N;
    }

  private:
    std::array<T, N> m_items{};
    size_t m_count{0};
};

/// Relative: multiples of the bird's base frequency (pitch) or time scale (time); otherwise Hz and seconds.
enum class BirdUnit
{
    Relative,
    Absolute
};

struct FormantSpec
{
    float freq{1.f};
    std::optional<BirdUnit> unit{};
    float q{5.f};
    float gainDb{0.f};
};

struct EqPoint
{
    float freq{1.f};
    float db{0.f};
};

/// The score's "bird" object; unset optionals are derived from the body mass (BirdScaling.h).
struct BirdSpec
{
    static constexpr size_t kMaxFormants{8};
    static constexpr size_t kMaxEqPoints{32};

    float massKg{0.02f};
    std::optional<float> baseFrequencyHz{};
    std::optional<float> timeScale{};

    struct Scaling
    {
        std::optional<float> frequencyExponent{};
        std::optional<float> timeExponent{};
        std::optional<float> referenceMassKg{};
        std::optional<float> referenceFrequencyHz{};
    } scaling{};

    struct Syrinx
    {
        AbacDsp::SyrinxSource source{AbacDsp::SyrinxSource::Position};
        float coupling{0.f};
        float turbulence{0.04f};
        float roughness{0.f};
        float roughnessBandwidth{0.5f};
    } syrinx{};

    struct Oec
    {
        std::optional<float> hz{};
        float q{2.5f};
        float mix{0.7f};
        bool tracksPitch{true};
        float ratio{1.f};
    };

    struct Tract
    {
        std::optional<float> tracheaLengthM{};
        float elongation{1.f};
        float reflection{0.6f};
        std::optional<float> lossHz{};
        Oec oec{};
        BoundedList<FormantSpec, kMaxFormants> formants{};
        std::optional<BirdUnit> eqUnit{};
        BoundedList<EqPoint, kMaxEqPoints> eq{};
    } tract{};

    struct Beak
    {
        std::optional<float> lengthM{};
        std::optional<float> resonanceHz{};
        float gape{0.5f};
        float restGape{0.1f};
        bool gapeTracksPitch{true};
        float radiation{0.5f};
        std::optional<float> modeHz{};
        float pouchHz{0.f};
    } beak{};

    /// Fixed output trim, replacing the Python whole-file normalization.
    float trimDb{0.f};
};

/// Frequency or amplitude modulation of a syllable; depth is in semitones (fm) or 0..1 (am).
struct ModulationSpec
{
    float rateHz{0.f};
    float depth{1.f};
    ModShape shape{ModShape::Sine};
    float phase{0.f};
};

/// One syrinx half; unset members fall back to the syllable's own values.
struct VoiceSpec
{
    std::optional<BirdCurve> pitch{};
    std::optional<BirdUnit> pitchUnit{};
    std::optional<BirdCurve> effort{};
    std::optional<BirdCurve> tonality{};
    std::optional<float> roughness{};
    std::optional<ModulationSpec> fm{};
    std::optional<ModulationSpec> am{};
    std::optional<float> gainDb{};
};

struct SyllableSpec
{
    static constexpr size_t kMaxVoices{AbacDsp::SyrinxOscillator::kMaxVoices};

    float duration{0.1f};
    std::optional<BirdUnit> timeUnit{};
    VoiceSpec common{};
    BoundedList<VoiceSpec, kMaxVoices> voices{};
    std::optional<float> turbulence{};
    std::optional<BirdCurve> gape{};
    std::optional<float> coupling{};
    float gainDb{0.f};
};

enum class NoiseKind
{
    Hiss,
    Breath,
    Turbulent
};

struct NoiseSpec
{
    NoiseKind kind{NoiseKind::Hiss};
    float duration{0.1f};
    std::optional<BirdUnit> timeUnit{};
    std::optional<BirdCurve> effort{};
    std::optional<float> center{};
    std::optional<float> bandwidth{};
    std::optional<float> level{};
    std::optional<BirdCurve> gape{};
    float gainDb{0.f};
};

enum class BeakKind
{
    Clap,
    Snap,
    Click,
    Clatter,
    Rattle
};

struct BeakSpec
{
    static constexpr size_t kMaxStrengths{32};

    BeakKind kind{BeakKind::Clap};
    std::optional<int> count{};
    std::optional<float> duration{};
    std::optional<BirdUnit> timeUnit{};
    std::optional<float> rateStartHz{};
    std::optional<float> rateEndHz{};
    std::optional<float> jitter{};
    BoundedList<float, kMaxStrengths> strength{};
    float pouch{0.f};
    float gainDb{0.f};
};

/// How one occurrence of an element differs from its definition (the modifiers of the Python timeline).
struct ElementModifiers
{
    float pitchMult{1.f};
    float effortMult{1.f};
    float durationMult{1.f};
    float gain{1.f};
};

/// Python's DEFAULT_EFFORT and DEFAULT_TONALITY.
[[nodiscard]] inline BirdCurve defaultEffortCurve() noexcept
{
    constexpr std::array<CurvePoint, 4> points{{{0.f, 0.f}, {0.12f, 1.f}, {0.85f, 1.f}, {1.f, 0.f}}};
    return *BirdCurve::create(points);
}

inline constexpr float kDefaultTonality{0.7f};
