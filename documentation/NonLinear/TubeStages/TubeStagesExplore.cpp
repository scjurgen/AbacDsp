// Verification plots for src/includes/NonLinear/KorenTube.h, TriodeStage.h and PushPullPowerStage.h, with the values
// of the AB763 Twin Reverb: the static curves against a direct solve, the harmonics against the level, a loud burst
// and what it leaves behind (bias shift, crossover gap), THD on a rising and a falling level, the aliasing with and
// without antiderivative antialiasing, and the separable push-pull pair against the coupled one. Plain-text
// PyConPlot.py output and a summary on stdout; see README.md.

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <numbers>
#include <string>
#include <vector>

#include "NonLinear/KorenTube.h"
#include "NonLinear/PushPullPowerStage.h"
#include "NonLinear/TriodeStage.h"

namespace
{
using namespace AbacDsp;

constexpr float kSampleRate{48000.f};
constexpr double kFs{48000.0};
constexpr double kPi{std::numbers::pi};

// V4B: 3.3M (plus V2B's output resistance) into 220k || 470k, 22 nF, 820 ohm shared by two triodes, 25 uF, AC 81k.
[[nodiscard]] TriodeStageCircuit v4b()
{
    return {{Koren::k12AX7, 410.0, 100e3, 820.0, 2, 81e3}, 25e-6, {3.3e6 + 32.2e3, 22e-9, 149.9e3, 0.0, 0.0}, 400.0};
}

// The same triode fed from a plate (38k) through 22 nF into 1M: the usual coupling between two preamp stages.
[[nodiscard]] TriodeStageCircuit plateFed()
{
    auto c = v4b();
    c.input = {38e3, 22e-9, 1e6, 0.0, 0.0};
    return c;
}

[[nodiscard]] PushPullPowerStageCircuit twinPower()
{
    return {{Koren::k12AT7, 450.0, 82e3, 100e3, 470.0, 22e3, 47.0, 129e3},
            {Koren::k6L6GC, 460.0, 458.0, -52.0, 2000.0, 4.0, 2},
            0.1e-6,
            220e3,
            1.5e3,
            820.0,
            47.0,
            40.0,
            500.0};
}

[[nodiscard]] double toDb(const double x)
{
    return 20.0 * std::log10(std::max(x, 1e-12));
}

/// Amplitude at f over [start, start + length), exact when length holds a whole number of periods.
[[nodiscard]] double amplitudeAt(const std::vector<float>& x, const size_t start, const size_t length, const double f)
{
    double s{0.0};
    double c{0.0};
    for (size_t n = 0; n < length; ++n)
    {
        const double phase = 2.0 * kPi * f * static_cast<double>(n) / kFs;
        s += x[start + n] * std::sin(phase);
        c += x[start + n] * std::cos(phase);
    }
    return 2.0 * std::hypot(s, c) / static_cast<double>(length);
}

/// Total harmonic distortion of the window (harmonics 2..20 below Nyquist), as a ratio.
[[nodiscard]] double thd(const std::vector<float>& x, const size_t start, const size_t length, const double f)
{
    const double h1 = amplitudeAt(x, start, length, f);
    double sum{0.0};
    for (int h = 2; h <= 20 && h * f < kFs / 2.0; ++h)
    {
        sum += std::pow(amplitudeAt(x, start, length, h * f), 2.0);
    }
    return std::sqrt(sum) / std::max(h1, 1e-12);
}

/// Alias power relative to the harmonics below Nyquist (exact on whole 2 Hz bins of 0.5 s).
[[nodiscard]] double aliasRatio(const std::vector<float>& x, const size_t start, const size_t length, const double f)
{
    double mean{0.0};
    for (size_t n = 0; n < length; ++n)
    {
        mean += x[start + n];
    }
    mean /= static_cast<double>(length);
    double total{0.0};
    for (size_t n = 0; n < length; ++n)
    {
        total += std::pow(x[start + n] - mean, 2.0);
    }
    total /= static_cast<double>(length);
    double harmonics{0.0};
    for (double h = f; h < kFs / 2.0; h += f)
    {
        harmonics += 0.5 * std::pow(amplitudeAt(x, start, length, h), 2.0);
    }
    return std::sqrt(std::max(total - harmonics, 1e-30) / harmonics);
}

[[nodiscard]] std::vector<float> sine(const size_t length, const double f, const double amplitude)
{
    std::vector<float> x(length);
    for (size_t n = 0; n < length; ++n)
    {
        x[n] = static_cast<float>(amplitude * std::sin(2.0 * kPi * f * static_cast<double>(n) / kFs));
    }
    return x;
}

template <typename Stage>
[[nodiscard]] std::vector<float> run(Stage& stage, const std::vector<float>& in)
{
    std::vector<float> out(in.size());
    stage.processBlock(in, out);
    return out;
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

void writeStatic(std::ofstream& out)
{
    const TriodeStage triode{v4b(), kSampleRate};
    const auto circuit = v4b();
    const auto op = triode.operatingPoint();
    GridCoupling coupling{circuit.input.gridCurrentResistor > 0.0
                              ? circuit.input
                              : GridCouplingCircuit{circuit.input.sourceResistance, circuit.input.capacitor,
                                                    circuit.input.gridLeak, circuit.input.gridStopper,
                                                    circuit.stage.tube.rgi},
                          kFs};
    out << "@New plot: title=\"V4B: plate swing over the source voltage (rest state)\" labelx=\"source (V)\" "
           "labely=\"plate swing (V)\"\n#table\n";
    for (double s = -150.0; s <= 150.0; s += 1.0)
    {
        out << s << " " << triode.staticOutput(s) << "\n";
    }
    double maxError{0.0};
    out << "@New plot: title=\"V4B: table against the direct solve\" labelx=\"source (V)\" labely=\"error (mV)\"\n"
           "#table - direct\n";
    for (double s = -150.0; s <= 150.0; s += 0.0731)
    {
        const double direct =
            Koren::loadLinePlate(circuit.stage, op, coupling.gridCathode(coupling.z(s, op.cathode))) - op.plate;
        const double error = triode.staticOutput(s) - direct;
        maxError = std::max(maxError, std::abs(error));
        out << s << " " << 1e3 * error << "\n";
    }
    std::printf("V4B table: largest error against the direct solve %.3f mV (%.4f %% of the 100 V swing)\n",
                1e3 * maxError, 100.0 * maxError / 100.0);

    const PushPullPowerStage power{twinPower(), kSampleRate};
    out << "@New plot: title=\"Power amp: secondary over the inverter grid\" labelx=\"inverter grid (V)\" "
           "labely=\"secondary (V)\"\n";
    for (const bool feedback : {false, true})
    {
        out << (feedback ? "#feedback (820 / 47 ohm)\n" : "#open loop\n");
        for (double u = -10.0; u <= 10.0; u += 0.05)
        {
            out << u << " " << power.staticOutput(u, feedback) << "\n";
        }
    }
}

void writeHarmonics(std::ofstream& out)
{
    // 375 Hz: 128 samples per period; 100 periods measured after 0.75 s of settling (bias shift included).
    constexpr double f{375.0};
    constexpr size_t settle{36000};
    constexpr size_t length{12800};
    const auto sweep = [&](auto makeStage, const double from, const double to, const char* title, const char* labelx)
    {
        out << "@New plot: title=\"" << title << "\" labelx=\"" << labelx
            << "\" labely=\"level re fundamental (dB)\" logx=true miny=-100 maxy=0\n";
        std::vector<std::vector<double>> rows;
        std::vector<double> levels;
        for (double a = from; a <= to * 1.0001; a *= std::pow(10.0, 1.0 / 20.0))
        {
            auto stage = makeStage();
            const auto y = run(stage, sine(settle + length, f, a));
            const double h1 = amplitudeAt(y, settle, length, f);
            levels.push_back(a);
            rows.push_back({toDb(amplitudeAt(y, settle, length, 2 * f) / h1),
                            toDb(amplitudeAt(y, settle, length, 3 * f) / h1),
                            toDb(amplitudeAt(y, settle, length, 5 * f) / h1), toDb(thd(y, settle, length, f))});
        }
        constexpr std::array names{"H2", "H3", "H5", "THD"};
        for (size_t k = 0; k < names.size(); ++k)
        {
            out << "#" << names[k] << "\n";
            for (size_t i = 0; i < levels.size(); ++i)
            {
                out << levels[i] << " " << rows[i][k] << "\n";
            }
        }
    };
    sweep([] { return TriodeStage{v4b(), kSampleRate}; }, 1.0, 300.0, "V4B, 375 Hz", "source amplitude (V)");
    sweep([] { return PushPullPowerStage{twinPower(), kSampleRate}; }, 0.05, 20.0, "Power amp with feedback, 375 Hz",
          "inverter grid amplitude (V)");

    // Levels for 1 % and 10 % THD, summary only.
    const auto thdAt = [&](auto makeStage, const double a)
    {
        auto stage = makeStage();
        const auto y = run(stage, sine(settle + length, f, a));
        return thd(y, settle, length, f);
    };
    const auto levelFor = [&](auto makeStage, const double target)
    {
        double lo{1e-3};
        double hi{500.0};
        for (int i = 0; i < 40; ++i)
        {
            const double mid = std::sqrt(lo * hi);
            (thdAt(makeStage, mid) < target ? lo : hi) = mid;
        }
        return std::sqrt(lo * hi);
    };
    const auto triode = [] { return TriodeStage{v4b(), kSampleRate}; };
    const auto power = [] { return PushPullPowerStage{twinPower(), kSampleRate}; };
    const double divider = 149.9e3 / (3.3e6 + 32.2e3 + 149.9e3 + 1.0 / (kFs * 22e-9));
    std::printf("V4B 1 %% THD at %.3f V source (%.3f V at the grid), 10 %% at %.3f V (%.3f V)\n",
                levelFor(triode, 0.01), divider * levelFor(triode, 0.01), levelFor(triode, 0.1),
                divider * levelFor(triode, 0.1));
    std::printf("power amp 1 %% THD at %.3f V inverter grid, 10 %% at %.3f V\n", levelFor(power, 0.01),
                levelFor(power, 0.1));
}

void writeBurst(std::ofstream& out)
{
    // 100 ms probe (1 kHz, 0.3 V), 200 ms burst (110 Hz, 8 V), 300 ms probe again.
    constexpr size_t probeBefore{4800};
    constexpr size_t burst{9600};
    constexpr size_t probeAfter{14400};
    std::vector<float> in(probeBefore + burst + probeAfter);
    for (size_t n = 0; n < in.size(); ++n)
    {
        const double t = static_cast<double>(n) / kFs;
        const bool loud = n >= probeBefore && n < probeBefore + burst;
        in[n] =
            static_cast<float>(loud ? 8.0 * std::sin(2.0 * kPi * 110.0 * t) : 0.3 * std::sin(2.0 * kPi * 1000.0 * t));
    }
    PushPullPowerStage power{twinPower(), kSampleRate};
    std::vector<float> y(in.size());
    std::vector<double> capA(in.size());
    std::vector<double> capB(in.size());
    for (size_t n = 0; n < in.size(); ++n)
    {
        y[n] = power.step(in[n]);
        capA[n] = power.capacitorVoltageA();
        capB[n] = power.capacitorVoltageB();
    }
    out << "@New plot: title=\"Power amp: 0.3 V at 1 kHz, 200 ms of 8 V at 110 Hz, 0.3 V again\" labelx=\"time (ms)\" "
           "labely=\"secondary (V)\"\n#output, peak per ms\n";
    for (size_t n = 0; n + 48 <= y.size(); n += 48)
    {
        float peak{0.f};
        for (size_t k = 0; k < 48; ++k)
        {
            peak = std::max(peak, std::abs(y[n + k]));
        }
        out << static_cast<double>(n) / 48.0 << " " << peak << "\n";
    }
    out << "@New plot: title=\"Power grid coupling capacitors (bias shift)\" labelx=\"time (ms)\" "
           "labely=\"voltage beyond rest (V)\"\n";
    for (const auto* cap : {&capA, &capB})
    {
        out << (cap == &capA ? "#side A\n" : "#side B\n");
        for (size_t n = 0; n < cap->size(); n += 48)
        {
            out << static_cast<double>(n) / 48.0 << " " << (*cap)[n] << "\n";
        }
    }
    out << "@New plot: title=\"The 1 kHz probe before the burst and 2 ms after it\" labelx=\"time (ms)\" "
           "labely=\"secondary (V)\"\n#before\n";
    for (size_t n = 0; n < 144; ++n)
    {
        out << static_cast<double>(n) / 48.0 << " " << y[probeBefore - 144 + n] << "\n";
    }
    out << "#after\n";
    const size_t after = probeBefore + burst + 96;
    for (size_t n = 0; n < 144; ++n)
    {
        out << static_cast<double>(n) / 48.0 << " " << y[after + n] << "\n";
    }

    const double before = amplitudeAt(y, probeBefore - 480, 480, 1000.0);
    std::printf("power amp burst: peak capacitor %.1f V (A) %.1f V (B); 1 kHz probe gain before %.2f, 0-10 ms after "
                "%.2f, 50-60 ms after %.2f, 200-210 ms after %.2f\n",
                *std::max_element(capA.begin(), capA.end()), *std::max_element(capB.begin(), capB.end()), before / 0.3,
                amplitudeAt(y, probeBefore + burst, 480, 1000.0) / 0.3,
                amplitudeAt(y, probeBefore + burst + 2400, 480, 1000.0) / 0.3,
                amplitudeAt(y, probeBefore + burst + 9600, 480, 1000.0) / 0.3);

    TriodeStage triode{plateFed(), kSampleRate};
    std::vector<double> cap(in.size());
    std::vector<double> cathode(in.size());
    for (size_t n = 0; n < in.size(); ++n)
    {
        const double t = static_cast<double>(n) / kFs;
        const bool loud = n >= probeBefore && n < probeBefore + burst;
        static_cast<void>(triode.step(static_cast<float>(loud ? 20.0 * std::sin(2.0 * kPi * 110.0 * t)
                                                              : 0.1 * std::sin(2.0 * kPi * 1000.0 * t))));
        cap[n] = triode.capacitorVoltage();
        cathode[n] = triode.cathodeShift();
    }
    out << "@New plot: title=\"Plate-fed triode, 200 ms of 20 V at 110 Hz: coupling capacitor and cathode\" "
           "labelx=\"time (ms)\" labely=\"voltage beyond rest (V)\"\n#coupling capacitor\n";
    for (size_t n = 0; n < cap.size(); n += 48)
    {
        out << static_cast<double>(n) / 48.0 << " " << cap[n] << "\n";
    }
    out << "#cathode x 10\n";
    for (size_t n = 0; n < cathode.size(); n += 48)
    {
        out << static_cast<double>(n) / 48.0 << " " << 10.0 * cathode[n] << "\n";
    }
    std::printf("plate-fed triode burst: peak capacitor %.2f V, peak cathode shift %.3f V\n",
                *std::max_element(cap.begin(), cap.end()), *std::max_element(cathode.begin(), cathode.end()));
}

void writeHysteresis(std::ofstream& out)
{
    // 220 Hz with the level ramped up over 0.5 s and down over 0.5 s (log), about the decay of a picked note;
    // THD per 50 ms window (11 periods).
    constexpr double f{220.0};
    constexpr size_t half{24000};
    constexpr size_t window{2400};
    const auto curve = [&](auto stage, const double from, const double to, const char* title, const char* labelx)
    {
        std::vector<float> in(2 * half);
        std::vector<double> level(2 * half);
        for (size_t n = 0; n < in.size(); ++n)
        {
            const double pos = n < half ? static_cast<double>(n) / half : static_cast<double>(2 * half - n) / half;
            level[n] = from * std::pow(to / from, pos);
            in[n] = static_cast<float>(level[n] * std::sin(2.0 * kPi * f * static_cast<double>(n) / kFs));
        }
        const auto y = run(stage, in);
        out << "@New plot: title=\"" << title << "\" labelx=\"" << labelx << "\" labely=\"THD (%)\" logx=true\n";
        for (const bool rising : {true, false})
        {
            out << (rising ? "#rising\n" : "#falling\n");
            for (size_t start = rising ? 0 : half; start + window <= (rising ? half : 2 * half); start += window)
            {
                out << level[start + window / 2] << " " << 100.0 * thd(y, start, window, f) << "\n";
            }
        }
    };
    curve(PushPullPowerStage{twinPower(), kSampleRate}, 0.3, 12.0, "Power amp, 220 Hz, level up and down in 0.5 s each",
          "inverter grid amplitude (V)");
    curve(TriodeStage{plateFed(), kSampleRate}, 0.5, 40.0, "Plate-fed triode, 220 Hz, level up and down in 0.5 s each",
          "source amplitude (V)");
}

void writeAliasing(std::ofstream& out)
{
    constexpr size_t settle{24000};
    constexpr size_t length{24000};
    const auto sweep = [&](auto makeStage, const double amplitude, const char* title, const char* name)
    {
        out << "@New plot: title=\"" << title
            << "\" labelx=\"frequency (Hz)\" labely=\"alias power re harmonics (dB)\" miny=-120 maxy=0\n";
        for (const bool antialiasing : {false, true})
        {
            out << (antialiasing ? "#ADAA\n" : "#plain\n");
            for (double f = 202.0; f < 12000.0; f *= 1.25)
            {
                const double fEven =
                    2.0 * std::round(f / 2.0) + (std::fmod(kFs, 2.0 * std::round(f / 2.0)) == 0.0 ? 2.0 : 0.0);
                auto stage = makeStage();
                stage.setAntialiasing(antialiasing);
                const auto y = run(stage, sine(settle + length, fEven, amplitude));
                const double ratio = toDb(aliasRatio(y, settle, length, fEven));
                out << fEven << " " << ratio << "\n";
                if (std::abs(fEven - 1002.0) < 300.0 || std::abs(fEven - 5000.0) < 1200.0)
                {
                    std::printf("%s %s at %.0f Hz: alias %.1f dB re harmonics\n", name, antialiasing ? "ADAA" : "plain",
                                fEven, ratio);
                }
            }
        }
    };
    sweep([] { return TriodeStage{v4b(), kSampleRate}; }, 120.0, "V4B, 120 V source (grid 5.2 V, hard clipping)",
          "V4B");
    sweep([] { return PushPullPowerStage{twinPower(), kSampleRate}; }, 4.0,
          "Power amp, 4 V at the inverter grid (full power, clipped)", "power");
}

void writeSeparable(std::ofstream& out)
{
    const auto o = twinPower().output;
    const double k = Koren::secondaryPerAmpere(o);
    out << "@New plot: title=\"Push-pull pair, grids at -52 V +- drive: coupled solve and separable halves\" "
           "labelx=\"drive (V)\" labely=\"secondary (V)\"\n";
    std::vector<double> drive;
    std::vector<double> coupled;
    std::vector<double> separable;
    for (double v = 0.0; v <= 70.0; v += 0.25)
    {
        drive.push_back(v);
        coupled.push_back(k * Koren::pushPullDifference(o, o.bias + v, o.bias - v));
        separable.push_back(k * (Koren::pushPullHalf(o, o.bias + v) - Koren::pushPullHalf(o, o.bias - v)));
    }
    out << "#coupled\n";
    for (size_t i = 0; i < drive.size(); ++i)
    {
        out << drive[i] << " " << coupled[i] << "\n";
    }
    out << "#separable\n";
    for (size_t i = 0; i < drive.size(); ++i)
    {
        out << drive[i] << " " << separable[i] << "\n";
    }
    out << "@New plot: title=\"Separable minus coupled\" labelx=\"drive (V)\" labely=\"difference (% of full scale)\"\n"
           "#separable - coupled\n";
    const double full = std::abs(coupled.back());
    double worst{0.0};
    double worstAt{0.0};
    for (size_t i = 0; i < drive.size(); ++i)
    {
        const double d = 100.0 * (separable[i] - coupled[i]) / full;
        if (std::abs(d) > std::abs(worst))
        {
            worst = d;
            worstAt = drive[i];
        }
        out << drive[i] << " " << d << "\n";
    }
    const double gainCoupled = (k * Koren::pushPullDifference(o, o.bias + 0.01, o.bias - 0.01)) / 0.02;
    const double gainSeparable =
        k * (Koren::pushPullHalf(o, o.bias + 0.01) - Koren::pushPullHalf(o, o.bias - 0.01)) / 0.02;
    std::printf("push-pull pair: separable largest difference %.4f %% of full scale (%.1f V) at %.1f V drive; idle "
                "gain coupled %.4f, separable %.4f (%.4f dB)\n",
                worst, full, worstAt, gainCoupled, gainSeparable, toDb(gainSeparable / gainCoupled));
}

void summary()
{
    const auto t0 = std::chrono::steady_clock::now();
    TriodeStage triode{v4b(), kSampleRate};
    const auto t1 = std::chrono::steady_clock::now();
    PushPullPowerStage power{twinPower(), kSampleRate};
    const auto t2 = std::chrono::steady_clock::now();
    const auto op = triode.operatingPoint();
    const auto pop = power.inverterOperatingPoint();
    const double divider = 149.9e3 / (3.3e6 + 32.2e3 + 149.9e3 + 1.0 / (kFs * 22e-9));
    std::printf("V4B: Ip %.4f mA, Vp %.2f V, Vk %.3f V, gain at the grid %.2f (%.1f dB)\n", 1e3 * op.current, op.plate,
                op.cathode, triode.smallSignalGain() / divider, toDb(std::abs(triode.smallSignalGain() / divider)));
    std::printf("inverter: Ia %.4f mA, Ib %.4f mA, Va %.2f V, Vb %.2f V, Vk %.2f V, Vgk %.3f V, plate output "
                "resistances %.0f / %.0f ohm\n",
                1e3 * pop.currentA, 1e3 * pop.currentB, pop.plateA, pop.plateB, pop.cathode, pop.gridCathode,
                power.inverterOutputResistance()[0], power.inverterOutputResistance()[1]);
    const double open = (power.staticOutput(0.01, false) - power.staticOutput(-0.01, false)) / 0.02;
    const double closed = (power.staticOutput(0.01) - power.staticOutput(-0.01)) / 0.02;
    std::printf("power amp: open loop %.2f (%.2f dB), closed %.3f (%.2f dB), beta %.4f, loop gain %.2f dB, max "
                "secondary %.1f V / %.1f V\n",
                open, toDb(open), closed, toDb(closed), power.feedbackFraction(),
                toDb(1.0 + power.feedbackFraction() * open), power.staticOutput(30.0), power.staticOutput(-30.0));
    std::printf("construction: triode %.1f ms, power amp %.1f ms\n",
                std::chrono::duration<double, std::milli>(t1 - t0).count(),
                std::chrono::duration<double, std::milli>(t2 - t1).count());

    const auto in = sine(480000, 220.0, 3.0);
    std::vector<float> y(in.size());
    auto c0 = std::chrono::steady_clock::now();
    power.processBlock(in, y);
    auto c1 = std::chrono::steady_clock::now();
    const double powerNs = std::chrono::duration<double, std::nano>(c1 - c0).count() / static_cast<double>(in.size());
    const auto inT = sine(480000, 220.0, 60.0);
    c0 = std::chrono::steady_clock::now();
    triode.processBlock(inT, y);
    c1 = std::chrono::steady_clock::now();
    const double triodeNs = std::chrono::duration<double, std::nano>(c1 - c0).count() / static_cast<double>(in.size());
    std::printf("cost on this machine (statistics only): triode %.1f ns/sample, power amp %.1f ns/sample\n", triodeNs,
                powerNs);
}
}

int main(int argc, char** argv)
{
    if (argc != 7)
    {
        std::fprintf(stderr, "usage: %s static harmonics burst hysteresis aliasing separable\n", argv[0]);
        return 1;
    }
    summary();
    auto staticOut = openOrDie(argv[1]);
    writeStatic(staticOut);
    auto harmonics = openOrDie(argv[2]);
    writeHarmonics(harmonics);
    auto burst = openOrDie(argv[3]);
    writeBurst(burst);
    auto hysteresis = openOrDie(argv[4]);
    writeHysteresis(hysteresis);
    auto aliasing = openOrDie(argv[5]);
    writeAliasing(aliasing);
    auto separable = openOrDie(argv[6]);
    writeSeparable(separable);
    return 0;
}
