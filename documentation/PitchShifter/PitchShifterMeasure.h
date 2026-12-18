#pragma once

// Test signals and measurements shared by the verification tests and the plot program.

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstddef>
#include <vector>

#include "KhansVoice.h"

namespace PitchShifterMeasure
{

inline constexpr double sampleRate = 48000.0;
inline constexpr double twoPi = 6.28318530717958647692;
inline constexpr std::size_t measureSize = 16384;
inline constexpr std::size_t warmUpSamples = 24000;
inline constexpr std::size_t signalSamples = warmUpSamples + measureSize;

enum class Wave
{
    Sine,
    Saw,
    Square
};

inline const char* name(const Wave wave)
{
    return wave == Wave::Sine ? "sine" : wave == Wave::Saw ? "saw" : "square";
}

inline const char* name(const khans::Quality quality)
{
    return quality == khans::Quality::Low ? "low" : quality == khans::Quality::Medium ? "mid" : "high";
}

/// Band limited additive waveform, harmonics up to maxHz
inline std::vector<float> makeSignal(const Wave wave, const double f0, const double maxHz = 8000.0,
                                     const std::size_t count = signalSamples)
{
    std::vector<double> acc(count, 0.0);
    const int step = wave == Wave::Square ? 2 : 1;
    const int last = wave == Wave::Sine ? 1 : static_cast<int>(maxHz / f0);
    for (int k = 1; k <= last; k += step)
    {
        const double w = twoPi * f0 * k / sampleRate;
        for (std::size_t n = 0; n < count; ++n)
        {
            acc[n] += std::sin(w * static_cast<double>(n)) / k;
        }
    }
    const double scale = wave == Wave::Sine ? 0.5 : 0.3;
    std::vector<float> out(count);
    std::ranges::transform(acc, out.begin(), [scale](const double v) { return static_cast<float>(v * scale); });
    return out;
}

/// Runs the whole signal through the voice, returns voice 1 (and voice 2 if requested)
template <typename T>
std::vector<T> run(khans::KhansVoice<T>& voice, const std::vector<float>& in, const T semitones1, const T semitones2,
                   std::vector<T>* second = nullptr)
{
    const std::size_t block = voice.blockSize();
    std::vector<T> out1(in.size(), T{0});
    std::vector<T> out2(in.size(), T{0});
    for (std::size_t pos = 0; pos + block <= in.size(); pos += block)
    {
        voice.process(in.data() + pos, out1.data() + pos, out2.data() + pos, semitones1, semitones2);
    }
    if (second != nullptr)
    {
        *second = std::move(out2);
    }
    return out1;
}

template <typename T>
double rms(const std::vector<T>& x, const std::size_t start, const std::size_t count)
{
    double sum = 0.0;
    for (std::size_t i = start; i < start + count; ++i)
    {
        sum += static_cast<double>(x[i]) * static_cast<double>(x[i]);
    }
    return std::sqrt(sum / static_cast<double>(count));
}

struct Spectrum
{
    std::vector<double> power; // |X|^2 of the Hann windowed last measureSize samples, bin 0 unused
    double binHz{0.0};
};

template <typename T>
Spectrum powerSpectrum(const std::vector<T>& y)
{
    pffft::Fft<double> fft(static_cast<int>(measureSize));
    auto frame = fft.valueVector();
    auto spec = fft.spectrumVector();
    const std::size_t start = y.size() - measureSize;
    for (std::size_t i = 0; i < measureSize; ++i)
    {
        const double w = 0.5 * (1.0 - std::cos(twoPi * static_cast<double>(i) / static_cast<double>(measureSize)));
        frame[i] = static_cast<double>(y[start + i]) * w;
    }
    fft.forward(frame.data(), spec.data());
    Spectrum s;
    s.binHz = sampleRate / static_cast<double>(measureSize);
    s.power.assign(measureSize / 2, 0.0);
    for (std::size_t k = 1; k < s.power.size(); ++k)
    {
        s.power[k] = std::norm(spec[k]);
    }
    return s;
}

struct Measurement
{
    double f0Hz;
    double centsError;
    double snrDb;
    double levelDb;
};

/// Pitch (strongest bin within +-3 percent of expectedF0, parabolic interpolation), harmonic SNR (power within
/// +-3 bins of every harmonic of the measured pitch against the rest) and level against inputRms.
template <typename T>
Measurement measure(const std::vector<T>& y, const double expectedF0, const double inputRms)
{
    const Spectrum s = powerSpectrum(y);
    const auto& power = s.power;
    const std::size_t bins = power.size();

    const auto lo = static_cast<std::size_t>(expectedF0 * 0.97 / s.binHz);
    const auto hi = static_cast<std::size_t>(expectedF0 * 1.03 / s.binHz) + 1;
    std::size_t peak = lo;
    for (std::size_t k = lo; k <= hi; ++k)
    {
        peak = power[k] > power[peak] ? k : peak;
    }
    const double a = std::log(power[peak - 1] + 1e-30);
    const double b = std::log(power[peak] + 1e-30);
    const double c = std::log(power[peak + 1] + 1e-30);
    const double f0 = (static_cast<double>(peak) + 0.5 * (a - c) / (a - 2 * b + c)) * s.binHz;

    std::vector<bool> isSignal(bins, false);
    for (int h = 1; h * f0 < sampleRate / 2 - 4 * s.binHz; ++h)
    {
        const auto centre = static_cast<long>(std::lround(h * f0 / s.binHz));
        for (long k = centre - 3; k <= centre + 3; ++k)
        {
            if (k >= 1 && k < static_cast<long>(bins))
            {
                isSignal[static_cast<std::size_t>(k)] = true;
            }
        }
    }
    double signal = 0.0;
    double total = 0.0;
    for (std::size_t k = 1; k < bins; ++k)
    {
        total += power[k];
        signal += isSignal[k] ? power[k] : 0.0;
    }
    return {f0, 1200.0 * std::log2(f0 / expectedF0), 10.0 * std::log10(signal / (total - signal)),
            20.0 * std::log10(rms(y, y.size() - measureSize, measureSize) / inputRms)};
}

/// Error in cents of the strongest sine within 30 cents of wantedHz in the last measureSize samples: golden
/// section search for the maximum of the Hann windowed DTFT.
template <typename T>
double fittedCents(const std::vector<T>& y, const double wantedHz)
{
    const std::size_t start = y.size() - measureSize;
    std::vector<double> windowed(measureSize);
    for (std::size_t i = 0; i < measureSize; ++i)
    {
        const double w = 0.5 * (1.0 - std::cos(twoPi * static_cast<double>(i) / static_cast<double>(measureSize)));
        windowed[i] = static_cast<double>(y[start + i]) * w;
    }
    const auto amplitude = [&windowed, wantedHz](const double cents)
    {
        const double hz = wantedHz * std::exp2(cents / 1200.0);
        const std::complex<double> step = std::polar(1.0, -twoPi * hz / sampleRate);
        std::complex<double> turn{1.0, 0.0};
        std::complex<double> sum{};
        for (const double x : windowed)
        {
            sum += x * turn;
            turn *= step;
        }
        return std::abs(sum);
    };
    // coarse scan first: the range spans several sidelobes, the golden section needs a single maximum
    double best = -30.0;
    for (double cents = -30.0; cents <= 30.0; cents += 0.5)
    {
        best = amplitude(cents) > amplitude(best) ? cents : best;
    }
    constexpr double golden = 0.61803398874989485;
    double low = best - 0.5;
    double high = best + 0.5;
    while (high - low > 0.001)
    {
        const double left = high - golden * (high - low);
        const double right = low + golden * (high - low);
        if (amplitude(left) < amplitude(right))
        {
            low = left;
        }
        else
        {
            high = right;
        }
    }
    return 0.5 * (low + high);
}

inline double inputRms(const std::vector<float>& in)
{
    return rms(in, warmUpSamples, measureSize);
}

} // namespace PitchShifterMeasure
