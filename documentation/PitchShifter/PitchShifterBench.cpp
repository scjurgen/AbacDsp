// Per block cost of KhansVoice (1 analysis + 2 synthesis voices) for the three quality levels.

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <vector>

#include "KhansVoice.h"

namespace
{

constexpr double sampleRate = 48000.0;

struct Result
{
    double medianUs;
    double maxUs;
};

template <typename T>
Result benchmark(const std::size_t block, const khans::Quality quality)
{
    constexpr std::size_t blocks = 20000;
    khans::KhansVoice<T> voice(block, quality);
    voice.setGaindB(0.0, 0.0);

    std::vector<float> in(block);
    std::vector<float> out1(block);
    std::vector<float> out2(block);
    std::vector<double> times;
    times.reserve(blocks);
    double phase = 0.0;
    for (std::size_t b = 0; b < blocks + 200; ++b)
    {
        for (auto& x : in)
        {
            phase += 110.0 / sampleRate;
            phase -= std::floor(phase);
            x = static_cast<float>(0.5 * (2.0 * phase - 1.0));
        }
        const auto t0 = std::chrono::steady_clock::now();
        voice.process(in.data(), out1.data(), out2.data(), static_cast<T>(7.0), static_cast<T>(-5.0));
        const auto t1 = std::chrono::steady_clock::now();
        if (b >= 200)
        {
            times.push_back(std::chrono::duration<double, std::micro>(t1 - t0).count());
        }
    }
    std::sort(times.begin(), times.end());
    return {times[times.size() / 2], times.back()};
}

template <typename T>
void table(const char* label)
{
    std::printf("\n%s, two voices, %.0f Hz\n", label, sampleRate);
    std::printf("%-6s %6s %6s %12s %12s %12s %10s\n", "qual", "block", "fft", "median us", "max us", "budget us",
                "load %");
    const char* names[] = {"low", "mid", "high"};
    for (auto q : {khans::Quality::Low, khans::Quality::Medium, khans::Quality::High})
    {
        for (std::size_t block : {64U, 128U, 256U})
        {
            const Result r = benchmark<T>(block, q);
            const double budget = 1e6 * static_cast<double>(block) / sampleRate;
            std::printf("%-6s %6zu %6zu %12.2f %12.2f %12.2f %10.2f\n", names[static_cast<int>(q)], block,
                        block * khans::overlapFrames(q, block), r.medianUs, r.maxUs, budget,
                        100.0 * r.medianUs / budget);
        }
    }
}

} // namespace

int main()
{
    table<float>("float");
    table<double>("double");
    return 0;
}
