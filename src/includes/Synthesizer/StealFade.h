#pragma once

#include <array>
#include <cmath>
#include <concepts>
#include <cstddef>
#include <numbers>

namespace AbacDsp
{

/**
 * @ingroup generators
 * @brief Plays the end of stolen voices: a stereo ring buffer that takes the next FadeSamples of a voice, faded to 0,
 * and gives them back block by block like one more voice.
 *
 * A stolen voice can so start its new note at once and from zero, while its old sound goes on from the very next
 * sample. Fades that overlap add up, so any number of voices can be stolen at any time. The fade is half a raised
 * cosine: 1 at the first sample, 0 at the end, flat at both. add() renders all FadeSamples at once, so the cost of a
 * steal falls into one moment.
 */
template <size_t BlockSize, size_t FadeSamples>
class StealFade
{
    static_assert(BlockSize > 0 && FadeSamples >= BlockSize && FadeSamples % BlockSize == 0,
                  "the fade is a whole number of blocks");

  public:
    StealFade() noexcept
    {
        for (size_t i = 0; i < FadeSamples; ++i)
        {
            const float position = static_cast<float>(i) / static_cast<float>(FadeSamples);
            m_gain[i] = 0.5f + 0.5f * std::cos(std::numbers::pi_v<float> * position);
        }
    }

    /// @brief Calls render(left, right) once for each block of the fade, to overwrite BlockSize samples each.
    /// The first of them is heard with the next play().
    template <std::invocable<float*, float*> Render>
    void add(Render&& render) noexcept
    {
        std::array<float, BlockSize> left{};
        std::array<float, BlockSize> right{};
        for (size_t block = 0; block < kBlocks; ++block)
        {
            render(left.data(), right.data());
            const size_t gainStart = block * BlockSize;
            const size_t start = ((m_block + block) % kBlocks) * BlockSize;
            for (size_t i = 0; i < BlockSize; ++i)
            {
                m_left[start + i] += left[i] * m_gain[gainStart + i];
                m_right[start + i] += right[i] * m_gain[gainStart + i];
            }
        }
        m_blocksLeft = kBlocks;
    }

    /// @brief Adds the next BlockSize samples to left and right; does nothing while no fade is playing.
    void play(float* left, float* right) noexcept
    {
        if (!isActive())
        {
            return;
        }
        const size_t start = m_block * BlockSize;
        for (size_t i = 0; i < BlockSize; ++i)
        {
            left[i] += m_left[start + i];
            right[i] += m_right[start + i];
            m_left[start + i] = 0.f;
            m_right[start + i] = 0.f;
        }
        m_block = (m_block + 1) % kBlocks;
        --m_blocksLeft;
    }

    [[nodiscard]] bool isActive() const noexcept
    {
        return m_blocksLeft > 0;
    }

    void reset() noexcept
    {
        m_left.fill(0.f);
        m_right.fill(0.f);
        m_block = 0;
        m_blocksLeft = 0;
    }

  private:
    static constexpr size_t kBlocks{FadeSamples / BlockSize};

    std::array<float, FadeSamples> m_gain{};
    std::array<float, FadeSamples> m_left{};
    std::array<float, FadeSamples> m_right{};
    size_t m_block{0};
    size_t m_blocksLeft{0};
};

}
