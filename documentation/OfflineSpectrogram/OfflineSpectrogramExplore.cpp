// Verification plots for src/includes/Analysis/OfflineStft.h, FrequencyScale.h and WaveformOverview.h: the level of a
// tone between two bins and of a click against its position, both against theory, the three frequency axes, and the
// waveform of a decaying sine against its envelope. PyConPlot.py output; see README.md.

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <numbers>
#include <string>
#include <utility>
#include <vector>

#include "Analysis/FrequencyScale.h"
#include "Analysis/OfflineStft.h"
#include "Analysis/WaveformOverview.h"

namespace
{
constexpr double kSampleRate = 48000.0;
constexpr double kPi = std::numbers::pi;

std::vector<float> sine(const size_t length, const double hz, const double amplitude)
{
    std::vector<float> signal(length);
    for (size_t n = 0; n < length; ++n)
    {
        signal[n] = static_cast<float>(amplitude * std::sin(2.0 * kPi * hz * static_cast<double>(n) / kSampleRate));
    }
    return signal;
}

float loudestOfColumn(AbacDsp::OfflineStft& stft, const size_t column)
{
    std::vector<float> levels(stft.bins());
    stft.computeColumn(column, levels);
    return *std::ranges::max_element(levels);
}

// ---- Level of a tone between two bins ----

/// Scalloping of the Hann window: |W(d)| / |W(0)| = sinc(d) / (1 - d^2), d in bins to the nearest one.
double hannScallopingDb(const double offset)
{
    const double d = std::min(offset, 1.0 - offset);
    if (d <= 0.0)
    {
        return 0.0;
    }
    return 20.0 * std::log10(std::sin(kPi * d) / (kPi * d) / (1.0 - d * d));
}

void writeScalloping(std::ofstream& out)
{
    out << "@New plot: title=\"Loudest bin for a full-scale sine between bin 40 and 41 (dB)\" miny=-1.6 maxy=0.2\n";
    double worst{0.0};
    for (const size_t length : {256u, 4096u, 16384u})
    {
        out << "#measured, window " << length << "\n";
        for (int i = 0; i <= 20; ++i)
        {
            const double offset = i / 20.0;
            const auto signal = sine(4 * length, (40.0 + offset) * kSampleRate / static_cast<double>(length), 1.0);
            AbacDsp::OfflineStft stft{signal, length, 4};
            const double db = loudestOfColumn(stft, 2);
            out << offset << " " << db << "\n";
            worst = std::max(worst, std::abs(db - hannScallopingDb(offset)));
        }
    }
    out << "#theory sinc(d) / (1 - d^2)\n";
    for (int i = 0; i <= 100; ++i)
    {
        out << i / 100.0 << " " << hannScallopingDb(i / 100.0) << "\n";
    }
    std::printf("scalloping: largest deviation from theory: %.3f dB\n", worst);
}

// ---- Level of a click against its position in the frame grid ----

/// A single sample of 1 reads 4 w(n) / N, w at its place n in the frame; the column keeps the largest.
double clickDb(const size_t length, const size_t position)
{
    const size_t hop = length / 4;
    double best{0.0};
    for (size_t frame = position / hop > 3 ? position / hop - 3 : 0; frame <= position / hop + 3; ++frame)
    {
        const double n = static_cast<double>(position) - static_cast<double>(frame * hop) + length / 2.0;
        if (n >= 0.0 && n < static_cast<double>(length))
        {
            best = std::max(best, 0.5 * (1.0 - std::cos(2.0 * kPi * n / static_cast<double>(length - 1))));
        }
    }
    return 20.0 * std::log10(4.0 * best / static_cast<double>(length));
}

void writeClick(std::ofstream& out)
{
    constexpr size_t length{4096};
    constexpr size_t columns{64};
    constexpr size_t columnLength{4 * length};
    out << "@New plot: title=\"Loudest bin of a full-scale click against its position, window 4096 (dB)\" miny=-64 "
           "maxy=-58\n";
    std::vector<std::pair<size_t, double>> measured;
    double worst{0.0};
    for (size_t offset = 0; offset <= length / 2; offset += 64)
    {
        std::vector<float> signal(columns * columnLength, 0.f);
        const size_t position = 20 * columnLength + 5 * length / 4 + offset;
        signal[position] = 1.f;
        AbacDsp::OfflineStft stft{signal, length, columns};
        const double db = loudestOfColumn(stft, 20);
        measured.emplace_back(offset, db);
        worst = std::max(worst, std::abs(db - clickDb(length, position)));
    }
    out << "#measured\n";
    for (const auto& [offset, db] : measured)
    {
        out << offset << " " << db << "\n";
    }
    out << "#theory 4 w(n) / N\n";
    for (const auto& [offset, db] : measured)
    {
        out << offset << " " << clickDb(length, 20 * columnLength + 5 * length / 4 + offset) << "\n";
    }
    std::printf("click: largest deviation from theory: %.3f dB\n", worst);
}

// ---- Frequency axes ----

void writeScales(std::ofstream& out)
{
    out << "@New plot: title=\"Position on the axis, 20 Hz to 24 kHz\" logx=true miny=0 maxy=1\n";
    constexpr std::array<std::pair<AbacDsp::FrequencyScaleType, const char*>, 3> types{
        {{AbacDsp::FrequencyScaleType::Linear, "linear"},
         {AbacDsp::FrequencyScaleType::Logarithmic, "logarithmic"},
         {AbacDsp::FrequencyScaleType::Mel, "mel"}}};
    double worst{0.0};
    for (const auto& [type, name] : types)
    {
        const AbacDsp::FrequencyScale scale{type, 20.f, 24000.f};
        out << "#" << name << "\n";
        for (int i = 0; i <= 200; ++i)
        {
            const double hz = 20.0 * std::pow(1200.0, i / 200.0);
            const float position = scale.positionOf(static_cast<float>(hz));
            out << hz << " " << position << "\n";
            worst = std::max(worst, std::abs(scale.hzAt(position) - hz) / hz);
        }
    }
    std::printf("scales: largest relative round-trip error: %.2e\n", worst);
}

// ---- Waveform overview ----

void writeWaveform(std::ofstream& out)
{
    constexpr size_t samples{96000};
    constexpr size_t columns{200};
    constexpr double decay{0.6};
    std::vector<float> signal = sine(samples, 440.0, 1.0);
    for (size_t n = 0; n < samples; ++n)
    {
        signal[n] *= static_cast<float>(std::exp(-static_cast<double>(n) / kSampleRate / decay));
    }
    const auto overview = AbacDsp::waveformOverview(signal, columns);
    const auto timeOf = [](const size_t column)
    { return static_cast<double>(AbacDsp::columnStart(column, samples, columns)) / kSampleRate; };
    out << "@New plot: title=\"Decaying 440 Hz sine in 200 columns\" miny=-1.05 maxy=1.05\n#max\n";
    double worst{0.0};
    for (size_t column = 0; column < columns; ++column)
    {
        out << timeOf(column) << " " << overview[column].max << "\n";
        worst = std::max(worst, std::abs(overview[column].max - std::exp(-timeOf(column) / decay)));
    }
    out << "#min\n";
    for (size_t column = 0; column < columns; ++column)
    {
        out << timeOf(column) << " " << overview[column].min << "\n";
    }
    for (const double sign : {1.0, -1.0})
    {
        out << (sign > 0 ? "#envelope\n" : "#negative envelope\n");
        for (size_t column = 0; column < columns; ++column)
        {
            out << timeOf(column) << " " << sign * std::exp(-timeOf(column) / decay) << "\n";
        }
    }
    std::printf("waveform: largest distance of a column maximum from the envelope: %.4f\n", worst);
}

// ---- Cost ----

void printCost()
{
    constexpr size_t columns{4096};
    const auto signal = sine(static_cast<size_t>(600 * kSampleRate), 440.0, 0.5);
    for (const size_t length : {256u, 4096u, 16384u})
    {
        const auto start = std::chrono::steady_clock::now();
        AbacDsp::OfflineStft stft{signal, length, columns};
        std::vector<float> levels(stft.bins());
        for (size_t column = 0; column < columns; ++column)
        {
            stft.computeColumn(column, levels);
        }
        const std::chrono::duration<double> seconds = std::chrono::steady_clock::now() - start;
        std::printf("cost: 10 min at 48 kHz, window %zu, %zu columns: %.2f s, result %.0f MiB\n", length, columns,
                    seconds.count(), static_cast<double>(columns * stft.bins() * sizeof(float)) / (1024.0 * 1024.0));
    }
}
} // namespace

int main(const int argc, char** argv)
{
    const std::array<std::string, 4> names{"os_scalloping.txt", "os_click.txt", "os_scales.txt", "os_waveform.txt"};
    std::array<std::ofstream, 4> files;
    for (size_t i = 0; i < files.size(); ++i)
    {
        files[i].open(argc > static_cast<int>(i) + 1 ? argv[i + 1] : names[i]);
    }
    writeScalloping(files[0]);
    writeClick(files[1]);
    writeScales(files[2]);
    writeWaveform(files[3]);
    printCost();
    return 0;
}
