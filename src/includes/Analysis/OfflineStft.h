#pragma once

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <optional>
#include <span>
#include <vector>

#include "Analysis/FftMisc.h"
#include "Analysis/WaveformOverview.h"

namespace AbacDsp
{

/**
 * @ingroup analysis
 * @brief Spectrogram of a whole signal in a fixed number of columns, in dB re a full-scale sine centred on a bin.
 *
 * Hann-windowed frames of fftLength samples, a quarter of it apart; frame i is centred on sample i * hop and reads 0
 * outside the signal, so a column shows what happens at its own time. A column holds, per bin, the maximum of the
 * frames centred inside it, so a short event stays visible however long the signal is. A column without a frame centre
 * takes the nearest frame. There are fftLength / 2 bins, bin k at k * sampleRate / fftLength.
 *
 * Columns are computed one by one, so that the caller can stop between two. Asking for them in rising order computes
 * each frame once. The signal is viewed, not copied, and must outlive the object. Construction allocates.
 * @see https://ccrma.stanford.edu/~jos/sasp/Short_Time_Fourier_Transform.html
 * @see https://ccrma.stanford.edu/~jos/sasp/Hann_Hanning_Raised_Cosine.html
 */
class OfflineStft
{
  public:
    /// The level of a bin that holds nothing.
    static constexpr float silenceDb{-200.f};

    OfflineStft(const std::span<const float> signal, const size_t fftLength, const size_t columns)
        : m_signal{signal}
        , m_columns{columns}
        , m_hop{fftLength / 4}
        , m_fft{fftLength}
        , m_frame(fftLength)
        , m_magnitudes(fftLength / 2)
    {
        assert(columns > 0 && fftLength >= 4 && (fftLength & (fftLength - 1)) == 0);
    }

    [[nodiscard]] size_t columns() const noexcept
    {
        return m_columns;
    }

    [[nodiscard]] size_t bins() const noexcept
    {
        return m_magnitudes.size();
    }

    /// Writes bins() levels of one column into `levelsDb`.
    void computeColumn(const size_t column, const std::span<float> levelsDb)
    {
        assert(column < m_columns && levelsDb.size() >= bins());
        const auto output = levelsDb.first(bins());
        std::ranges::fill(output, silenceDb);
        if (m_signal.empty())
        {
            return;
        }
        const auto [first, last] = framesOf(column);
        for (size_t frame = first; frame <= last; ++frame)
        {
            transform(frame);
            std::ranges::transform(output, m_magnitudes, output.begin(),
                                   [](const float db, const float magnitude) { return std::max(db, toDb(magnitude)); });
        }
    }

  private:
    struct FrameRange
    {
        size_t first;
        size_t last;
    };

    /// The magnitude of a full-scale sine on a bin: half for the Hann window, half for the negative frequency.
    static constexpr float fullScaleSineMagnitude{0.25f};

    [[nodiscard]] static float toDb(const float magnitude) noexcept
    {
        return std::max(silenceDb, 20.f * std::log10(magnitude / fullScaleSineMagnitude));
    }

    [[nodiscard]] FrameRange framesOf(const size_t column) const noexcept
    {
        const size_t begin = columnStart(column, m_signal.size(), m_columns);
        const size_t end = columnStart(column + 1, m_signal.size(), m_columns);
        const size_t lastFrame = (m_signal.size() - 1) / m_hop;
        const size_t first = (begin + m_hop - 1) / m_hop;
        if (first * m_hop >= end)
        {
            const size_t nearest = std::min(lastFrame, (begin + end + m_hop) / (2 * m_hop));
            return {nearest, nearest};
        }
        return {first, (end - 1) / m_hop};
    }

    void transform(const size_t frame)
    {
        if (m_transformed == frame)
        {
            return;
        }
        const auto length = static_cast<std::ptrdiff_t>(m_frame.size());
        const auto start = static_cast<std::ptrdiff_t>(frame * m_hop) - length / 2;
        const auto from = std::max<std::ptrdiff_t>(0, start);
        const auto to = std::min(static_cast<std::ptrdiff_t>(m_signal.size()), start + length);
        std::ranges::fill(m_frame, 0.f);
        std::copy(m_signal.begin() + from, m_signal.begin() + to, m_frame.begin() + (from - start));
        m_fft.compute(m_frame, m_magnitudes);
        m_transformed = frame;
    }

    std::span<const float> m_signal;
    size_t m_columns;
    size_t m_hop;
    HannWindowMagnitudesFft m_fft;
    std::vector<float> m_frame;
    std::vector<float> m_magnitudes;
    std::optional<size_t> m_transformed{};
};

} // namespace AbacDsp
