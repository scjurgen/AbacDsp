#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <span>

#include "BirdDefinition.h"
#include "BirdScaling.h"
#include "BirdSources.h"
#include "Filters/Biquad.h"
#include "Filters/SvfMultiMode.h"
#include "Numbers/Random.h"

/// Mode frequency factor, decay and contact burst (s, at time scale 1), level and default hit count per beak kind.
struct BeakKindParams
{
    float frequencyFactor{1.f};
    float decayS{0.0035f};
    float burstS{0.0006f};
    float level{1.f};
    int count{1};
};

[[nodiscard]] inline constexpr BeakKindParams beakKindParams(const BeakKind kind) noexcept
{
    switch (kind)
    {
        case BeakKind::Clap:
            return {1.f, 0.0035f, 0.0006f, 1.f, 1};
        case BeakKind::Snap:
            return {1.8f, 0.0015f, 0.0003f, 1.f, 1};
        case BeakKind::Click:
            return {2.5f, 0.0008f, 0.0002f, 0.35f, 1};
        case BeakKind::Clatter:
            return {1.f, 0.0018f, 0.0012f, 1.f, 12};
        case BeakKind::Rattle:
            return {2.f, 0.0012f, 0.0003f, 0.6f, 20};
    }
    return {};
}

[[nodiscard]] inline float uniformIn(AbacDsp::Random& random, const float lo, const float hi) noexcept
{
    return lo + (hi - lo) * random.uniform();
}

/// Onset times (s) of the hits of one beak event; only clatter and rattle make trains.
struct HitTimes
{
    static constexpr size_t kMaxHits{64};
    std::array<float, kMaxHits> seconds{};
    size_t count{1};
};

/**
 * Train timing as in the Python reference: the rate moves geometrically from the start to the end rate (both divided
 * by the time scale), each step jittered by +-jitter but at least a fifth of the period, then scaled to the duration
 * if one is given. Defaults: 12 Hz for clatter, 30 Hz for rattle, jitter 0.3 for rattle and 0.05 otherwise.
 */
[[nodiscard]] inline HitTimes beakHitTimes(const BeakSpec& spec, const float timeScale, const float durationS,
                                           AbacDsp::Random& random) noexcept
{
    HitTimes times{};
    const bool train{spec.kind == BeakKind::Clatter || spec.kind == BeakKind::Rattle};
    const int count{
        std::clamp(spec.count.value_or(beakKindParams(spec.kind).count), 1, static_cast<int>(HitTimes::kMaxHits))};
    if (!train || count <= 1)
    {
        return times;
    }
    const float defaultRate{spec.kind == BeakKind::Clatter ? 12.f : 30.f};
    const float r0{spec.rateStartHz.value_or(defaultRate) / timeScale};
    const float r1{spec.rateEndHz.value_or(spec.rateStartHz.value_or(defaultRate)) / timeScale};
    const float jitter{spec.jitter.value_or(spec.kind == BeakKind::Rattle ? 0.3f : 0.05f)};
    times.count = static_cast<size_t>(count);
    for (size_t i = 1; i < times.count; ++i)
    {
        const float frac{static_cast<float>(i) / static_cast<float>(times.count - 1)};
        const float rate{r0 * std::pow(r1 / r0, frac)};
        const float step{1.f / rate * (1.f + jitter * uniformIn(random, -1.f, 1.f))};
        times.seconds[i] = times.seconds[i - 1] + std::max(step, 0.2f / rate);
    }
    const float last{times.seconds[times.count - 1]};
    if (durationS > 0.f && last > 0.f)
    {
        std::ranges::transform(times.seconds, times.seconds.begin(),
                               [&](const float t) { return t * durationS / last; });
    }
    return times;
}

/// The hit times of one occurrence of a beak element, with its time unit and duration modifier applied.
[[nodiscard]] inline HitTimes beakTrainTimes(const BeakSpec& spec, const BirdContext& ctx, const ElementModifiers& mods,
                                             AbacDsp::Random& random) noexcept
{
    const float tf{ctx.timeFactor(spec.timeUnit)};
    const float duration{spec.duration ? *spec.duration * tf * mods.durationMult : 0.f};
    return beakHitTimes(spec, tf != 1.f ? ctx.bird.timeScale : 1.f, duration, random);
}

/// Onset of the last hit (s) of the occurrence that PercussionSlot::start() plays with the same seed.
[[nodiscard]] inline float beakTrainSeconds(const BeakSpec& spec, const BirdContext& ctx, const ElementModifiers& mods,
                                            const uint64_t seed) noexcept
{
    AbacDsp::Random random{seed};
    const auto times = beakTrainTimes(spec, ctx, mods, random);
    return times.seconds[times.count - 1];
}

/**
 * One hit of the beak: five decaying modes of the keratin-covered mandibles (ratios 1, 1.71, 2.63, 3.89, 5.3, faster
 * decay for higher modes) at the bird's mode frequency, detuned per hit and alternating between two mandible
 * variants, plus a high-passed contact noise burst; normalized to its peak, then 0.5 times the kind's level. Rendered
 * whole into a buffer when the hit starts, with recursive complex rotation per mode instead of exp and sin.
 */
class BeakHit
{
  public:
    static constexpr size_t kMaxLength{16384};
    static constexpr size_t kMaxContact{2048};

    /// Renders into buffer and returns the number of samples used.
    [[nodiscard]] static size_t render(std::span<float, kMaxLength> buffer, std::span<float, kMaxContact> contact,
                                       const BirdParams& bird, const BeakKind kind, const bool variant,
                                       AbacDsp::Random& random, const float sampleRate) noexcept
    {
        const auto params = beakKindParams(kind);
        const float ts{std::sqrt(bird.timeScale)};
        const float decay{params.decayS * ts};
        const float burst{params.burstS * ts};
        const size_t n{std::min(static_cast<size_t>((6.f * decay + burst) * sampleRate) + 1, kMaxLength)};
        std::fill_n(buffer.begin(), n, 0.f);
        addModes(buffer.first(n), bird.beakModeHz * params.frequencyFactor, decay, variant, random, sampleRate);
        normalize(buffer.first(n), 1.f);
        const size_t nb{std::clamp(static_cast<size_t>(burst * sampleRate), size_t{2}, std::min(n, kMaxContact))};
        makeContact(contact.first(nb), std::min(0.25f * bird.beakModeHz * params.frequencyFactor, 0.4f * sampleRate),
                    random, sampleRate);
        std::ranges::transform(buffer.first(nb), contact.first(nb), buffer.begin(),
                               [](const float b, const float c) { return b + 1.6f * c; });
        normalize(buffer.first(n), 0.5f * params.level);
        return n;
    }

  private:
    static constexpr std::array<float, 5> kModeRatios{1.f, 1.71f, 2.63f, 3.89f, 5.3f};
    static constexpr std::array<float, 5> kModeLevels{1.f, 0.6f, 0.45f, 0.3f, 0.2f};

    static void addModes(const std::span<float> out, const float baseHz, const float decay, const bool variant,
                         AbacDsp::Random& random, const float sampleRate) noexcept
    {
        std::array<float, kModeRatios.size()> freqs{};
        for (size_t k = 0; k < freqs.size(); ++k)
        {
            freqs[k] = baseHz * kModeRatios[k] * (1.f + (variant ? 0.04f : -0.03f) + 0.02f * random.gaussian());
        }
        std::array<float, kModeLevels.size()> levels{};
        for (size_t k = 0; k < levels.size(); ++k)
        {
            levels[k] = kModeLevels[k] * uniformIn(random, 0.5f, 1.3f);
        }
        for (size_t k = 0; k < freqs.size(); ++k)
        {
            if (freqs[k] >= 0.45f * sampleRate)
            {
                continue;
            }
            const double ratio{static_cast<double>(freqs[k] / freqs[0])};
            const double tau{static_cast<double>(decay) / (1.0 + 0.3 * (ratio - 1.0))};
            const auto phase = static_cast<double>(uniformIn(random, 0.f, 2.f * std::numbers::pi_v<float>));
            const auto fs = static_cast<double>(sampleRate);
            const std::complex<double> rotation{std::exp(
                std::complex<double>{-1.0 / (tau * fs), 2.0 * std::numbers::pi * static_cast<double>(freqs[k]) / fs})};
            std::complex<double> phasor{std::polar(static_cast<double>(levels[k]), phase)};
            for (float& v : out)
            {
                v += static_cast<float>(phasor.imag());
                phasor *= rotation;
            }
        }
    }

    static void makeContact(const std::span<float> contact, const float highPassHz, AbacDsp::Random& random,
                            const float sampleRate) noexcept
    {
        AbacDsp::Biquad<AbacDsp::BiquadFilterType::HighPass> highPass{};
        highPass.computeCoefficients(sampleRate, highPassHz, 1.f / std::numbers::sqrt2_v<float>, 0.f);
        const float decay{0.3f * static_cast<float>(contact.size())};
        for (size_t i = 0; i < contact.size(); ++i)
        {
            contact[i] = highPass.singleStepHighPass(random.gaussian() * std::exp(-static_cast<float>(i) / decay));
        }
        normalize(contact, 1.f);
    }

    static void normalize(const std::span<float> x, const float target) noexcept
    {
        const float peak{std::ranges::max(x, {}, [](const float v) { return std::abs(v); })};
        const float scale{target / std::max(std::abs(peak), 1e-12f)};
        std::ranges::transform(x, x.begin(), [scale](const float v) { return v * scale; });
    }
};

/**
 * One beak event: its hits at their times, each rendered when it starts into one of two buffers (a hit may still
 * ring when the next begins), weighted by its strength (from the strength list over the train, +-15 % per hit), then
 * an optional throat pouch resonance (band-pass Q 4 at the pouch frequency, or 0.6 times the base frequency) mixed in.
 */
class PercussionSlot
{
  public:
    explicit PercussionSlot(const float internalRate) noexcept
        : m_rate{internalRate}
        , m_pouchFilter{internalRate}
    {
    }

    void start(const BeakSpec& spec, const BirdContext& ctx, const ElementModifiers& mods, const uint64_t seed) noexcept
    {
        m_random.seed(seed);
        m_bird = ctx.bird;
        m_kind = spec.kind;
        m_strengths = spec.strength;
        m_times = beakTrainTimes(spec, ctx, mods, m_random);
        m_nextHit = 0;
        m_sample = 0;
        for (auto& voice : m_voices)
        {
            voice.length = 0;
            voice.position = 0;
        }
        m_gain = mods.gain * mods.effortMult * std::pow(10.f, spec.gainDb / 20.f);
        m_pouch = spec.pouch;
        const float pouchHz{ctx.bird.pouchHz > 0.f ? ctx.bird.pouchHz : 0.6f * ctx.bird.baseFrequencyHz};
        m_pouchFilter.computeCoefficients(std::clamp(pouchHz, 1.f, 0.49f * m_rate), 4.f);
        m_pouchFilter.reset();
        m_active = true;
    }

    [[nodiscard]] bool active() const noexcept
    {
        return m_active;
    }

    void stop() noexcept
    {
        m_active = false;
    }

    [[nodiscard]] float step() noexcept
    {
        if (m_nextHit < m_times.count && m_sample >= static_cast<uint64_t>(m_times.seconds[m_nextHit] * m_rate))
        {
            startHit();
        }
        float out{0.f};
        for (auto& voice : m_voices)
        {
            if (voice.position < voice.length)
            {
                out += voice.strength * voice.buffer[voice.position++];
            }
        }
        if (m_pouch > 0.f)
        {
            out = (1.f - m_pouch) * out + m_pouch * 2.5f * m_pouchFilter.step(out).band / 4.f;
        }
        ++m_sample;
        m_active = m_nextHit < m_times.count ||
                   std::ranges::any_of(m_voices, [](const HitVoice& v) { return v.position < v.length; });
        return m_gain * out;
    }

  private:
    struct HitVoice
    {
        std::array<float, BeakHit::kMaxLength> buffer{};
        size_t length{0};
        size_t position{0};
        float strength{0.f};
    };

    void startHit() noexcept
    {
        HitVoice& voice{*std::ranges::min_element(m_voices, {}, [](const HitVoice& v)
                                                  { return v.length - std::min(v.position, v.length); })};
        voice.length = BeakHit::render(voice.buffer, m_contact, m_bird, m_kind, m_nextHit % 2 == 1, m_random, m_rate);
        voice.position = 0;
        voice.strength = strengthOf(m_nextHit) * (1.f + 0.15f * uniformIn(m_random, -1.f, 1.f));
        ++m_nextHit;
    }

    [[nodiscard]] float strengthOf(const size_t hit) const noexcept
    {
        const auto list = m_strengths.items();
        if (list.empty())
        {
            return 1.f;
        }
        if (list.size() == 1)
        {
            return list[0];
        }
        const float frac{static_cast<float>(hit) / static_cast<float>(std::max<size_t>(m_times.count - 1, 1))};
        const float position{frac * static_cast<float>(list.size() - 1)};
        const size_t i{std::min(static_cast<size_t>(position), list.size() - 2)};
        return list[i] + (list[i + 1] - list[i]) * (position - static_cast<float>(i));
    }

    float m_rate;
    AbacDsp::Random m_random{};
    BirdParams m_bird{};
    BeakKind m_kind{BeakKind::Clap};
    BoundedList<float, BeakSpec::kMaxStrengths> m_strengths{};
    HitTimes m_times{};
    size_t m_nextHit{0};
    uint64_t m_sample{0};
    std::array<HitVoice, 2> m_voices{};
    std::array<float, BeakHit::kMaxContact> m_contact{};
    float m_gain{1.f};
    float m_pouch{0.f};
    AbacDsp::SvfMultiMode m_pouchFilter;
    bool m_active{false};
};

/**
 * The percussion slots of one bird; they bypass the tract. At most kMaxEvents beak events sound at once; a new one
 * beyond that steals the oldest, which fades out over 3 ms in the spare slot while the new one starts on time.
 */
class PercussionBank
{
  public:
    static constexpr size_t kMaxEvents{3};
    static constexpr size_t kSlots{kMaxEvents + 1};

    explicit PercussionBank(const float internalRate) noexcept
        : m_slots{Slot{internalRate}, Slot{internalRate}, Slot{internalRate}, Slot{internalRate}}
        , m_fadeStep{1.f / (0.003f * internalRate)}
    {
        static_assert(kSlots == 4);
    }

    void start(const BeakSpec& spec, const BirdContext& ctx, const ElementModifiers& mods, const uint64_t seed) noexcept
    {
        if (soundingCount() >= kMaxEvents)
        {
            oldest([](const Slot& s) { return s.percussion.active() && !s.releasing; }).releasing = true;
        }
        const auto free = std::ranges::find_if(m_slots, [](const Slot& s) { return !s.percussion.active(); });
        Slot& slot{free != m_slots.end() ? *free : oldest([](const Slot& s) { return s.releasing; })};
        slot.order = ++m_counter;
        slot.fade = 1.f;
        slot.releasing = false;
        slot.percussion.start(spec, ctx, mods, seed);
    }

    [[nodiscard]] float step() noexcept
    {
        float out{0.f};
        for (auto& slot : m_slots)
        {
            if (!slot.percussion.active())
            {
                continue;
            }
            out += slot.fade * slot.percussion.step();
            if (slot.releasing)
            {
                slot.fade = std::max(slot.fade - m_fadeStep, 0.f);
                if (slot.fade <= 0.f)
                {
                    slot.percussion.stop();
                }
            }
        }
        return out;
    }

    [[nodiscard]] size_t soundingCount() const noexcept
    {
        return static_cast<size_t>(std::ranges::count_if(
            m_slots, [](const Slot& s) { return s.percussion.active() && !s.releasing && s.fade > 0.f; }));
    }

  private:
    struct Slot
    {
        explicit Slot(const float rate) noexcept
            : percussion{rate}
        {
        }

        PercussionSlot percussion;
        uint64_t order{0};
        float fade{1.f};
        bool releasing{false};
    };

    template <typename Predicate>
    [[nodiscard]] Slot& oldest(Predicate&& matches) noexcept
    {
        return *std::ranges::min_element(m_slots, {}, [&](const Slot& s) { return matches(s) ? s.order : UINT64_MAX; });
    }

    std::array<Slot, kSlots> m_slots;
    float m_fadeStep;
    uint64_t m_counter{0};
};
