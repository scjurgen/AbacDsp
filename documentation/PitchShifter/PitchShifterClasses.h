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
        : hop_(hop)
        , frames_(frames)
        , size_(hop * frames)
        , bins_(size_ / 2)
        , fft_(validatedFftSize<T>(hop, frames))
        , history_(size_, T{0})
        , window_(hannWindow<T>(size_))
        , frame_(fft_.valueVector())
        , spectrum_(fft_.spectrumVector())
        , previous_(fft_.spectrumVector())
        , power_(bins_, T{0})
        , crossReal_(bins_, T{0})
        , crossImag_(bins_, T{0})
    {
        // a phase of zero before the first frame
        std::fill(spectrum_.begin(), spectrum_.end(), std::complex<T>{T{1}, T{0}});
        peaks_.reserve(bins_);
    }

    PSAnalysis(const PSAnalysis&) = delete;
    PSAnalysis& operator=(const PSAnalysis&) = delete;

    /// Push one block of hop() samples and analyse the last size() samples.
    template <typename In>
    void process(const In* block)
    {
        std::copy(history_.begin() + static_cast<std::ptrdiff_t>(hop_), history_.end(), history_.begin());
        std::copy(block, block + hop_, history_.end() - static_cast<std::ptrdiff_t>(hop_));
        analyse();
    }

    [[nodiscard]] std::size_t hop() const noexcept
    {
        return hop_;
    }
    [[nodiscard]] std::size_t frames() const noexcept
    {
        return frames_;
    }
    [[nodiscard]] std::size_t size() const noexcept
    {
        return size_;
    }
    [[nodiscard]] std::size_t bins() const noexcept
    {
        return bins_;
    }

    /// Spectrum of the latest frame, bin 0 holds DC and Nyquist packed by pffft.
    [[nodiscard]] const Spectrum& spectrum() const noexcept
    {
        return spectrum_;
    }
    /// Peaks of the latest frame in ascending order, their regions cover bins 1 .. bins() - 1.
    [[nodiscard]] std::span<const Peak<T>> peaks() const noexcept
    {
        return peaks_;
    }

  private:
    void analyse()
    {
        std::transform(history_.begin(), history_.end(), window_.begin(), frame_.begin(), std::multiplies<T>());
        previous_.swap(spectrum_);
        fft_.forward(frame_.data(), spectrum_.data());
        for (std::size_t k = 1; k < bins_; ++k)
        {
            power_[k] = std::norm(spectrum_[k]);
        }
        findPeaks();
        measurePeaks();
    }

    /// Local maxima of the power, each with this bin times the conjugate of the frame before
    void findPeaks()
    {
        peaks_.clear();
        for (std::size_t k = 1; k < bins_; ++k)
        {
            const T right = k + 1 < bins_ ? power_[k + 1] : T{0};
            if (power_[k] > power_[k - 1] && power_[k] >= right)
            {
                if (!peaks_.empty())
                {
                    peaks_.back().last = (peaks_.back().bin + k) / 2;
                }
                const auto cross = spectrum_[k] * std::conj(previous_[k]);
                crossReal_[peaks_.size()] = cross.real();
                crossImag_[peaks_.size()] = cross.imag();
                peaks_.push_back({k, bins_ - 1, T{0}, T{0}});
            }
        }
    }

    void measurePeaks() noexcept
    {
        // the angle of the cross product is the phase advance
        for (std::size_t n = 0; n < peaks_.size(); ++n)
        {
            if constexpr (std::is_same_v<T, float>)
            {
                peaks_[n].advance = AbacDsp::fastAtan2(crossImag_[n], crossReal_[n]);
            }
            else
            {
                peaks_[n].advance = std::atan2(crossImag_[n], crossReal_[n]);
            }
        }
        const T binWidth = twoPi<T> / static_cast<T>(size_);
        const T hop = static_cast<T>(hop_);
        for (auto& peak : peaks_)
        {
            const T expected = binWidth * static_cast<T>(peak.bin);
            T deviation = peak.advance - expected * hop;
            deviation -= twoPi<T> * std::floor((deviation + pi<T>) / twoPi<T>);
            peak.frequency = expected + deviation / hop;
        }
    }

    std::size_t hop_;
    std::size_t frames_;
    std::size_t size_;
    std::size_t bins_;
    pffft::Fft<T> fft_;
    std::vector<T> history_; // the last size_ input samples
    std::vector<T> window_;  // Hann window
    pffft::AlignedVector<T> frame_;
    Spectrum spectrum_;
    Spectrum previous_; // of the frame before
    std::vector<T> power_;
    std::vector<T> crossReal_; // per peak
    std::vector<T> crossImag_;
    std::vector<Peak<T>> peaks_;
};

template <typename T>
class PSSynthesis
{
    static_assert(isSupportedSample<T>, "PSSynthesis supports float and double");

  public:
    /// hop and frames must match the PSAnalysis that drives this stage
    PSSynthesis(const std::size_t hop, const std::size_t frames)
        : hop_(hop)
        , size_(hop * frames)
        , bins_(size_ / 2)
        , fft_(validatedFftSize<T>(hop, frames))
        , window_(hannWindow<T>(size_))
        , hops_(frames, hop)
        , angle_(bins_, T{0})
        , turn_(bins_, T{0})
        , rotation_(bins_)
        , spectrum_(fft_.spectrumVector())
        , frame_(fft_.valueVector())
        , overlapAdd_(size_ + (frames - 1) * maxHop() + 1, T{0})
        , output_(hop, T{0})
    {
        std::fill(spectrum_.begin(), spectrum_.end(), std::complex<T>{});
    }

    PSSynthesis(const PSSynthesis&) = delete;
    PSSynthesis& operator=(const PSSynthesis&) = delete;

    /// Synthesise the next hop() output samples from the latest analysis.
    /// @param semitones shift, clamped to +-maxShiftSemitones
    void process(const PSAnalysis<T>& analysis, const T semitones)
    {
        const T clamped = std::clamp(semitones, static_cast<T>(-maxShiftSemitones), static_cast<T>(maxShiftSemitones));
        const double exactHop = static_cast<double>(hop_) * std::exp2(static_cast<double>(clamped) / 12.0);
        // Frames start on whole samples: the output is read at the exact ratio from a fractional position
        const double lead = fraction_; // read position minus frame start, -0.5 .. 0.5
        fraction_ += exactHop;
        const auto newHop = static_cast<std::size_t>(std::lround(fraction_));
        fraction_ -= static_cast<double>(newHop);

        // distance of this frame from the one before, chosen with that frame
        const std::size_t distance = hops_.back();
        std::rotate(hops_.begin(), hops_.begin() + 1, hops_.end());
        hops_.back() = newHop;

        // the newest frame starts after the hops of all older frames
        const std::size_t offset = std::accumulate(hops_.begin(), hops_.end() - 1, std::size_t{0});
        const std::size_t length = offset + size_;

        // bins from here on would land above Nyquist
        const auto limit = static_cast<std::size_t>(std::ceil(static_cast<double>(bins_ * hop_) / exactHop));
        synthesiseFrame(analysis, distance, std::min(limit, bins_));
        addFrame(offset, static_cast<T>(exactHop));
        resample(static_cast<T>(offset) + static_cast<T>(lead), static_cast<T>(exactHop / static_cast<double>(hop_)));

        // the oldest hop is complete, drop it
        const std::size_t consumed = hops_.front();
        const auto end = overlapAdd_.begin() + static_cast<std::ptrdiff_t>(length);
        std::copy(overlapAdd_.begin() + static_cast<std::ptrdiff_t>(consumed), end, overlapAdd_.begin());
        std::fill(end - static_cast<std::ptrdiff_t>(consumed), end, T{0});
    }

    [[nodiscard]] const std::vector<T>& output() const noexcept
    {
        return output_;
    }

  private:
    [[nodiscard]] std::size_t maxHop() const
    {
        return static_cast<std::size_t>(std::ceil(static_cast<double>(hop_) * std::exp2(maxShiftSemitones / 12.0)));
    }

    /// Identity phase locking (Laroche and Dolson 1999): the phase of each peak advances with its true frequency
    /// and its region keeps the phase relation to it, so the region is the analysis turned by one angle.
    void synthesiseFrame(const PSAnalysis<T>& analysis, const std::size_t distance, const std::size_t limit)
    {
        takeTurns(analysis.peaks(), static_cast<T>(distance));
        std::fill(spectrum_.begin(), spectrum_.end(), std::complex<T>{}); // DC, Nyquist and silent bins
        rotateRegions(analysis);
        std::fill(spectrum_.begin() + static_cast<std::ptrdiff_t>(limit), spectrum_.end(), std::complex<T>{});
        fft_.inverse(spectrum_.data(), frame_.data());
    }

    // All turns before any angle_ is written: a later peak can need the old angle of a bin in an earlier region
    void takeTurns(const std::span<const Peak<T>> peaks, const T distance) noexcept
    {
        for (std::size_t i = 0; i < peaks.size(); ++i)
        {
            const Peak<T>& peak = peaks[i];
            turn_[i] = wrapPhase(angle_[peak.bin] + distance * peak.frequency - peak.advance);
        }
        for (std::size_t i = 0; i < peaks.size(); ++i)
        {
            if constexpr (std::is_same_v<T, float>)
            {
                const auto [sine, cosine] = AbacDsp::fastSinCos(turn_[i]);
                rotation_[i] = {cosine, sine};
            }
            else
            {
                rotation_[i] = {std::cos(turn_[i]), std::sin(turn_[i])};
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
            const T re = rotation_[i].real();
            const T im = rotation_[i].imag();
            for (; k <= peaks[i].last; ++k)
            {
                // written out: std::complex multiplication checks for NaN and does not vectorise
                const T x = source[k].real();
                const T y = source[k].imag();
                spectrum_[k] = {x * re - y * im, x * im + y * re};
                angle_[k] = turn_[i];
            }
        }
    }

    void addFrame(const std::size_t offset, const T exactHop)
    {
        // inverse(forward(x)) = N * x, and the squared Hann windows overlap-add to 3/8 * N / hop
        const T scale = static_cast<T>(8) * exactHop / (static_cast<T>(3) * static_cast<T>(size_ * size_));
        std::transform(frame_.begin(), frame_.end(), window_.begin(), frame_.begin(),
                       [scale](const T q, const T w) { return q * w * scale; });
        const auto target = overlapAdd_.begin() + static_cast<std::ptrdiff_t>(offset);
        std::transform(frame_.begin(), frame_.end(), target, target, std::plus<T>());
    }

    /// Read hop_ samples of the stretched signal, ratio samples apart, by linear interpolation.
    void resample(const T start, const T ratio)
    {
        std::size_t n = 0;
        std::generate(output_.begin(), output_.end(),
                      [this, &n, start, ratio]()
                      {
                          const T position = start + static_cast<T>(n++) * ratio;
                          const auto index = static_cast<std::size_t>(position);
                          const T fraction = position - static_cast<T>(index);
                          return overlapAdd_[index] + (overlapAdd_[index + 1] - overlapAdd_[index]) * fraction;
                      });
    }

    std::size_t hop_;
    std::size_t size_;
    std::size_t bins_;
    pffft::Fft<T> fft_;
    std::vector<T> window_;
    std::vector<std::size_t> hops_;         // the hops of the last few frames, newest last
    std::vector<T> angle_;                  // per bin: what the last frame turned the analysis phase by
    std::vector<T> turn_;                   // per peak of this frame
    std::vector<std::complex<T>> rotation_; // cosine and sine of turn_
    pffft::AlignedVector<typename pffft::Fft<T>::Complex> spectrum_;
    pffft::AlignedVector<T> frame_;
    std::vector<T> overlapAdd_; // time stretched signal
    std::vector<T> output_;
    double fraction_{0.0}; // exact position of the newest frame minus its whole sample
};

} // namespace khans
