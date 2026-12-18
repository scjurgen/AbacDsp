// Plot data (PyConPlot text format) and listening files for the phase vocoder pitch shifter.
//
// Usage: PitchShifterExplore <data dir> <audio dir> [guitar.wav ...]

#include <array>
#include <filesystem>
#include <format>
#include <fstream>
#include <iostream>
#include <string>

#include "AudioFile/LoadWav.h"
#include "AudioFile/SaveWav.h"

#include "PitchShifterMeasure.h"

using namespace PitchShifterMeasure;
namespace fs = std::filesystem;

namespace
{

constexpr std::array<khans::Quality, 3> qualities{khans::Quality::Low, khans::Quality::Medium, khans::Quality::High};
constexpr std::size_t block = 128;

using Series = std::vector<std::pair<double, double>>;

void writeSeries(std::ofstream& out, const std::string& label, const Series& series)
{
    out << '#' << label << '\n';
    for (const auto& [x, y] : series)
    {
        out << std::format("{:.6g} {:.6g}\n", x, y);
    }
}

void newPlot(std::ofstream& out, const std::string& attributes)
{
    out << "\n@New plot: " << attributes << '\n';
}

std::vector<float> shifted(const std::vector<float>& in, const khans::Quality quality, const float semitones)
{
    khans::KhansVoice<float> voice(block, quality);
    voice.setGaindB(0.0, 0.0);
    return run<float>(voice, in, semitones, 0.0F);
}

template <typename T>
Series spectrumDb(const std::vector<T>& y, const double maxHz, const double referencePower)
{
    const Spectrum s = powerSpectrum(y);
    Series series;
    for (std::size_t k = 1; static_cast<double>(k) * s.binHz <= maxHz; ++k)
    {
        series.emplace_back(static_cast<double>(k) * s.binHz, 10.0 * std::log10(s.power[k] / referencePower + 1e-12));
    }
    return series;
}

double maxPower(const std::vector<float>& y)
{
    const auto p = powerSpectrum(y).power;
    return *std::ranges::max_element(p);
}

void spectrumSine(const fs::path& file)
{
    std::ofstream out(file);
    const auto in = makeSignal(Wave::Sine, 110.0);
    const double ref = maxPower(in);
    newPlot(out, "title=\"Sine 110 Hz shifted +7 semitones (3 / 2 = 165 Hz), FFT of 16384\" miny=-120 maxy=5");
    writeSeries(out, "input", spectrumDb(in, 800.0, ref));
    for (const auto q : qualities)
    {
        writeSeries(out, name(q), spectrumDb(shifted(in, q, 7.0F), 800.0, ref));
    }
}

void spectrumSaw(const fs::path& file, const double f0, const float semitones, const double maxHz)
{
    std::ofstream out(file);
    const auto in = makeSignal(Wave::Saw, f0);
    const double shiftedF0 = f0 * std::exp2(static_cast<double>(semitones) / 12.0);
    const auto ideal = makeSignal(Wave::Saw, shiftedF0, 8000.0);
    const double ref = maxPower(ideal);
    for (const auto q : qualities)
    {
        newPlot(out, std::format("title=\"Saw {:.1f} Hz shifted {:+.0f}: {} (FFT {})\" miny=-100 maxy=5", f0,
                                 static_cast<double>(semitones), name(q), block * khans::overlapFrames(q, block)));
        writeSeries(out, "ideal saw", spectrumDb(ideal, maxHz, ref));
        writeSeries(out, "shifted", spectrumDb(shifted(in, q, semitones), maxHz, ref));
    }
}

struct Sweep
{
    Series snr, level;
};

Sweep sweepShift(const Wave wave, const double f0, const khans::Quality quality, const std::size_t blockSize)
{
    Sweep sweep;
    const auto in = makeSignal(wave, f0);
    const double inRms = inputRms(in);
    for (int s = -24; s <= 24; ++s)
    {
        khans::KhansVoice<float> voice(blockSize, quality);
        voice.setGaindB(0.0, 0.0);
        const auto out = run<float>(voice, in, static_cast<float>(s), 0.0F);
        const Measurement m = measure(out, f0 * std::exp2(s / 12.0), inRms);
        sweep.snr.emplace_back(s, m.snrDb);
        sweep.level.emplace_back(s, m.levelDb);
    }
    return sweep;
}

Series pitchErrors(const std::size_t blockSize)
{
    Series cents;
    const auto in = makeSignal(Wave::Sine, 440.0);
    for (int s = -24; s <= 24; ++s)
    {
        khans::KhansVoice<float> voice(blockSize, khans::Quality::Medium);
        voice.setGaindB(0.0, 0.0);
        const auto out = run<float>(voice, in, static_cast<float>(s), 0.0F);
        cents.emplace_back(s, fittedCents(out, 440.0 * std::exp2(s / 12.0)));
    }
    return cents;
}

void sweeps(const fs::path& file)
{
    std::ofstream out(file);
    std::array<Sweep, 3> saw{};
    std::array<Sweep, 3> sine{};
    for (std::size_t i = 0; i < qualities.size(); ++i)
    {
        saw[i] = sweepShift(Wave::Saw, 110.0, qualities[i], block);
        sine[i] = sweepShift(Wave::Sine, 110.0, qualities[i], block);
    }
    newPlot(out, "title=\"Harmonic SNR, saw 110 Hz (dB)\"");
    for (std::size_t i = 0; i < 3; ++i)
    {
        writeSeries(out, name(qualities[i]), saw[i].snr);
    }
    newPlot(out, "title=\"Harmonic SNR, sine 110 Hz (dB)\"");
    for (std::size_t i = 0; i < 3; ++i)
    {
        writeSeries(out, name(qualities[i]), sine[i].snr);
    }
    newPlot(out, "title=\"Level against the input (dB)\" miny=-1 maxy=2");
    for (std::size_t i = 0; i < 3; ++i)
    {
        writeSeries(out, std::string("sine ") + name(qualities[i]), sine[i].level);
    }
    writeSeries(out, "saw high", saw[2].level);

    newPlot(out, "title=\"Pitch error against 2^(s/12), sine 440 Hz, mid quality (cents)\" miny=-0.1 maxy=0.1");
    for (const std::size_t b : {64U, 128U, 256U})
    {
        writeSeries(out, std::format("block {}", b), pitchErrors(b));
    }
}

void resolution(const fs::path& file)
{
    std::ofstream out(file);
    std::array<Series, 3> snr{};
    for (double f0 = 60.0; f0 <= 400.0; f0 += 10.0)
    {
        const auto in = makeSignal(Wave::Saw, f0);
        const double inRms = inputRms(in);
        for (std::size_t i = 0; i < 3; ++i)
        {
            const auto o = shifted(in, qualities[i], 7.0F);
            snr[i].emplace_back(f0, measure(o, f0 * std::exp2(7.0 / 12.0), inRms).snrDb);
        }
    }
    newPlot(out, "title=\"Harmonic SNR of a saw shifted +7 against its fundamental, vertical lines: 3 bins\"");
    for (std::size_t i = 0; i < 3; ++i)
    {
        writeSeries(out, name(qualities[i]), snr[i]);
    }
    for (const auto q : qualities)
    {
        const double threeBins = 3.0 * sampleRate / static_cast<double>(block * khans::overlapFrames(q, block));
        writeSeries(out, std::format("3 bins, {}", name(q)), Series{{threeBins, 0.0}, {threeBins, 50.0}});
    }
}

void save(const fs::path& file, const std::vector<float>& samples)
{
    AudioUtility::SaveWav::saveMonoAs(file.string(), samples, static_cast<float>(sampleRate));
}

/// Voice 1 sweeping an octave up and down, once every two seconds
std::vector<float> swept(const std::vector<float>& in, const khans::Quality quality)
{
    khans::KhansVoice<float> voice(block, quality);
    voice.setGaindB(0.0, 0.0);
    std::vector<float> out(in.size(), 0.0F);
    std::vector<float> scratch(block);
    for (std::size_t pos = 0; pos + block <= in.size(); pos += block)
    {
        const double seconds = static_cast<double>(pos) / sampleRate;
        const auto semitones = static_cast<float>(12.0 * std::sin(twoPi * 0.5 * seconds));
        voice.process(in.data() + pos, out.data() + pos, scratch.data(), semitones, 0.0F);
    }
    return out;
}

void syntheticAudio(const fs::path& dir)
{
    constexpr std::size_t length = 3 * 48000;
    for (const double f0 : {110.0, 82.41})
    {
        const auto in = makeSignal(Wave::Saw, f0, 8000.0, length);
        const std::string stem = std::format("saw{:.0f}", f0);
        save(dir / (stem + "_in.wav"), in);
        for (const auto q : qualities)
        {
            save(dir / std::format("{}_p7_{}.wav", stem, name(q)), shifted(in, q, 7.0F));
            save(dir / std::format("{}_m5_{}.wav", stem, name(q)), shifted(in, q, -5.0F));
            save(dir / std::format("{}_sweep_{}.wav", stem, name(q)), swept(in, q));
        }
    }
}

std::string stemOf(const fs::path& path)
{
    std::string stem = path.stem().string().substr(0, 24);
    std::ranges::replace_if(stem, [](const char c) { return !std::isalnum(static_cast<unsigned char>(c)); }, '_');
    return stem;
}

void guitarAudio(const fs::path& dir, const fs::path& wav)
{
    const auto in = AudioUtility::LoadWav::loadMonoFromFile(wav.string());
    const std::string stem = stemOf(wav);
    save(dir / (stem + "_in.wav"), in);
    for (const auto q : qualities)
    {
        khans::KhansVoice<float> voice(block, q);
        voice.setGaindB(0.0, 0.0);
        std::vector<float> up;
        std::vector<float> down;
        std::vector<float> scratch;
        scratch = run<float>(voice, in, 7.0F, -5.0F, &down);
        up = std::move(scratch);
        save(dir / std::format("{}_p7_{}.wav", stem, name(q)), up);
        save(dir / std::format("{}_m5_{}.wav", stem, name(q)), down);
        save(dir / std::format("{}_sweep_{}.wav", stem, name(q)), swept(in, q));
    }
}

} // namespace

int main(const int argc, char** argv)
{
    if (argc < 3)
    {
        std::cerr << "usage: PitchShifterExplore <data dir> <audio dir> [guitar.wav ...]\n";
        return 2;
    }
    const fs::path data = argv[1];
    const fs::path audio = argv[2];
    fs::create_directories(data);
    fs::create_directories(audio);

    spectrumSine(data / "ps_spectrum_sine.txt");
    spectrumSaw(data / "ps_spectrum_saw.txt", 110.0, 7.0F, 3000.0);
    spectrumSaw(data / "ps_spectrum_e2.txt", 82.41, 7.0F, 1500.0);
    sweeps(data / "ps_sweep.txt");
    resolution(data / "ps_resolution.txt");
    syntheticAudio(audio);
    for (int i = 3; i < argc; ++i)
    {
        guitarAudio(audio, argv[i]);
    }
    std::cout << "done\n";
    return 0;
}
