#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <variant>

#include "BirdDefinition.h"

/// A syllable from the bird's library, by index.
struct SyllableRef
{
    size_t index{0};
};

using BirdElement = std::variant<SyllableRef, NoiseSpec, BeakSpec>;

/// One element to start at an absolute output sample, with the modifiers of this occurrence. The seed decides all
/// random parts of the occurrence (noise, beak hit times); BirdEngine::push() draws one when it is unset.
struct BirdEvent
{
    uint64_t startSample{0};
    BirdElement element{};
    ElementModifiers modifiers{};
    std::optional<uint64_t> seed{};
};

/**
 * Fixed-capacity queue of scheduled elements, kept in start order (events with the same start keep their push order,
 * which decides which one writes the tract tracks). push() drops the event when the queue is full; no allocation.
 */
template <size_t Capacity = 64>
class BirdEventQueue
{
  public:
    [[nodiscard]] bool push(const BirdEvent& event) noexcept
    {
        if (m_count == Capacity)
        {
            return false;
        }
        size_t i{m_count};
        while (i > 0 && m_events[i - 1].startSample > event.startSample)
        {
            m_events[i] = m_events[i - 1];
            --i;
        }
        m_events[i] = event;
        ++m_count;
        return true;
    }

    /// The earliest event starting before endSample, removed from the queue.
    [[nodiscard]] std::optional<BirdEvent> popDue(const uint64_t endSample) noexcept
    {
        if (m_count == 0 || m_events[0].startSample >= endSample)
        {
            return std::nullopt;
        }
        BirdEvent due{m_events[0]};
        for (size_t i = 1; i < m_count; ++i)
        {
            m_events[i - 1] = m_events[i];
        }
        --m_count;
        return due;
    }

    [[nodiscard]] std::optional<uint64_t> nextStart() const noexcept
    {
        return m_count == 0 ? std::nullopt : std::optional<uint64_t>{m_events[0].startSample};
    }

    [[nodiscard]] size_t size() const noexcept
    {
        return m_count;
    }

    void clear() noexcept
    {
        m_count = 0;
    }

  private:
    std::array<BirdEvent, Capacity> m_events{};
    size_t m_count{0};
};
