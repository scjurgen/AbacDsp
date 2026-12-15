#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>

#include "Numbers/Random.h"

namespace AbacDsp
{

/**
 * @ingroup generators
 * @brief The jolts of a spring tank when its amplifier is kicked: half-sine pulses to add at the tank's input.
 *
 * An episode is a main bump (kMainStrength, random sign), 0 to kMaxRattles rattles (kRattleDelay later,
 * kRattleStrength of it) and one rock back (kRockBackDelay later, opposite sign), each a half-sine of kPulseSeconds.
 * The shape is chosen by listening. next() returns the running pulses' sum in units of a full jolt.
 *
 * kick() starts an episode: running pulses end as they are, waiting pulses of the previous episode are dropped.
 * The draws come from a seeded Random (the same episodes everywhere); reset() reseeds. Real-time safe.
 * @see R. Elliott, "Care and Feeding of Spring Reverb Tanks" (tanks need protection against vibration)
 */
class TankKick
{
  public:
    struct Range
    {
        float low;
        float high;
    };

    struct Pulse
    {
        uint64_t start;
        uint64_t length;
        float strength;
    };

    static constexpr Range kMainStrength{0.6f, 1.0f};
    static constexpr size_t kMaxRattles{2};
    static constexpr Range kRattleDelay{0.020f, 0.060f};
    static constexpr Range kRattleStrength{0.15f, 0.35f};
    static constexpr Range kRockBackDelay{0.3f, 0.6f};
    static constexpr Range kRockBackStrength{0.2f, 0.4f};
    static constexpr Range kPulseSeconds{0.003f, 0.008f};
    /// Pulses of one episode: the main bump, the rattles, the rock back.
    static constexpr size_t kEpisodePulses{2 + kMaxRattles};
    /// Room for a new episode plus the running pulses of the one before.
    static constexpr size_t kMaxPulses{2 * kEpisodePulses};

    explicit TankKick(const float sampleRate, const uint64_t seedValue = Random::kDefaultSeed) noexcept
        : m_sampleRate{sampleRate}
        , m_seed{seedValue}
        , m_random{seedValue}
    {
    }

    void setSampleRate(const float sampleRate) noexcept
    {
        m_sampleRate = sampleRate;
    }

    /// Drops every pulse and reseeds: the next kicks repeat those after construction.
    void reset() noexcept
    {
        m_random.seed(m_seed);
        m_count = 0;
        m_time = 0;
    }

    /// Starts an episode at the next sample.
    void kick() noexcept
    {
        size_t kept = 0;
        for (size_t i = 0; i < m_count; ++i)
        {
            if (m_pulses[i].start < m_time)
            {
                m_pulses[kept++] = m_pulses[i];
            }
        }
        m_count = kept;
        const float main = draw(kMainStrength) * (m_random.uniform() < 0.5f ? -1.0f : 1.0f);
        add(0.0f, main);
        const auto rattles = static_cast<size_t>(m_random.uniform() * static_cast<float>(kMaxRattles + 1));
        for (size_t i = 0; i < rattles && i < kMaxRattles; ++i)
        {
            const float delay = draw(kRattleDelay);
            const float sign = m_random.uniform() < 0.5f ? -1.0f : 1.0f;
            add(delay, std::abs(main) * draw(kRattleStrength) * sign);
        }
        const float delay = draw(kRockBackDelay);
        add(delay, -main * draw(kRockBackStrength));
    }

    [[nodiscard]] float next() noexcept
    {
        float sum = 0.0f;
        size_t kept = 0;
        for (size_t i = 0; i < m_count; ++i)
        {
            const Pulse& p = m_pulses[i];
            if (m_time >= p.start + p.length)
            {
                continue;
            }
            if (m_time >= p.start)
            {
                const auto phase = static_cast<float>(m_time - p.start) / static_cast<float>(p.length);
                sum += p.strength * std::sin(std::numbers::pi_v<float> * phase);
            }
            m_pulses[kept++] = p;
        }
        m_count = kept;
        ++m_time;
        return sum;
    }

    /// True while a pulse is running or waiting.
    [[nodiscard]] bool active() const noexcept
    {
        return m_count != 0;
    }

    /// Number of pulses running or waiting (for tests).
    [[nodiscard]] size_t pulseCount() const noexcept
    {
        return m_count;
    }

    /// A running or waiting pulse; start and length in samples, start counted from the last reset().
    [[nodiscard]] const Pulse& pulse(const size_t index) const noexcept
    {
        return m_pulses[index];
    }

    /// Samples since the last reset().
    [[nodiscard]] uint64_t time() const noexcept
    {
        return m_time;
    }

  private:
    [[nodiscard]] float draw(const Range& range) noexcept
    {
        return range.low + (range.high - range.low) * m_random.uniform();
    }

    void add(const float delaySeconds, const float strength) noexcept
    {
        if (m_count == kMaxPulses)
        {
            return;
        }
        const auto length = static_cast<uint64_t>(std::lround(draw(kPulseSeconds) * m_sampleRate));
        m_pulses[m_count++] = {m_time + static_cast<uint64_t>(std::lround(delaySeconds * m_sampleRate)),
                               length > 1 ? length : 2, strength};
    }

    float m_sampleRate;
    uint64_t m_seed;
    Random m_random;
    std::array<Pulse, kMaxPulses> m_pulses{};
    size_t m_count{0};
    uint64_t m_time{0};
};

}
