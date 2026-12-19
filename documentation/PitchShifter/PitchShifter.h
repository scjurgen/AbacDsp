#pragma once

// Phase vocoder pitch shifter: one analysis stage feeds any number of synthesis stages.
// Time stretch by phase accumulation + overlap-add, then resample back to the block size.
//
// Based on Flanagan and Golden 1966, Dolson 1986, Laroche and Dolson 1999, Puckette 1995, Zoelzer DAFX.
//
// DC and Nyquist bins are discarded (irrelevant for the target material, a guitar).

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstddef>
#include <numeric>
#include <pffft.hpp>
#include <span>
#include <stdexcept>
#include <type_traits>
#include <vector>

#include "Numbers/FastTrig.h"

namespace khans
{

template <typename T>
inline constexpr bool isSupportedSample = std::is_same_v<T, float> || std::is_same_v<T, double>;

template <typename T>
inline constexpr T pi = static_cast<T>(3.14159265358979323846264338327950288);

template <typename T>
inline constexpr T twoPi = static_cast<T>(2) * pi<T>;

/// Largest supported shift. It bounds the overlap-add buffer: the synthesis hop is at most 4x the analysis hop.
inline constexpr double maxShiftSemitones = 24.0;

template <typename T>
std::vector<T> hannWindow(const std::size_t size)
{
    std::vector<T> window(size);
    const T step = twoPi<T> / static_cast<T>(size - 1);
    std::size_t n = 0;
    std::generate(window.begin(), window.end(), [&n, step]()
                  { return static_cast<T>(0.5) * (static_cast<T>(1) - std::cos(step * static_cast<T>(n++))); });
    return window;
}

template <typename T>
int validatedFftSize(const std::size_t hop, const std::size_t frames)
{
    const auto size = static_cast<int>(hop * frames);
    if (hop == 0 || frames == 0 || !pffft::Fft<T>::isValidSize(size))
    {
        throw std::invalid_argument("PitchShifter: hop * frames is not a valid pffft real transform size");
    }
    return size;
}

template <typename T>
[[nodiscard]] T wrapPhase(const T phase) noexcept
{
    return phase - twoPi<T> * std::round(phase / twoPi<T>);
}

/// A local maximum of the magnitude and the bins nearer to it than to the next one.
template <typename T>
struct Peak
{
    std::size_t bin;
    std::size_t last; ///< last bin of the region, which starts after the region before
    T advance;        ///< phase of this frame less that of the frame before, -pi .. pi
    T frequency;      ///< instantaneous, radians per sample
};

template <typename T>
class PSAnalysis
{
    static_assert(isSupportedSample<T>, "PSAnalysis supports float and double");

  public:
    using Spectrum = pffft::AlignedVector<typename pffft::Fft<T>::Complex>;

    /// @param hop    block size, the analysis hop
    /// @param frames number of overlapping frames, the FFT size is hop * frames
    PSAnalysis(const std::size_t hop, const std::size_t frames)
        : m_hop(hop)
        , m_frames(frames)
        , m_size(hop * frames)
        , m_bins(m_size / 2)
        , m_fft(validatedFftSize<T>(hop, frames))
        , m_history(m_size, T{0})
        , m_window(hannWindow<T>(m_size))
        , m_frame(m_fft.valueVector())
        , m_spectrum(m_fft.spectrumVector())
        , m_previous(m_fft.spectrumVector())
        , m_power(m_bins, T{0})
        , m_crossReal(m_bins, T{0})
        , m_crossImag(m_bins, T{0})
    {
        // a phase of zero before the first frame
        std::fill(m_spectrum.begin(), m_spectrum.end(), std::complex<T>{T{1}, T{0}});
        m_peaks.reserve(m_bins);
    }

    PSAnalysis(const PSAnalysis&) = delete;
    PSAnalysis& operator=(const PSAnalysis&) = delete;

    /// Push one block of hop() samples and analyse the last size() samples.
    template <typename In>
    void process(const In* block)
    {
        std::copy(m_history.begin() + static_cast<std::ptrdiff_t>(m_hop), m_history.end(), m_history.begin());
        std::copy(block, block + m_hop, m_history.end() - static_cast<std::ptrdiff_t>(m_hop));
        analyse();
    }

    [[nodiscard]] std::size_t hop() const noexcept
    {
        return m_hop;
    }
    [[nodiscard]] std::size_t frames() const noexcept
    {
        return m_frames;
    }
    [[nodiscard]] std::size_t size() const noexcept
    {
        return m_size;
    }
    [[nodiscard]] std::size_t bins() const noexcept
    {
        return m_bins;
    }

    /// Spectrum of the latest frame, bin 0 holds DC and Nyquist packed by pffft.
    [[nodiscard]] const Spectrum& spectrum() const noexcept
    {
        return m_spectrum;
    }
    /// Peaks of the latest frame in ascending order, their regions cover bins 1 .. bins() - 1.
    [[nodiscard]] std::span<const Peak<T>> peaks() const noexcept
    {
        return m_peaks;
    }

  private:
    void analyse()
    {
        std::transform(m_history.begin(), m_history.end(), m_window.begin(), m_frame.begin(), std::multiplies<T>());
        m_previous.swap(m_spectrum);
        m_fft.forward(m_frame.data(), m_spectrum.data());
        for (std::size_t k = 1; k < m_bins; ++k)
        {
            m_power[k] = std::norm(m_spectrum[k]);
        }
        findPeaks();
        measurePeaks();
    }

    /// Local maxima of the power, each with this bin times the conjugate of the frame before
    void findPeaks()
    {
        m_peaks.clear();
        for (std::size_t k = 1; k < m_bins; ++k)
        {
            const T right = k + 1 < m_bins ? m_power[k + 1] : T{0};
            if (m_power[k] > m_power[k - 1] && m_power[k] >= right)
            {
                if (!m_peaks.empty())
                {
                    m_peaks.back().last = (m_peaks.back().bin + k) / 2;
                }
                const auto cross = m_spectrum[k] * std::conj(m_previous[k]);
                m_crossReal[m_peaks.size()] = cross.real();
                m_crossImag[m_peaks.size()] = cross.imag();
                m_peaks.push_back({k, m_bins - 1, T{0}, T{0}});
            }
        }
    }

    void measurePeaks() noexcept
    {
        // the angle of the cross product is the phase advance
        for (std::size_t n = 0; n < m_peaks.size(); ++n)
        {
            if constexpr (std::is_same_v<T, float>)
            {
                m_peaks[n].advance = AbacDsp::fastAtan2(m_crossImag[n], m_crossReal[n]);
            }
            else
            {
                m_peaks[n].advance = std::atan2(m_crossImag[n], m_crossReal[n]);
            }
        }
        const T binWidth = twoPi<T> / static_cast<T>(m_size);
        const T hop = static_cast<T>(m_hop);
        for (auto& peak : m_peaks)
        {
            const T expected = binWidth * static_cast<T>(peak.bin);
            T deviation = peak.advance - expected * hop;
            deviation -= twoPi<T> * std::floor((deviation + pi<T>) / twoPi<T>);
            peak.frequency = expected + deviation / hop;
        }
    }

    std::size_t m_hop;
    std::size_t m_frames;
    std::size_t m_size;
    std::size_t m_bins;
    pffft::Fft<T> m_fft;
    std::vector<T> m_history; // the last m_size input samples
    std::vector<T> m_window;  // Hann window
    pffft::AlignedVector<T> m_frame;
    Spectrum m_spectrum;
    Spectrum m_previous; // of the frame before
    std::vector<T> m_power;
    std::vector<T> m_crossReal; // per peak
    std::vector<T> m_crossImag;
    std::vector<Peak<T>> m_peaks;
};

template <typename T>
class PSSynthesis
{
    static_assert(isSupportedSample<T>, "PSSynthesis supports float and double");

  public:
    /// hop and frames must match the PSAnalysis that drives this stage
    PSSynthesis(const std::size_t hop, const std::size_t frames)
        : m_hop(hop)
        , m_size(hop * frames)
        , m_bins(m_size / 2)
        , m_fft(validatedFftSize<T>(hop, frames))
        , m_window(hannWindow<T>(m_size))
        , m_hops(frames, hop)
        , m_angle(m_bins, T{0})
        , m_turn(m_bins, T{0})
        , m_rotation(m_bins)
        , m_spectrum(m_fft.spectrumVector())
        , m_frame(m_fft.valueVector())
        , m_overlapAdd(m_size + (frames - 1) * maxHop() + 1, T{0})
        , m_output(hop, T{0})
    {
        std::fill(m_spectrum.begin(), m_spectrum.end(), std::complex<T>{});
    }

    PSSynthesis(const PSSynthesis&) = delete;
    PSSynthesis& operator=(const PSSynthesis&) = delete;

    /// Synthesise the next hop() output samples from the latest analysis.
    /// @param semitones shift, clamped to +-maxShiftSemitones
    void process(const PSAnalysis<T>& analysis, const T semitones)
    {
        const T clamped = std::clamp(semitones, static_cast<T>(-maxShiftSemitones), static_cast<T>(maxShiftSemitones));
        const double exactHop = static_cast<double>(m_hop) * std::exp2(static_cast<double>(clamped) / 12.0);
        // Frames start on whole samples: the output is read at the exact ratio from a fractional position
        const double lead = m_fraction; // read position minus frame start, -0.5 .. 0.5
        m_fraction += exactHop;
        const auto newHop = static_cast<std::size_t>(std::lround(m_fraction));
        m_fraction -= static_cast<double>(newHop);

        // distance of this frame from the one before, chosen with that frame
        const std::size_t distance = m_hops.back();
        std::rotate(m_hops.begin(), m_hops.begin() + 1, m_hops.end());
        m_hops.back() = newHop;

        // the newest frame starts after the hops of all older frames
        const std::size_t offset = std::accumulate(m_hops.begin(), m_hops.end() - 1, std::size_t{0});
        const std::size_t length = offset + m_size;

        // bins from here on would land above Nyquist
        const auto limit = static_cast<std::size_t>(std::ceil(static_cast<double>(m_bins * m_hop) / exactHop));
        synthesiseFrame(analysis, distance, std::min(limit, m_bins));
        addFrame(offset, static_cast<T>(exactHop));
        resample(static_cast<T>(offset) + static_cast<T>(lead), static_cast<T>(exactHop / static_cast<double>(m_hop)));

        // the oldest hop is complete, drop it
        const std::size_t consumed = m_hops.front();
        const auto end = m_overlapAdd.begin() + static_cast<std::ptrdiff_t>(length);
        std::copy(m_overlapAdd.begin() + static_cast<std::ptrdiff_t>(consumed), end, m_overlapAdd.begin());
        std::fill(end - static_cast<std::ptrdiff_t>(consumed), end, T{0});
    }

    [[nodiscard]] const std::vector<T>& output() const noexcept
    {
        return m_output;
    }

  private:
    [[nodiscard]] std::size_t maxHop() const
    {
        return static_cast<std::size_t>(std::ceil(static_cast<double>(m_hop) * std::exp2(maxShiftSemitones / 12.0)));
    }

    /// Identity phase locking (Laroche and Dolson 1999): the phase of each peak advances with its true frequency
    /// and its region keeps the phase relation to it, so the region is the analysis turned by one angle.
    void synthesiseFrame(const PSAnalysis<T>& analysis, const std::size_t distance, const std::size_t limit)
    {
        takeTurns(analysis.peaks(), static_cast<T>(distance));
        std::fill(m_spectrum.begin(), m_spectrum.end(), std::complex<T>{}); // DC, Nyquist and silent bins
        rotateRegions(analysis);
        std::fill(m_spectrum.begin() + static_cast<std::ptrdiff_t>(limit), m_spectrum.end(), std::complex<T>{});
        m_fft.inverse(m_spectrum.data(), m_frame.data());
    }

    // All turns before any m_angle is written: a later peak can need the old angle of a bin in an earlier region
    void takeTurns(const std::span<const Peak<T>> peaks, const T distance) noexcept
    {
        for (std::size_t i = 0; i < peaks.size(); ++i)
        {
            const Peak<T>& peak = peaks[i];
            m_turn[i] = wrapPhase(m_angle[peak.bin] + distance * peak.frequency - peak.advance);
        }
        for (std::size_t i = 0; i < peaks.size(); ++i)
        {
            if constexpr (std::is_same_v<T, float>)
            {
                const auto [sine, cosine] = AbacDsp::fastSinCos(m_turn[i]);
                m_rotation[i] = {cosine, sine};
            }
            else
            {
                m_rotation[i] = {std::cos(m_turn[i]), std::sin(m_turn[i])};
            }
        }
    }

    void rotateRegions(const PSAnalysis<T>& analysis) noexcept
    {
        const auto& source = analysis.spectrum();
        const auto peaks = analysis.peaks();
        std::size_t k = 1;
        for (std::size_t i = 0; i < peaks.size(); ++i)
        {
            const T re = m_rotation[i].real();
            const T im = m_rotation[i].imag();
            for (; k <= peaks[i].last; ++k)
            {
                // written out: std::complex multiplication checks for NaN and does not vectorise
                const T x = source[k].real();
                const T y = source[k].imag();
                m_spectrum[k] = {x * re - y * im, x * im + y * re};
                m_angle[k] = m_turn[i];
            }
        }
    }

    void addFrame(const std::size_t offset, const T exactHop)
    {
        // inverse(forward(x)) = N * x, and the squared Hann windows overlap-add to 3/8 * N / hop
        const T scale = static_cast<T>(8) * exactHop / (static_cast<T>(3) * static_cast<T>(m_size * m_size));
        std::transform(m_frame.begin(), m_frame.end(), m_window.begin(), m_frame.begin(),
                       [scale](const T q, const T w) { return q * w * scale; });
        const auto target = m_overlapAdd.begin() + static_cast<std::ptrdiff_t>(offset);
        std::transform(m_frame.begin(), m_frame.end(), target, target, std::plus<T>());
    }

    /// Read m_hop samples of the stretched signal, ratio samples apart, by linear interpolation.
    void resample(const T start, const T ratio)
    {
        std::size_t n = 0;
        std::generate(m_output.begin(), m_output.end(),
                      [this, &n, start, ratio]()
                      {
                          const T position = start + static_cast<T>(n++) * ratio;
                          const auto index = static_cast<std::size_t>(position);
                          const T fraction = position - static_cast<T>(index);
                          return m_overlapAdd[index] + (m_overlapAdd[index + 1] - m_overlapAdd[index]) * fraction;
                      });
    }

    std::size_t m_hop;
    std::size_t m_size;
    std::size_t m_bins;
    pffft::Fft<T> m_fft;
    std::vector<T> m_window;
    std::vector<std::size_t> m_hops;         // the hops of the last few frames, newest last
    std::vector<T> m_angle;                  // per bin: what the last frame turned the analysis phase by
    std::vector<T> m_turn;                   // per peak of this frame
    std::vector<std::complex<T>> m_rotation; // cosine and sine of m_turn
    pffft::AlignedVector<typename pffft::Fft<T>::Complex> m_spectrum;
    pffft::AlignedVector<T> m_frame;
    std::vector<T> m_overlapAdd; // time stretched signal
    std::vector<T> m_output;
    double m_fraction{0.0}; // exact position of the newest frame minus its whole sample
};

} // namespace khans
