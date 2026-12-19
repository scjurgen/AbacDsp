// Spectral/PhaseVocoderPitcher.h against Spectral/PhaseVocoderPitchShifter.h: quality against the shift, level and
// steps while the shift sweeps, and the cost per call at block 16.
//
// Usage: PitchShifterCompare [sweep data dir]

#include <array>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>

#include "LibraryPitcher.h"
#include "NewPitcher.h"
#include "PitchShifterMeasure.h"

using namespace PitchShifterMeasure;

namespace
{

constexpr std::size_t blockSize = 16;

struct Variant
{
    const char* name;
    std::size_t fftSize; // 0: the old class
    std::size_t hop;
};

constexpr auto variants = std::to_array<Variant>({{"old 4096", 0, 512},
                                                  {"new 1280/128", 1280, 128},
                                                  {"new 2048/128", 2048, 128},
                                                  {"new 4096/128", 4096, 128},
                                                  {"new 4096/512", 4096, 512}});

class Pitcher
{
  public:
    Pitcher(const Variant& variant, const std::size_t hopPhase = 0)
    {
        if (variant.fftSize == 0)
        {
            old_ = std::make_unique<LibraryPitcher>(static_cast<float>(sampleRate));
        }
        else
        {
            new_ = std::make_unique<NewPitcher>(variant.fftSize, variant.hop, hopPhase);
        }
    }

    void setSemitones(const float semitones) noexcept
    {
        if (old_)
        {
            old_->setPitchRatio(std::exp2(semitones / 12.0F));
        }
        else
        {
            new_->setSemitones(semitones);
        }
    }

    void process(const float* in, float* out) noexcept
    {
        if (old_)
        {
            old_->processBlock(in, out, blockSize);
        }
        else
        {
            new_->processBlock(in, out, blockSize);
        }
    }

  private:
    std::unique_ptr<LibraryPitcher> old_;
    std::unique_ptr<NewPitcher> new_;
};

template <typename Semitones>
std::vector<float> render(const Variant& variant, const std::vector<float>& in, Semitones&& semitones)
{
    Pitcher pitcher(variant);
    std::vector<float> out(in.size(), 0.0F);
    for (std::size_t pos = 0; pos + blockSize <= in.size(); pos += blockSize)
    {
        pitcher.setSemitones(semitones(static_cast<double>(pos) / sampleRate));
        pitcher.process(in.data() + pos, out.data() + pos);
    }
    return out;
}

void quality(const Wave wave, const double f0)
{
    const auto in = makeSignal(wave, f0);
    const double inRms = inputRms(in);
    std::printf("\n%s %.0f Hz: harmonic SNR dB / level dB%s\n", name(wave), f0,
                wave == Wave::Sine ? " / pitch error cent" : "");
    std::printf("%5s", "st");
    for (const auto& v : variants)
    {
        std::printf(" | %-20s", v.name);
    }
    std::printf("\n");
    for (const int s : {-12, -7, -5, -2, 0, 2, 5, 7, 12})
    {
        std::printf("%+5d", s);
        for (const auto& v : variants)
        {
            const auto out = render(v, in, [s](double) { return static_cast<float>(s); });
            const double wanted = f0 * std::exp2(s / 12.0);
            const auto m = measure(out, wanted, inRms);
            if (wave == Wave::Sine)
            {
                std::printf(" | %5.1f %+5.1f %+7.2f", m.snrDb, m.levelDb, fittedCents(out, wanted));
            }
            else
            {
                std::printf(" | %5.1f %+5.1f       ", m.snrDb, m.levelDb);
            }
        }
        std::printf("\n");
    }
}

/// Strongest component away from the shifted sine, relative to it: what the resampling leaves behind.
void spurious()
{
    std::printf("\nsine shifted +7: strongest other component dB\n%8s", "input Hz");
    for (const auto& v : variants)
    {
        std::printf(" | %-14s", v.name);
    }
    std::printf("\n");
    for (const double hz : {500.0, 1000.0, 2000.0, 4000.0, 6000.0, 8000.0})
    {
        const auto in = makeSignal(Wave::Sine, hz);
        std::printf("%8.0f", hz);
        for (const auto& v : variants)
        {
            const auto spectrum = powerSpectrum(render(v, in, [](double) { return 7.0F; }));
            const auto wanted = static_cast<std::size_t>(std::lround(hz * std::exp2(7.0 / 12.0) / spectrum.binHz));
            double peak = 0.0;
            double other = 0.0;
            for (std::size_t k = 1; k < spectrum.power.size(); ++k)
            {
                double& target = k + 20 > wanted && k < wanted + 20 ? peak : other;
                target = std::max(target, spectrum.power[k]);
            }
            std::printf(" | %14.1f", 10.0 * std::log10(other / peak + 1e-30));
        }
        std::printf("\n");
    }
}

void sweep(const double hz, const double rate)
{
    constexpr std::size_t chunk = 512;
    const auto in = makeSignal(Wave::Sine, hz, 8000.0, 48000 * 6);
    std::printf("\nsine %.0f Hz, shift swept +-12 at %.2f Hz: level range dB, largest step\n", hz, rate);
    for (const auto& v : variants)
    {
        const auto out =
            render(v, in, [rate](const double t) { return static_cast<float>(12.0 * std::sin(twoPi * rate * t)); });
        double low = 100.0;
        double high = -100.0;
        double step = 0.0;
        for (std::size_t pos = warmUpSamples; pos + chunk < out.size() - blockSize; pos += chunk)
        {
            const double db = 20.0 * std::log10(rms(out, pos, chunk) / inputRms(in) + 1e-30);
            low = std::min(low, db);
            high = std::max(high, db);
            for (std::size_t n = pos; n < pos + chunk; ++n)
            {
                step = std::max(step, std::fabs(static_cast<double>(out[n + 1] - out[n])));
            }
        }
        std::printf("  %-14s %+6.2f to %+5.2f   step %.2f\n", v.name, low, high,
                    step / (0.5 * twoPi * 2.0 * hz / sampleRate));
    }
}

/// Mean and worst call. The worst is taken per position in a 32 block cycle (every hop here divides it), as the
/// median over all cycles, so that interruptions by the system do not count.
void cost(const Variant& v, const std::size_t instances, const bool spread)
{
    constexpr std::size_t cycle = 32;
    constexpr std::size_t cycles = 3000;
    std::vector<std::unique_ptr<Pitcher>> pitchers;
    for (std::size_t i = 0; i < instances; ++i)
    {
        const std::size_t phase = spread ? i * v.hop / instances : 0;
        pitchers.push_back(std::make_unique<Pitcher>(v, phase));
        pitchers.back()->setSemitones(7.0F);
    }
    const auto in = makeSignal(Wave::Saw, 110.0, 8000.0, cycle * cycles * blockSize);
    std::array<float, blockSize> out{};
    std::array<std::vector<double>, cycle> times;
    double sum = 0.0;
    for (std::size_t b = 0; b < cycle * cycles; ++b)
    {
        const auto begin = std::chrono::steady_clock::now();
        for (auto& pitcher : pitchers)
        {
            pitcher->process(in.data() + b * blockSize, out.data());
        }
        const auto end = std::chrono::steady_clock::now();
        const double us = std::chrono::duration<double, std::micro>(end - begin).count();
        times[b % cycle].push_back(us);
        sum += us;
    }
    double worst = 0.0;
    for (auto& t : times)
    {
        std::ranges::sort(t);
        worst = std::max(worst, t[t.size() / 2]);
    }
    const double budget = 1e6 * blockSize / sampleRate;
    const double mean = sum / static_cast<double>(cycle * cycles);
    std::printf("  %-14s %zu %-7s mean %7.2f us (%4.1f %%)   worst call %7.2f us (%5.1f %%)\n", v.name, instances,
                spread ? "spread" : "aligned", mean, 100.0 * mean / budget, worst, 100.0 * worst / budget);
}

/// Raw float output of a logarithmic sine sweep shifted up a fifth, for a spectrogram.
void writeSweeps(const std::filesystem::path& dir)
{
    constexpr double seconds = 8.0;
    constexpr double from = 50.0;
    constexpr double to = 12000.0;
    std::vector<float> in(static_cast<std::size_t>(seconds * sampleRate));
    const double k = std::log(to / from) / seconds;
    for (std::size_t n = 0; n < in.size(); ++n)
    {
        const double t = static_cast<double>(n) / sampleRate;
        in[n] = static_cast<float>(0.5 * std::sin(twoPi * from * (std::exp(k * t) - 1.0) / k));
    }
    for (std::size_t i = 0; i < variants.size(); ++i)
    {
        const auto out = render(variants[i], in, [](double) { return 7.0F; });
        std::ofstream file(dir / ("sweep" + std::to_string(i) + ".f32"), std::ios::binary);
        file.write(reinterpret_cast<const char*>(out.data()), static_cast<std::streamsize>(out.size() * sizeof(float)));
    }
}

} // namespace

int main(const int argc, char** argv)
{
    quality(Wave::Sine, 110.0);
    quality(Wave::Saw, 110.0);
    quality(Wave::Saw, 220.0);
    spurious();
    for (const double rate : {0.25, 2.0})
    {
        sweep(220.0, rate);
        sweep(2000.0, rate);
    }
    std::printf("\ncost at block %zu, 7 semitones up, saw 110 Hz\n", blockSize);
    for (const auto& v : variants)
    {
        cost(v, 1, false);
        cost(v, 4, false);
        if (v.fftSize != 0)
        {
            cost(v, 4, true);
        }
    }
    if (argc > 1)
    {
        writeSweeps(argv[1]);
    }
    return 0;
}
