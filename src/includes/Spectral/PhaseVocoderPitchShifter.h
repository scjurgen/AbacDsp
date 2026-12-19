#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <memory>
#include <numbers>
#include <numeric>
#include <span>
#include <stdexcept>
#include <vector>

#include "Numbers/FastTrig.h"
#include "Numbers/Interpolation.h"
#include "pffft.h"

namespace AbacDsp
{

namespace detail
{

struct PffftDeleter
{
    void operator()(float* data) const noexcept
    {
        pffft_aligned_free(data);
    }
    void operator()(PFFFT_Setup* setup) const noexcept
    {
        pffft_destroy_setup(setup);
    }
};

using PffftBuffer = std::unique_ptr<float, PffftDeleter>;
using PffftSetup = std::unique_ptr<PFFFT_Setup, PffftDeleter>;

[[nodiscard]] inline PffftBuffer makePffftBuffer(const size_t count)
{
    return PffftBuffer{static_cast<float*>(pffft_aligned_malloc(count * sizeof(float)))};
}

/// Takes one hop, windows and transforms the newest frame, finds the spectral peaks and their phase and frequency.
class SpectralPeakAnalysis
{
  public:
    /// A local maximum of the magnitude and the bins nearer to it than to the next one.
    struct Peak
    {
        size_t bin;
        size_t last;     ///< last bin of the region, which starts after the region before
        float advance;   ///< phase of this frame less that of the frame before, -pi .. pi
        float frequency; ///< instantaneous, radians per sample
    };

    SpectralPeakAnalysis(const size_t fftSize, const size_t hop)
        : m_hop(hop)
        , m_size(fftSize)
        , m_bins(fftSize / 2)
        , m_history(fftSize, 0.f)
        , m_window(fftSize)
        , m_bin(fftSize, 0.f)
        , m_previous(fftSize, 0.f)
        , m_power(m_bins, 0.f)
        , m_crossReal(m_bins, 0.f)
        , m_crossImag(m_bins, 0.f)
        , m_advance(m_bins, 0.f)
        , m_setup(pffft_new_setup(static_cast<int>(fftSize), PFFFT_REAL))
        , m_time(makePffftBuffer(fftSize))
        , m_spectrum(makePffftBuffer(fftSize))
        , m_work(makePffftBuffer(fftSize))
    {
        const float step = 2.f * std::numbers::pi_v<float> / static_cast<float>(m_size - 1);
        for (size_t n = 0; n < m_size; ++n)
        {
            m_window[n] = 0.5f * (1.f - std::cos(step * static_cast<float>(n)));
        }
        m_peaks.reserve(m_bins);
        reset();
    }

    /// @param block hop() samples
    void process(const std::span<const float> block) noexcept
    {
        std::copy(m_history.begin() + static_cast<std::ptrdiff_t>(m_hop), m_history.end(), m_history.begin());
        std::ranges::copy(block, m_history.end() - static_cast<std::ptrdiff_t>(m_hop));
        transform();
        findPeaks();
        measurePeaks();
    }

    void reset() noexcept
    {
        std::ranges::fill(m_history, 0.f);
        std::ranges::fill(m_power, 0.f);
        // a phase of zero in every bin before the first frame
        for (size_t k = 0; k < m_bins; ++k)
        {
            m_bin[2 * k] = 1.f;
            m_bin[2 * k + 1] = 0.f;
        }
        m_peaks.clear();
    }

    [[nodiscard]] size_t hop() const noexcept
    {
        return m_hop;
    }
    [[nodiscard]] size_t size() const noexcept
    {
        return m_size;
    }
    [[nodiscard]] size_t bins() const noexcept
    {
        return m_bins;
    }
    [[nodiscard]] std::span<const float> window() const noexcept
    {
        return m_window;
    }
    /// Real and imaginary part per bin of the latest frame; bin 0 holds DC and Nyquist.
    [[nodiscard]] std::span<const float> spectrum() const noexcept
    {
        return m_bin;
    }
    /// In ascending order, the regions cover bins 1 .. bins() - 1.
    [[nodiscard]] std::span<const Peak> peaks() const noexcept
    {
        return m_peaks;
    }

  private:
    void transform() noexcept
    {
        std::transform(m_history.begin(), m_history.end(), m_window.begin(), m_time.get(), std::multiplies<>());
        pffft_transform_ordered(m_setup.get(), m_time.get(), m_spectrum.get(), m_work.get(), PFFFT_FORWARD);
        m_previous.swap(m_bin);
        std::copy_n(m_spectrum.get(), m_size, m_bin.begin());
        for (size_t k = 1; k < m_bins; ++k)
        {
            m_power[k] = m_bin[2 * k] * m_bin[2 * k] + m_bin[2 * k + 1] * m_bin[2 * k + 1];
        }
    }

    /// Local maxima of the power, each with this bin times the conjugate of the frame before
    void findPeaks() noexcept
    {
        m_peaks.clear();
        for (size_t k = 1; k < m_bins; ++k)
        {
            const float right = k + 1 < m_bins ? m_power[k + 1] : 0.f;
            if (m_power[k] > m_power[k - 1] && m_power[k] >= right)
            {
                addPeak(k);
            }
        }
    }

    void addPeak(const size_t k) noexcept
    {
        if (!m_peaks.empty())
        {
            m_peaks.back().last = (m_peaks.back().bin + k) / 2;
        }
        const float re = m_bin[2 * k];
        const float im = m_bin[2 * k + 1];
        const float oldRe = m_previous[2 * k];
        const float oldIm = m_previous[2 * k + 1];
        m_crossReal[m_peaks.size()] = re * oldRe + im * oldIm;
        m_crossImag[m_peaks.size()] = im * oldRe - re * oldIm;
        m_peaks.push_back({k, m_bins - 1, 0.f, 0.f});
    }

    void measurePeaks() noexcept
    {
        constexpr float pi = std::numbers::pi_v<float>;
        // the angle of the cross product is the phase advance; on plain arrays the loop vectorises
        for (size_t n = 0; n < m_peaks.size(); ++n)
        {
            m_advance[n] = fastAtan2(m_crossImag[n], m_crossReal[n]);
        }
        const float binWidth = 2.f * pi / static_cast<float>(m_size);
        const auto hop = static_cast<float>(m_hop);
        for (size_t n = 0; n < m_peaks.size(); ++n)
        {
            Peak& peak = m_peaks[n];
            const float expected = binWidth * static_cast<float>(peak.bin);
            float deviation = m_advance[n] - expected * hop;
            deviation -= 2.f * pi * std::floor((deviation + pi) / (2.f * pi));
            peak.advance = m_advance[n];
            peak.frequency = expected + deviation / hop;
        }
    }

    size_t m_hop;
    size_t m_size;
    size_t m_bins;
    std::vector<float> m_history;
    std::vector<float> m_window;
    std::vector<float> m_bin;      // spectrum of this frame
    std::vector<float> m_previous; // and of the frame before
    std::vector<float> m_power;
    std::vector<float> m_crossReal; // per peak
    std::vector<float> m_crossImag;
    std::vector<float> m_advance;
    std::vector<Peak> m_peaks;
    PffftSetup m_setup;
    PffftBuffer m_time;
    PffftBuffer m_spectrum;
    PffftBuffer m_work;
};

/// One shifted output of a SpectralPeakAnalysis: turns the peak regions, overlap-adds and resamples one hop.
class PitchShiftVoice
{
  public:
    static constexpr float kMaxSemitones{24.f};

    PitchShiftVoice(const size_t fftSize, const size_t hop)
        : m_hop(hop)
        , m_size(fftSize)
        , m_bins(fftSize / 2)
        , m_hops(fftSize / hop, hop)
        , m_angle(m_bins, 0.f)
        , m_turn(m_bins, 0.f)
        , m_cos(m_bins, 0.f)
        , m_sin(m_bins, 0.f)
        , m_overlapAdd(fftSize + (fftSize / hop - 1) * maxDistance(hop) + 1, 0.f)
        , m_setup(pffft_new_setup(static_cast<int>(fftSize), PFFFT_REAL))
        , m_spectrum(makePffftBuffer(fftSize))
        , m_time(makePffftBuffer(fftSize))
        , m_work(makePffftBuffer(fftSize))
    {
    }

    /// Write the next hop of output samples from the latest analysis.
    void process(const SpectralPeakAnalysis& analysis, const float semitones, const std::span<float> output) noexcept
    {
        const float clamped = std::clamp(semitones, -kMaxSemitones, kMaxSemitones);
        const double exact = static_cast<double>(m_hop) * std::exp2(static_cast<double>(clamped) / 12.0);
        // Frames start on whole samples: the output is read at the exact ratio from a fractional position
        const auto lead = static_cast<float>(m_fraction); // read position minus frame start, -0.5 .. 0.5
        m_fraction += exact;
        const auto distance = static_cast<size_t>(std::lround(m_fraction));
        m_fraction -= static_cast<double>(distance);

        // the phase advances by the distance to the frame before, which was chosen with that frame
        const size_t previous = m_hops.back();
        std::rotate(m_hops.begin(), m_hops.begin() + 1, m_hops.end());
        m_hops.back() = distance;
        const size_t offset = std::accumulate(m_hops.begin(), m_hops.end() - 1, size_t{0});

        // bins from here on would land above Nyquist
        const auto limit = static_cast<size_t>(std::ceil(static_cast<double>(m_bins * m_hop) / exact));
        synthesise(analysis, previous, std::min(limit, m_bins));
        add(analysis.window(), offset, static_cast<float>(exact));
        resample(static_cast<float>(offset) + lead, static_cast<float>(exact / static_cast<double>(m_hop)), output);
        discard(offset + m_size, m_hops.front());
    }

    void reset() noexcept
    {
        std::ranges::fill(m_hops, m_hop);
        std::ranges::fill(m_angle, 0.f);
        std::ranges::fill(m_overlapAdd, 0.f);
        m_fraction = 0.0;
    }

  private:
    [[nodiscard]] static size_t maxDistance(const size_t hop) noexcept
    {
        return static_cast<size_t>(std::ceil(static_cast<double>(hop) * std::exp2(kMaxSemitones / 12.0)));
    }

    [[nodiscard]] static float wrap(const float phase) noexcept
    {
        constexpr float turn = 2.f * std::numbers::pi_v<float>;
        return phase - turn * std::round(phase / turn);
    }

    void synthesise(const SpectralPeakAnalysis& analysis, const size_t advance, const size_t limit) noexcept
    {
        float* const spectrum = m_spectrum.get();
        takeTurns(analysis.peaks(), static_cast<float>(advance));
        std::fill_n(spectrum, m_size, 0.f); // DC, Nyquist and silent bins
        rotateRegions(analysis);
        std::fill(spectrum + 2 * limit, spectrum + m_size, 0.f);
        pffft_transform_ordered(m_setup.get(), spectrum, m_time.get(), m_work.get(), PFFFT_BACKWARD);
    }

    // All turns before any angle is written: a later peak can need the old angle of a bin in an earlier region
    void takeTurns(const std::span<const SpectralPeakAnalysis::Peak> peaks, const float advance) noexcept
    {
        for (size_t i = 0; i < peaks.size(); ++i)
        {
            m_turn[i] = wrap(m_angle[peaks[i].bin] + advance * peaks[i].frequency - peaks[i].advance);
        }
        for (size_t i = 0; i < peaks.size(); ++i)
        {
            const auto [sine, cosine] = fastSinCos(m_turn[i]);
            m_cos[i] = cosine;
            m_sin[i] = sine;
        }
    }

    // Identity phase locking: a region keeps the phase relation to its peak, so it is turned by one angle
    void rotateRegions(const SpectralPeakAnalysis& analysis) noexcept
    {
        const auto source = analysis.spectrum();
        const auto peaks = analysis.peaks();
        float* const spectrum = m_spectrum.get();
        size_t k = 1;
        for (size_t i = 0; i < peaks.size(); ++i)
        {
            const float re = m_cos[i];
            const float im = m_sin[i];
            for (; k <= peaks[i].last; ++k)
            {
                const float x = source[2 * k];
                const float y = source[2 * k + 1];
                spectrum[2 * k] = x * re - y * im;
                spectrum[2 * k + 1] = x * im + y * re;
                m_angle[k] = m_turn[i];
            }
        }
    }

    void add(const std::span<const float> window, const size_t offset, const float exactHop) noexcept
    {
        // inverse(forward(x)) = size * x, and the squared Hann windows overlap-add to 3/8 * size / hop
        const float scale = 8.f * exactHop / (3.f * static_cast<float>(m_size) * static_cast<float>(m_size));
        const float* const time = m_time.get();
        for (size_t n = 0; n < m_size; ++n)
        {
            m_overlapAdd[offset + n] += time[n] * window[n] * scale;
        }
    }

    /// One hop from the stretched signal, ratio samples apart, by cubic (Lagrange) interpolation.
    void resample(const float start, const float ratio, const std::span<float> output) const noexcept
    {
        for (size_t n = 0; n < output.size(); ++n)
        {
            const float position = start + static_cast<float>(n) * ratio;
            const auto index = static_cast<size_t>(position);
            const float fraction = position - static_cast<float>(index);
            output[n] = Interpolation::lagrange43x(m_overlapAdd.data() + index - 1, fraction);
        }
    }

    /// The oldest distance is complete: drop it.
    void discard(const size_t length, const size_t count) noexcept
    {
        const auto begin = m_overlapAdd.begin();
        const auto end = begin + static_cast<std::ptrdiff_t>(length);
        std::copy(begin + static_cast<std::ptrdiff_t>(count), end, begin);
        std::fill(end - static_cast<std::ptrdiff_t>(count), end, 0.f);
    }

    size_t m_hop;
    size_t m_size;
    size_t m_bins;
    std::vector<size_t> m_hops; // the frame distances of the last frames, newest last
    std::vector<float> m_angle; // per bin: what the last frame turned the analysis phase by
    std::vector<float> m_turn;  // per peak of this frame
    std::vector<float> m_cos;   // of m_turn
    std::vector<float> m_sin;
    std::vector<float> m_overlapAdd; // time stretched signal
    PffftSetup m_setup;
    PffftBuffer m_spectrum;
    PffftBuffer m_time;
    PffftBuffer m_work;
    double m_fraction{0.0}; // exact position of the newest frame minus its whole sample
};

} // namespace detail

/**
 * @ingroup spectral
 * @brief Phase vocoder pitch shifter, one input and NumVoices shifted outputs, up to two octaves either way.
 *
 * Every hop one analysis finds the spectral peaks; each voice turns the peak regions (identity phase locking),
 * overlap-adds frames 2^(semitones / 12) hops apart and resamples them. The output lags by exactly the FFT size
 * and does not depend on how the input is split into blocks. DC, Nyquist and what would land above it are left out.
 * All of a hop's work falls into the call that completes it. Large upward shifts need many overlapping frames.
 *
 * Flanagan and Golden 1966, Dolson 1986, Puckette 1995, Laroche and Dolson 1999, Zölzer: DAFX.
 * @see https://ccrma.stanford.edu/~jos/sasp/Phase_Vocoder.html
 */
template <size_t NumVoices>
    requires(NumVoices >= 1)
class PhaseVocoderPitchShifter
{
  public:
    static constexpr float kMaxSemitones{detail::PitchShiftVoice::kMaxSemitones};
    static constexpr size_t kDefaultFftSize{1280};
    static constexpr size_t kDefaultHop{128};
    static constexpr size_t kMinFrames{8};

    /**
     * @param fftSize pffft real transform size, at least kMinFrames hops
     * @param hop samples between two frames, divides fftSize
     * @param hopPhase below hop; instances with different phases do their transforms in different calls
     */
    explicit PhaseVocoderPitchShifter(const size_t fftSize = kDefaultFftSize, const size_t hop = kDefaultHop,
                                      const size_t hopPhase = 0)
        : m_analysis(validated(fftSize, hop, hopPhase), hop)
        , m_input(hop, 0.f)
        , m_hopPhase(hopPhase)
        , m_position(hopPhase)
    {
        for (size_t v = 0; v < NumVoices; ++v)
        {
            m_voices[v] = std::make_unique<detail::PitchShiftVoice>(fftSize, hop);
            m_output[v].assign(hop, 0.f);
        }
    }

    [[nodiscard]] size_t latency() const noexcept
    {
        return m_analysis.size();
    }

    /// Takes effect at the next hop.
    void setSemitones(const size_t voice, const float semitones) noexcept
    {
        m_semitones[voice] = semitones;
    }

    /// Each output holds at least input.size() samples; one of them may be the input buffer.
    void processBlock(const std::span<const float> input,
                      const std::array<std::span<float>, NumVoices>& outputs) noexcept
    {
        size_t done = 0;
        while (done < input.size())
        {
            const size_t count = std::min(input.size() - done, m_input.size() - m_position);
            std::copy_n(input.data() + done, count, m_input.data() + m_position);
            for (size_t v = 0; v < NumVoices; ++v)
            {
                std::copy_n(m_output[v].data() + m_position, count, outputs[v].data() + done);
            }
            done += count;
            advance(count);
        }
    }

    /// Back to the state after construction, the shifts stay.
    void reset() noexcept
    {
        m_analysis.reset();
        for (size_t v = 0; v < NumVoices; ++v)
        {
            m_voices[v]->reset();
            std::ranges::fill(m_output[v], 0.f);
        }
        std::ranges::fill(m_input, 0.f);
        m_position = m_hopPhase;
    }

  private:
    [[nodiscard]] static size_t validated(const size_t fftSize, const size_t hop, const size_t hopPhase)
    {
        if (hop == 0 || fftSize % hop != 0 || fftSize / hop < kMinFrames || hopPhase >= hop ||
            pffft_is_valid_size(static_cast<int>(fftSize), PFFFT_REAL) == 0)
        {
            throw std::invalid_argument("PhaseVocoderPitchShifter: invalid FFT size, hop or hop phase");
        }
        return fftSize;
    }

    void advance(const size_t count) noexcept
    {
        m_position += count;
        if (m_position < m_input.size())
        {
            return;
        }
        m_position = 0;
        m_analysis.process(m_input);
        for (size_t v = 0; v < NumVoices; ++v)
        {
            m_voices[v]->process(m_analysis, m_semitones[v], m_output[v]);
        }
    }

    detail::SpectralPeakAnalysis m_analysis;
    std::array<std::unique_ptr<detail::PitchShiftVoice>, NumVoices> m_voices;
    std::array<std::vector<float>, NumVoices> m_output;
    std::array<float, NumVoices> m_semitones{};
    std::vector<float> m_input;
    size_t m_hopPhase;
    size_t m_position;
};

} // namespace AbacDsp
