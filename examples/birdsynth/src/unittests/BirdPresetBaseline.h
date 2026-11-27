#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <map>
#include <numbers>
#include <optional>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "BirdRenderOutput.h"
#include "BirdTestSink.h"
#include "Filters/Biquad.h"
#include "impl/BirdPlayer.h"

/**
 * Features of a preset render that the C++ baseline compares: peak, octave-band energies of the whole render, and per
 * element (5 ms frames within 30 dB of the loudest, gaps up to 10 ms merged) onset, duration, RMS and the centroid of
 * its octave-band energies. The tolerances only absorb float differences between compilers, so any change of the
 * sound shows up. The snapshot is plain text, one value group per line.
 */
namespace BirdBaseline
{
constexpr float kSampleRate{48000.f};
constexpr size_t kBlockSize{16};
constexpr size_t kFrame{240};
constexpr double kMaxSeconds{25.0};
constexpr double kTrailingSilenceSeconds{3.0};
constexpr float kSilenceDb{-100.f};
constexpr float kElementRangeDb{30.f};
constexpr size_t kMaxGapFrames{2};
constexpr size_t kMinElementFrames{2};
constexpr auto kBandCentersHz = std::to_array<float>({125.f, 250.f, 500.f, 1000.f, 2000.f, 4000.f, 8000.f, 16000.f});
constexpr float kTimeToleranceS{0.001f};
constexpr float kLevelToleranceDb{0.5f};
constexpr float kCentroidTolerance{0.01f};

struct Element
{
    float onsetS{};
    float durationS{};
    float rmsDb{};
    float centroidHz{};
};

struct Features
{
    float peakDb{};
    std::array<float, kBandCentersHz.size()> bandDb{};
    std::vector<Element> elements;
};

using Baseline = std::map<std::string, Features>;
using BandEnergies = std::array<double, kBandCentersHz.size()>;

[[nodiscard]] inline float toDb(const double power)
{
    return static_cast<float>(10.0 * std::log10(power + 1e-20));
}

/// Mono render (the bird before pan) of a script, dry and close, until kTrailingSilenceSeconds of silence follow the
/// first sound or kMaxSeconds pass. Empty when the script does not load.
[[nodiscard]] inline std::vector<float> render(const std::string_view script, const uint64_t seed = 1)
{
    BirdPlayer player{kSampleRate, kBlockSize, seed};
    player.setSeed(seed);
    player.setImportResolver(baseScriptImport);
    if (!player.setScript(script))
    {
        return {};
    }
    player.engine().setEnvironment(BirdEnvironment::None);
    player.engine().setDistance(0.f);
    player.engine().setPan(0.f);
    player.start();
    const auto maxFrames = static_cast<size_t>(kMaxSeconds * kSampleRate) / kFrame;
    const auto silenceFrames = static_cast<size_t>(kTrailingSilenceSeconds * kSampleRate) / kFrame;
    std::vector<float> mono;
    std::array<float, kFrame> left{};
    std::array<float, kFrame> right{};
    size_t silentFrames{0};
    bool sounded{false};
    for (size_t frame = 0; frame < maxFrames && !(sounded && silentFrames >= silenceFrames); ++frame)
    {
        for (size_t offset = 0; offset < kFrame; offset += kBlockSize)
        {
            player.processBlock(std::span{left}.subspan(offset, kBlockSize),
                                std::span{right}.subspan(offset, kBlockSize));
        }
        const auto out = RenderOutput::of(left, right, false);
        double power{0.0};
        for (const float x : out.channels[0])
        {
            power += static_cast<double>(x) * static_cast<double>(x);
        }
        const bool silent{toDb(power / static_cast<double>(kFrame)) < kSilenceDb};
        sounded = sounded || !silent;
        silentFrames = silent ? silentFrames + 1 : 0;
        mono.insert(mono.end(), out.channels[0].begin(), out.channels[0].end());
    }
    return mono;
}

/// Runs of frames above threshold as [first, end) frame indices, short gaps merged, short runs dropped.
[[nodiscard]] inline std::vector<std::pair<size_t, size_t>> segments(const std::vector<float>& levelDb,
                                                                     const float threshold)
{
    std::vector<std::pair<size_t, size_t>> runs;
    for (size_t i = 0; i < levelDb.size();)
    {
        if (levelDb[i] <= threshold)
        {
            ++i;
            continue;
        }
        size_t end{i};
        while (end < levelDb.size() && levelDb[end] > threshold)
        {
            ++end;
        }
        if (!runs.empty() && i - runs.back().second <= kMaxGapFrames)
        {
            runs.back().second = end;
        }
        else
        {
            runs.emplace_back(i, end);
        }
        i = end;
    }
    std::erase_if(runs, [](const auto& run) { return run.second - run.first < kMinElementFrames; });
    return runs;
}

[[nodiscard]] inline Features extract(const std::span<const float> x)
{
    const size_t frames{x.size() / kFrame};
    std::vector<double> total(frames);
    std::vector<BandEnergies> bands(frames);
    std::array<AbacDsp::Biquad<AbacDsp::BiquadFilterType::BandPass>, kBandCentersHz.size()> filters{};
    for (size_t b = 0; b < filters.size(); ++b)
    {
        filters[b].computeCoefficients(kSampleRate, kBandCentersHz[b], std::numbers::sqrt2_v<float>, 0.f);
    }
    Features f{};
    float peak{0.f};
    for (size_t i = 0; i < frames * kFrame; ++i)
    {
        const float s{x[i]};
        peak = std::max(peak, std::abs(s));
        total[i / kFrame] += static_cast<double>(s) * static_cast<double>(s);
        for (size_t b = 0; b < filters.size(); ++b)
        {
            const float y{filters[b].singleStepBandPass(s)};
            bands[i / kFrame][b] += static_cast<double>(y) * static_cast<double>(y);
        }
    }
    f.peakDb = 20.f * std::log10(std::max(peak, 1e-12f));
    const auto samples = static_cast<double>(std::max<size_t>(frames * kFrame, 1));
    for (size_t b = 0; b < kBandCentersHz.size(); ++b)
    {
        double sum{0.0};
        for (const auto& frame : bands)
        {
            sum += frame[b];
        }
        f.bandDb[b] = toDb(sum / samples);
    }
    std::vector<float> levelDb(frames);
    std::ranges::transform(total, levelDb.begin(), [](const double e) { return toDb(e / kFrame); });
    const float loudest{levelDb.empty() ? kSilenceDb : std::ranges::max(levelDb)};
    for (const auto& [first, end] : segments(levelDb, std::max(loudest - kElementRangeDb, kSilenceDb)))
    {
        double energy{0.0};
        BandEnergies bandEnergy{};
        for (size_t i = first; i < end; ++i)
        {
            energy += total[i];
            for (size_t b = 0; b < bandEnergy.size(); ++b)
            {
                bandEnergy[b] += bands[i][b];
            }
        }
        double weighted{0.0};
        double sum{0.0};
        for (size_t b = 0; b < bandEnergy.size(); ++b)
        {
            weighted += static_cast<double>(kBandCentersHz[b]) * bandEnergy[b];
            sum += bandEnergy[b];
        }
        const auto frameSeconds = static_cast<float>(kFrame) / kSampleRate;
        f.elements.push_back({static_cast<float>(first) * frameSeconds, static_cast<float>(end - first) * frameSeconds,
                              toDb(energy / static_cast<double>((end - first) * kFrame)),
                              sum > 0.0 ? static_cast<float>(weighted / sum) : 0.f});
    }
    return f;
}

[[nodiscard]] inline std::string toText(const Baseline& baseline)
{
    std::string text{"# Birdsynth preset baseline (BirdPresetBaseline_tests.cpp); regenerate with "
                     "BIRDSYNTH_UPDATE_BASELINE=1.\n"};
    for (const auto& [name, f] : baseline)
    {
        text += std::format("preset {}\npeak_db {:.4f}\nbands_db", name, f.peakDb);
        for (const float b : f.bandDb)
        {
            text += std::format(" {:.4f}", b);
        }
        text += "\n";
        for (const auto& e : f.elements)
        {
            text += std::format("element {:.4f} {:.4f} {:.4f} {:.2f}\n", e.onsetS, e.durationS, e.rmsDb, e.centroidHz);
        }
    }
    return text;
}

[[nodiscard]] inline std::optional<Baseline> parse(const std::string_view text)
{
    Baseline baseline;
    Features* current{nullptr};
    std::istringstream lines{std::string{text}};
    for (std::string line; std::getline(lines, line);)
    {
        std::istringstream in{line};
        std::string key;
        if (!(in >> key) || key.starts_with('#'))
        {
            continue;
        }
        if (key == "preset")
        {
            std::string name;
            in >> name;
            current = &baseline[name];
            continue;
        }
        if (current == nullptr)
        {
            return std::nullopt;
        }
        if (key == "peak_db")
        {
            in >> current->peakDb;
        }
        else if (key == "bands_db")
        {
            for (float& b : current->bandDb)
            {
                in >> b;
            }
        }
        else if (key == "element")
        {
            Element e{};
            in >> e.onsetS >> e.durationS >> e.rmsDb >> e.centroidHz;
            current->elements.push_back(e);
        }
        else
        {
            return std::nullopt;
        }
        if (in.fail())
        {
            return std::nullopt;
        }
    }
    return baseline;
}

/// Every value outside its tolerance, as readable lines; empty when the render matches the baseline.
[[nodiscard]] inline std::vector<std::string> differences(const Features& actual, const Features& expected)
{
    std::vector<std::string> out;
    const auto check = [&out](const std::string_view what, const float a, const float e, const float tolerance)
    {
        if (std::abs(a - e) > tolerance)
        {
            out.push_back(std::format("{} {:.4f}, baseline {:.4f}", what, a, e));
        }
    };
    check("peak dB", actual.peakDb, expected.peakDb, kLevelToleranceDb);
    for (size_t b = 0; b < kBandCentersHz.size(); ++b)
    {
        check(std::format("band {} Hz dB", kBandCentersHz[b]), actual.bandDb[b], expected.bandDb[b], kLevelToleranceDb);
    }
    if (actual.elements.size() != expected.elements.size())
    {
        out.push_back(std::format("{} elements, baseline {}", actual.elements.size(), expected.elements.size()));
        return out;
    }
    for (size_t i = 0; i < actual.elements.size(); ++i)
    {
        const auto& a = actual.elements[i];
        const auto& e = expected.elements[i];
        check(std::format("element {} onset s", i), a.onsetS, e.onsetS, kTimeToleranceS);
        check(std::format("element {} duration s", i), a.durationS, e.durationS, kTimeToleranceS);
        check(std::format("element {} rms dB", i), a.rmsDb, e.rmsDb, kLevelToleranceDb);
        check(std::format("element {} centroid Hz", i), a.centroidHz, e.centroidHz, kCentroidTolerance * e.centroidHz);
    }
    return out;
}
} // namespace BirdBaseline
