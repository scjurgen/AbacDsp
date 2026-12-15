// Verification data for SpectralRadiusStabiliser, AnalogStereoDelay and SlapDelay (GlidingDelayLine is exercised
// through both). Argument: output directory; writes asd_*.txt plot series and asd_sweep_*.txt spectrogram grids.
// ../generate.sh renders them, see README.md next to this file.

#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <iostream>
#include <numbers>
#include <random>
#include <string>
#include <vector>

#include "Delays/AnalogStereoDelay.h"
#include "Delays/SlapDelay.h"
#include "Delays/SpectralRadiusStabiliser.h"
#include "DelaysExploreCommon.h"

namespace
{
using AbacDsp::AnalogStereoDelay;
using AbacDsp::SlapDelay;
using AbacDsp::SpectralRadiusStabiliser;

struct Stereo
{
    std::vector<float> left;
    std::vector<float> right;
};

constexpr size_t kMsSamples{48};

template <typename Effect>
[[nodiscard]] Stereo render(Effect& effect, const std::vector<float>& inLeft, const std::vector<float>& inRight)
{
    Stereo out{std::vector<float>(inLeft.size()), std::vector<float>(inLeft.size())};
    for (size_t i = 0; i < inLeft.size(); ++i)
    {
        std::tie(out.left[i], out.right[i]) = effect.step(inLeft[i], inRight[i]);
    }
    return out;
}

[[nodiscard]] std::vector<float> impulse(const size_t length, const float height)
{
    std::vector<float> x(length, 0.0f);
    x[0] = height;
    return x;
}

void writePlotHeader(std::ofstream& out, const std::string& title, const std::string& labelx, const std::string& labely,
                     const std::string& extra = "")
{
    out << "@New plot: title=\"" << title << "\" labelx=\"" << labelx << "\" labely=\"" << labely << "\" " << extra
        << "\n";
}

void writeEnvelope(std::ofstream& out, const std::string& name, const std::vector<float>& x, const size_t block)
{
    out << "#" << name << "\n";
    for (size_t start = 0; start + block <= x.size(); start += block)
    {
        float peak = 0.0f;
        for (size_t i = start; i < start + block; ++i)
        {
            peak = std::max(peak, std::abs(x[i]));
        }
        out << static_cast<double>(start + block / 2) / (kSampleRate / 1000.0f) << " " << peak << "\n";
    }
}

void writeStabiliser(std::ofstream& out)
{
    writePlotHeader(out, "Spectral radius of the applied feedback matrix", "parallel feedback (cross as labelled)",
                    "radius", "miny=0 maxy=1.3");
    for (const float cross : {0.0f, 0.25f, 0.5f, 0.75f, 1.0f})
    {
        out << "#cross " << cross << "\n";
        for (int step = 0; step <= 100; ++step)
        {
            const float p = static_cast<float>(step) / 100.0f;
            const auto applied = SpectralRadiusStabiliser::stabilise({p, p, cross, cross});
            out << p << " " << SpectralRadiusStabiliser::spectralRadius(applied) << "\n";
        }
    }
}

[[nodiscard]] AnalogStereoDelay makeDelay(const float leftMs, const float rightMs, const float tone,
                                          const float parallel, const float cross)
{
    AnalogStereoDelay delay{kSampleRate};
    delay.setTimesMs(leftMs, rightMs);
    delay.setTone(tone);
    delay.setMix(1.0f);
    delay.setFeedback(parallel, cross, cross, parallel);
    delay.reset();
    return delay;
}

void writeFeedbackPaths(std::ofstream& out)
{
    struct Case
    {
        float parallel;
        float cross;
        bool bothInputs;
    };
    const std::array<Case, 3> cases{{{0.6f, 0.0f, true}, {0.0f, 0.6f, false}, {0.5f, 0.3f, false}}};
    for (const auto& [parallel, cross, bothInputs] : cases)
    {
        auto delay = makeDelay(300.0f, 450.0f, 1.0f, parallel, cross);
        const size_t length = 3 * static_cast<size_t>(kSampleRate);
        const auto echoes =
            render(delay, impulse(length, 0.5f), bothInputs ? impulse(length, 0.5f) : std::vector<float>(length, 0.0f));
        writePlotHeader(out,
                        std::string{"Echoes of a "} + (bothInputs ? "mono" : "left") +
                            " impulse, left 300 ms, right 450 ms, parallel " + std::to_string(parallel).substr(0, 3) +
                            ", cross " + std::to_string(cross).substr(0, 3),
                        "time (ms)", "peak level");
        writeEnvelope(out, "left", echoes.left, kMsSamples);
        writeEnvelope(out, "right", echoes.right, kMsSamples);
    }
}

[[nodiscard]] double magnitudeAt(const std::vector<float>& x, const size_t first, const size_t length, const double hz)
{
    double re = 0.0;
    double im = 0.0;
    for (size_t i = 0; i < length; ++i)
    {
        const double phase = 2.0 * std::numbers::pi * hz * static_cast<double>(i) / kSampleRate;
        re += static_cast<double>(x[first + i]) * std::cos(phase);
        im -= static_cast<double>(x[first + i]) * std::sin(phase);
    }
    return std::hypot(re, im);
}

void writeToneSpectra(std::ofstream& out)
{
    constexpr float kHeight{0.01f};
    constexpr size_t kRepeat{4800};
    for (const size_t echo : {1u, 4u})
    {
        writePlotHeader(out, "Spectrum of echo " + std::to_string(echo) + ", parallel feedback 0.9", "frequency (Hz)",
                        "dB re the input", "logx=true hzticks=true miny=-60 maxy=6");
        for (const float tone : {0.0f, 0.5f, 1.0f})
        {
            auto delay = makeDelay(100.0f, 100.0f, tone, 0.9f, 0.0f);
            const auto echoes = render(delay, impulse(6 * kRepeat, kHeight), std::vector<float>(6 * kRepeat, 0.0f));
            out << "#tone " << tone << "\n";
            for (int k = 0; k <= 120; ++k)
            {
                const double hz = 50.0 * std::pow(20000.0 / 50.0, static_cast<double>(k) / 120.0);
                const double magnitude = magnitudeAt(echoes.left, echo * kRepeat, kRepeat, hz) / kHeight;
                out << hz << " " << 20.0 * std::log10(std::max(magnitude, 1e-9)) << "\n";
            }
        }
    }
}

void writeBounded(std::ofstream& out)
{
    writePlotHeader(out, "Level after a 0.1 s noise burst, 100 ms delay, tone 0.7", "time (s)", "rms (dB)",
                    "miny=-120 maxy=6");
    constexpr size_t kLength{30 * 48000};
    std::mt19937 random{5};
    std::uniform_real_distribution<float> noise{-0.5f, 0.5f};
    std::vector<float> burst(kLength, 0.0f);
    for (size_t i = 0; i < 4800; ++i)
    {
        burst[i] = noise(random);
    }
    const std::array<std::array<float, 2>, 4> cases{{{0.5f, 0.3f}, {1.0f, 0.0f}, {0.9f, 0.9f}, {1.0f, 1.0f}}};
    for (const auto& [parallel, cross] : cases)
    {
        auto delay = makeDelay(100.0f, 100.0f, 0.7f, parallel, cross);
        const auto result = render(delay, burst, burst);
        out << "#parallel " << parallel << " cross " << cross << "\n";
        constexpr size_t kBlock{12000};
        for (size_t start = 0; start + kBlock <= kLength; start += kBlock)
        {
            double energy = 0.0;
            for (size_t i = start; i < start + kBlock; ++i)
            {
                energy += static_cast<double>(result.left[i]) * static_cast<double>(result.left[i]);
            }
            const double rms = std::sqrt(energy / kBlock);
            out << static_cast<double>(start + kBlock / 2) / kSampleRate << " "
                << 20.0 * std::log10(std::max(rms, 1e-9)) << "\n";
        }
    }
}

void writeSlapImpulses(std::ofstream& out)
{
    const std::array<std::array<float, 2>, 4> cases{{{100.0f, 1.0f}, {-100.0f, 1.0f}, {100.0f, 0.5f}, {100.0f, 0.0f}}};
    for (const auto& [time, spread] : cases)
    {
        SlapDelay slap{kSampleRate};
        slap.setTimeMs(time);
        slap.setMix(0.8f);
        slap.setSpread(spread);
        slap.reset();
        const size_t length = 7200;
        const auto result = render(slap, impulse(length, 1.0f), impulse(length, 1.0f));
        writePlotHeader(out,
                        "Slap on a mono impulse, time " + std::to_string(static_cast<int>(time)) + " ms, spread " +
                            std::to_string(spread).substr(0, 3) + ", mix 0.8",
                        "time (ms)", "peak level", "miny=0 maxy=1.05");
        writeEnvelope(out, "left", result.left, 24);
        writeEnvelope(out, "right", result.right, 24);
    }
}

void writeSlapPower(std::ofstream& out)
{
    writePlotHeader(out, "Slap crossfade against the mix knob (spread 0)", "mix", "gain", "miny=0 maxy=1.1");
    std::array<std::vector<std::array<float, 2>>, 3> series;
    for (int step = 0; step <= 50; ++step)
    {
        const float mix = static_cast<float>(step) / 50.0f;
        SlapDelay slap{kSampleRate};
        slap.setTimeMs(10.0f);
        slap.setMix(mix);
        slap.setSpread(0.0f);
        slap.reset();
        const auto result = render(slap, impulse(600, 1.0f), impulse(600, 1.0f));
        const float dry = result.left[0];
        const float echo = result.left[480];
        series[0].push_back({mix, dry});
        series[1].push_back({mix, echo});
        series[2].push_back({mix, dry * dry + echo * echo});
    }
    const std::array<const char*, 3> names{"dry gain", "echo gain", "power (dry^2 + echo^2)"};
    for (size_t s = 0; s < series.size(); ++s)
    {
        out << "#" << names[s] << "\n";
        for (const auto& [x, y] : series[s])
        {
            out << x << " " << y << "\n";
        }
    }
}

[[nodiscard]] std::vector<float> makeSweep(const float startHz, const float endHz, const size_t numSamples)
{
    std::vector<float> tone(numSamples);
    float phase = 0.0f;
    for (size_t i = 0; i < numSamples; ++i)
    {
        const float frac = static_cast<float>(i) / static_cast<float>(numSamples - 1);
        tone[i] = 0.5f * std::sin(phase);
        phase += 2.0f * std::numbers::pi_v<float> * (startHz + (endHz - startHz) * frac) / kSampleRate;
    }
    return tone;
}

void writeSweep(const std::string& outDir, const std::string& name, const float fromMs, const float toMs)
{
    const auto input = makeSweep(50.0f, 12000.0f, static_cast<size_t>(4.0f * kSampleRate));
    auto delay = makeDelay(fromMs, fromMs, 1.0f, 0.0f, 0.0f);
    std::vector<float> echo(input.size());
    for (size_t i = 0; i < input.size(); ++i)
    {
        if (i == static_cast<size_t>(1.0f * kSampleRate))
        {
            delay.setTimesMs(toMs, toMs);
        }
        echo[i] = delay.step(input[i], 0.0f).first - input[i];
    }
    std::ofstream grid(outDir + "/asd_sweep_" + name + ".txt");
    writeSpectrogramGrid(grid, echo, 4096);
}
}

int main(int argc, char* argv[])
{
    const std::string outDir = argc > 1 ? argv[1] : ".";
    std::ofstream stabiliser(outDir + "/asd_stabiliser.txt");
    if (!stabiliser)
    {
        std::cerr << "AnalogStereoDelayExplore: ERROR - failed to open output files in " << outDir << std::endl;
        return 1;
    }
    std::ofstream paths(outDir + "/asd_paths.txt");
    std::ofstream tone(outDir + "/asd_tone.txt");
    std::ofstream bounded(outDir + "/asd_bounded.txt");
    std::ofstream slap(outDir + "/asd_slap.txt");
    std::ofstream power(outDir + "/asd_slap_power.txt");
    writeStabiliser(stabiliser);
    writeFeedbackPaths(paths);
    writeToneSpectra(tone);
    writeBounded(bounded);
    writeSlapImpulses(slap);
    writeSlapPower(power);
    writeSweep(outDir, "fixed", 100.0f, 100.0f);
    writeSweep(outDir, "longer", 100.0f, 145.0f);
    writeSweep(outDir, "shorter", 145.0f, 100.0f);
    writeSweep(outDir, "snap", 100.0f, 400.0f);
    std::cout << "AnalogStereoDelayExplore: wrote plot data and spectrogram grids into " << outDir << std::endl;
}
