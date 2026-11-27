#pragma once

#include <cmath>

#include "BirdScaling.h"
#include "Reverbs/FdnTankGlide.h"

enum class BirdEnvironment
{
    None,
    Open,
    Forest,
    ReedBed,
    Cave
};

/// FDN settings standing in for the Python impulse responses (mid-band RT60, high-band damping, room size).
struct ReverbSettings
{
    float decayMs{0.f};
    float dampingHz{6000.f};
    float minSizeM{2.f};
    float maxSizeM{6.f};
};

[[nodiscard]] inline constexpr ReverbSettings reverbSettings(const BirdEnvironment environment) noexcept
{
    switch (environment)
    {
        case BirdEnvironment::None:
            return {};
        case BirdEnvironment::Open:
            return {200.f, 3000.f, 2.f, 6.f};
        case BirdEnvironment::Forest:
            return {1100.f, 3000.f, 6.f, 20.f};
        case BirdEnvironment::ReedBed:
            return {450.f, 3000.f, 3.f, 10.f};
        case BirdEnvironment::Cave:
            return {2600.f, 6000.f, 10.f, 30.f};
    }
    return {};
}

/// The reverb relative to its environment: room sizes and RT60 times a factor, damping cutoff shifted in octaves.
struct ReverbShape
{
    float size{1.f};
    float decay{1.f};
    float toneOctaves{0.f};
};

/// Block size 1: one sample per call, so the host block size does not matter. Lines up to 1 s at 48 kHz; half of
/// them damped, so the damping cutoff shapes the whole tail.
using BirdReverbTank = AbacDsp::FdnTankGlide<48000, 32, 1, 16>;

inline constexpr float kBirdReverbMaxDampingHz{20000.f};

inline void configureBirdReverb(BirdReverbTank& tank, const BirdEnvironment environment,
                                const ReverbShape& shape) noexcept
{
    const auto settings = reverbSettings(environment);
    tank.setMinSize(settings.minSizeM * shape.size);
    tank.setMaxSize(settings.maxSizeM * shape.size);
    tank.setDecay(settings.decayMs * shape.decay);
    tank.setDamping(std::fmin(settings.dampingHz * std::exp2(shape.toneOctaves), kBirdReverbMaxDampingHz));
}

/// Long enough for the longest line's first pass and three RT60 of tail.
[[nodiscard]] inline float birdReverbImpulseSeconds(const BirdEnvironment environment,
                                                    const ReverbShape& shape) noexcept
{
    const auto settings = reverbSettings(environment);
    return 3.f * settings.decayMs * shape.decay / 1000.f + 2.f * settings.maxSizeM * shape.size / kSpeedOfSound + 0.1f;
}
