// Harmonic SNR of Spectral/PhaseVocoderPitcher.h against the fundamental, for one window size (compile-time
// PVP_WINDOW, see window-sweep.sh), and the cost per block.
//
// Usage: PhaseVocoderPitcherWindowSweep <data dir>

#include <chrono>
#include <filesystem>
#include <format>
#include <fstream>
#include <iostream>

#include "LibraryPitcher.h"
#include "PitchShifterMeasure.h"

using namespace PitchShifterMeasure;
namespace fs = std::filesystem;

namespace
{

constexpr std::size_t block = 128;

std::vector<float> pitched(const std::vector<float>& in, const float semitones)
{
    LibraryPitcher pitcher(static_cast<float>(sampleRate));
    pitcher.setPitchRatio(std::exp2(semitones / 12.0F));
    std::vector<float> out(in.size(), 0.0F);
    for (std::size_t pos = 0; pos + block <= in.size(); pos += block)
    {
        pitcher.processBlock(in.data() + pos, out.data() + pos, block);
    }
    return out;
}

void snrAgainstFundamental(const fs::path& file, const float semitones)
{
    std::ofstream out(file);
    out << std::format("#window {}\n", PVP_WINDOW);
    for (double f0 = 60.0; f0 <= 400.0; f0 += 10.0)
    {
        const auto in = makeSignal(Wave::Saw, f0);
        const auto result =
            measure(pitched(in, semitones), f0 * std::exp2(static_cast<double>(semitones) / 12.0), inputRms(in));
        out << std::format("{:.1f} {:.2f}\n", f0, result.snrDb);
    }
}

void cost()
{
    constexpr std::size_t blocks = 20000;
    constexpr std::size_t smallBlock = 64;
    LibraryPitcher pitcher(static_cast<float>(sampleRate));
    pitcher.setPitchRatio(std::exp2(7.0F / 12.0F));
    std::vector<float> in(smallBlock);
    std::vector<float> out(smallBlock);
    std::vector<double> times;
    double phase = 0.0;
    for (std::size_t b = 0; b < blocks; ++b)
    {
        for (auto& x : in)
        {
            phase += 110.0 / sampleRate;
            phase -= std::floor(phase);
            x = static_cast<float>(0.5 * (2.0 * phase - 1.0));
        }
        const auto t0 = std::chrono::steady_clock::now();
        pitcher.processBlock(in.data(), out.data(), smallBlock);
        const auto t1 = std::chrono::steady_clock::now();
        if (b >= 1000)
        {
            times.push_back(std::chrono::duration<double, std::micro>(t1 - t0).count());
        }
    }
    double sum = 0.0;
    for (const double t : times)
    {
        sum += t;
    }
    std::ranges::sort(times);
    const double budget = 1e6 * static_cast<double>(smallBlock) / sampleRate;
    std::cout << std::format("window {:>5}  latency {:6.1f} ms  hop {:>4}  mean {:6.2f} us  max {:7.2f} us  max/budget "
                             "{:5.1f} % (block 64)\n",
                             PVP_WINDOW, 1000.0 * PVP_WINDOW / sampleRate, PVP_WINDOW / 8,
                             sum / static_cast<double>(times.size()), times.back(), 100.0 * times.back() / budget);
}

} // namespace

int main(const int argc, char** argv)
{
    if (argc < 2)
    {
        std::cerr << "usage: PhaseVocoderPitcherWindowSweep <data dir>\n";
        return 2;
    }
    const fs::path data = argv[1];
    fs::create_directories(data);
    snrAgainstFundamental(data / std::format("pvp_window_p7_{}.txt", PVP_WINDOW), 7.0F);
    snrAgainstFundamental(data / std::format("pvp_window_m5_{}.txt", PVP_WINDOW), -5.0F);
    cost();
    return 0;
}
