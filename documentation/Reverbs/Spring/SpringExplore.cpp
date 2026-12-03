// Which reverb structure gives the sound of a spring? Six structures on one impulse and on one plucked note:
// Eigenghost's kind of tank (Schroeder diffuser into a 16-line Walsh-Hadamard FdnTankSpiced), a spectral delay
// filter in front of that tank, a spectral delay filter inside every line of it, and low-order loops with one
// filter per spring (one spring; two springs on a near-identity rotation; four springs on a full Hadamard).
// Spring values: one spring of a Leem Pro KA-1210, manual calibration in Gamper, Parker, Valimaki, DAFx-11,
// table 1 (Td 56 ms, fC 4300 Hz, 100 sections, a 0.62, loop gain -0.8). Writes text data for PyConPlot.py and
// spectrogram grids into the directory given as argument, the summary to stdout.

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <complex>
#include <format>
#include <fstream>
#include <iostream>
#include <memory>
#include <numbers>
#include <random>
#include <string>
#include <valarray>
#include <vector>

#include "BlockProcessors/BlockProcessorBase.h"
#include "Diffuser/SchroederDiffuser.h"
#include "Filters/Biquad.h"
#include "Filters/SpectralDelayFilter.h"
#include "Reverbs/FdnTankSpiced.h"
#include "Reverbs/SpringReverb.h"

using namespace AbacDsp;

namespace
{
constexpr float kFs{48000.f};
constexpr size_t kBlock{16};
constexpr size_t kLength{72000}; // 1.5 s
constexpr float kTd{0.056f};
constexpr float kTransition{4300.f};
constexpr size_t kSections{100};
constexpr float kCoefficient{0.62f};
constexpr float kLoopGain{-0.8f};
// T60 of the spring's loop: -20 log10(0.8) dB per 56 ms
const float kT60Seconds{60.f / (-20.f * std::log10(std::abs(kLoopGain))) * kTd};

using Signal = std::vector<float>;

SpectralDelayFilter springChain(const float transition)
{
    SpectralDelayFilter chain{kSections, 16.f};
    chain.setSections(kSections);
    chain.setCoefficient(kCoefficient);
    chain.setStretch(SpectralDelayFilter::stretchForTransition(transition, kFs));
    return chain;
}

/// The model's output lowpass at fC, 4th-order Butterworth, applied to every structure alike.
Signal lowpass(const Signal& x)
{
    std::array<Biquad<BiquadFilterType::LowPass>, 2> lp{};
    for (size_t i = 0; i < lp.size(); ++i)
    {
        lp[i].computeCoefficients(kFs, kTransition, i == 0 ? 0.5412f : 1.3066f, 0.f);
    }
    Signal y(x.size());
    for (size_t n = 0; n < x.size(); ++n)
    {
        y[n] = lp[1].singleStepLowPass(lp[0].singleStepLowPass(x[n]));
    }
    return y;
}

using Tank = FdnTankSpiced<8192, 16, kBlock>;

std::unique_ptr<Tank> eigenghostTank()
{
    // Eigenghost's defaults: shortest line 12 m, spread 3, bulge 0.6; the decay matched to the spring's
    auto tank = std::make_unique<Tank>(kFs);
    tank->setMinSize(12.f);
    tank->setMaxSize(36.f);
    tank->setSpreadBulge(0.6f);
    tank->setDecay(kT60Seconds * 1000.f);
    return tank;
}

Signal runTank(Tank& tank, const Signal& in)
{
    Signal out(in.size(), 0.f);
    for (size_t n = 0; n + kBlock <= in.size(); n += kBlock)
    {
        tank.processBlock(in.data() + n, out.data() + n);
    }
    return out;
}

Signal eigenghost(const Signal& in)
{
    // 6 stages from 1.3 m (187 samples) to three times that, bulge 0.4, gain 0.45 (diffusion 60 % of 0.75)
    SchroederDiffuser<2400, 6, kBlock> diffuser{kFs};
    diffuser.setBottomSize(187);
    diffuser.setTopSize(562);
    diffuser.setBulge(6, 0.4f);
    diffuser.setFeedback(0.45f);
    Signal diffused(in.size(), 0.f);
    for (size_t n = 0; n + kBlock <= in.size(); n += kBlock)
    {
        diffuser.processBlock(in.data() + n, diffused.data() + n);
    }
    auto tank = eigenghostTank();
    return runTank(*tank, diffused);
}

Signal chainBeforeTank(const Signal& in)
{
    auto chain = springChain(kTransition);
    Signal dispersed(in.size());
    for (size_t n = 0; n < in.size(); ++n)
    {
        dispersed[n] = chain.step(in[n]);
    }
    auto tank = eigenghostTank();
    return runTank(*tank, dispersed);
}

class ChainInLine final : public BlockProcessorBase<kBlock>
{
  public:
    ChainInLine()
        : m_chain{springChain(kTransition)}
    {
    }

    void process(std::array<float, kBlock>& block) noexcept override
    {
        for (float& v : block)
        {
            v = m_chain.step(v);
        }
    }

  private:
    SpectralDelayFilter m_chain;
};

Signal chainInEveryLine(const Signal& in)
{
    auto tank = eigenghostTank();
    for (size_t line = 0; line < 16; ++line)
    {
        tank->setDelayCallback(line, std::make_shared<ChainInLine>());
    }
    return runTank(*tank, in);
}

/// Low-order loops, one per spring: in + g (R d) -> spectral delay filter -> delay line d; out = mean of the filters.
template <size_t N>
Signal springLoops(const Signal& in, const std::array<std::array<float, N>, N>& mixing,
                   const std::array<float, N>& tdScale, const std::array<float, N>& fcScale)
{
    std::vector<SpectralDelayFilter> chains;
    std::array<std::vector<float>, N> lines;
    std::array<size_t, N> pos{};
    for (size_t i = 0; i < N; ++i)
    {
        chains.push_back(springChain(kTransition * fcScale[i]));
        const double dc = chains[i].groupDelay(0.0);
        lines[i].assign(static_cast<size_t>(std::lround(kTd * tdScale[i] * kFs - dc)), 0.f);
    }
    Signal out(in.size());
    for (size_t n = 0; n < in.size(); ++n)
    {
        std::array<float, N> delayed{};
        for (size_t i = 0; i < N; ++i)
        {
            delayed[i] = lines[i][pos[i]];
        }
        float sum{0.f};
        for (size_t i = 0; i < N; ++i)
        {
            float feedback{0.f};
            for (size_t j = 0; j < N; ++j)
            {
                feedback += mixing[i][j] * delayed[j];
            }
            const float y = chains[i].step(in[n] + kLoopGain * feedback);
            lines[i][pos[i]] = y;
            pos[i] = pos[i] + 1 == lines[i].size() ? 0 : pos[i] + 1;
            sum += y;
        }
        out[n] = sum / static_cast<float>(N);
    }
    return out;
}

Signal oneSpring(const Signal& in)
{
    return springLoops<1>(in, {{{1.f}}}, {1.f}, {1.f});
}

Signal twoSprings(const Signal& in)
{
    // a rotation by 0.1 rad: each spring hands 10 % of its amplitude to the other per pass
    const float c = std::cos(0.1f);
    const float s = std::sin(0.1f);
    return springLoops<2>(in, {{{c, s}, {-s, c}}}, {1.f, 1.07f}, {1.f, 0.95f});
}

Signal fourSpringsHadamard(const Signal& in)
{
    const float h = 0.5f;
    return springLoops<4>(in, {{{h, h, h, h}, {h, -h, h, -h}, {h, h, -h, -h}, {h, -h, -h, h}}},
                          {1.f, 1.07f, 0.94f, 1.13f}, {1.f, 0.95f, 1.04f, 0.91f});
}

Signal impulse()
{
    Signal x(kLength, 0.f);
    x[0] = 1.f;
    return x;
}

/// A plucked A2 (110 Hz): twelve harmonics falling as 1/k, decaying with 0.3 s, 0.4 s long with a 10 ms
/// raised-cosine fade-out, then silence.
Signal pluck()
{
    Signal x(kLength, 0.f);
    for (size_t n = 0; n < 19200; ++n)
    {
        const double t = static_cast<double>(n) / static_cast<double>(kFs);
        double v{0.0};
        for (int k = 1; k <= 12; ++k)
        {
            v += std::sin(2.0 * std::numbers::pi * 110.0 * k * t) / k * std::exp(-t * (1.0 + 0.5 * k) / 0.3);
        }
        const double fade =
            n < 18720 ? 1.0 : 0.5 + 0.5 * std::cos(std::numbers::pi * static_cast<double>(n - 18720) / 480.0);
        x[n] = static_cast<float>(0.3 * v * fade);
    }
    return x;
}

/// Normalised echo density (Abel and Huang): share of samples beyond one standard deviation in a 20 ms window,
/// divided by erfc(1 / sqrt 2); 1 for Gaussian noise, small for sparse echoes.
double echoDensity(const Signal& x, const size_t centre)
{
    constexpr size_t half{480};
    const size_t lo = centre > half ? centre - half : 0;
    const size_t hi = std::min(centre + half, x.size());
    double power{0.0};
    for (size_t n = lo; n < hi; ++n)
    {
        power += static_cast<double>(x[n]) * x[n];
    }
    const double sigma = std::sqrt(power / static_cast<double>(hi - lo));
    size_t beyond{0};
    for (size_t n = lo; n < hi; ++n)
    {
        beyond += std::abs(static_cast<double>(x[n])) > sigma ? 1 : 0;
    }
    return static_cast<double>(beyond) / static_cast<double>(hi - lo) / std::erfc(1.0 / std::numbers::sqrt2);
}

/// In-place radix-2 FFT (Cooley-Tukey, power-of-two length).
void fft(std::valarray<std::complex<double>>& x)
{
    const size_t n = x.size();
    for (size_t i = 1, j = 0; i < n; ++i)
    {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1)
        {
            j ^= bit;
        }
        j ^= bit;
        if (i < j)
        {
            std::swap(x[i], x[j]);
        }
    }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const std::complex<double> step = std::polar(1.0, -2.0 * std::numbers::pi / static_cast<double>(len));
        for (size_t i = 0; i < n; i += len)
        {
            std::complex<double> w{1.0};
            for (size_t k = 0; k < len / 2; ++k)
            {
                const auto a = x[i + k];
                const auto b = x[i + k + len / 2] * w;
                x[i + k] = a + b;
                x[i + k + len / 2] = a - b;
                w *= step;
            }
        }
    }
}

constexpr size_t kFft{1024};
constexpr size_t kHop{128};

/// STFT magnitudes in dB (Hann, 1024, hop 128) relative to the largest, rows = frames.
std::vector<std::vector<double>> spectrogram(const Signal& x)
{
    std::vector<std::vector<double>> grid;
    double top{1e-30};
    for (size_t start = 0; start + kFft <= x.size(); start += kHop)
    {
        std::valarray<std::complex<double>> frame(kFft);
        for (size_t i = 0; i < kFft; ++i)
        {
            const double w = 0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * static_cast<double>(i) / kFft);
            frame[i] = w * static_cast<double>(x[start + i]);
        }
        fft(frame);
        std::vector<double> row(kFft / 2 + 1);
        for (size_t k = 0; k < row.size(); ++k)
        {
            row[k] = std::abs(frame[k]);
            top = std::max(top, row[k]);
        }
        grid.push_back(std::move(row));
    }
    for (auto& row : grid)
    {
        for (double& v : row)
        {
            v = 20.0 * std::log10(std::max(v / top, 1e-9));
        }
    }
    return grid;
}

void writeSpectrogram(const std::string& path, const Signal& x)
{
    const auto grid = spectrogram(x);
    std::ofstream out(path);
    out << grid.size() << " " << kFft / 2 + 1 << " " << kFs << " " << kFft << " " << kHop << "\n";
    for (const auto& row : grid)
    {
        for (size_t k = 0; k < row.size(); ++k)
        {
            out << std::format("{:.1f}", row[k]) << (k + 1 < row.size() ? " " : "\n");
        }
    }
}

/// Frame centre time (s) of the largest STFT magnitude at hz within [from, to) seconds.
double ridgeTime(const std::vector<std::vector<double>>& grid, const double hz, const double from, const double to)
{
    const auto bin = static_cast<size_t>(std::lround(hz * kFft / kFs));
    double best{-1e9};
    double when{0.0};
    for (size_t r = 0; r < grid.size(); ++r)
    {
        const double t = (static_cast<double>(r * kHop) + 0.5 * kFft) / kFs;
        if (t >= from && t < to && grid[r][bin] > best)
        {
            best = grid[r][bin];
            when = t;
        }
    }
    return when;
}

constexpr size_t kEnvFft{512};
constexpr size_t kEnvHop{32};
constexpr double kEnvRate{kFs / kEnvHop};

/// Energy from 500 to 1500 Hz per frame (Hann 512, hop 32) in dB. There one pass delays by 2.8 to 3.7 ms, nearly
/// flat, so a spring's echo stays a compact pulse while its waveform disperses further with every pass.
std::vector<double> bandEnvelopeDb(const Signal& x)
{
    const auto lo = static_cast<size_t>(500.0 * kEnvFft / kFs);
    const auto hi = static_cast<size_t>(1500.0 * kEnvFft / kFs);
    std::vector<double> env;
    for (size_t start = 0; start + kEnvFft <= x.size(); start += kEnvHop)
    {
        std::valarray<std::complex<double>> frame(kEnvFft);
        for (size_t i = 0; i < kEnvFft; ++i)
        {
            const double w = 0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * static_cast<double>(i) / kEnvFft);
            frame[i] = w * static_cast<double>(x[start + i]);
        }
        fft(frame);
        double energy{1e-30};
        for (size_t k = lo; k <= hi; ++k)
        {
            energy += std::norm(frame[k]);
        }
        env.push_back(10.0 * std::log10(energy));
    }
    return env;
}

/// Frames [from, to) of e with their least-squares line (the decay) removed.
std::vector<double> detrended(const std::vector<double>& e, const size_t from, const size_t to)
{
    const auto n = static_cast<double>(to - from);
    double sx{0.0};
    double sy{0.0};
    double sxx{0.0};
    double sxy{0.0};
    for (size_t i = from; i < to; ++i)
    {
        const auto x = static_cast<double>(i - from);
        sx += x;
        sy += e[i];
        sxx += x * x;
        sxy += x * e[i];
    }
    const double slope = (n * sxy - sx * sy) / (n * sxx - sx * sx);
    const double offset = (sy - slope * sx) / n;
    std::vector<double> d(to - from);
    for (size_t i = from; i < to; ++i)
    {
        d[i - from] = e[i] - offset - slope * static_cast<double>(i - from);
    }
    return d;
}

const auto kLagFrom = static_cast<size_t>(0.02 * kEnvRate);
const auto kLagTo = static_cast<size_t>(0.15 * kEnvRate);

/// Pearson correlation of d with itself lag frames later, for lags from 20 to 150 ms.
std::vector<double> envelopeAutocorrelation(const std::vector<double>& d)
{
    std::vector<double> r;
    for (size_t lag = kLagFrom; lag < kLagTo; ++lag)
    {
        const size_t n = d.size() - lag;
        double ma{0.0};
        double mb{0.0};
        for (size_t i = 0; i < n; ++i)
        {
            ma += d[i];
            mb += d[i + lag];
        }
        ma /= static_cast<double>(n);
        mb /= static_cast<double>(n);
        double sab{0.0};
        double saa{1e-30};
        double sbb{1e-30};
        for (size_t i = 0; i < n; ++i)
        {
            sab += (d[i] - ma) * (d[i + lag] - mb);
            saa += (d[i] - ma) * (d[i] - ma);
            sbb += (d[i + lag] - mb) * (d[i + lag] - mb);
        }
        r.push_back(sab / std::sqrt(saa * sbb));
    }
    return r;
}

/// 90th minus 10th percentile of the detrended envelope in dB: deep gaps between echoes give a wide spread.
double decileSpread(std::vector<double> d)
{
    const auto at = [&d](const double q)
    {
        auto it = d.begin() + static_cast<std::ptrdiff_t>(q * static_cast<double>(d.size() - 1));
        std::nth_element(d.begin(), it, d.end());
        return *it;
    };
    return at(0.9) - at(0.1);
}

/// Gaussian noise decaying with the spring's T60, the reference for a response without echo structure.
Signal decayingNoise()
{
    std::mt19937 generator{1};
    std::normal_distribution<float> normal{0.f, 0.05f};
    Signal x(kLength);
    for (size_t n = 0; n < x.size(); ++n)
    {
        x[n] = normal(generator) * std::exp(-6.9078f * static_cast<float>(n) / kFs / kT60Seconds);
    }
    return x;
}

struct Structure
{
    std::string file;
    std::string title;
    Signal (*run)(const Signal&);
};

// Part 2: the SpringReverb class.

SpringReverb::Tank leemTank(const size_t springs)
{
    // spring 1 as in part 1 with its wide-band series; spring 2 7 % longer, fC 5 % lower, as there
    SpringReverb::Tank tank{};
    tank.springCount = springs;
    tank.springs[1] = {kTd * 1.07f, kTransition * 0.95f, kSections, kCoefficient, 200, -0.6f};
    return tank;
}

Signal tankResponse(SpringReverb& reverb, const Signal& in)
{
    reverb.reset();
    Signal out(in.size());
    for (size_t n = 0; n < in.size(); ++n)
    {
        out[n] = reverb.step(in[n]);
    }
    return out;
}

/// T60 at hz from the energy in 50 ms windows over [from, to) s, after three bandpass sections (Q 8) at hz.
double measuredT60(const Signal& h, const float hz, const double from, const double to)
{
    std::array<Biquad<BiquadFilterType::BandPass>, 3> band{};
    for (auto& section : band)
    {
        section.computeCoefficients(kFs, hz, 8.f, 0.f);
    }
    constexpr size_t window{2400};
    std::vector<double> db;
    double energy{0.0};
    for (size_t n = 0; n < h.size(); ++n)
    {
        float v = h[n];
        for (auto& section : band)
        {
            v = section.singleStepBandPass(v);
        }
        energy += static_cast<double>(v) * v;
        if ((n + 1) % window == 0)
        {
            db.push_back(10.0 * std::log10(energy + 1e-300));
            energy = 0.0;
        }
    }
    const auto a = static_cast<size_t>(from * kFs / window);
    const auto b = static_cast<size_t>(to * kFs / window);
    double sx{0.0};
    double sy{0.0};
    double sxx{0.0};
    double sxy{0.0};
    for (size_t i = a; i < b; ++i)
    {
        const auto x = static_cast<double>(i);
        sx += x;
        sy += db[i];
        sxx += x * x;
        sxy += x * db[i];
    }
    const auto n = static_cast<double>(b - a);
    const double dbPerWindow = (n * sxy - sx * sy) / (n * sxx - sx * sx);
    return -60.0 / dbPerWindow * window / kFs;
}

/// T60 at hz in theory: the pass there (delay line plus one cascade) over -log10 of the loop gain, times 3.
double theoryT60(const SpringReverb& reverb, const double hz)
{
    const double w = 2.0 * std::numbers::pi * hz / kFs;
    const double pass = (static_cast<double>(reverb.lowLineSamples(0)) + reverb.lowFilter(0).groupDelay(w)) / kFs;
    return -3.0 * pass / std::log10(reverb.lowLoopGain(0, hz));
}

void writeTank(const std::string& dir)
{
    SpringReverb reverb{kFs, {}};
    const SpringReverb::Decay flat{kT60Seconds, 1.f, 1.3f};
    const SpringReverb::Decay damped{kT60Seconds, 0.5f, 1.3f};
    const Signal pulse = impulse();
    reverb.setTank(leemTank(1));
    reverb.setDecay(flat);
    const Signal one = tankResponse(reverb, pulse);
    writeSpectrogram(dir + "/sp_tank_one.grid", one);
    reverb.setTank(leemTank(2));
    const Signal two = tankResponse(reverb, pulse);
    writeSpectrogram(dir + "/sp_tank_two.grid", two);
    reverb.setDecay(damped);
    writeSpectrogram(dir + "/sp_tank_two_damped.grid", tankResponse(reverb, pulse));
    double energy{0.0};
    for (const float v : two)
    {
        energy += static_cast<double>(v) * v;
    }
    std::cout << std::format("tank, two springs: impulse response energy {:.4f} ({:.1f} dB)\n", energy,
                             10.0 * std::log10(energy));

    // decay against frequency, main series alone
    auto lowOnly = leemTank(1);
    lowOnly.springs[0].highSections = 0;
    reverb.setTank(lowOnly);
    std::ofstream out(dir + "/sp_tank_decay.txt");
    out << "@New plot: title=\"T60 of one spring (main series), loop gain set for 1.73 s\" labelx=\"frequency (Hz)\" "
           "labely=\"s\" miny=0\n";
    const Signal longPulse = []
    {
        Signal x(3 * static_cast<size_t>(kFs), 0.f);
        x[0] = 1.f;
        return x;
    }();
    for (const auto& [decay, name] : {std::pair{flat, "flat loop gain (ratio 1)"}, std::pair{damped, "ratio 0.5"}})
    {
        reverb.setDecay(decay);
        out << "#theory, " << name << "\n";
        for (double hz = 100.0; hz <= 4300.0; hz += 25.0)
        {
            out << hz << " " << theoryT60(reverb, hz) << "\n";
        }
        const Signal h = tankResponse(reverb, longPulse);
        out << "#measured, " << name << "\n";
        std::cout << "decay, " << name << ":";
        for (const float hz : {250.f, 500.f, 1000.f, 2000.f, 3000.f, 3600.f, 4000.f, 4300.f})
        {
            const double measured = measuredT60(h, hz, 0.3, 2.8);
            out << hz << " " << measured << "\n";
            std::cout << std::format(" {:.0f} Hz {:.2f} s (theory {:.2f})", hz, measured,
                                     theoryT60(reverb, static_cast<double>(hz)));
        }
        std::cout << "\n";
    }

    // no subnormals in a long tail
    reverb.setTank(leemTank(2));
    reverb.setDecay(flat);
    size_t subnormals{0};
    float last{0.f};
    for (size_t n = 0; n < 40 * static_cast<size_t>(kFs); ++n)
    {
        last = reverb.step(n == 0 ? 1.f : 0.f);
        subnormals += std::fpclassify(last) == FP_SUBNORMAL ? 1 : 0;
    }
    std::cout << std::format("tail of 40 s, two springs: {} subnormal samples, last |y| {:.1e}\n", subnormals,
                             std::abs(last));

    // cost on this machine, release build
    struct Cost
    {
        const char* name;
        size_t springs;
        size_t high;
    };
    for (const auto& c : {Cost{"one spring, main series only", 1, 0}, Cost{"one spring, both series", 1, 200},
                          Cost{"two springs, main series only", 2, 0}, Cost{"two springs, both series", 2, 200},
                          Cost{"four springs, both series", 4, 200}})
    {
        auto tank = leemTank(c.springs);
        for (size_t i = 0; i < c.springs; ++i)
        {
            tank.springs[i].highSections = c.high;
        }
        reverb.setTank(tank);
        const Signal noise = decayingNoise();
        float sink{0.f};
        const auto start = std::chrono::steady_clock::now();
        for (int pass = 0; pass < 4; ++pass)
        {
            for (const float v : noise)
            {
                sink += reverb.step(v);
            }
        }
        const auto ns = std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - start).count();
        std::cout << std::format("cost, {}: {:.0f} ns per sample (sink {:.1e})\n", c.name,
                                 ns / (4.0 * static_cast<double>(noise.size())), static_cast<double>(sink));
    }
}

void writeGroupDelay(const std::string& dir)
{
    auto chain = springChain(kTransition);
    std::ofstream out(dir + "/sp_group_delay.txt");
    out << "@New plot: title=\"Group delay of one pass: 100 sections, a 0.62, fC 4300 Hz\" labelx=\"frequency (Hz)\" "
           "labely=\"ms\"\n#theory (eq. 4 with the Thiran inner delay)\n";
    for (double f = 20.0; f <= 10000.0; f += 20.0)
    {
        out << f << " " << chain.groupDelay(2.0 * std::numbers::pi * f / kFs) / kFs * 1000.0 << "\n";
    }
}
}

int main(int argc, char** argv)
{
    if (argc < 2)
    {
        std::cerr << "usage: SpringExplore <output directory>\n";
        return 1;
    }
    const std::string dir = argv[1];
    const std::array<Structure, 6> structures{{
        {"sp_ir_eigenghost", "Eigenghost's tank: diffuser, 16 lines, Walsh-Hadamard", eigenghost},
        {"sp_ir_chain_before", "Spectral delay filter in front of the 16-line tank", chainBeforeTank},
        {"sp_ir_chain_in_lines", "Spectral delay filter in every line of the 16-line tank", chainInEveryLine},
        {"sp_ir_one_spring", "One spring: one loop, one spectral delay filter", oneSpring},
        {"sp_ir_two_springs", "Two springs, near-identity rotation (0.1 rad)", twoSprings},
        {"sp_ir_four_hadamard", "Four springs, full Walsh-Hadamard", fourSpringsHadamard},
    }};
    const auto chain = springChain(kTransition);
    std::cout << std::format("spring: stretch {:.4f}, group delay of one pass {:.2f} ms at DC, {:.2f} ms at 500 Hz, "
                             "{:.2f} ms at 3 kHz, {:.2f} ms at fC; T60 of the loop {:.2f} s\n",
                             chain.stretch(), chain.groupDelay(0.0) / kFs * 1000.0,
                             chain.groupDelay(2.0 * std::numbers::pi * 500.0 / kFs) / kFs * 1000.0,
                             chain.groupDelay(2.0 * std::numbers::pi * 3000.0 / kFs) / kFs * 1000.0,
                             chain.groupDelay(2.0 * std::numbers::pi * kTransition / kFs) / kFs * 1000.0, kT60Seconds);
    writeGroupDelay(dir);
    std::ofstream acf(dir + "/sp_autocorrelation.txt");
    acf << "@New plot: title=\"Autocorrelation of the 0.5 to 1.5 kHz envelope (dB, decay removed), 0.1 to 1.2 s\" "
           "labelx=\"lag (ms)\" labely=\"r\" miny=-0.4 maxy=1\n";
    std::ofstream contrast(dir + "/sp_contrast.txt");
    contrast << "@New plot: title=\"Echo contrast: decile spread of the 0.5 to 1.5 kHz envelope in 0.2 s windows\" "
                "labelx=\"window start (s)\" labely=\"dB\" miny=0\n";
    const auto analyse = [&acf, &contrast](const std::string& title, const Signal& ir)
    {
        const auto env = bandEnvelopeDb(ir);
        const auto r = envelopeAutocorrelation(
            detrended(env, static_cast<size_t>(0.1 * kEnvRate), static_cast<size_t>(1.2 * kEnvRate)));
        const auto peak = std::ranges::max_element(r);
        acf << "#" << title << "\n";
        for (size_t i = 0; i < r.size(); ++i)
        {
            acf << (static_cast<double>(kLagFrom + i) / kEnvRate * 1000.0) << " " << r[i] << "\n";
        }
        const auto spread = [&env](const double from)
        {
            const auto a = static_cast<size_t>(from * kEnvRate);
            return decileSpread(detrended(env, a, a + static_cast<size_t>(0.2 * kEnvRate)));
        };
        contrast << "#" << title << "\n";
        for (double from = 0.05; from < 1.26; from += 0.05)
        {
            contrast << from << " " << spread(from) << "\n";
        }
        std::cout << std::format(
            "{}:\n  envelope autocorrelation peak {:.2f} at {:.1f} ms; contrast {:.1f} dB at "
            "0.1 s, {:.1f} at 0.4 s, {:.1f} at 0.7 s, {:.1f} at 1.0 s; echo density {:.2f} at "
            "0.1 s, {:.2f} at 0.5 s, {:.2f} at 1.0 s\n",
            title, *peak, static_cast<double>(kLagFrom + static_cast<size_t>(peak - r.begin())) / kEnvRate * 1000.0,
            spread(0.1), spread(0.4), spread(0.7), spread(1.0), echoDensity(ir, 4800), echoDensity(ir, 24000),
            echoDensity(ir, 48000));
    };
    const Signal pulse = impulse();
    const Signal note = pluck();
    for (const auto& s : structures)
    {
        const Signal ir = lowpass(s.run(pulse));
        writeSpectrogram(dir + "/" + s.file + ".grid", ir);
        analyse(s.title, ir);
        if (s.file == "sp_ir_one_spring")
        {
            // echo n leaves after n passes through the filter and n - 1 through the delay line of Td - D(0):
            // t = (n - 1) (Td - D(0)) + n D(f)
            const auto grid = spectrogram(ir);
            for (const int n : {3, 5})
            {
                std::cout << "  echo " << n << ":";
                for (const double hz : {500.0, 1500.0, 3000.0})
                {
                    const double d = chain.groupDelay(2.0 * std::numbers::pi * hz / kFs) / kFs;
                    const double theory = (n - 1) * (static_cast<double>(kTd) - chain.groupDelay(0.0) / kFs) + n * d;
                    const double measured = ridgeTime(grid, hz, theory - 0.5 * static_cast<double>(kTd),
                                                      theory + 0.5 * static_cast<double>(kTd));
                    std::cout << std::format(" {:.0f} Hz at {:.1f} ms (theory {:.1f})", hz, measured * 1000.0,
                                             theory * 1000.0);
                }
                std::cout << "\n";
            }
        }
        if (s.file == "sp_ir_eigenghost" || s.file == "sp_ir_two_springs")
        {
            writeSpectrogram(dir + "/sp_pluck_" + s.file.substr(6) + ".grid", lowpass(s.run(note)));
        }
    }
    analyse("Reference: decaying Gaussian noise, same T60", lowpass(decayingNoise()));
    writeSpectrogram(dir + "/sp_pluck_dry.grid", lowpass(note));
    writeTank(dir);
    return 0;
}
