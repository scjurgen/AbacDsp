#pragma once

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <complex>
#include <cstddef>
#include <numbers>
#include <optional>
#include <span>
#include <vector>

#include "Analysis/FftMisc.h"
#include "Filters/Biquad.h"

namespace AbacDsp
{

/// @ingroup analysis
/// @brief A partial that is not on the harmonic series: frequency as a ratio to the fundamental, amplitude re a
/// full-scale sine. An amplitude of 0 is an empty slot.
struct HarmonicSpectrumPeak
{
    float ratio{0.f};
    float amplitude{0.f};
};

/// @ingroup analysis
/// @brief The result of HarmonicSpectrum::analyse(): `harmonics[h - 1]` is the amplitude of harmonic h, `peaks` the
/// strongest partials between the harmonics, loudest first.
template <size_t HarmonicCount, size_t PeakCount>
struct HarmonicSpectrumFrame
{
    std::array<float, HarmonicCount> harmonics{};
    std::array<HarmonicSpectrumPeak, PeakCount> peaks{};
};

/**
 * @ingroup analysis
 * @brief Amplitudes of the harmonics of a known fundamental and the strongest partials between them, from one
 * Hann-windowed FFT of the last FftSize samples.
 *
 * Amplitudes are re a full-scale sine (a sine of amplitude A reads A). A spectral peak is placed with Grandke's
 * three-bin estimator for the Hann window, offset 2 (|X+1| - |X-1|) / (|X-1| + 2 |X0| + |X+1|), and its amplitude is
 * the peak bin divided by the Hann kernel at that offset: exact for an isolated sinusoid up to O(1/N^2), so the
 * scalloping loss of up to 1.4 dB is removed. Neighbouring partials closer than four bins bias both. Harmonic h is the
 * loudest peak within `tolerance` of h f0, tolerance = max(toleranceBins bins, toleranceRatio f0); without a peak there
 * it is the largest bin in that range (leakage, small). A partial counts as inharmonic when it is farther than the
 * tolerance from every multiple of f0, also those past HarmonicCount, is the largest bin within two bins either side
 * (rejecting the Hann side lobes, -31 dB and below), and is above both `floor` and `relativeFloor` times the largest
 * bin. Nothing above the limit is read: 0.48 of the sample rate, or with `decimation` n > 1 the cutoff of the
 * 4th-order Butterworth lowpass in front of keeping every n-th sample, 0.4 of the reduced rate (a harmonic just below
 * it reads up to 3 dB low). The FFT spans n FftSize samples, its bins are fs / (n FftSize) apart, and below about 3.5
 * bins per f0 the main lobes of the harmonics overlap and bias them, 0.5 dB at 2.8 bins. push() is cheap; analyse()
 * does the transform, allocates nothing and is meant to run at a much lower rate than the samples arrive.
 * Construction allocates.
 * @see T. Grandke, "Interpolation Algorithms for Discrete Fourier Transforms of Weighted Signals", IEEE Trans.
 * Instrumentation and Measurement 32(2), 1983, pp. 350-355, doi:10.1109/TIM.1983.4315077
 * @see https://ccrma.stanford.edu/~jos/sasp/Hann_Hanning_Raised_Cosine.html
 * @see https://en.wikipedia.org/wiki/Window_function#Hann_and_Hamming_windows
 * @see https://en.wikipedia.org/wiki/Butterworth_filter
 */
template <size_t FftSize, size_t HarmonicCount, size_t PeakCount>
class HarmonicSpectrum
{
  public:
    static_assert(std::has_single_bit(FftSize) && FftSize >= 64);
    static_assert(HarmonicCount > 0);

    using Frame = HarmonicSpectrumFrame<HarmonicCount, PeakCount>;

    struct Settings
    {
        float toleranceBins{1.5f};
        float toleranceRatio{0.25f};
        float floor{1e-4f};
        float relativeFloor{0.01f};
        /// 1 analyses every sample; n > 1 every n-th after the lowpass, n times cheaper per second of signal.
        size_t decimation{1};
    };

    explicit HarmonicSpectrum(const float sampleRate, const Settings& settings = {})
        : m_settings{settings}
        , m_decimation{std::max<size_t>(1, settings.decimation)}
        , m_binHz{analysedRate(sampleRate) / static_cast<float>(FftSize)}
        , m_maxHz{(m_decimation > 1 ? antiAliasFraction : 0.48f) * analysedRate(sampleRate)}
        , m_antiAlias{designAntiAlias(sampleRate, m_maxHz)}
        , m_history(FftSize, 0.f)
        , m_window(FftSize, 0.f)
        , m_fftIn(FftSize)
        , m_fftOut(FftSize)
        , m_magnitude(FftSize / 2 + 1, 0.f)
        , m_fft(FftSize, false)
    {
        for (size_t n = 0; n < FftSize; ++n)
        {
            const float phase{2.f * std::numbers::pi_v<float> * static_cast<float>(n) / static_cast<float>(FftSize)};
            m_window[n] = 0.5f * (1.f - std::cos(phase));
        }
    }

    [[nodiscard]] float binHz() const noexcept
    {
        return m_binHz;
    }

    void push(const std::span<const float> samples) noexcept
    {
        if (m_decimation == 1)
        {
            for (const float sample : samples)
            {
                store(sample);
            }
            return;
        }
        for (const float sample : samples)
        {
            const float filtered{m_antiAlias[1].singleStepLowPass(m_antiAlias[0].singleStepLowPass(sample))};
            if (++m_phase == m_decimation)
            {
                m_phase = 0;
                store(filtered);
            }
        }
    }

    /// A window that is only partly filled has a hard edge, whose sinc side lobes (-13 dB) would pass as peaks.
    [[nodiscard]] bool isFull() const noexcept
    {
        return m_pushed == FftSize;
    }

    void reset() noexcept
    {
        std::ranges::fill(m_history, 0.f);
        m_writePos = 0;
        m_pushed = 0;
        m_phase = 0;
        for (auto& section : m_antiAlias)
        {
            section.reset();
        }
    }

    /// A fundamental that is not positive, not finite or above the highest harmonic limit gives an empty frame.
    [[nodiscard]] Frame analyse(const float fundamentalHz) noexcept
    {
        if (!(fundamentalHz > 0.f) || !std::isfinite(fundamentalHz) || fundamentalHz > m_maxHz) [[unlikely]]
        {
            return {};
        }
        transform();
        Frame frame{};
        const float tolerance{std::max(m_settings.toleranceBins * m_binHz, m_settings.toleranceRatio * fundamentalHz)};
        for (size_t h = 1; h <= HarmonicCount; ++h)
        {
            frame.harmonics[h - 1] = harmonicAmplitude(static_cast<float>(h) * fundamentalHz, tolerance);
        }
        collectPeaks(fundamentalHz, tolerance, frame.peaks);
        return frame;
    }

  private:
    using AntiAlias = std::array<Biquad<BiquadFilterType::LowPass>, 2>;

    static constexpr size_t lastBin{FftSize / 2 - 1};
    static constexpr size_t sideLobeReach{2};
    static constexpr float antiAliasFraction{0.4f};

    [[nodiscard]] float analysedRate(const float sampleRate) const noexcept
    {
        return sampleRate / static_cast<float>(m_decimation);
    }

    /// The Q of the two sections of a 4th-order Butterworth: 1 / (2 cos(pi / 8)) and 1 / (2 cos(3 pi / 8)).
    [[nodiscard]] static AntiAlias designAntiAlias(const float sampleRate, const float cutoff)
    {
        AntiAlias sections{};
        sections[0].computeCoefficients(sampleRate, cutoff, 0.5412f, 0.f);
        sections[1].computeCoefficients(sampleRate, cutoff, 1.3066f, 0.f);
        return sections;
    }

    void store(const float sample) noexcept
    {
        m_history[m_writePos] = sample;
        m_writePos = (m_writePos + 1) & (FftSize - 1);
        m_pushed = std::min(FftSize, m_pushed + 1);
    }

    struct Located
    {
        float hz{0.f};
        float amplitude{0.f};
    };

    void transform() noexcept
    {
        for (size_t n = 0; n < FftSize; ++n)
        {
            m_fftIn[n] = {m_history[(m_writePos + n) & (FftSize - 1)] * m_window[n], 0.f};
        }
        m_fft.compute(m_fftIn.data(), m_fftOut.data());
        constexpr float scale{4.f / static_cast<float>(FftSize)};
        m_largest = 0.f;
        for (size_t k = 0; k < m_magnitude.size(); ++k)
        {
            m_magnitude[k] = std::abs(m_fftOut[k]) * scale;
            m_largest = std::max(m_largest, m_magnitude[k]);
        }
    }

    [[nodiscard]] bool isLocalMaximum(const size_t k) const noexcept
    {
        return m_magnitude[k] > m_magnitude[k - 1] && m_magnitude[k] >= m_magnitude[k + 1];
    }

    /// The magnitude of the Hann kernel `x` bins off its centre, relative to the centre.
    [[nodiscard]] static float hannKernel(const float x) noexcept
    {
        if (std::abs(x) < 1e-6f)
        {
            return 1.f;
        }
        const float px{std::numbers::pi_v<float> * x};
        return std::sin(px) / px / (1.f - x * x);
    }

    /// Grandke's offset from bin k for a Hann window and the amplitude with the kernel at that offset divided out.
    [[nodiscard]] Located interpolated(const size_t k) const noexcept
    {
        const float a{m_magnitude[k - 1]};
        const float b{m_magnitude[k]};
        const float c{m_magnitude[k + 1]};
        const float sum{a + 2.f * b + c};
        const float offset{sum > 0.f ? std::clamp(2.f * (c - a) / sum, -0.5f, 0.5f) : 0.f};
        return {(static_cast<float>(k) + offset) * m_binHz, b / hannKernel(offset)};
    }

    [[nodiscard]] float harmonicAmplitude(const float hz, const float tolerance) const noexcept
    {
        if (hz > m_maxHz)
        {
            return 0.f;
        }
        const auto first{
            static_cast<size_t>(std::clamp(std::ceil((hz - tolerance) / m_binHz), 1.f, static_cast<float>(lastBin)))};
        const auto last{
            static_cast<size_t>(std::clamp(std::floor((hz + tolerance) / m_binHz), 1.f, static_cast<float>(lastBin)))};
        float leakage{0.f};
        float peak{0.f};
        for (size_t k = first; k <= last; ++k)
        {
            leakage = std::max(leakage, m_magnitude[k]);
            if (isLocalMaximum(k))
            {
                peak = std::max(peak, interpolated(k).amplitude);
            }
        }
        return peak > 0.f ? peak : leakage;
    }

    [[nodiscard]] bool dominatesNeighbourhood(const size_t k) const noexcept
    {
        const size_t from{k > sideLobeReach ? k - sideLobeReach : 0};
        const size_t to{std::min(k + sideLobeReach, m_magnitude.size() - 1)};
        for (size_t j = from; j <= to; ++j)
        {
            if (j != k && m_magnitude[j] > m_magnitude[k])
            {
                return false;
            }
        }
        return true;
    }

    [[nodiscard]] std::optional<HarmonicSpectrumPeak> inharmonicPeakAt(const size_t k, const float fundamentalHz,
                                                                       const float tolerance) const noexcept
    {
        const float threshold{std::max(m_settings.floor, m_settings.relativeFloor * m_largest)};
        if (m_magnitude[k] < threshold || !isLocalMaximum(k) || !dominatesNeighbourhood(k))
        {
            return std::nullopt;
        }
        const Located located{interpolated(k)};
        const float nearest{std::max(1.f, std::round(located.hz / fundamentalHz))};
        if (std::abs(located.hz - nearest * fundamentalHz) <= tolerance || located.hz > m_maxHz)
        {
            return std::nullopt;
        }
        return HarmonicSpectrumPeak{located.hz / fundamentalHz, located.amplitude};
    }

    void collectPeaks(const float fundamentalHz, const float tolerance,
                      std::array<HarmonicSpectrumPeak, PeakCount>& peaks) const noexcept
    {
        for (size_t k = 1; k <= lastBin; ++k)
        {
            if (const auto peak{inharmonicPeakAt(k, fundamentalHz, tolerance)})
            {
                insertByAmplitude(*peak, peaks);
            }
        }
    }

    static void insertByAmplitude(const HarmonicSpectrumPeak& peak,
                                  std::array<HarmonicSpectrumPeak, PeakCount>& peaks) noexcept
    {
        for (size_t i = 0; i < PeakCount; ++i)
        {
            if (peak.amplitude > peaks[i].amplitude)
            {
                std::shift_right(peaks.begin() + static_cast<std::ptrdiff_t>(i), peaks.end(), 1);
                peaks[i] = peak;
                return;
            }
        }
    }

    Settings m_settings;
    size_t m_decimation;
    float m_binHz;
    float m_maxHz;
    AntiAlias m_antiAlias;
    size_t m_phase{0};
    size_t m_writePos{0};
    size_t m_pushed{0};
    float m_largest{0.f};
    std::vector<float> m_history;
    std::vector<float> m_window;
    std::vector<std::complex<float>> m_fftIn;
    std::vector<std::complex<float>> m_fftOut;
    std::vector<float> m_magnitude;
    KissFft<float> m_fft;
};

} // namespace AbacDsp
