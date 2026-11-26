// Verification data for SyrinxNormalForm and SyrinxOscillator: limit cycle against effort, pitch error over the
// range, pitch glide and effort ramp as WAVs, waveforms for the comparison with the Python reference.
// Usage: SyrinxExplore <output-dir>; see README.md and generate.sh.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <format>
#include <fstream>
#include <functional>
#include <string>
#include <vector>

#include "AudioFile/SaveWav.h"

#include "Generators/SyrinxOscillator.h"

namespace
{
using AbacDsp::SyrinxCalibration;
using AbacDsp::SyrinxNormalForm;
using AbacDsp::SyrinxOscillator;
using AbacDsp::SyrinxSource;

constexpr float kSampleRate{192000.f};
constexpr std::array kTonalities{0.0, 0.25, 0.5, 0.75, 1.0};

void writeBifurcation(const std::string& dir)
{
    std::ofstream out{dir + "/syrinx_bifurcation.txt"};
    const auto plot = [&](const char* title, const std::function<double(const SyrinxNormalForm::Oscillation&)>& value)
    {
        out << "@New plot: title=\"" << title << "\"\n";
        for (const double tonality : kTonalities)
        {
            out << std::format("#tonality {:.2f}\n", tonality);
            const double alphaOn{SyrinxCalibration::alphaOn(tonality)};
            for (double effort = 0.0; effort <= SyrinxNormalForm::kEffortMax + 1e-9; effort += 0.01)
            {
                const auto osc = SyrinxNormalForm::measure(SyrinxNormalForm::alphaOf(effort, alphaOn),
                                                           SyrinxNormalForm::betaOf(tonality));
                out << std::format("{:.3f} {:.6f}\n", effort, value(osc));
            }
        }
    };
    plot("Limit cycle: peak-to-peak amplitude of x against effort", [](const auto& osc) { return osc.amplitude; });
    plot("Natural frequency (cycles per unit tau) against effort, 0 where silent",
         [](const auto& osc) { return std::isfinite(osc.cyclesPerTau) ? osc.cyclesPerTau : 0.0; });
}

std::vector<float> renderConstant(const float f0, const float tonality, const SyrinxSource source, const float seconds)
{
    SyrinxOscillator osc{kSampleRate};
    osc.setSource(source);
    osc.setControl(0, {f0, 1.f, tonality});
    osc.start();
    std::vector<float> out(static_cast<size_t>(seconds * kSampleRate));
    osc.processBlock(out);
    return out;
}

double autocorrelation(const std::vector<float>& x, const size_t lag)
{
    double sum{0.0};
    for (size_t i = 0; i + lag < x.size(); ++i)
    {
        sum += static_cast<double>(x[i]) * static_cast<double>(x[i + lag]);
    }
    return sum / static_cast<double>(x.size() - lag);
}

double peakLag(const std::vector<float>& x, const size_t lo, const size_t hi)
{
    size_t best{lo};
    for (size_t lag = lo + 1; lag <= hi; ++lag)
    {
        best = autocorrelation(x, lag) > autocorrelation(x, best) ? lag : best;
    }
    const double a{autocorrelation(x, best - 1)};
    const double b{autocorrelation(x, best)};
    const double c{autocorrelation(x, best + 1)};
    const double denominator{a - 2.0 * b + c};
    return static_cast<double>(best) + (denominator != 0.0 ? 0.5 * (a - c) / denominator : 0.0);
}

// Autocorrelation period near one period, refined at about 40 periods to divide the lag error.
double measuredF0(const std::vector<float>& x, const double f0)
{
    const double fs{kSampleRate};
    const double coarse{peakLag(x, static_cast<size_t>(fs / (1.6 * f0)), static_cast<size_t>(1.6 * fs / f0))};
    const double periods{std::floor(std::min(40.0, static_cast<double>(x.size()) / 4.0 / coarse))};
    const auto around = static_cast<size_t>(periods * coarse);
    const auto margin = static_cast<size_t>(0.3 * coarse) + 1;
    return fs * periods / peakLag(x, around - margin, around + margin);
}

void writePitchError(const std::string& dir)
{
    std::ofstream out{dir + "/syrinx_pitch.txt"};
    for (const auto source : {SyrinxSource::Position, SyrinxSource::Velocity})
    {
        out << "@New plot: title=\"Pitch error (cents) against the requested f0 (Hz), "
            << (source == SyrinxSource::Position ? "position" : "velocity")
            << " output, 192 kHz\" logx=true miny=-10 maxy=10\n";
        for (const float tonality : {0.2f, 0.5f, 0.9f})
        {
            out << std::format("#tonality {:.1f}\n", tonality);
            for (double f0 = 200.0; f0 <= 16000.0; f0 *= std::pow(2.0, 1.0 / 4.0))
            {
                const auto y = renderConstant(static_cast<float>(f0), tonality, source, 0.15f);
                const std::vector<float> steady(y.begin() + static_cast<std::ptrdiff_t>(0.05 * kSampleRate), y.end());
                out << std::format("{:.1f} {:.4f}\n", f0, 1200.0 * std::log2(measuredF0(steady, f0) / f0));
            }
        }
    }
}

void writeGlide(const std::string& dir, const float tonality)
{
    SyrinxOscillator osc{kSampleRate};
    constexpr float seconds{3.f};
    std::vector<float> out(static_cast<size_t>(seconds * kSampleRate));
    for (size_t i = 0; i < out.size(); ++i)
    {
        const float t{static_cast<float>(i) / kSampleRate};
        const float f0{300.f * std::pow(40.f, t / seconds)};
        const float effort{std::clamp(std::min(t / 0.1f, (seconds - t) / 0.1f), 0.f, 1.f)};
        osc.setControl(0, {f0, effort, tonality});
        if (i == 0)
        {
            osc.start();
        }
        out[i] = osc.step();
    }
    AudioUtility::SaveWav::saveMonoAs(std::format("{}/syrinx_glide_t{:.1f}.wav", dir, tonality), out, kSampleRate);
}

void writeEffortRamp(const std::string& dir)
{
    SyrinxOscillator osc{kSampleRate};
    constexpr float seconds{3.f};
    std::vector<float> out(static_cast<size_t>(seconds * kSampleRate));
    for (size_t i = 0; i < out.size(); ++i)
    {
        const float effort{static_cast<float>(SyrinxNormalForm::kEffortMax) * static_cast<float>(i) /
                           static_cast<float>(out.size())};
        osc.setControl(0, {1000.f, effort, 0.3f});
        if (i == 0)
        {
            osc.start();
        }
        out[i] = osc.step();
    }
    AudioUtility::SaveWav::saveMonoAs(dir + "/syrinx_effort_ramp.wav", out, kSampleRate);
}

void writeWaveforms(const std::string& dir)
{
    for (const auto source : {SyrinxSource::Position, SyrinxSource::Velocity})
    {
        for (const float tonality : {0.1f, 0.5f, 0.9f})
        {
            const auto y = renderConstant(1000.f, tonality, source, 0.1f);
            std::ofstream out{std::format("{}/syrinx_wave_{}_{:.1f}.txt", dir,
                                          source == SyrinxSource::Position ? "position" : "velocity", tonality)};
            for (const float v : y)
            {
                out << std::format("{:.8f}\n", v);
            }
        }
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
    writeBifurcation(dir);
    writePitchError(dir);
    writeGlide(dir, 0.1f);
    writeGlide(dir, 0.9f);
    writeEffortRamp(dir);
    writeWaveforms(dir);
    std::printf("wrote syrinx data to %s\n", dir.c_str());
    return 0;
}
