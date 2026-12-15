// Reverb tails of the stereo Twin after a noise burst, for matched sides (one tank twice) and individual sides
// (the two detuned tanks). Argument: output directory; writes tails_matched.txt and tails_individual.txt with the
// left and right output per line. stereo_tanks.py turns them into the coherence and level plots.

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <string>

#include "impl/TwinAmp.h"

namespace
{
constexpr float kSampleRate{48000.0f};
constexpr size_t kBurst{9600};
constexpr size_t kTailStart{3 * kBurst};
constexpr size_t kTailLength{4 * 48000};

void writeTails(const SideVoicing voicing, const std::filesystem::path& path)
{
    TwinAmp amp{kSampleRate, voicing};
    amp.setReverb(10.0f);
    amp.reset();
    std::mt19937 random{7};
    std::uniform_real_distribution<float> noise{-0.3f, 0.3f};
    std::ofstream file{path};
    for (size_t i = 0; i < kTailStart + kTailLength; ++i)
    {
        const auto [left, right] = amp.stepStereo(i < kBurst ? noise(random) : 0.0f);
        if (i >= kTailStart)
        {
            file << left << ' ' << right << '\n';
        }
    }
}
}

int main(int argc, char** argv)
{
    if (argc < 2)
    {
        std::cerr << "usage: StereoTankExplore <output directory>\n";
        return 1;
    }
    const std::filesystem::path directory{argv[1]};
    std::filesystem::create_directories(directory);
    writeTails(SideVoicing::Matched, directory / "tails_matched.txt");
    writeTails(SideVoicing::Individual, directory / "tails_individual.txt");
    return 0;
}
