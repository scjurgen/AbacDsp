// Verification plots for src/includes/Analysis/HarmonicSpectrum.h: the amplitude and frequency of a sine against its
// position between two bins, the harmonics of a band-limited saw against 1/h over the pitch range, and which partials
// count as inharmonic as one is swept between the harmonics, and the decimated analysis (saw harmonics and aliasing
// against the 4th-order Butterworth lowpass). PyConPlot.py output; see README.md.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <numbers>
#include <string>
#include <vector>

#include "Analysis/HarmonicSpectrum.h"

namespace
{
constexpr float kSampleRate = 48000.f;
constexpr size_t kFftSize = 4096;
constexpr size_t kHarmonics = 16;
using Analyser = AbacDsp::HarmonicSpectrum<kFftSize, kHarmonics, 3>;

struct Partial
{
    double hz{0.0};
    double amplitude{0.0};
};

void feed(Analyser& analyser, const std::vector<Partial>& partials)
{
    std::vector<float> window(kFftSize);
    for (size_t n = 0; n < kFftSize; ++n)
    {
        const double t = static_cast<double>(n) / kSampleRate;
        double sum{0.0};
        for (const auto& [hz, amplitude] : partials)
        {
            sum += amplitude * std::sin(2.0 * std::numbers::pi * hz * t + 0.7);
        }
        window[n] = static_cast<float>(sum);
    }
    analyser.push(window);
}

double toDb(const double gain)
{
    return 20.0 * std::log10(std::max(std::abs(gain), 1e-12));
}

/// The Hann kernel relative to its centre, `x` bins off: the scalloping loss of the raw peak bin.
double hannKernel(const double x)
{
    if (std::abs(x) < 1e-9)
    {
        return 1.0;
    }
    if (std::abs(std::abs(x) - 1.0) < 1e-9)
    {
        return 0.5;
    }
    const double px = std::numbers::pi * x;
    return std::sin(px) / px / (1.0 - x * x);
}

/// The log-parabola (Gaussian) estimate for a lone tone `delta` bins above a bin, from the exact kernel values.
std::pair<double, double> logParabola(const double delta)
{
    const double a = std::log(std::abs(hannKernel(-1.0 - delta)));
    const double b = std::log(std::abs(hannKernel(-delta)));
    const double c = std::log(std::abs(hannKernel(1.0 - delta)));
    const double offset = 0.5 * (a - c) / (a - 2.0 * b + c);
    return {offset, std::exp(b - 0.25 * (a - c) * offset)};
}

// ---- Amplitude and frequency against the position between two bins ----

void writeScalloping(std::ofstream& out)
{
    Analyser probe{kSampleRate};
    const double binHz = probe.binHz();
    std::vector<std::array<double, 5>> rows;
    double worstDb{0.0};
    double worstBins{0.0};
    for (int i = 0; i <= 100; ++i)
    {
        const double delta = i / 100.0 - 0.5;
        const double hz = binHz * (100.0 + delta);
        Analyser analyser{kSampleRate};
        feed(analyser, {{hz, 0.5}});
        const auto frame = analyser.analyse(static_cast<float>(hz));
        const double measuredDb = toDb(frame.harmonics[0] / 0.5);
        const auto [parabolaOffset, parabolaAmplitude] = logParabola(delta);
        rows.push_back({delta, toDb(hannKernel(delta)), toDb(parabolaAmplitude), measuredDb, parabolaOffset - delta});
        worstDb = std::max(worstDb, std::abs(measuredDb));

        Analyser located{kSampleRate};
        feed(located, {{hz, 0.5}, {hz * 1.73, 0.4}});
        const auto peak = located.analyse(static_cast<float>(hz)).peaks[0];
        worstBins = std::max(worstBins, std::abs(peak.ratio * hz - hz * 1.73) / binHz);
    }
    out << "@New plot: title=\"Amplitude of a sine against its offset from a bin (dB re its amplitude)\" miny=-1.6 "
           "maxy=0.5\n";
    const std::array<std::string, 3> names{"raw peak bin (Hann kernel, theory)", "log parabola", "HarmonicSpectrum"};
    for (size_t c = 0; c < names.size(); ++c)
    {
        out << "#" << names[c] << "\n";
        for (const auto& row : rows)
        {
            out << row[0] << " " << row[c + 1] << "\n";
        }
    }
    out << "@New plot: title=\"Frequency error of the log parabola (bins)\" miny=-0.05 maxy=0.05\n#log parabola\n";
    for (const auto& row : rows)
    {
        out << row[0] << " " << row[4] << "\n";
    }
    std::printf("scalloping: largest amplitude error %.4f dB, largest frequency error of a peak %.4f bins\n", worstDb,
                worstBins);
}

// ---- Harmonics of a saw over the pitch range ----

void writeSaw(std::ofstream& out)
{
    out << "@New plot: title=\"Band-limited saw: harmonic level against 1/h (dB error)\" miny=-1 maxy=1\n";
    for (const double f0 : {32.7, 41.2, 55.0, 110.0, 440.0, 1760.0})
    {
        Analyser analyser{kSampleRate};
        std::vector<Partial> saw;
        for (int h = 1; h * f0 < 0.45 * kSampleRate; ++h)
        {
            saw.push_back({h * f0, 0.6 / h});
        }
        feed(analyser, saw);
        const auto frame = analyser.analyse(static_cast<float>(f0));
        out << "#f0 " << f0 << " Hz (" << f0 / analyser.binHz() << " bins)\n";
        double worst{0.0};
        for (size_t h = 1; h <= kHarmonics && h * f0 < 0.45 * kSampleRate; ++h)
        {
            const double error = toDb(frame.harmonics[h - 1] / (0.6 / static_cast<double>(h)));
            out << h << " " << error << "\n";
            worst = std::max(worst, std::abs(error));
        }
        std::printf("saw f0 %7.1f Hz: largest harmonic error %.3f dB\n", f0, worst);
    }
}

// ---- Inharmonic partial swept between the harmonics ----

void writeSweep(std::ofstream& out)
{
    constexpr double f0 = 220.0;
    out << "@New plot: title=\"A partial at 0.3 swept from 1 to 3.5 f0 beside a saw-like f0 at 0.5: reported ratio\" "
           "miny=0 maxy=4\n#reported ratio (0 = taken as a harmonic)\n";
    int reported{0};
    double worstRatio{0.0};
    for (int i = 0; i <= 500; ++i)
    {
        const double ratio = 1.0 + 2.5 * i / 500.0;
        Analyser analyser{kSampleRate};
        feed(analyser, {{f0, 0.5}, {f0 * 2.0, 0.25}, {f0 * 3.0, 0.17}, {f0 * ratio, 0.3}});
        const auto peak = analyser.analyse(static_cast<float>(f0)).peaks[0];
        out << ratio << " " << peak.ratio << "\n";
        if (peak.amplitude > 0.f)
        {
            ++reported;
            worstRatio = std::max(worstRatio, std::abs(peak.ratio - ratio));
        }
    }
    out << "#ideal\n1 1\n3.5 3.5\n";
    std::printf("sweep: %d of 501 positions reported as inharmonic, largest ratio error %.4f\n", reported, worstRatio);
}

// ---- Decimated by 4: 12 kHz, FFT 512 ----

constexpr size_t kDecimation = 4;
constexpr size_t kDecimatedFft = 512;
constexpr double kCutoff = 0.4 * kSampleRate / kDecimation;
using Decimated = AbacDsp::HarmonicSpectrum<kDecimatedFft, kHarmonics, 3>;

Decimated decimated()
{
    Decimated::Settings settings{};
    settings.decimation = kDecimation;
    return Decimated{kSampleRate, settings};
}

/// Two decimated windows, so the lowpass has settled before the analysed one.
void feedDecimated(Decimated& analyser, const std::vector<Partial>& partials)
{
    std::vector<float> signal(2 * kDecimatedFft * kDecimation);
    for (size_t n = 0; n < signal.size(); ++n)
    {
        const double t = static_cast<double>(n) / kSampleRate;
        double sum{0.0};
        for (const auto& [hz, amplitude] : partials)
        {
            sum += amplitude * std::sin(2.0 * std::numbers::pi * hz * t + 0.7);
        }
        signal[n] = static_cast<float>(sum);
    }
    analyser.push(signal);
}

/// The bilinear transform of the 4th-order Butterworth, prewarped at the cutoff as the Biquad is designed.
double butterworthDb(const double hz)
{
    const double ratio =
        std::tan(std::numbers::pi * hz / kSampleRate) / std::tan(std::numbers::pi * kCutoff / kSampleRate);
    return toDb(1.0 / std::sqrt(1.0 + std::pow(ratio, 8.0)));
}

void writeDecimatedSaw(std::ofstream& out)
{
    out << "@New plot: title=\"Decimated by 4 (12 kHz, FFT 512): saw harmonics against 1/h (dB) by frequency\" "
           "miny=-4 maxy=0.5\n#4th-order Butterworth at 4.8 kHz, bilinear (theory)\n";
    for (int hz = 0; hz <= 4800; hz += 100)
    {
        out << hz << " " << butterworthDb(hz) << "\n";
    }
    for (const double f0 : {110.0, 220.0, 440.0})
    {
        Decimated analyser{decimated()};
        std::vector<Partial> saw;
        for (int h = 1; h * f0 < 0.45 * kSampleRate; ++h)
        {
            saw.push_back({h * f0, 0.6 / h});
        }
        feedDecimated(analyser, saw);
        const auto frame = analyser.analyse(static_cast<float>(f0));
        out << "#f0 " << f0 << " Hz\n";
        double worst{0.0};
        for (size_t h = 1; h <= kHarmonics && h * f0 <= kCutoff; ++h)
        {
            const double hz = static_cast<double>(h) * f0;
            const double error = toDb(frame.harmonics[h - 1] / (0.6 / static_cast<double>(h)));
            out << hz << " " << error << "\n";
            worst = std::max(worst, std::abs(error - butterworthDb(hz)));
        }
        std::printf("decimated saw f0 %5.0f Hz: largest deviation from the lowpass %.3f dB\n", f0, worst);
    }
}

/// A sine read at the frequency it lands on after keeping every 4th sample; above 4.8 kHz nothing is read.
void writeDecimatedAlias(std::ofstream& out)
{
    out << "@New plot: title=\"Decimated by 4: a sine of 0.5 read where it lands at 12 kHz (dB re 0.5)\" miny=-90 "
           "maxy=5\n#4th-order Butterworth, bilinear (theory)\n";
    for (int hz = 1000; hz <= 23000; hz += 100)
    {
        out << hz << " " << butterworthDb(hz) << "\n";
    }
    out << "#HarmonicSpectrum\n";
    constexpr double reducedRate = kSampleRate / kDecimation;
    double loudestAlias{-200.0};
    double worstDeviation{0.0};
    for (int hz = 1000; hz <= 23000; hz += 100)
    {
        const double landed = std::abs(hz - reducedRate * std::round(hz / reducedRate));
        if (landed < 100.0 || landed > kCutoff)
        {
            continue;
        }
        Decimated analyser{decimated()};
        feedDecimated(analyser, {{static_cast<double>(hz), 0.5}});
        const double db = toDb(analyser.analyse(static_cast<float>(landed)).harmonics[0] / 0.5);
        out << hz << " " << db << "\n";
        if (db > -80.0)
        {
            worstDeviation = std::max(worstDeviation, std::abs(db - butterworthDb(hz)));
        }
        if (hz > reducedRate / 2)
        {
            loudestAlias = std::max(loudestAlias, db);
        }
    }
    std::printf("decimated: loudest alias of a sine above 6 kHz %.1f dB, largest deviation from the lowpass %.2f dB\n",
                loudestAlias, worstDeviation);
}
} // namespace

int main(const int argc, char** argv)
{
    const std::array<std::string, 4> names{"hs_scalloping.txt", "hs_saw.txt", "hs_sweep.txt", "hs_decimated.txt"};
    std::array<std::ofstream, 4> files;
    for (size_t i = 0; i < files.size(); ++i)
    {
        files[i].open(argc > static_cast<int>(i) + 1 ? argv[i + 1] : names[i]);
    }
    writeScalloping(files[0]);
    writeSaw(files[1]);
    writeSweep(files[2]);
    writeDecimatedSaw(files[3]);
    writeDecimatedAlias(files[3]);
    return 0;
}
