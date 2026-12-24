// Verification plots for SrPullConverter and SrPushConverter: sweep spectrograms and a
// spur and gain table across ratio and sinc kernel. Writes into argv[1]; see README.md.

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <fstream>
#include <functional>
#include <iostream>
#include <memory>
#include <numbers>
#include <string>
#include <thread>
#include <vector>

#include "AudioFile/SaveWav.h"

#include "Analysis/FftMisc.h"
#include "Analysis/Spectrogram.h"
#include "Filters/Sinc/sinc_11_128.h"
#include "Filters/Sinc/sinc_21_512.h"
#include "Filters/Sinc/sinc_33_512.h"
#include "Filters/Sinc/sinc_4.h"
#include "Filters/Sinc/sinc_69_768.h"
#include "Filters/Sinc/sinc_7_128.h"
#include "SamplerateConverter/SrPullConverter.h"
#include "SamplerateConverter/SrPushConverter.h"

namespace
{
constexpr float kSampleRate = 48000.f;

struct FilterEntry
{
    std::string name;
    std::shared_ptr<AbacDsp::SincFilter> filter;
};

// Six of the kernels in src/includes/Filters/Sinc/, named by identifier: the short sinc4
// and five wider ones that trade processing cost for stopband depth.
[[nodiscard]] std::vector<FilterEntry> makeFilterSet()
{
    return {
        {"sinc4", std::make_shared<AbacDsp::SincFilter>(sinc4)},
        {"init_7_128", std::make_shared<AbacDsp::SincFilter>(AbacDsp::init_7_128)},
        {"init_11_128", std::make_shared<AbacDsp::SincFilter>(AbacDsp::init_11_128)},
        {"init_21_512", std::make_shared<AbacDsp::SincFilter>(AbacDsp::init_21_512)},
        {"init_33_512", std::make_shared<AbacDsp::SincFilter>(AbacDsp::init_33_512)},
        {"init_69_768", std::make_shared<AbacDsp::SincFilter>(AbacDsp::init_69_768)},
    };
}

// Input frames past the rendered range, so that the converter never runs out of source.
constexpr size_t kInputPadFrames = 8192;

[[nodiscard]] size_t inputFramesFor(const float ratio, const size_t outFrames)
{
    return static_cast<size_t>(std::lround(static_cast<double>(outFrames) / static_cast<double>(ratio)));
}

// Sweeps over sweepFrames and then holds endHz for the padding. The phase is a wrapped
// double: an unwrapped float loses the low bits of each step and distorts the tone.
[[nodiscard]] std::vector<float> makeSweepTone(const float startHz, const float endHz, const size_t sweepFrames)
{
    constexpr double twoPi = 2.0 * std::numbers::pi;
    std::vector<float> tone(sweepFrames + kInputPadFrames);
    double phase = 0.0;
    for (size_t i = 0; i < tone.size(); ++i)
    {
        const double frac = std::min(1.0, static_cast<double>(i) / static_cast<double>(sweepFrames));
        const double hz = static_cast<double>(startHz) + static_cast<double>(endHz - startHz) * frac;
        tone[i] = static_cast<float>(std::sin(phase));
        phase = std::fmod(phase + twoPi * hz / static_cast<double>(kSampleRate), twoPi);
    }
    return tone;
}

// Renders through SrPushConverter in one fetchBlock() call at a static ratio. The sweep
// spans exactly the input that the desired output consumes.
[[nodiscard]] std::vector<float> renderPushSweep(const std::shared_ptr<AbacDsp::SincFilter>& filter, const float ratio,
                                                 const float startHz, const float endHz, const size_t desiredOutFrames)
{
    const auto in = makeSweepTone(startHz, endHz, inputFramesFor(ratio, desiredOutFrames));

    AbacDsp::SrPushConverter<1> conv(filter);
    std::vector<float> out(desiredOutFrames + 8192);
    const auto generated = conv.fetchBlock(ratio, in.data(), in.size(), out.data(), out.size());
    out.resize(std::min(generated, desiredOutFrames));
    return out;
}

// Same contract as renderPushSweep(), through SrPullConverter: one callback serves the
// whole sweep and one fetchBlock() call requests the whole output.
[[nodiscard]] std::vector<float> renderPullSweep(const std::shared_ptr<const AbacDsp::SincFilter>& filter,
                                                 const float ratio, const float startHz, const float endHz,
                                                 const size_t desiredOutFrames)
{
    const auto in = makeSweepTone(startHz, endHz, inputFramesFor(ratio, desiredOutFrames));

    AbacDsp::SrPullConverter conv(filter);
    std::vector<float> out(desiredOutFrames);
    bool served = false;
    std::function<long(float**, size_t)> cb = [&](float** ptr, size_t) -> long
    {
        if (served)
        {
            *ptr = nullptr;
            return 0;
        }
        served = true;
        *ptr = const_cast<float*>(in.data());
        return static_cast<long>(in.size());
    };
    conv.fetchBlock(ratio, out.data(), desiredOutFrames, 1, cb);
    return out;
}

// SimpleSpectrogram silently drops frames fed while its queue is full, so poll
// queueHasRoom() first. sampleRate is the output rate, kSampleRate * ratio.
void writeSpectrogramGrid(std::ofstream& out, const std::vector<float>& audio, const float sampleRate,
                          const unsigned fftLength)
{
    AbacDsp::SimpleSpectrogram spec;
    spec.setSampleRate(sampleRate);
    spec.setFftLength(fftLength);
    const size_t hop = spec.forwardLength();
    const size_t expectedFrames = audio.size() >= fftLength ? (audio.size() - fftLength) / hop + 1 : 0;
    spec.setSlices(expectedFrames + 8);

    for (size_t fed = 0; fed < audio.size();)
    {
        while (!spec.queueHasRoom())
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        const size_t chunk = std::min(hop, audio.size() - fed);
        spec.processBlock(audio.data() + fed, chunk);
        fed += chunk;
    }
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (spec.getImageSet().activeSlice < expectedFrames && std::chrono::steady_clock::now() < deadline)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }

    const auto img = spec.getImageSet();
    out << img.activeSlice << " " << img.height << " " << img.sampleRate << " " << img.fftLength << " " << hop << "\n";
    for (size_t row = 0; row < img.activeSlice; ++row)
    {
        for (size_t bin = 0; bin < img.height; ++bin)
        {
            const float db = 20.f * std::log10(std::max(img.data[row * img.height + bin], 1e-9f));
            out << db << (bin + 1 < img.height ? ' ' : '\n');
        }
    }
}

// ---- Aliasing spectrograms: extreme downsample (1:10), clean control (1:1), extreme
// upsample (4:1), for both converter classes, all six filters as stacked panels ----

constexpr std::array<float, 3> kSpectrogramRatios{0.1f, 1.0f, 4.0f};
constexpr std::array<const char*, 3> kSpectrogramRatioTags{"0.1", "1.0", "4.0"};
constexpr float kSweepStartHz = 50.f;
constexpr float kSweepEndHz = 15000.f;
constexpr auto kSpecOutFrames = static_cast<size_t>(1.5f * kSampleRate);
constexpr unsigned kSpecFftLength = 2048;

void writeAliasingSpectrograms(const std::string& outDir)
{
    const auto filters = makeFilterSet();

    for (size_t r = 0; r < kSpectrogramRatios.size(); ++r)
    {
        const float ratio = kSpectrogramRatios[r];
        const float outRate = kSampleRate * ratio;

        for (const auto& entry : filters)
        {
            const auto pushAudio = renderPushSweep(entry.filter, ratio, kSweepStartHz, kSweepEndHz, kSpecOutFrames);
            const auto pushBase = outDir + "/sr_aliasing_push_" + kSpectrogramRatioTags[r] + "_" + entry.name;
            std::ofstream pushOut(pushBase + ".txt");
            writeSpectrogramGrid(pushOut, pushAudio, outRate, kSpecFftLength);
            AudioUtility::SaveWav::saveMonoAs(pushBase + ".wav", pushAudio, outRate);

            const auto pullAudio = renderPullSweep(entry.filter, ratio, kSweepStartHz, kSweepEndHz, kSpecOutFrames);
            const auto pullBase = outDir + "/sr_aliasing_pull_" + kSpectrogramRatioTags[r] + "_" + entry.name;
            std::ofstream pullOut(pullBase + ".txt");
            writeSpectrogramGrid(pullOut, pullAudio, outRate, kSpecFftLength);
            AudioUtility::SaveWav::saveMonoAs(pullBase + ".wav", pullAudio, outRate);
        }
    }
}

// ---- Spur level and tone gain, full ratio sweep x all six filters ----

// The probe follows the lower of the two Nyquist frequencies, so it stays in the output band.
constexpr float kProbeFraction = 0.9f;

// At 0.1, 0.2, 0.5 and 1.0 every image of a tone folds onto the tone itself, as 48000 Hz is
// a multiple of the output rate. 0.101, 0.19, 0.55 and 1.03 stand in for them.
constexpr auto kTableRatios = std::to_array<float>(
    {0.101f, 0.19f, 0.3f, 0.4f, 0.55f, 0.6f, 0.7f, 0.8f, 0.9f, 1.03f, 1.5f, 2.f, 2.5f, 3.f, 3.5f, 4.f});

[[nodiscard]] constexpr float probeHzForRatio(const float ratio)
{
    const float nyquist = kSampleRate * 0.5f * (ratio < 1.f ? ratio : 1.f);
    return kProbeFraction * nyquist;
}

constexpr size_t kFftLength = 8192;
// Excluded to each side of the tone: the window's main lobe reaches 7 bins.
constexpr size_t kGuardBins = 8;
constexpr size_t kWarmupFrames = 8192;              // skipped: past the FIR startup transient
constexpr size_t kAnalysisFrames = kFftLength * 16; // averaged across many overlapping windows
constexpr auto kTableOutFrames = kWarmupFrames + kAnalysisFrames;

// 7-term cosine-sum window with side lobes at -180 dB, doi:10.1109/ICASSP.2001.940309.
constexpr auto kWindowTerms =
    std::to_array<double>({2.712203605850388e-1, 4.334446123274422e-1, 2.180041228929303e-1, 6.578534329560609e-2,
                           1.076186730534183e-2, 7.700127105808265e-4, 1.368088305992921e-5});

[[nodiscard]] std::vector<double> makeWindow()
{
    std::vector<double> window(kFftLength);
    for (size_t n = 0; n < window.size(); ++n)
    {
        const double phase = 2.0 * std::numbers::pi * static_cast<double>(n) / static_cast<double>(window.size());
        double sign = 1.0;
        for (size_t k = 0; k < kWindowTerms.size(); ++k)
        {
            window[n] += sign * kWindowTerms[k] * std::cos(static_cast<double>(k) * phase);
            sign = -sign;
        }
    }
    return window;
}

// Welch average of the magnitude spectrum in double precision; the DC bin stays zero.
[[nodiscard]] std::vector<double> averageSpectrum(const std::vector<float>& audio)
{
    const auto window = makeWindow();
    AbacDsp::KissFft<double> fft(kFftLength, false);
    std::vector<std::complex<double>> frame(kFftLength);
    std::vector<std::complex<double>> spectrum(kFftLength);
    std::vector<double> sum(kFftLength / 2, 0.0);
    for (size_t start = kWarmupFrames; start + kFftLength <= audio.size(); start += kFftLength / 4)
    {
        for (size_t i = 0; i < kFftLength; ++i)
        {
            frame[i] = window[i] * static_cast<double>(audio[start + i]);
        }
        fft.compute(frame.data(), spectrum.data());
        for (size_t i = 1; i < sum.size(); ++i)
        {
            sum[i] += std::abs(spectrum[i]);
        }
    }
    return sum;
}

// Both relative to the input tone, which has unit amplitude.
struct ToneMeasurement
{
    float gainDb{};
    float spurDb{};
};

// The reference is an exact unit sine at the same frequency and rate, so the window's
// scalloping cancels. The spur is the strongest bin outside the tone's main lobe.
[[nodiscard]] ToneMeasurement measureTone(const std::vector<float>& audio, const float toneHz, const float sampleRate)
{
    const auto mag = averageSpectrum(audio);
    std::vector<float> ideal(audio.size());
    const double cyclesPerSample = static_cast<double>(toneHz) / static_cast<double>(sampleRate);
    for (size_t i = 0; i < ideal.size(); ++i)
    {
        const double cycles = std::fmod(cyclesPerSample * static_cast<double>(i), 1.0);
        ideal[i] = static_cast<float>(std::sin(2.0 * std::numbers::pi * cycles));
    }
    const auto reference = averageSpectrum(ideal);

    const auto peakIt = std::ranges::max_element(reference);
    const auto peakIdx = static_cast<size_t>(std::distance(reference.begin(), peakIt));
    double toneMag = 0.0;
    double spurMag = 0.0;
    for (size_t i = 0; i < mag.size(); ++i)
    {
        const bool inGuardBand = i + kGuardBins >= peakIdx && i <= peakIdx + kGuardBins;
        auto& strongest = inGuardBand ? toneMag : spurMag;
        strongest = std::max(strongest, mag[i]);
    }
    const auto relativeDb = [&](const double value)
    { return static_cast<float>(20.0 * std::log10(std::max(value, 1e-12) / *peakIt)); };
    return {relativeDb(toneMag), relativeDb(spurMag)};
}

[[nodiscard]] std::ofstream openTable(const std::string& path, const std::vector<FilterEntry>& filters)
{
    std::ofstream out(path);
    out << "ratio";
    for (const auto& entry : filters)
    {
        out << " " << entry.name;
    }
    out << "\n";
    return out;
}

void writeToneTables(const std::string& outDir)
{
    const auto filters = makeFilterSet();
    auto spurOut = openTable(outDir + "/sr_spur_table.txt", filters);
    auto gainOut = openTable(outDir + "/sr_gain_table.txt", filters);
    for (const float ratio : kTableRatios)
    {
        const float probeHz = probeHzForRatio(ratio);
        spurOut << ratio;
        gainOut << ratio;
        for (const auto& entry : filters)
        {
            const auto audio = renderPushSweep(entry.filter, ratio, probeHz, probeHz, kTableOutFrames);
            const auto [gainDb, spurDb] = measureTone(audio, probeHz, kSampleRate * ratio);
            spurOut << " " << spurDb;
            gainOut << " " << gainDb;
        }
        spurOut << "\n";
        gainOut << "\n";
    }
}

// The table uses SrPushConverter only; this prints both classes at two ratios to show
// that SrPullConverter measures the same.
void printPullPushSpotCheck()
{
    const auto filters = makeFilterSet();
    for (const float ratio : {0.101f, 2.0f})
    {
        const float probeHz = probeHzForRatio(ratio);
        const auto pushAudio = renderPushSweep(filters[0].filter, ratio, probeHz, probeHz, kTableOutFrames);
        const auto pullAudio = renderPullSweep(filters[0].filter, ratio, probeHz, probeHz, kTableOutFrames);
        const auto push = measureTone(pushAudio, probeHz, kSampleRate * ratio);
        const auto pull = measureTone(pullAudio, probeHz, kSampleRate * ratio);
        std::cout << "spot check ratio=" << ratio << " sinc4 push spur=" << push.spurDb << "dB gain=" << push.gainDb
                  << "dB, pull spur=" << pull.spurDb << "dB gain=" << pull.gainDb << "dB\n";
    }
}
}

int main(int argc, char* argv[])
{
    const std::string outDir = argc > 1 ? argv[1] : ".";

    writeAliasingSpectrograms(outDir);
    writeToneTables(outDir);
    printPullPushSpotCheck();

    std::cout << "SamplerateConverterExplore: wrote spectrogram grids/WAVs and the tables into " << outDir << std::endl;
}
