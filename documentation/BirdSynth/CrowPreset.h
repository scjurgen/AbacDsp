// The crow-caw preset of the Python reference (python-reference/src/birdsynth/presets/crow-caw.json) as C++
// definitions, shared by the explore programs until the Lua presets of phase 4 exist.
#pragma once

#include <array>
#include <initializer_list>
#include <span>

#include "BirdDefinition.h"

[[nodiscard]] inline BirdSpec crowBird()
{
    BirdSpec spec{};
    spec.massKg = 0.5f;
    spec.syrinx.source = AbacDsp::SyrinxSource::Velocity;
    spec.syrinx.turbulence = 0.03f;
    spec.syrinx.roughness = 0.06f;
    spec.syrinx.roughnessBandwidth = 3.f;
    spec.tract.reflection = 0.1f;
    spec.tract.oec.mix = 0.f;
    constexpr std::array<std::array<float, 3>, 6> formants{{{0.6f, 2.5f, -6.f},
                                                            {1.178f, 4.f, 1.5f},
                                                            {1.721f, 4.f, 0.f},
                                                            {2.582f, 6.f, -2.f},
                                                            {5.345f, 3.f, -3.f},
                                                            {6.523f, 3.f, -8.3f}}};
    for (const auto& [freq, q, gainDb] : formants)
    {
        spec.tract.formants.push({freq, std::nullopt, q, gainDb});
    }
    constexpr std::array<std::array<float, 2>, 18> eq{{{2.537f, 0.0f},
                                                       {2.718f, -4.6f},
                                                       {2.944f, -12.5f},
                                                       {3.171f, -13.9f},
                                                       {3.397f, -12.4f},
                                                       {3.624f, -11.0f},
                                                       {3.85f, -10.7f},
                                                       {4.077f, -10.2f},
                                                       {4.303f, -8.7f},
                                                       {4.53f, -6.9f},
                                                       {4.983f, -3.1f},
                                                       {5.436f, -2.0f},
                                                       {5.889f, -3.7f},
                                                       {6.342f, -5.1f},
                                                       {6.795f, -7.8f},
                                                       {7.248f, -10.9f},
                                                       {8.154f, -13.1f},
                                                       {9.06f, -13.0f}}};
    for (const auto& [freq, db] : eq)
    {
        spec.tract.eq.push({freq, db});
    }
    spec.beak.gape = 1.f;
    spec.beak.gapeTracksPitch = false;
    spec.beak.radiation = 1.f;
    return spec;
}

[[nodiscard]] inline SyllableSpec cawSyllable()
{
    const auto curve = [](const std::initializer_list<CurvePoint> points)
    { return BirdCurve::create(std::span{points.begin(), points.size()}, CurveShape::Smooth).value_or(BirdCurve{}); };
    SyllableSpec s{};
    s.duration = 0.24f;
    s.common.tonality = BirdCurve{0.15f};
    s.common.effort = curve({{0.f, 0.f}, {0.08f, 1.f}, {0.5f, 0.95f}, {0.85f, 0.7f}, {1.f, 0.f}});
    s.common.pitch = curve({{0.f, 0.29f}, {0.15f, 0.322f}, {0.35f, 0.318f}, {1.f, 0.25f}});
    return s;
}
