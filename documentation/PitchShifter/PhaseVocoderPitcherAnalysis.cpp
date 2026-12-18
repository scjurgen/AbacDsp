// Measures Spectral/PhaseVocoderPitcher.h with the metrics used for the pitch shifter in this folder:
// quality against the shift, quality against run time, and the cost of every processBlock() call.
//
// Usage: PhaseVocoderPitcherAnalysis <data dir>

#include <array>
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

using Series = std::vector<std::pair<double, double>>;

void writeSeries(std::ofstream& out, const std::string& label, const Series& series)
{
    out << '#' << label << '\n';
    for (const auto& [x, y] : series)
    {
        out << std::format("{:.6g} {:.6g}\n", x, y);
    }
}

std::vector<float> pitched(const std::vector<float>& in, const float semitones, const std::size_t blockSize)
{
    LibraryPitcher pitcher(static_cast<float>(sampleRate));
    pitcher.setPitchRatio(std::exp2(semitones / 12.0F));
    std::vector<float> out(in.size(), 0.0F);
    for (std::size_t pos = 0; pos + blockSize <= in.size(); pos += blockSize)
    {
        pitcher.processBlock(in.data() + pos, out.data() + pos, blockSize);
    }
    return out;
}

std::vector<float> khansHigh(const std::vector<float>& in, const float semitones)
{
    khans::KhansVoice<float> voice(128, khans::Quality::High);
    voice.setGaindB(0.0, 0.0);
    return run<float>(voice, in, semitones, 0.0F);
}

void shiftSweep(std::ofstream& out, const Wave wave, const double f0)
{
    const auto in = makeSignal(wave, f0);
    const double inRms = inputRms(in);
    Series theirs;
    Series ours;
    Series level;
    for (int s = -12; s <= 12; ++s)
    {
        const double ratio = std::exp2(s / 12.0);
        const auto a = measure(pitched(in, static_cast<float>(s), 128), f0 * ratio, inRms);
        const auto b = measure(khansHigh(in, static_cast<float>(s)), f0 * ratio, inRms);
        theirs.emplace_back(s, a.snrDb);
        ours.emplace_back(s, b.snrDb);
        level.emplace_back(s, a.levelDb);
    }
    out << std::format("\n@New plot: title=\"Harmonic SNR, {} {:.0f} Hz (dB)\"\n", name(wave), f0);
    writeSeries(out, "PhaseVocoderPitcher", theirs);
    writeSeries(out, "KhansVoice high", ours);
    if (wave == Wave::Sine)
    {
        out << "\n@New plot: title=\"PhaseVocoderPitcher level against the input, sine 110 Hz (dB)\"\n";
        writeSeries(out, "level", level);
    }
}

void runTime(std::ofstream& out)
{
    constexpr double seconds = 90.0;
    constexpr double f0 = 220.0;
    constexpr float semitones = 7.0F;
    const auto count = static_cast<std::size_t>(seconds * sampleRate);
    const auto in = makeSignal(Wave::Sine, f0, 8000.0, count);
    const auto a = pitched(in, semitones, 128);
    const auto b = khansHigh(in, semitones);
    Series theirs;
    Series ours;
    for (double t = 2.0; t + 0.4 < seconds; t += 4.0)
    {
        const auto begin = static_cast<std::size_t>(t * sampleRate);
        const auto window = [&](const std::vector<float>& v)
        {
            return std::vector<float>(v.begin() + static_cast<std::ptrdiff_t>(begin),
                                      v.begin() + static_cast<std::ptrdiff_t>(begin + measureSize));
        };
        const auto wi = window(in);
        const double inRms = rms(wi, 0, measureSize);
        theirs.emplace_back(t, measure(window(a), f0 * std::exp2(semitones / 12.0), inRms).snrDb);
        ours.emplace_back(t, measure(window(b), f0 * std::exp2(semitones / 12.0), inRms).snrDb);
    }
    out << "\n@New plot: title=\"Harmonic SNR of a sine 220 Hz shifted +7 against the run time (dB)\"\n";
    writeSeries(out, "PhaseVocoderPitcher", theirs);
    writeSeries(out, "KhansVoice high", ours);
}

Series blockTimesUs(const std::size_t blockSize, const std::size_t blocks, auto&& process)
{
    Series times;
    std::vector<float> in(blockSize);
    std::vector<float> out(blockSize);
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
        process(in.data(), out.data());
        const auto t1 = std::chrono::steady_clock::now();
        times.emplace_back(static_cast<double>(b), std::chrono::duration<double, std::micro>(t1 - t0).count());
    }
    return times;
}

void report(const char* label, const Series& times, const std::size_t blockSize)
{
    Series tail(times.begin() + 1000, times.end());
    std::vector<double> v;
    for (const auto& [x, y] : tail)
    {
        v.push_back(y);
    }
    std::ranges::sort(v);
    const double budget = 1e6 * static_cast<double>(blockSize) / sampleRate;
    double sum = 0.0;
    for (const double y : v)
    {
        sum += y;
    }
    std::cout << std::format("{:<22} block {:>3}  median {:8.2f} us  mean {:8.2f} us  max {:8.2f} us  budget {:8.2f} "
                             "us  max/budget {:6.1f} %\n",
                             label, blockSize, v[v.size() / 2], sum / static_cast<double>(v.size()), v.back(), budget,
                             100.0 * v.back() / budget);
}

void timing(std::ofstream& out)
{
    for (const std::size_t blockSize : {64U, 128U, 256U})
    {
        LibraryPitcher pitcher(static_cast<float>(sampleRate));
        pitcher.setPitchRatio(std::exp2(7.0F / 12.0F));
        const auto theirs =
            blockTimesUs(blockSize, 20000, [&](const float* in, float* o) { pitcher.processBlock(in, o, blockSize); });
        khans::KhansVoice<float> voice(blockSize, khans::Quality::High);
        voice.setGaindB(0.0, 0.0);
        std::vector<float> second(blockSize);
        const auto ours = blockTimesUs(blockSize, 20000, [&](const float* in, float* o)
                                       { voice.process(in, o, second.data(), 7.0F, -5.0F); });
        report("PhaseVocoderPitcher", theirs, blockSize);
        report("KhansVoice high (2 v)", ours, blockSize);
        if (blockSize == 64)
        {
            out << "\n@New plot: title=\"Time per processBlock call, block 64 (us), 7 semitones up\"\n";
            writeSeries(out, "PhaseVocoderPitcher", Series(theirs.begin() + 2000, theirs.begin() + 2160));
            writeSeries(out, "KhansVoice high, 2 voices", Series(ours.begin() + 2000, ours.begin() + 2160));
        }
    }
}

} // namespace

int main(const int argc, char** argv)
{
    if (argc < 2)
    {
        std::cerr << "usage: PhaseVocoderPitcherAnalysis <data dir>\n";
        return 2;
    }
    const fs::path data = argv[1];
    fs::create_directories(data);
    {
        std::ofstream out(data / "pvp_shift.txt");
        shiftSweep(out, Wave::Sine, 110.0);
        shiftSweep(out, Wave::Saw, 110.0);
        shiftSweep(out, Wave::Saw, 220.0);
    }
    {
        std::ofstream out(data / "pvp_runtime.txt");
        runTime(out);
    }
    {
        std::ofstream out(data / "pvp_timing.txt");
        timing(out);
    }
    return 0;
}
