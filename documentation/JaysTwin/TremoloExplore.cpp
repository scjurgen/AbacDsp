// Curve-following lamp and photocell model of the Twin Reverb vibrato, fitted to the traced figure outline.
// Argument: directory with tm_ref_*_db.txt (extract_reference.py). Writes the model's plot data there.
// With a second argument --fit it only refits the baseline and prints the constants kSlowOnly and kBothSpeeds.

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <format>
#include <fstream>
#include <iostream>
#include <numeric>
#include <optional>
#include <random>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "Modulation/OpticalTremolo.h"

namespace
{
using AbacDsp::OpticalTremolo;
using AbacDsp::OpticalTremoloCurves;

constexpr double kFitRate{24000.0};
constexpr double kOutputRate{48000.0};
constexpr double kWarmupSeconds{0.8};
constexpr double kBeforeEdgeSeconds{0.15};
constexpr double kEdgeDb{-6.0206};
constexpr double kErrorFloorDb{-40.0};
constexpr size_t kPlotStride{12};
constexpr size_t kIterations{15000};
constexpr size_t kRestarts{3};
constexpr double kSmoothness{0.01};

constexpr auto& kKnotDb = OpticalTremoloCurves::kKnotDb;
constexpr size_t kKnots{kKnotDb.size()};
constexpr size_t kParameterCount{3 + 2 * kKnots};

using Parameters = OpticalTremoloCurves;

/// Organic variation: amount 0 is the baseline curves exactly and draws nothing, 1 is the full spread.
struct Organic
{
    double amount{0.0};
    unsigned seed{1};
};

struct Series
{
    std::vector<double> t;
    std::vector<double> db;
};

struct Target
{
    std::string name;
    double rateHz;
    Series reference;
};

[[nodiscard]] Series loadSeries(const std::filesystem::path& path)
{
    std::ifstream in{path};
    if (!in)
    {
        throw std::runtime_error{std::format("cannot read {}: run extract_reference.py first", path.string())};
    }
    Series series;
    std::string line;
    while (std::getline(in, line))
    {
        std::istringstream fields{line};
        double t{};
        double value{};
        if (!line.empty() && line.front() != '#' && fields >> t >> value)
        {
            series.t.push_back(t);
            series.db.push_back(value);
        }
    }
    return series;
}

/// Fractional sample index where the signal crosses the level, searched from `from`.
[[nodiscard]] std::optional<double> crossing(const std::vector<double>& signal, const size_t from, const double level,
                                             const bool rising)
{
    for (size_t i = std::max<size_t>(from, 1); i < signal.size(); ++i)
    {
        const double before = signal[i - 1] - level;
        const double after = signal[i] - level;
        if (rising ? (before < 0.0 && after >= 0.0) : (before >= 0.0 && after < 0.0))
        {
            return static_cast<double>(i - 1) + before / (before - after);
        }
    }
    return std::nullopt;
}

struct Aligned
{
    std::vector<double> db;
    double edge;
};

/// The gain of the library model in dB, for a constant input of 1.
[[nodiscard]] std::vector<double> renderDb(const Parameters& parameters, const double rateHz, const double sampleRate,
                                           const size_t numSamples, const Organic& organic)
{
    OpticalTremolo model{static_cast<float>(sampleRate), parameters};
    model.setRate(static_cast<float>(rateHz));
    model.setOrganic(static_cast<float>(organic.amount), organic.seed);
    std::vector<double> db(numSamples);
    std::ranges::generate(db, [&model] { return 20.0 * std::log10(static_cast<double>(model.step(1.f))); });
    return db;
}

/// The gain in dB at the sample rate, and the sample position of the first falling edge through 50 % after warm-up.
[[nodiscard]] std::optional<Aligned> renderAligned(const Parameters& parameters, const double rateHz,
                                                   const double sampleRate, const double afterEdgeSeconds)
{
    const auto numSamples = static_cast<size_t>((kWarmupSeconds + 1.0 / rateHz + afterEdgeSeconds + 0.05) * sampleRate);
    auto db = renderDb(parameters, rateHz, sampleRate, numSamples, {});
    const auto edge = crossing(db, static_cast<size_t>(kWarmupSeconds * sampleRate), kEdgeDb, false);
    if (!edge)
    {
        return std::nullopt;
    }
    return Aligned{std::move(db), *edge};
}

[[nodiscard]] double sampleAt(const std::vector<double>& db, const double position) noexcept
{
    const auto index = std::min(static_cast<size_t>(std::max(position, 0.0)), db.size() - 2);
    const double fraction = position - static_cast<double>(index);
    return db[index] + fraction * (db[index + 1] - db[index]);
}

[[nodiscard]] double rmsErrorDb(const Parameters& parameters, const Target& target, const double sampleRate)
{
    constexpr double kNoEdgePenaltyDb{100.0};
    const auto aligned = renderAligned(parameters, target.rateHz, sampleRate, target.reference.t.back());
    if (!aligned)
    {
        return kNoEdgePenaltyDb;
    }
    double sum = 0.0;
    for (size_t k = 0; k < target.reference.t.size(); ++k)
    {
        const double model = sampleAt(aligned->db, aligned->edge + target.reference.t[k] * sampleRate);
        const double error = std::max(model, kErrorFloorDb) - std::max(target.reference.db[k], kErrorFloorDb);
        sum += error * error;
    }
    return std::sqrt(sum / static_cast<double>(target.reference.t.size()));
}

[[nodiscard]] double meanRmsErrorDb(const Parameters& parameters, const std::span<const Target> targets,
                                    const double sampleRate)
{
    double sum = 0.0;
    for (const Target& target : targets)
    {
        sum += rmsErrorDb(parameters, target, sampleRate);
    }
    return sum / static_cast<double>(targets.size());
}

using Vector = std::array<double, kParameterCount>;

// Printed by `TremoloExplore <directory> --fit`: threshold, edge depth, peak depth, then the log-rates of down and up.
constexpr Vector kBothSpeeds{0.611265945, 16.9323197,   10.0637385,   2.15248036,   1.70063387,
                             1.27968984,  1.03134172,   0.860941326,  0.607126792,  0.263271649,
                             0.193420648, 0.149195829,  -0.406899225, -1.32389684,  -2.213599,
                             -1.57613739, -1.07633677,  -0.769676941, -0.616785285, -0.474885592,
                             -0.1113087,  0.0219729035, -1.39006328,  -2.62361755,  -3.11604809};
constexpr Vector kSlowOnly{0.831390579,  23.3845817,   6.28725608,    0.814239527,  0.848356095,
                           0.927775891,  1.05539693,   1.08830661,    0.8353428,    -0.00816170314,
                           -1.0507367,   -0.685184737, -0.0470130265, 0.248534636,  -2.45080654,
                           -1.74226902,  -1.11906736,  -0.750145701,  -0.608877879, -0.517497048,
                           -0.424415122, -0.62851601,  -1.65174644,   -1.60900425,  -1.72634537};

[[nodiscard]] Parameters toParameters(const Vector& x) noexcept
{
    Parameters parameters{static_cast<float>(x[0]), static_cast<float>(x[1]), static_cast<float>(x[2]), {}, {}};
    for (size_t k = 0; k < kKnots; ++k)
    {
        parameters.downLogRate[k] = static_cast<float>(x[3 + k]);
        parameters.upLogRate[k] = static_cast<float>(x[3 + kKnots + k]);
    }
    return parameters;
}

[[nodiscard]] Vector startVector()
{
    Vector x{0.73, 24.0, 6.0};
    constexpr std::array<double, kKnots> kDown{4.0, 3.0, 2.2, 1.5, 1.0, 0.8, 0.6, 0.5, 0.4, 0.3, 0.2};
    constexpr std::array<double, kKnots> kUp{0.15, 0.2, 0.3, 0.5, 0.7, 0.8, 0.7, 0.6, 0.4, 0.2, 0.1};
    for (size_t k = 0; k < kKnots; ++k)
    {
        x[3 + k] = std::log(kDown[k]);
        x[3 + kKnots + k] = std::log(kUp[k]);
    }
    return x;
}

void clampToBounds(Vector& x) noexcept
{
    x[0] = std::clamp(x[0], 0.3, 0.97);
    x[1] = std::clamp(x[1], 0.0, 40.0);
    x[2] = std::clamp(x[2], 0.0, 20.0);
    for (size_t i = 3; i < kParameterCount; ++i)
    {
        x[i] = std::clamp(x[i], std::log(0.005), std::log(50.0));
    }
}

[[nodiscard]] double baseStep(const size_t index) noexcept
{
    constexpr std::array<double, 3> kScalar{0.02, 1.0, 1.0};
    constexpr double kLogRateStep{0.15};
    return index < kScalar.size() ? kScalar[index] : kLogRateStep;
}

/// Sum of the squared second differences of both log-rate curves: zero for a curve that is straight in log-rate.
[[nodiscard]] double roughness(const Vector& x) noexcept
{
    double sum = 0.0;
    for (const size_t curve : {size_t{3}, 3 + kKnots})
    {
        for (size_t k = 1; k + 1 < kKnots; ++k)
        {
            const double bend = x[curve + k - 1] - 2.0 * x[curve + k] + x[curve + k + 1];
            sum += bend * bend;
        }
    }
    return sum;
}

[[nodiscard]] double objective(const Vector& x, const std::span<const Target> targets)
{
    return meanRmsErrorDb(toParameters(x), targets, kFitRate) + kSmoothness * roughness(x);
}

/// (1+1) evolution strategy with the one-fifth success rule, mutating a random subset of the parameters.
[[nodiscard]] Vector fit(const std::span<const Target> targets, const unsigned seed)
{
    std::mt19937_64 random{seed};
    std::normal_distribution<double> normal;
    std::bernoulli_distribution mutates{0.3};
    Vector best = startVector();
    double bestCost = objective(best, targets);
    double scale = 1.0;
    for (size_t iteration = 0; iteration < kIterations; ++iteration)
    {
        Vector candidate = best;
        for (size_t i = 0; i < kParameterCount; ++i)
        {
            candidate[i] += mutates(random) ? scale * baseStep(i) * normal(random) : 0.0;
        }
        clampToBounds(candidate);
        const double cost = objective(candidate, targets);
        const bool better = cost <= bestCost;
        scale = std::clamp(better ? scale * 1.4 : scale * std::pow(1.4, -0.25), 0.02, 3.0);
        if (better)
        {
            best = candidate;
            bestCost = cost;
        }
    }
    return best;
}

[[nodiscard]] Vector bestOfRestarts(const std::span<const Target> targets)
{
    Vector best{};
    double bestCost = 1e9;
    for (unsigned seed = 1; seed <= kRestarts; ++seed)
    {
        const Vector candidate = fit(targets, seed);
        const double cost = objective(candidate, targets);
        std::cout << std::format("  restart {}: mean rms {:.3f} dB, roughness {:.2f}\n", seed,
                                 meanRmsErrorDb(toParameters(candidate), targets, kFitRate), roughness(candidate));
        if (cost < bestCost)
        {
            best = candidate;
            bestCost = cost;
        }
    }
    return best;
}

struct Metrics
{
    double riseMs;
    double fallMs;
    double aboveHalfSeconds;
    double fallToRiseMs;
    double floor;
};

[[nodiscard]] Metrics measure(const std::vector<double>& db, const size_t edge, const double rateHz,
                              const double sampleRate)
{
    std::vector<double> gain(db.size());
    std::ranges::transform(db, gain.begin(), [](const double v) { return std::pow(10.0, v / 20.0); });
    const auto cycle = static_cast<size_t>(sampleRate / rateHz);
    const auto first = gain.begin() + static_cast<std::ptrdiff_t>(edge);
    const auto last = first + static_cast<std::ptrdiff_t>(cycle);
    const auto lowest = std::min_element(first, last);
    const auto lowestIndex = static_cast<size_t>(lowest - gain.begin());
    const double rise = *crossing(gain, lowestIndex, 0.9, true) - *crossing(gain, lowestIndex, 0.1, true);
    const double fall = *crossing(gain, edge, 0.1, false) - *crossing(gain, edge - cycle / 4, 0.9, false);
    const double fallToRise = *crossing(gain, lowestIndex, 0.5, true) - *crossing(gain, edge - cycle / 4, 0.5, false);
    const auto above = static_cast<double>(std::count_if(first, last, [](const double g) { return g > 0.5; }));
    return {1000.0 * rise / sampleRate, 1000.0 * fall / sampleRate, above / sampleRate,
            1000.0 * fallToRise / sampleRate, *lowest};
}

void writeSeries(std::ofstream& out, const std::string& label, const Aligned& aligned, const double endSeconds,
                 const bool inDb)
{
    out << '#' << label << '\n';
    const auto first = static_cast<size_t>(std::ceil(aligned.edge - kBeforeEdgeSeconds * kOutputRate));
    const auto last = static_cast<size_t>(aligned.edge + endSeconds * kOutputRate);
    for (size_t i = first; i < last; i += kPlotStride)
    {
        const double value =
            inDb ? std::max(aligned.db[i], kErrorFloorDb - 10.0) : std::pow(10.0, aligned.db[i] / 20.0);
        out << std::format("{:.5f} {:.5f}\n", (static_cast<double>(i) - aligned.edge) / kOutputRate, value);
    }
}

void report(const std::string& label, const Parameters& parameters, const std::span<const Target> targets)
{
    std::cout << std::format("{}: lamp threshold {:.3f}, edge depth {:.1f} dB, peak depth {:.1f} dB\n", label,
                             parameters.lampThreshold, parameters.edgeDepthDb, parameters.peakDepthDb);
    std::cout << "   gain dB   down dB/ms   up dB/ms\n";
    for (size_t k = 0; k < kKnots; ++k)
    {
        std::cout << std::format("   {:7.1f}   {:10.3f}   {:8.3f}\n", kKnotDb[k], std::exp(parameters.downLogRate[k]),
                                 std::exp(parameters.upLogRate[k]));
    }
    for (const Target& target : targets)
    {
        std::cout << std::format("   {}: rms error {:.3f} dB at {:.0f} Hz sampling, {:.3f} dB at {:.0f} Hz\n",
                                 target.name, rmsErrorDb(parameters, target, kFitRate), kFitRate,
                                 rmsErrorDb(parameters, target, kOutputRate), kOutputRate);
        const auto aligned = renderAligned(parameters, target.rateHz, kOutputRate, 0.5);
        const auto [riseMs, fallMs, aboveHalfSeconds, fallToRiseMs, floor] =
            measure(aligned->db, static_cast<size_t>(aligned->edge), target.rateHz, kOutputRate);
        std::cout << std::format(
            "   {}: rise 10-90 {:.1f} ms, fall 90-10 {:.1f} ms, above 50% {:.0f}%, fall to rise {:.0f} ms,"
            " floor {:.1f}%\n",
            target.name, riseMs, fallMs, 100.0 * aboveHalfSeconds * target.rateHz, fallToRiseMs, 100.0 * floor);
    }
}

void writeTarget(const std::filesystem::path& outDir, const Target& target, const Parameters& both,
                 const Parameters& slowOnly)
{
    const double endSeconds = target.reference.t.back();
    const auto bothAligned = renderAligned(both, target.rateHz, kOutputRate, endSeconds);
    const auto slowAligned = renderAligned(slowOnly, target.rateHz, kOutputRate, endSeconds);
    for (const bool inDb : {false, true})
    {
        std::ofstream out{outDir / std::format("tm_model_{}_{}.txt", target.name, inDb ? "db" : "lin")};
        writeSeries(out, "model fitted on both speeds", *bothAligned, endSeconds, inDb);
        writeSeries(out, "model fitted on the slow speed only", *slowAligned, endSeconds, inDb);
    }
}

[[nodiscard]] std::vector<double> renderFree(const Parameters& parameters, const double rateHz, const double sampleRate,
                                             const double seconds, const Organic& organic)
{
    return renderDb(parameters, rateHz, sampleRate, static_cast<size_t>(seconds * sampleRate), organic);
}

struct Cycles
{
    std::vector<double> periods;
    std::vector<double> rises;
    std::vector<double> floors;
};

/// Period, 10 to 90 % rise (both in samples) and floor (dB) of every cycle between two falling edges.
[[nodiscard]] Cycles collectCycles(const std::vector<double>& db, const double sampleRate)
{
    constexpr double kTenPercentDb{-20.0};
    constexpr double kNinetyPercentDb{-0.9151};
    Cycles cycles;
    std::optional<double> previous;
    auto from = static_cast<size_t>(kWarmupSeconds * sampleRate);
    while (const auto edge = crossing(db, from, kEdgeDb, false))
    {
        if (previous)
        {
            const auto begin = db.begin() + static_cast<std::ptrdiff_t>(*previous);
            const auto lowest = static_cast<size_t>(
                std::min_element(begin, db.begin() + static_cast<std::ptrdiff_t>(*edge)) - db.begin());
            const auto low = crossing(db, lowest, kTenPercentDb, true);
            const auto high = crossing(db, lowest, kNinetyPercentDb, true);
            cycles.periods.push_back(*edge - *previous);
            cycles.floors.push_back(db[lowest]);
            if (low && high && *high < *edge)
            {
                cycles.rises.push_back(*high - *low);
            }
        }
        previous = edge;
        from = static_cast<size_t>(*edge) + 2;
    }
    return cycles;
}

[[nodiscard]] double mean(const std::vector<double>& values) noexcept
{
    return std::accumulate(values.begin(), values.end(), 0.0) / static_cast<double>(values.size());
}

[[nodiscard]] double standardDeviation(const std::vector<double>& values) noexcept
{
    const double average = mean(values);
    double sum = 0.0;
    for (const double value : values)
    {
        sum += (value - average) * (value - average);
    }
    return std::sqrt(sum / static_cast<double>(values.size()));
}

void printSpread(const Parameters& parameters, const std::span<const Target> targets)
{
    constexpr double kSeconds{60.0};
    for (const Target& target : targets)
    {
        const bool deterministic = renderFree(parameters, target.rateHz, kOutputRate, 2.0, {0.0, 1}) ==
                                   renderFree(parameters, target.rateHz, kOutputRate, 2.0, {0.0, 2});
        std::cout << std::format("{}: amount 0 gives the same curve for two seeds: {}\n", target.name,
                                 deterministic ? "yes" : "NO");
        for (const double amount : {0.0, 0.5, 1.0})
        {
            const auto cycles =
                collectCycles(renderFree(parameters, target.rateHz, kOutputRate, kSeconds, {amount, 1}), kOutputRate);
            std::cout << std::format(
                "   amount {:.1f}: {} cycles, period spread {:.2f} %, rise 10-90 spread {:.1f} % ({} cycles stay below "
                "90 %), floor {:.1f} dB, floor spread {:.2f} dB\n",
                amount, cycles.periods.size(), 100.0 * standardDeviation(cycles.periods) / mean(cycles.periods),
                100.0 * standardDeviation(cycles.rises) / mean(cycles.rises),
                cycles.periods.size() - cycles.rises.size(), mean(cycles.floors), standardDeviation(cycles.floors));
        }
    }
}

void writeOrganic(const std::filesystem::path& outDir, const Target& target, const Parameters& parameters)
{
    constexpr double kShownSeconds{1.6};
    const std::array<std::pair<std::string, Organic>, 4> variants{{{"baseline (amount 0)", {0.0, 1}},
                                                                   {"amount 0.4, seed 1", {0.4, 1}},
                                                                   {"amount 1, seed 1", {1.0, 1}},
                                                                   {"amount 1, seed 2", {1.0, 2}}}};
    std::ofstream out{outDir / std::format("tm_organic_{}.txt", target.name)};
    const auto start = static_cast<size_t>(kWarmupSeconds * kOutputRate);
    for (const auto& [label, organic] : variants)
    {
        const auto db = renderFree(parameters, target.rateHz, kOutputRate, kWarmupSeconds + kShownSeconds, organic);
        out << '#' << label << '\n';
        for (size_t i = start; i < db.size(); i += kPlotStride)
        {
            out << std::format("{:.5f} {:.5f}\n", static_cast<double>(i - start) / kOutputRate,
                               std::max(db[i], kErrorFloorDb - 10.0));
        }
    }
}

void printVector(const std::string_view name, const Vector& x)
{
    std::cout << std::format("constexpr Vector {}{{", name);
    for (size_t i = 0; i < x.size(); ++i)
    {
        std::cout << std::format("{}{:.9g}", i == 0 ? "" : ", ", x[i]);
    }
    std::cout << "};\n";
}

void refit(const std::span<const Target> targets)
{
    std::cout << "fit on the slow speed only (the fast speed is held out)\n";
    const Vector slowOnly = bestOfRestarts(targets.first(1));
    report("slow-only fit", toParameters(slowOnly), targets);
    printVector("kSlowOnly", slowOnly);
    std::cout << "fit on both speeds\n";
    const Vector both = bestOfRestarts(targets);
    report("both-speeds fit", toParameters(both), targets);
    printVector("kBothSpeeds", both);
}
} // namespace

int main(const int argc, const char* const argv[])
{
    const std::filesystem::path outDir{argc > 1 ? argv[1] : "documentation/JaysTwin/generated"};
    try
    {
        const std::array<Target, 2> targets{{{"slow", 3.748, loadSeries(outDir / "tm_ref_slow_db.txt")},
                                             {"fast", 11.68, loadSeries(outDir / "tm_ref_fast_db.txt")}}};
        if (argc > 2 && std::string_view{argv[2]} == "--fit")
        {
            refit(targets);
            return 0;
        }
        const Parameters slowOnly = toParameters(kSlowOnly);
        const Parameters both = toParameters(kBothSpeeds);
        report("baseline (both speeds)", both, targets);
        printSpread(both, targets);
        for (const Target& target : targets)
        {
            writeTarget(outDir, target, both, slowOnly);
            writeOrganic(outDir, target, both);
        }
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}
