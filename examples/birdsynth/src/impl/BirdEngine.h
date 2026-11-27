#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <span>
#include <utility>
#include <variant>
#include <vector>

#include "BeakPercussion.h"
#include "BirdAirAbsorption.h"
#include "BirdEnvironment.h"
#include "BirdEqFilter.h"
#include "BirdEventQueue.h"
#include "BirdSources.h"
#include "BirdTract.h"
#include "Filters/Biquad.h"
#include "Numbers/Random.h"
#include "SamplerateConverter/UpDownSampler.h"

inline constexpr size_t kBirdEqTaps{512};
inline constexpr size_t kMaxBirdSyllables{32};
using BirdEq = BirdEqFilter<kBirdEqTaps>;
using SyllableLibrary = std::array<SyllableSpec, kMaxBirdSyllables>;

/// Everything about a bird that has to be computed off the audio thread.
struct PreparedBird
{
    BirdParams params{};
    BirdEq::Taps eqTaps{};
};

/// Resolves the bird and designs its eq (allocates; not on the audio thread).
[[nodiscard]] inline PreparedBird prepareBird(const BirdSpec& spec, const BirdUnit pitchUnit, const float outputRate)
{
    PreparedBird bird{};
    bird.params = resolveBird(spec, pitchUnit);
    bird.eqTaps = BirdEq::design(bird.params.eq.items(), outputRate);
    return bird;
}

/// The oversampled part of a bird before the eq: sources, control tracks and the shared tract.
class BirdVoiceProcessor
{
  public:
    BirdVoiceProcessor(const float internalRate, const size_t factor, const BirdContext& context,
                       const SyllableLibrary& library) noexcept
        : m_factor{factor}
        , m_context{context}
        , m_library{library}
        , m_bank{internalRate}
        , m_tracks{internalRate}
        , m_tract{internalRate}
    {
    }

    void configure(const BirdParams& bird) noexcept
    {
        m_tract.configure(bird);
        m_tracks.configure(bird);
    }

    void reset() noexcept
    {
        m_tract.reset();
        m_tracks.reset();
        m_queue.clear();
    }

    void clearQueue() noexcept
    {
        m_queue.clear();
    }

    [[nodiscard]] bool push(const BirdEvent& event) noexcept
    {
        return m_queue.push(event);
    }

    [[nodiscard]] bool idle() const noexcept
    {
        return m_queue.size() == 0 && m_bank.soundingCount() == 0;
    }

    [[nodiscard]] std::optional<uint64_t> nextStart() const noexcept
    {
        return m_queue.nextStart();
    }

    void processBlock(const std::span<const float>, const std::span<float> out) noexcept
    {
        for (float& sample : out)
        {
            startDue();
            const auto source = m_bank.step();
            const auto [oecHz, gape] = m_tracks.step(source.tracks);
            sample = m_tract.step(source.signal, oecHz, gape);
            ++m_internal;
        }
    }

  private:
    void startDue() noexcept
    {
        while (const auto start = m_queue.nextStart())
        {
            if (*start * m_factor > m_internal)
            {
                return;
            }
            const auto event = m_queue.popDue(UINT64_MAX);
            const uint64_t seed{event->seed.value_or(0)};
            if (const auto* ref = std::get_if<SyllableRef>(&event->element))
            {
                if (ref->index < m_library.size())
                {
                    m_bank.startSyllable(m_library[ref->index], m_context, event->modifiers, seed);
                }
            }
            else if (const auto* noise = std::get_if<NoiseSpec>(&event->element))
            {
                m_bank.startNoise(*noise, m_context, event->modifiers, seed);
            }
        }
    }

    size_t m_factor;
    const BirdContext& m_context;
    const SyllableLibrary& m_library;
    BirdEventQueue<64> m_queue{};
    SourceBank m_bank;
    ControlTracks m_tracks;
    BirdTract m_tract;
    uint64_t m_internal{0};
};

/// The oversampled beak percussion, which bypasses the tract and the eq.
class BirdPercussionProcessor
{
  public:
    BirdPercussionProcessor(const float internalRate, const size_t factor, const BirdContext& context) noexcept
        : m_factor{factor}
        , m_context{context}
        , m_bank{internalRate}
    {
    }

    [[nodiscard]] bool push(const BirdEvent& event) noexcept
    {
        return m_queue.push(event);
    }

    void reset() noexcept
    {
        m_queue.clear();
    }

    [[nodiscard]] std::optional<uint64_t> nextStart() const noexcept
    {
        return m_queue.nextStart();
    }

    void processBlock(const std::span<const float>, const std::span<float> out) noexcept
    {
        for (float& sample : out)
        {
            while (const auto start = m_queue.nextStart())
            {
                if (*start * m_factor > m_internal)
                {
                    break;
                }
                const auto event = m_queue.popDue(UINT64_MAX);
                const uint64_t seed{event->seed.value_or(0)};
                if (const auto* beak = std::get_if<BeakSpec>(&event->element))
                {
                    m_bank.start(*beak, m_context, event->modifiers, seed);
                }
            }
            sample = m_bank.step();
            ++m_internal;
        }
    }

  private:
    size_t m_factor;
    const BirdContext& m_context;
    BirdEventQueue<64> m_queue{};
    PercussionBank m_bank;
    uint64_t m_internal{0};
};

/// One-pole glide of a control value (20 ms unless set otherwise).
class Glide
{
  public:
    Glide(const float sampleRate, const float value, const float seconds = 0.02f) noexcept
        : m_pole{std::exp(-1.f / (seconds * sampleRate))}
        , m_target{value}
        , m_value{value}
    {
    }

    void set(const float target) noexcept
    {
        m_target = target;
    }

    [[nodiscard]] float step() noexcept
    {
        m_value = m_target + m_pole * (m_value - m_target);
        return m_value;
    }

  private:
    float m_pole;
    float m_target;
    float m_value;
};

/**
 * One bird, sample-accurate and allocation-free in processBlock(). Two UpDownSamplers run at 4x on silence: one
 * around the sources, control tracks and tract, one around the percussion, so the eq (512-tap minimum-phase FIR,
 * 48 kHz) acts on the tract only, as in Python. Both have the same latency, so the two stay aligned. Then a DC
 * high-pass (min(20 Hz, 0.3 base frequency)), the bird's trim, air absorption, constant-power pan and the reverb
 * send mixed as (1 - mix) dry + mix wet at the reference distance; farther the dry falls as 1 / distance against the
 * wet at constant total power (distanceBalance). A new bird takes effect when the next element is due or the bird is
 * silent. Events carry absolute output samples; one due earlier than now starts at once.
 */
class BirdEngine
{
  public:
    static constexpr size_t kOversampling{4};
    static constexpr size_t kInternalFrame{64};
    static constexpr float kReferenceDistanceM{10.f};
    static constexpr float kMinDistanceM{1.f};

    /// Dry and wet gain for a mix at a distance (at least 1 m): (1 - mix) r0 / r against mix, scaled to the power at r0.
    [[nodiscard]] static std::pair<float, float> distanceBalance(const float mix, const float meters) noexcept
    {
        const float dry{(1.f - mix) * kReferenceDistanceM / std::max(meters, kMinDistanceM)};
        const float wet{mix};
        const float power{dry * dry + wet * wet};
        if (power <= 0.f)
        {
            return {0.f, 0.f};
        }
        const float scale{std::sqrt(((1.f - mix) * (1.f - mix) + mix * mix) / power)};
        return {scale * dry, scale * wet};
    }

    BirdEngine(const float sampleRate, const size_t maxBlockSize, const uint64_t seed = 1)
        : m_sampleRate{sampleRate}
        , m_maxBlockSize{std::max<size_t>(maxBlockSize, 1)}
        , m_voice{m_maxBlockSize, internalRate(), kOversampling, m_context, m_library}
        , m_percussion{m_maxBlockSize, internalRate(), kOversampling, m_context}
        , m_air{}
        , m_reverb{sampleRate}
        , m_silence(m_maxBlockSize, 0.f)
        , m_voiceOut(m_maxBlockSize, 0.f)
        , m_percussionOut(m_maxBlockSize, 0.f)
        , m_panLeft{sampleRate, 1.f / std::numbers::sqrt2_v<float>}
        , m_panRight{sampleRate, 1.f / std::numbers::sqrt2_v<float>}
        , m_dryGain{sampleRate, 1.f, 0.05f}
        , m_wetGain{sampleRate, 0.f, 0.05f}
        , m_level{sampleRate, 1.f}
        , m_random{seed}
    {
        m_context.internalRate = internalRate();
        m_context.outputRate = sampleRate;
        m_voice.setRatio(static_cast<float>(kOversampling), true);
        m_percussion.setRatio(static_cast<float>(kOversampling), true);
        apply(prepareBird(BirdSpec{}, m_context.pitchUnit, sampleRate));
        m_voice.processor().reset();
    }

    [[nodiscard]] float internalRate() const noexcept
    {
        return m_sampleRate * static_cast<float>(kOversampling);
    }

    /// Library entry for SyllableRef events; not while the engine is running.
    void setSyllable(const size_t index, const SyllableSpec& spec) noexcept
    {
        if (index < m_library.size())
        {
            m_library[index] = spec;
        }
    }

    void setUnits(const BirdUnit time, const BirdUnit pitch) noexcept
    {
        m_context.timeUnit = time;
        m_context.pitchUnit = pitch;
    }

    void setBird(const PreparedBird& bird) noexcept
    {
        m_pending = bird;
        m_hasPending = true;
    }

    [[nodiscard]] const BirdParams& bird() const noexcept
    {
        return m_context.bird;
    }

    /// false when the queue of that element kind is full.
    [[nodiscard]] bool push(BirdEvent event) noexcept
    {
        if (!event.seed)
        {
            event.seed = m_random.next();
        }
        return std::holds_alternative<BeakSpec>(event.element) ? m_percussion.processor().push(event)
                                                               : m_voice.processor().push(event);
    }

    /// Drops the events that have not started yet; sounding elements play on.
    void clearQueued() noexcept
    {
        m_voice.processor().clearQueue();
        m_percussion.processor().reset();
    }

    [[nodiscard]] uint64_t position() const noexcept
    {
        return m_position;
    }

    void setDistance(const float meters) noexcept
    {
        m_air.setDistance(meters);
        m_distance = meters;
        updateBalance();
    }

    void setPan(const float pan) noexcept
    {
        const auto [left, right] = panGains(pan);
        m_panLeft.set(left);
        m_panRight.set(right);
    }

    void setEnvironment(const BirdEnvironment environment) noexcept
    {
        m_reverb.setEnvironment(environment);
        updateBalance();
    }

    void setReverbShape(const ReverbShape& shape) noexcept
    {
        m_reverb.setShape(shape);
    }

    void setReverbMix(const float mix) noexcept
    {
        m_mix = std::clamp(mix, 0.f, 1.f);
        updateBalance();
    }

    void setLevel(const float gain) noexcept
    {
        m_level.set(gain);
    }

    void processBlock(const std::span<float> left, const std::span<float> right) noexcept
    {
        const size_t total{std::min(left.size(), right.size())};
        for (size_t offset = 0; offset < total; offset += m_maxBlockSize)
        {
            const size_t count{std::min(m_maxBlockSize, total - offset)};
            processChunk(left.subspan(offset, count), right.subspan(offset, count));
        }
    }

  private:
    using VoiceSampler = AbacDsp::UpDownSampler<BirdVoiceProcessor, kInternalFrame>;
    using PercussionSampler = AbacDsp::UpDownSampler<BirdPercussionProcessor, kInternalFrame>;

    void apply(const PreparedBird& bird) noexcept
    {
        m_context.bird = bird.params;
        m_voice.processor().configure(bird.params);
        m_eq.setTaps(bird.eqTaps);
        m_dc.computeCoefficients(m_sampleRate, std::min(20.f, 0.3f * bird.params.baseFrequencyHz),
                                 1.f / std::numbers::sqrt2_v<float>, 0.f);
        m_trim = std::pow(10.f, bird.params.trimDb / 20.f);
    }

    void applyPendingBird(const size_t count) noexcept
    {
        if (!m_hasPending)
        {
            return;
        }
        const uint64_t end{m_position + count};
        const auto dueBefore = [end](const std::optional<uint64_t> start) { return start && *start < end; };
        if (m_voice.processor().idle() || dueBefore(m_voice.processor().nextStart()) ||
            dueBefore(m_percussion.processor().nextStart()))
        {
            apply(m_pending);
            m_hasPending = false;
        }
    }

    void updateBalance() noexcept
    {
        const float mix{m_reverb.environment() == BirdEnvironment::None ? 0.f : m_mix};
        const auto [dry, wet] = distanceBalance(mix, m_distance);
        m_dryGain.set(dry);
        m_wetGain.set(wet);
    }

    void processChunk(const std::span<float> left, const std::span<float> right) noexcept
    {
        const size_t count{left.size()};
        applyPendingBird(count);
        const std::span<const float> silence{m_silence.data(), count};
        m_voice.processBlock(silence, std::span{m_voiceOut.data(), count});
        m_percussion.processBlock(silence, std::span{m_percussionOut.data(), count});
        for (size_t i = 0; i < count; ++i)
        {
            const float mixed{m_eq.step(m_voiceOut[i]) + m_percussionOut[i]};
            const float dry{m_air.step(m_trim * m_dc.singleStepHighPass(mixed))};
            const auto [wetLeft, wetRight] = m_reverb.step(dry);
            const float wetMix{m_wetGain.step()};
            const float dryGain{m_dryGain.step()};
            const float level{m_level.step()};
            left[i] = level * (dryGain * m_panLeft.step() * dry + wetMix * wetLeft);
            right[i] = level * (dryGain * m_panRight.step() * dry + wetMix * wetRight);
        }
        m_position += count;
    }

    float m_sampleRate;
    size_t m_maxBlockSize;
    BirdContext m_context{};
    SyllableLibrary m_library{};
    VoiceSampler m_voice;
    PercussionSampler m_percussion;
    BirdEq m_eq{};
    AbacDsp::Biquad<AbacDsp::BiquadFilterType::HighPass> m_dc{};
    BirdAirAbsorption m_air;
    BirdReverb m_reverb;
    std::vector<float> m_silence;
    std::vector<float> m_voiceOut;
    std::vector<float> m_percussionOut;
    Glide m_panLeft;
    Glide m_panRight;
    Glide m_dryGain;
    Glide m_wetGain;
    Glide m_level;
    float m_trim{1.f};
    float m_mix{0.25f};
    float m_distance{kReferenceDistanceM};
    PreparedBird m_pending{};
    bool m_hasPending{false};
    uint64_t m_position{0};
    AbacDsp::Random m_random;
};
