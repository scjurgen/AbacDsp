// Impulse responses of the birdsynth tract pieces with the crow-caw bird, for the comparison with the Python
// reference (compare_tract.py). Usage: TractExplore <output-dir>; one value per line, rate in the file name.

#include <array>
#include <cstdio>
#include <format>
#include <fstream>
#include <functional>
#include <string>

#include "BirdAirAbsorption.h"
#include "BirdEqFilter.h"
#include "BirdTract.h"

namespace
{
constexpr float kTractRate{192000.f};
constexpr float kOutputRate{48000.f};
constexpr size_t kLength{1u << 16};

[[nodiscard]] BirdParams crow()
{
    BirdSpec spec{};
    spec.massKg = 0.5f;
    spec.syrinx.source = AbacDsp::SyrinxSource::Velocity;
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
    return resolveBird(spec);
}

void write(const std::string& path, const std::function<float(float)>& process)
{
    std::ofstream out{path};
    for (size_t i = 0; i < kLength; ++i)
    {
        out << std::format("{:.9g}\n", process(i == 0 ? 1.f : 0.f));
    }
}
}

int main(const int argc, char** argv)
{
    if (argc != 2)
    {
        std::fprintf(stderr, "usage: %s <output-dir>\n", argv[0]);
        return 2;
    }
    const std::string dir{argv[1]};
    const BirdParams bird{crow()};

    TracheaTube trachea{kTractRate};
    trachea.configure(bird.tracheaLengthM, 0.9f, bird.tracheaLossHz);
    trachea.reset();
    write(dir + "/tract_trachea_192000.txt", [&](const float x) { return trachea.step(x); });

    OecResonator oec{kTractRate};
    oec.configure(bird.oecQ, 0.7f);
    write(dir + "/tract_oec_192000.txt", [&](const float x) { return oec.step(x, bird.baseFrequencyHz); });

    FormantBank formants;
    formants.configure(bird.formants.items(), kTractRate);
    write(dir + "/tract_formants_192000.txt", [&](const float x) { return formants.step(x); });

    BeakRadiator beak{kTractRate};
    beak.configure(bird.beakResonanceHz, bird.radiation, 0.15f * bird.beakLengthM);
    write(dir + "/tract_beak_192000.txt", [&](const float x) { return beak.step(x, bird.gape); });

    BirdTract tract{kTractRate};
    tract.configure(bird);
    tract.reset();
    write(dir + "/tract_chain_192000.txt", [&](const float x) { return tract.step(x, bird.oecHz, bird.gape); });

    BirdEqFilter<512> eq;
    eq.setTaps(BirdEqFilter<512>::design(bird.eq.items(), kOutputRate));
    write(dir + "/tract_eq_48000.txt", [&](const float x) { return eq.step(x); });

    for (const float distance : {10.f, 50.f, 100.f, 200.f})
    {
        BirdAirAbsorption air;
        air.setDistance(distance, true);
        write(std::format("{}/tract_air{:.0f}_48000.txt", dir, distance), [&](const float x) { return air.step(x); });
    }
    std::printf("wrote tract impulse responses to %s\n", dir.c_str());
    return 0;
}
