#pragma once

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstddef>
#include <filesystem>
#include <numbers>
#include <string_view>
#include <vector>

namespace AbacDsp::Test::measure
{

[[nodiscard]] inline double toDb(const double gain)
{
    return 20.0 * std::log10(std::max(std::abs(gain), 1e-12));
}

/// Complex amplitude of one frequency in a signal (Hann-windowed single-bin DFT), scaled so that a sine of amplitude
/// A gives |result| = A.
[[nodiscard]] inline std::complex<double> toneAmplitude(const std::vector<float>& signal, const double frequencyHz,
                                                        const double sampleRate)
{
    std::complex<double> sum{0.0, 0.0};
    double windowSum = 0.0;
    const size_t n = signal.size();
    for (size_t i = 0; i < n; ++i)
    {
        const double window =
            0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * static_cast<double>(i) / static_cast<double>(n));
        const double phase = -2.0 * std::numbers::pi * frequencyHz * static_cast<double>(i) / sampleRate;
        sum += window * static_cast<double>(signal[i]) * std::polar(1.0, phase);
        windowSum += window;
    }
    return 2.0 * sum / windowSum;
}

/// Steady-state gain of a per-sample processor for a sine: feeds the sine for settleSeconds, then measures the
/// output amplitude over measureSeconds and divides by the input amplitude.
template <typename Processor>
[[nodiscard]] double measureSineGain(Processor&& process, const double frequencyHz, const double sampleRate,
                                     const double amplitude = 0.01, const double settleSeconds = 0.5,
                                     const double measureSeconds = 1.0)
{
    const auto settle = static_cast<size_t>(settleSeconds * sampleRate);
    const auto measureSamples = static_cast<size_t>(measureSeconds * sampleRate);
    std::vector<float> out;
    out.reserve(measureSamples);
    const double omega = 2.0 * std::numbers::pi * frequencyHz / sampleRate;
    for (size_t i = 0; i < settle + measureSamples; ++i)
    {
        const float y = process(static_cast<float>(amplitude * std::sin(omega * static_cast<double>(i))));
        if (i >= settle)
        {
            out.push_back(y);
        }
    }
    return std::abs(toneAmplitude(out, frequencyHz, sampleRate)) / amplitude;
}

/// A file of documentation/JaysTwin, found from the location of this header in the source tree.
[[nodiscard]] inline std::filesystem::path jaysTwinDocumentation(const std::string_view name)
{
    return std::filesystem::path{__FILE__}.parent_path().parent_path().parent_path() / "documentation" / "JaysTwin" /
           name;
}

}
