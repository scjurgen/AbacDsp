#pragma once

#include <algorithm>
#include <cstddef>
#include <span>
#include <vector>

namespace AbacDsp
{

/// @ingroup analysis
/// @brief The extreme values of a stretch of a signal.
struct WaveformRange
{
    float min{0.f};
    float max{0.f};
};

/// @ingroup analysis
/// @brief First sample of a column when `length` samples are split into `columns` columns of near equal size; column
/// `columns` gives `length`.
[[nodiscard]] constexpr size_t columnStart(const size_t column, const size_t length, const size_t columns) noexcept
{
    return column * length / columns;
}

/// @ingroup analysis
/// @brief Minimum and maximum of each of `columns` consecutive stretches of the signal, the data of a waveform plot.
/// Every sample is in one column; with more columns than samples neighbours repeat a sample. An empty signal gives 0.
[[nodiscard]] inline std::vector<WaveformRange> waveformOverview(const std::span<const float> signal,
                                                                 const size_t columns)
{
    std::vector<WaveformRange> result(columns);
    if (signal.empty())
    {
        return result;
    }
    for (size_t column = 0; column < columns; ++column)
    {
        const auto first = columnStart(column, signal.size(), columns);
        const auto last = std::max(first + 1, columnStart(column + 1, signal.size(), columns));
        const auto [low, high] = std::ranges::minmax(signal.subspan(first, last - first));
        result[column] = {low, high};
    }
    return result;
}

} // namespace AbacDsp
