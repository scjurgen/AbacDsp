// Verification plots for src/includes/Filters/TunedComb.h: the response in both modes, the tuning of the fundamental
// from C1 to C8 against CombResonator, the decay against the set T60 and its limit, and the output gain against the
// loop gain. Plain-text PyConPlot.py output and a summary on stdout; see README.md.

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <numbers>
#include <string>
#include <tuple>
#include <vector>

#include "Filters/CombResonator.h"
#include "Filters/TunedComb.h"

namespace
{
constexpr float kSampleRate{48000.f};
constexpr double kPi{std::numbers::pi};
constexpr size_t kCombResonatorSize{4096};

using Comb = AbacDsp::TunedComb<>;
using Resonator = AbacDsp::CombResonator<kCombResonatorSize>;

[[nodiscard]] Comb makeComb(const float hz, const float decaySeconds, const bool negative)
{
    Comb comb{kSampleRate};
    comb.setNegative(negative);
    comb.setFrequency(hz);
    comb.setDecay(decaySeconds);
    return comb;
}

[[nodiscard]] double toDb(const double gain)
{
    return 20.0 * std::log10(std::max(gain, 1e-12));
}

[[nodiscard]] double cents(const double measured, const double expected)
{
    return 1200.0 * std::log2(measured / expected);
}

[[nodiscard]] double midiToHz(const int note)
{
    return 440.0 * std::pow(2.0, (note - 69) / 12.0);
}

/// Hann-windowed amplitude of one frequency in a signal, scaled to the amplitude of a sine.
[[nodiscard]] double toneAmplitude(const std::vector<float>& signal, const double hz)
{
    std::complex<double> sum{0.0, 0.0};
    double windowSum{0.0};
    const size_t n{signal.size()};
    for (size_t i = 0; i < n; ++i)
    {
        const double window{0.5 - 0.5 * std::cos(2.0 * kPi * static_cast<double>(i) / static_cast<double>(n))};
        sum += window * static_cast<double>(signal[i]) *
               std::polar(1.0, -2.0 * kPi * hz * static_cast<double>(i) / static_cast<double>(kSampleRate));
        windowSum += window;
    }
    return 2.0 * std::abs(sum) / windowSum;
}

/// Argument of the largest value of a unimodal function within a semitone of hz (golden section search).
[[nodiscard]] double peakNear(const std::function<double(double)>& magnitude, const double hz, const int iterations)
{
    double low{hz * std::pow(2.0, -1.0 / 12.0)};
    double high{hz * std::pow(2.0, 1.0 / 12.0)};
    constexpr double ratio{0.6180339887498949};
    for (int i = 0; i < iterations; ++i)
    {
        const double a{high - ratio * (high - low)};
        const double b{low + ratio * (high - low)};
        if (magnitude(a) > magnitude(b))
        {
            high = b;
        }
        else
        {
            low = a;
        }
    }
    return 0.5 * (low + high);
}

/// Steady-state gain of a per-sample processor for a sine (amplitude 0.01): settle, then measure.
template <typename Process>
[[nodiscard]] double sineGain(Process&& process, const double hz, const double settleSeconds,
                              const double measureSeconds)
{
    constexpr double amplitude{0.01};
    const auto settle{static_cast<size_t>(settleSeconds * kSampleRate)};
    const auto measure{static_cast<size_t>(measureSeconds * kSampleRate)};
    std::vector<float> out;
    out.reserve(measure);
    for (size_t i = 0; i < settle + measure; ++i)
    {
        const double phase{2.0 * kPi * hz * static_cast<double>(i) / static_cast<double>(kSampleRate)};
        const float y{process(static_cast<float>(amplitude * std::sin(phase)))};
        if (i >= settle)
        {
            out.push_back(y);
        }
    }
    return toneAmplitude(out, hz) / amplitude;
}

/// T60 of the fundamental from the drop between two windows of the free decay after a sine at the pitch.
template <typename Process>
[[nodiscard]] double measureT60(Process&& process, const double hz, const double expectedSeconds)
{
    for (size_t n = 0; n < static_cast<size_t>(kSampleRate); ++n)
    {
        const double phase{2.0 * kPi * hz * static_cast<double>(n) / static_cast<double>(kSampleRate)};
        std::ignore = process(static_cast<float>(0.1 * std::sin(phase)));
    }
    const auto window{static_cast<size_t>(std::max(0.05, 8.0 / hz) * kSampleRate)};
    const auto gap{static_cast<size_t>(0.25 * expectedSeconds * kSampleRate)};
    std::vector<float> first;
    std::vector<float> second;
    for (size_t n = 0; n < gap + window; ++n)
    {
        const float y{process(0.f)};
        if (n < window)
        {
            first.push_back(y);
        }
        if (n >= gap)
        {
            second.push_back(y);
        }
    }
    const double drop{toDb(toneAmplitude(first, hz)) - toDb(toneAmplitude(second, hz))};
    return 60.0 * static_cast<double>(gap) / static_cast<double>(kSampleRate) / drop;
}

struct Summary
{
    double worstCents{0.0};
    double worstCentsNegative{0.0};
    double resonatorCentsA4{0.0};
    double resonatorCentsC6{0.0};
    double resonatorCentsC8{0.0};
    double worstT60Error{0.0};
    double resonatorT60Ratio{0.0};
    double longestC8{0.0};
    double longestC8Negative{0.0};
    double peakAt098{0.0};
    double noiseAt098{0.0};
    double oddDip{0.0};
    double poleA4{0.0};
    double highestCappedPole{0.0};
};

// ---- Response, both modes ----

void writeResponse(std::ofstream& out, Summary& summary)
{
    constexpr float hz{220.f};
    constexpr float decay{0.3f};
    for (const bool negative : {false, true})
    {
        const Comb comb{makeComb(hz, decay, negative)};
        out << "@New plot: title=\"TunedComb at 220 Hz, T60 0.3 s, " << (negative ? "negative (Comb Odd)" : "positive")
            << "\" labelx=\"frequency (Hz)\" labely=\"magnitude (dB)\" miny=-40 maxy=15\n";
        out << "#" << (negative ? "negative" : "positive") << "\n";
        for (double f = 1.0; f <= 2000.0; f += 0.25)
        {
            out << f << " " << toDb(std::abs(comb.response(f))) << "\n";
        }
        if (negative)
        {
            summary.oddDip = toDb(std::abs(comb.response(hz))) - toDb(std::abs(comb.response(2.0 * hz)));
        }
    }
}

// ---- Tuning from C1 to C8 ----

void writeTuning(std::ofstream& out, Summary& summary)
{
    std::vector<std::pair<double, double>> positive;
    std::vector<std::pair<double, double>> negative;
    std::vector<std::pair<double, double>> resonator;
    for (int note = 24; note <= 108; ++note)
    {
        const double hz{midiToHz(note)};
        for (const bool neg : {false, true})
        {
            const Comb comb{makeComb(static_cast<float>(hz), 0.5f, neg)};
            const double peak{peakNear([&comb](const double f) { return std::abs(comb.response(f)); }, hz, 200)};
            const double error{cents(peak, hz)};
            (neg ? negative : positive).emplace_back(hz, error);
            double& worst{neg ? summary.worstCentsNegative : summary.worstCents};
            worst = std::max(worst, std::abs(error));
        }
        if (note % 3 == 0)
        {
            // decay 0.072 s is a T60 of about 0.5 s (the decay is a time constant there)
            const auto gain = [hz](const double f)
            {
                Resonator sut{kSampleRate};
                sut.setByDecay(static_cast<float>(hz), 0.072f);
                return sineGain([&sut](const float x) { return sut.step(x); }, f, 1.0, 0.5);
            };
            const double error{cents(peakNear(gain, hz, 32), hz)};
            resonator.emplace_back(hz, error);
            if (note == 69)
            {
                summary.resonatorCentsA4 = error;
            }
            if (note == 84)
            {
                summary.resonatorCentsC6 = error;
            }
            if (note == 108)
            {
                summary.resonatorCentsC8 = error;
            }
        }
    }
    const auto series = [&out](const char* name, const std::vector<std::pair<double, double>>& points)
    {
        out << "#" << name << "\n";
        for (const auto& [hz, error] : points)
        {
            out << hz << " " << error << "\n";
        }
    };
    out << "@New plot: title=\"Fundamental against the pitch, C1 to C8\" labelx=\"pitch (Hz)\" "
           "labely=\"error (cent)\" logx=true hzticks=true\n";
    series("TunedComb", positive);
    series("TunedComb negative", negative);
    series("CombResonator (measured)", resonator);
    out << "@New plot: title=\"TunedComb only\" labelx=\"pitch (Hz)\" labely=\"error (cent)\" logx=true "
           "hzticks=true miny=-0.2 maxy=0.2\n";
    series("TunedComb", positive);
    series("TunedComb negative", negative);
}

// ---- Decay ----

void writeDecay(std::ofstream& out, Summary& summary)
{
    out << "@New plot: title=\"Measured T60 of the fundamental, set 0.5 s and 2 s\" labelx=\"pitch (Hz)\" "
           "labely=\"T60 (s)\" logx=true hzticks=true\n";
    for (const bool negative : {false, true})
    {
        for (const float decay : {0.5f, 2.f})
        {
            out << "#" << (negative ? "negative" : "positive") << ", set " << decay << " s\n";
            for (int note = 24; note <= 108; note += 3)
            {
                const double hz{midiToHz(note)};
                Comb comb{makeComb(static_cast<float>(hz), decay, negative)};
                const double expected{std::min(static_cast<double>(decay), static_cast<double>(comb.longestDecay()))};
                const double t60{measureT60([&comb](const float x) { return comb.step(x); }, hz, expected)};
                summary.worstT60Error = std::max(summary.worstT60Error, std::abs(t60 / expected - 1.0));
                out << hz << " " << t60 << "\n";
            }
        }
    }
    out << "#CombResonator, set 0.5 s\n";
    for (int note = 24; note <= 108; note += 3)
    {
        const double hz{midiToHz(note)};
        // its T60 is not known beforehand: a rough measure sets the gap of the second one
        const auto measure = [hz](const double expected)
        {
            Resonator sut{kSampleRate};
            sut.setByDecay(static_cast<float>(hz), 0.5f);
            return measureT60([&sut](const float x) { return sut.step(x); }, hz, expected);
        };
        const double t60{measure(measure(0.2))};
        out << hz << " " << t60 << "\n";
        if (note == 69)
        {
            summary.resonatorT60Ratio = t60 / 0.5;
        }
    }

    out << "@New plot: title=\"Longest T60 (loop gain at its cap) and damping pole\" labelx=\"pitch (Hz)\" "
           "labely=\"T60 (s) / pole\" logx=true hzticks=true logy=true\n";
    for (const bool negative : {false, true})
    {
        out << "#longest T60, " << (negative ? "negative" : "positive") << "\n";
        for (int note = 24; note <= 108; ++note)
        {
            const Comb comb{makeComb(static_cast<float>(midiToHz(note)), 1.f, negative)};
            out << midiToHz(note) << " " << comb.longestDecay() << "\n";
        }
    }
    out << "#damping pole\n";
    for (int note = 24; note <= 108; ++note)
    {
        const Comb comb{makeComb(static_cast<float>(midiToHz(note)), 1.f, false)};
        out << midiToHz(note) << " " << comb.dampingPole() << "\n";
        if (comb.dampingPole() >= Comb::kMaxDampingPole)
        {
            summary.highestCappedPole = midiToHz(note);
        }
        if (note == 69)
        {
            summary.poleA4 = comb.dampingPole();
        }
    }
    summary.longestC8 = makeComb(static_cast<float>(midiToHz(108)), 1.f, false).longestDecay();
    summary.longestC8Negative = makeComb(static_cast<float>(midiToHz(108)), 1.f, true).longestDecay();
}

// ---- Output gain ----

void writeGain(std::ofstream& out, Summary& summary)
{
    constexpr double hz{220.0};
    const Comb probe{makeComb(static_cast<float>(hz), 1.f, false)};
    const auto pole{static_cast<double>(probe.dampingPole())};
    const double lowpass{
        std::abs((1.0 - pole) / (1.0 - pole * std::polar(1.0, -2.0 * kPi * hz / static_cast<double>(kSampleRate))))};
    std::vector<std::pair<double, double>> peak;
    std::vector<std::pair<double, double>> noise;
    std::vector<std::pair<double, double>> peakNormalised;
    for (const double g : {0.1, 0.3, 0.5, 0.7, 0.8, 0.9, 0.95, 0.98, 0.99, 0.995, 0.999, 0.9995})
    {
        Comb comb{makeComb(static_cast<float>(hz), 0.f, false)};
        comb.setDecay(static_cast<float>(-3.0 / (hz * std::log10(g * lowpass))));
        const double peakDb{toDb(std::abs(
            comb.response(peakNear([&comb](const double f) { return std::abs(comb.response(f)); }, hz, 200))))};
        double power{0.0};
        constexpr int bins{1 << 16};
        for (int k = 0; k < bins; ++k)
        {
            power += std::norm(comb.response((k + 0.5) / bins * kSampleRate / 2.0));
        }
        const double noiseDb{10.0 * std::log10(power / bins)};
        const double loss{-std::log10(1.0 - g)};
        peak.emplace_back(loss, peakDb);
        noise.emplace_back(loss, noiseDb);
        peakNormalised.emplace_back(loss, 10.0 * std::log10((1.0 - g) / (1.0 + g)));
        if (g == 0.98)
        {
            summary.peakAt098 = peakDb;
            summary.noiseAt098 = noiseDb;
        }
    }
    out << "@New plot: title=\"Output gain against the loop gain g (220 Hz)\" labelx=\"-log10(1 - g)\" "
           "labely=\"gain (dB)\"\n";
    const auto series = [&out](const char* name, const std::vector<std::pair<double, double>>& points)
    {
        out << "#" << name << "\n";
        for (const auto& [x, y] : points)
        {
            out << x << " " << y << "\n";
        }
    };
    series("peak of the fundamental", peak);
    series("white noise", noise);
    series("white noise of a peak-normalised undamped comb", peakNormalised);
}

[[nodiscard]] std::ofstream openOrDie(const std::string& path)
{
    std::ofstream out{path};
    if (!out)
    {
        std::fprintf(stderr, "cannot write %s\n", path.c_str());
        std::exit(1);
    }
    return out;
}
}

int main(const int argc, char* argv[])
{
    const std::string responsePath{argc > 1 ? argv[1] : "tc_response.txt"};
    const std::string tuningPath{argc > 2 ? argv[2] : "tc_tuning.txt"};
    const std::string decayPath{argc > 3 ? argv[3] : "tc_decay.txt"};
    const std::string gainPath{argc > 4 ? argv[4] : "tc_gain.txt"};
    Summary summary{};
    {
        auto out{openOrDie(responsePath)};
        writeResponse(out, summary);
    }
    {
        auto out{openOrDie(tuningPath)};
        writeTuning(out, summary);
    }
    {
        auto out{openOrDie(decayPath)};
        writeDecay(out, summary);
    }
    {
        auto out{openOrDie(gainPath)};
        writeGain(out, summary);
    }
    std::printf("tuning, C1 to C8: largest error %.4f cent positive, %.4f cent negative\n", summary.worstCents,
                summary.worstCentsNegative);
    std::printf("CombResonator tuning (T60 about 0.5 s): A4 %+.2f cent, C6 %+.2f cent, C8 %+.2f cent\n",
                summary.resonatorCentsA4, summary.resonatorCentsC6, summary.resonatorCentsC8);
    std::printf("T60, C1 to C8, both modes, set 0.5 s and 2 s (or the longest): largest error %.2f %%\n",
                100.0 * summary.worstT60Error);
    std::printf("CombResonator setByDecay(A4, 0.5 s): measured T60 %.2f times the set value\n",
                summary.resonatorT60Ratio);
    std::printf("longest T60 at C8: %.2f s positive, %.2f s negative\n", summary.longestC8, summary.longestC8Negative);
    std::printf("damping pole: capped up to %.1f Hz (semitone grid), %.3f at A4\n", summary.highestCappedPole,
                summary.poleA4);
    std::printf("g 0.98 at 220 Hz: peak %+.2f dB, white noise %+.2f dB\n", summary.peakAt098, summary.noiseAt098);
    std::printf("negative mode at 220 Hz, T60 0.3 s: 2f lies %.1f dB below f\n", summary.oddDip);
    return 0;
}
