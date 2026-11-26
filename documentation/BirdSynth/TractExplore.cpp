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
#include "CrowPreset.h"

namespace
{
constexpr float kTractRate{192000.f};
constexpr float kOutputRate{48000.f};
constexpr size_t kLength{1u << 16};

[[nodiscard]] BirdParams crow()
{
    return resolveBird(crowBird());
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
