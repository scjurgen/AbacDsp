#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "BirdCurves.h"
#include "BirdDefinition.h"
#include "BirdNoise.h"
#include "BirdScaling.h"
#include "Generators/SyrinxOscillator.h"
#include "Numbers/Random.h"

/// What an element needs to know about its bird: the resolved parameters, the score's default units and the rates.
struct BirdContext
{
    BirdParams bird{};
    BirdUnit timeUnit{BirdUnit::Relative};
    BirdUnit pitchUnit{BirdUnit::Relative};
    float internalRate{192000.f};
    float outputRate{48000.f};

    [[nodiscard]] float timeFactor(const std::optional<BirdUnit> unit) const noexcept
    {
        return unit.value_or(timeUnit) == BirdUnit::Relative ? bird.timeScale : 1.f;
    }

    /// Element length in internal samples, at least 2 as in the Python reference.
    [[nodiscard]] size_t samplesOf(const float seconds) const noexcept
    {
        return std::max<size_t>(static_cast<size_t>(std::lround(std::max(seconds, 0.f) * internalRate)), 2);
    }
};

/// One internal sample of a source: its signal and the OEC center and gape it asks the tract for.
struct SourceSample
{
    float signal{0.f};
    float oecHz{0.f};
    float gape{0.f};
};

/**
 * Largest |output| of SyrinxOscillator at effort 1 and gain 1, per source over tonality 0, 0.1 ... 1, measured once at
 * construction (20 ms rendered per entry). The turbulence of a syllable is modulated by the voiced signal relative to
 * its peak; the Python reference takes that peak from the whole element, the port estimates it from this table.
 */
class SyrinxPeaks
{
  public:
    explicit SyrinxPeaks(const float sampleRate) noexcept
    {
        for (const auto source : {AbacDsp::SyrinxSource::Position, AbacDsp::SyrinxSource::Velocity})
        {
            for (size_t i = 0; i < kSteps; ++i)
            {
                m_peaks[static_cast<size_t>(source)][i] = measure(sampleRate, source, static_cast<float>(i) / 10.f);
            }
        }
    }

    [[nodiscard]] float at(const AbacDsp::SyrinxSource source, const float tonality) const noexcept
    {
        const float position{std::clamp(tonality, 0.f, 1.f) * static_cast<float>(kSteps - 1)};
        const size_t i{std::min(static_cast<size_t>(position), kSteps - 2)};
        const auto& row = m_peaks[static_cast<size_t>(source)];
        return row[i] + (row[i + 1] - row[i]) * (position - static_cast<float>(i));
    }

  private:
    static constexpr size_t kSteps{11};

    [[nodiscard]] static float measure(const float sampleRate, const AbacDsp::SyrinxSource source,
                                       const float tonality) noexcept
    {
        AbacDsp::SyrinxOscillator syrinx{sampleRate};
        syrinx.setSource(source);
        syrinx.setControl(0, {1000.f, 1.f, tonality});
        syrinx.start();
        const auto settle = static_cast<size_t>(0.02f * sampleRate);
        float peak{0.f};
        for (size_t i = 0; i < 2 * settle; ++i)
        {
            const float y{syrinx.step()};
            peak = i >= settle ? std::max(peak, std::abs(y)) : peak;
        }
        return peak;
    }

    std::array<std::array<float, kSteps>, 2> m_peaks{};
};

/**
 * One syllable: the syrinx with one or two halves, turbulence, and the OEC and gape tracks, sample by sample at the
 * internal rate, following the Python reference. Curves run over the element (t = i / (n - 1)), fm and am in seconds
 * scaled by the time factor. Per half the roughness cutoff and the DC block follow the median and minimum f0 of the
 * element, taken from 257 points when it starts. As in Python, the syllable's gain_db is both the element gain and
 * the default gain of each half (set by the definition reader).
 */
class SyllableSource
{
  public:
    explicit SyllableSource(const float internalRate) noexcept
        : m_rate{internalRate}
        , m_syrinx{internalRate}
    {
    }

    void start(const SyllableSpec& spec, const BirdContext& ctx, const ElementModifiers& mods, const SyrinxPeaks& peaks,
               const uint64_t seed) noexcept
    {
        m_random.seed(seed);
        m_syrinx.seed(seed ^ 0x9e3779b97f4a7c15ULL);
        const auto& bird = ctx.bird;
        m_timeFactor = ctx.timeFactor(spec.timeUnit);
        m_length = ctx.samplesOf(spec.duration * m_timeFactor * mods.durationMult);
        m_index = 0;
        m_nyquistLimit = 0.45f * ctx.outputRate;
        m_gain = mods.gain * std::pow(10.f, spec.gainDb / 20.f);
        m_voiceCount = std::max<size_t>(spec.voices.size(), 1);
        for (size_t k = 0; k < m_voiceCount; ++k)
        {
            m_voices[k] = mergeVoice(spec.common, spec.voices.empty() ? nullptr : &spec.voices.items()[k], ctx, mods);
        }
        m_baseFrequencyHz = bird.baseFrequencyHz;
        m_oecTracksPitch = bird.oecTracksPitch;
        m_oecRatio = bird.oecRatio;
        m_oecHz = bird.oecHz;
        m_gapeCurve = spec.gape;
        m_gapeTracksPitch = bird.gapeTracksPitch;
        m_restingGape = bird.gape;
        m_turbulence = spec.turbulence.value_or(bird.syrinx.turbulence);
        startSyrinx(spec, bird, peaks);
        if (m_turbulence > 0.f)
        {
            m_turbulenceNoise.configure(m_rate, 1.5f * bird.baseFrequencyHz, 3.f, m_random);
        }
    }

    [[nodiscard]] bool active() const noexcept
    {
        return m_index < m_length;
    }

    [[nodiscard]] SourceSample step() noexcept
    {
        const float tn{normalizedTime(m_index)};
        const double seconds{static_cast<double>(m_index) / static_cast<double>(m_rate)};
        float effortEnvelope{0.f};
        float loudness{-1.f};
        float mainF0{0.f};
        for (size_t k = 0; k < m_voiceCount; ++k)
        {
            const auto& v = m_voices[k];
            const float f0{voiceF0(v, tn, seconds)};
            const float effort{voiceEffort(v, tn, seconds)};
            m_syrinx.setControl(k, {f0, effort, v.tonality.at(tn)});
            effortEnvelope = std::max(effortEnvelope, effort);
            if (effort * v.gain > loudness)
            {
                loudness = effort * v.gain;
                mainF0 = f0;
            }
        }
        float voiced{m_syrinx.step()};
        if (m_turbulence > 0.f)
        {
            const float flow{0.3f + 0.7f * std::clamp(voiced / m_peak, 0.f, 1.f)};
            voiced +=
                m_turbulence * 0.5f * m_turbulenceNoise.step(m_random) * flow * std::clamp(effortEnvelope, 0.f, 1.5f);
        }
        ++m_index;
        return {m_gain * voiced, m_oecTracksPitch ? mainF0 * m_oecRatio : m_oecHz, gape(tn, mainF0)};
    }

  private:
    static constexpr size_t kProbePoints{257};

    struct Voice
    {
        BirdCurve pitch{1.f};
        float pitchScale{1.f};
        BirdCurve effort{};
        float effortMult{1.f};
        BirdCurve tonality{kDefaultTonality};
        float roughness{0.f};
        std::optional<ModulationSpec> fm{};
        std::optional<ModulationSpec> am{};
        float gain{1.f};
    };

    /// Each key of the half overrides the syllable's, as the Python dict merge does.
    [[nodiscard]] static Voice mergeVoice(const VoiceSpec& common, const VoiceSpec* own, const BirdContext& ctx,
                                          const ElementModifiers& mods) noexcept
    {
        const auto pick = [own, &common](auto member) { return own && (own->*member) ? own->*member : common.*member; };
        const bool ownPitch{own && own->pitch};
        Voice v{};
        v.pitch = (ownPitch ? own->pitch : common.pitch).value_or(BirdCurve{1.f});
        const auto unit = (ownPitch ? own->pitchUnit : common.pitchUnit).value_or(ctx.pitchUnit);
        v.pitchScale = (unit == BirdUnit::Relative ? ctx.bird.baseFrequencyHz : 1.f) * mods.pitchMult;
        v.effort = pick(&VoiceSpec::effort).value_or(defaultEffortCurve());
        v.effortMult = mods.effortMult;
        v.tonality = pick(&VoiceSpec::tonality).value_or(BirdCurve{kDefaultTonality});
        v.roughness = pick(&VoiceSpec::roughness).value_or(ctx.bird.syrinx.roughness);
        v.fm = pick(&VoiceSpec::fm);
        v.am = pick(&VoiceSpec::am);
        v.gain = std::pow(10.f, pick(&VoiceSpec::gainDb).value_or(0.f) / 20.f);
        return v;
    }

    [[nodiscard]] float normalizedTime(const size_t i) const noexcept
    {
        return m_length > 1 ? static_cast<float>(i) / static_cast<float>(m_length - 1) : 0.f;
    }

    [[nodiscard]] float modulation(const ModulationSpec& mod, const double seconds) const noexcept
    {
        return periodic(mod.shape, static_cast<double>(mod.rateHz) / static_cast<double>(m_timeFactor) * seconds +
                                       static_cast<double>(mod.phase));
    }

    [[nodiscard]] float voiceF0(const Voice& v, const float tn, const double seconds) const noexcept
    {
        float f0{v.pitch.at(tn) * v.pitchScale};
        if (v.fm)
        {
            f0 *= std::exp2(v.fm->depth / 12.f * modulation(*v.fm, seconds));
        }
        return std::clamp(f0, 10.f, std::max(m_nyquistLimit, 10.f));
    }

    [[nodiscard]] float voiceEffort(const Voice& v, const float tn, const double seconds) const noexcept
    {
        float effort{v.effort.at(tn) * v.effortMult};
        if (v.am)
        {
            effort *= 1.f - v.am->depth * (0.5f - 0.5f * modulation(*v.am, seconds));
        }
        return effort;
    }

    [[nodiscard]] float gape(const float tn, const float mainF0) const noexcept
    {
        if (m_gapeCurve)
        {
            return m_gapeCurve->at(tn);
        }
        if (m_gapeTracksPitch)
        {
            return std::clamp(0.35f + 0.45f * std::log2(mainF0 / m_baseFrequencyHz), 0.05f, 1.f);
        }
        return m_restingGape;
    }

    struct Probe
    {
        float medianF0{0.f};
        float minF0{0.f};
        float maxEffort{0.f};
        float tonalityAtMax{0.f};
    };

    [[nodiscard]] Probe probe(const Voice& v) const noexcept
    {
        std::array<float, kProbePoints> f0s{};
        Probe p{};
        p.maxEffort = -1.f;
        for (size_t i = 0; i < kProbePoints; ++i)
        {
            const float tn{static_cast<float>(i) / static_cast<float>(kProbePoints - 1)};
            const double seconds{static_cast<double>(tn) * static_cast<double>(m_length - 1) /
                                 static_cast<double>(m_rate)};
            f0s[i] = voiceF0(v, tn, seconds);
            const float effort{voiceEffort(v, tn, seconds)};
            if (effort > p.maxEffort)
            {
                p.maxEffort = effort;
                p.tonalityAtMax = v.tonality.at(tn);
            }
        }
        p.minF0 = std::ranges::min(f0s);
        std::ranges::nth_element(f0s, f0s.begin() + kProbePoints / 2);
        p.medianF0 = f0s[kProbePoints / 2];
        return p;
    }

    void startSyrinx(const SyllableSpec& spec, const BirdParams& bird, const SyrinxPeaks& peaks) noexcept
    {
        m_syrinx.setSource(bird.syrinx.source);
        m_syrinx.setVoiceCount(m_voiceCount);
        m_syrinx.setCoupling(spec.coupling.value_or(bird.syrinx.coupling));
        std::array<Probe, AbacDsp::SyrinxOscillator::kMaxVoices> probes{};
        float peak{0.f};
        for (size_t k = 0; k < m_voiceCount; ++k)
        {
            const auto& v = m_voices[k];
            probes[k] = probe(v);
            m_syrinx.setVoiceGain(k, v.gain);
            m_syrinx.setRoughness(k, v.roughness, bird.syrinx.roughnessBandwidth * probes[k].medianF0);
            m_syrinx.setControl(k, {voiceF0(v, 0.f, 0.0), voiceEffort(v, 0.f, 0.0), v.tonality.at(0.f)});
            peak +=
                v.gain *
                static_cast<float>(AbacDsp::SyrinxNormalForm::effortLevel(static_cast<double>(probes[k].maxEffort))) *
                peaks.at(bird.syrinx.source, probes[k].tonalityAtMax);
        }
        m_peak = std::max(peak, 1e-9f);
        m_syrinx.start();
        for (size_t k = 0; k < m_voiceCount; ++k)
        {
            m_syrinx.setDcBlockCutoff(k, 0.25f * probes[k].minF0);
        }
    }

    float m_rate;
    AbacDsp::SyrinxOscillator m_syrinx;
    AbacDsp::Random m_random{};
    BandPassNoise m_turbulenceNoise{};
    std::array<Voice, AbacDsp::SyrinxOscillator::kMaxVoices> m_voices{};
    size_t m_voiceCount{1};
    size_t m_length{0};
    size_t m_index{0};
    float m_timeFactor{1.f};
    float m_nyquistLimit{21600.f};
    float m_gain{1.f};
    float m_turbulence{0.f};
    float m_peak{1.f};
    float m_baseFrequencyHz{1000.f};
    bool m_oecTracksPitch{true};
    float m_oecRatio{1.f};
    float m_oecHz{1000.f};
    std::optional<BirdCurve> m_gapeCurve{};
    bool m_gapeTracksPitch{true};
    float m_restingGape{0.5f};
};

/**
 * One unvoiced noise element (hiss, breath, turbulent): unit-RMS band-pass noise around its center (relative to the
 * base frequency times the pitch modifier), times the clipped effort curve and the kind's level; a hiss gets a slow
 * amplitude flutter (30 Hz noise, 15 %). The OEC stays at the bird's resting frequency.
 */
class NoiseSource
{
  public:
    explicit NoiseSource(const float internalRate) noexcept
        : m_rate{internalRate}
    {
    }

    void start(const NoiseSpec& spec, const BirdContext& ctx, const ElementModifiers& mods,
               const uint64_t seed) noexcept
    {
        m_random.seed(seed);
        const auto defaults = noiseKindDefaults(spec.kind);
        m_length = ctx.samplesOf(spec.duration * ctx.timeFactor(spec.timeUnit) * mods.durationMult);
        m_index = 0;
        m_effort = spec.effort.value_or(defaultEffortCurve());
        m_effortMult = mods.effortMult;
        m_gape = spec.gape.value_or(BirdCurve{defaults.gape});
        m_oecHz = ctx.bird.oecHz;
        m_scale = mods.gain * std::pow(10.f, spec.gainDb / 20.f) * 0.5f * spec.level.value_or(defaults.level);
        const float center{spec.center.value_or(defaults.center) * ctx.bird.baseFrequencyHz * mods.pitchMult};
        m_noise.configure(m_rate, center, spec.bandwidth.value_or(defaults.bandwidthOct), m_random);
        m_hiss = spec.kind == NoiseKind::Hiss;
        m_flutter.setCutoff(m_rate, 30.f);
        m_flutter.reset();
    }

    [[nodiscard]] bool active() const noexcept
    {
        return m_index < m_length;
    }

    [[nodiscard]] SourceSample step() noexcept
    {
        const float tn{static_cast<float>(m_index) / static_cast<float>(m_length - 1)};
        float noise{m_noise.step(m_random)};
        if (m_hiss)
        {
            noise *= 1.f + 0.15f * m_flutter.step(m_random);
        }
        ++m_index;
        const float effort{std::clamp(m_effort.at(tn) * m_effortMult, 0.f, 1.5f)};
        return {m_scale * noise * effort, m_oecHz, m_gape.at(tn)};
    }

  private:
    float m_rate;
    AbacDsp::Random m_random{};
    BandPassNoise m_noise{};
    AbacDsp::UnitLowPassNoise m_flutter{};
    BirdCurve m_effort{};
    BirdCurve m_gape{};
    float m_effortMult{1.f};
    float m_scale{0.f};
    float m_oecHz{1000.f};
    size_t m_length{0};
    size_t m_index{0};
    bool m_hiss{false};
};

/// Mixed output of all source slots and the tracks of the most recently started one, if any is sounding.
struct BankSample
{
    float signal{0.f};
    std::optional<SourceSample> tracks{};
};

/**
 * The source slots of one bird. At most kMaxSources elements sound at once; a new one beyond that steals the oldest,
 * which fades out over 3 ms in one of the spare slots while the new one starts on time. The most recently started
 * sounding element writes the OEC and gape tracks, as the later event in the Python reference overwrites the earlier.
 */
class SourceBank
{
  public:
    static constexpr size_t kMaxSources{4};
    static constexpr size_t kSlots{kMaxSources + 2};

    explicit SourceBank(const float internalRate) noexcept
        : m_peaks{internalRate}
        , m_slots{makeSlots(internalRate)}
        , m_fadeStep{1.f / (0.003f * internalRate)}
    {
    }

    void startSyllable(const SyllableSpec& spec, const BirdContext& ctx, const ElementModifiers& mods,
                       const uint64_t seed) noexcept
    {
        Slot& slot{claim()};
        slot.kind = Kind::Syllable;
        slot.syllable.start(spec, ctx, mods, m_peaks, seed);
    }

    void startNoise(const NoiseSpec& spec, const BirdContext& ctx, const ElementModifiers& mods,
                    const uint64_t seed) noexcept
    {
        Slot& slot{claim()};
        slot.kind = Kind::Noise;
        slot.noise.start(spec, ctx, mods, seed);
    }

    [[nodiscard]] BankSample step() noexcept
    {
        BankSample out{};
        uint64_t newest{0};
        for (auto& slot : m_slots)
        {
            if (slot.kind == Kind::None)
            {
                continue;
            }
            const SourceSample s{slot.kind == Kind::Syllable ? slot.syllable.step() : slot.noise.step()};
            out.signal += slot.fade * s.signal;
            if (!slot.releasing && slot.order >= newest)
            {
                newest = slot.order;
                out.tracks = s;
            }
            advance(slot);
        }
        return out;
    }

    [[nodiscard]] size_t soundingCount() const noexcept
    {
        return static_cast<size_t>(
            std::ranges::count_if(m_slots, [](const Slot& s) { return s.kind != Kind::None && !s.releasing; }));
    }

  private:
    enum class Kind
    {
        None,
        Syllable,
        Noise
    };

    struct Slot
    {
        explicit Slot(const float rate) noexcept
            : syllable{rate}
            , noise{rate}
        {
        }

        Kind kind{Kind::None};
        SyllableSource syllable;
        NoiseSource noise;
        uint64_t order{0};
        float fade{1.f};
        bool releasing{false};
    };

    [[nodiscard]] static std::array<Slot, kSlots> makeSlots(const float rate) noexcept
    {
        return {Slot{rate}, Slot{rate}, Slot{rate}, Slot{rate}, Slot{rate}, Slot{rate}};
    }

    void advance(Slot& slot) noexcept
    {
        const bool finished{slot.kind == Kind::Syllable ? !slot.syllable.active() : !slot.noise.active()};
        if (slot.releasing)
        {
            slot.fade -= m_fadeStep;
        }
        if (finished || slot.fade <= 0.f)
        {
            slot.kind = Kind::None;
        }
    }

    [[nodiscard]] Slot& claim() noexcept
    {
        if (soundingCount() >= kMaxSources)
        {
            Slot& oldest{
                *std::ranges::min_element(m_slots, {}, [](const Slot& s)
                                          { return s.kind != Kind::None && !s.releasing ? s.order : UINT64_MAX; })};
            oldest.releasing = true;
        }
        const auto free = std::ranges::find_if(m_slots, [](const Slot& s) { return s.kind == Kind::None; });
        Slot& slot{free != m_slots.end() ? *free
                                         : *std::ranges::min_element(m_slots, {}, [](const Slot& s)
                                                                     { return s.releasing ? s.order : UINT64_MAX; })};
        slot.order = ++m_counter;
        slot.fade = 1.f;
        slot.releasing = false;
        return slot;
    }

    SyrinxPeaks m_peaks;
    std::array<Slot, kSlots> m_slots;
    float m_fadeStep;
    uint64_t m_counter{0};
};

/**
 * The OEC and gape tracks as the tract gets them: the newest element's values, in gaps the last OEC center and the
 * bird's resting gape, each smoothed by two cascaded one-poles (4 ms and 8 ms times the time scale). Python smooths
 * with the same one-pole forward and backward (zero phase); the cascade has the same magnitude and lags by about
 * twice the time constant.
 */
class ControlTracks
{
  public:
    explicit ControlTracks(const float internalRate) noexcept
        : m_rate{internalRate}
    {
    }

    void configure(const BirdParams& bird) noexcept
    {
        m_restingGape = bird.restGape;
        m_oecPole = std::exp(-1.0 / (0.004 * static_cast<double>(bird.timeScale * m_rate)));
        m_gapePole = std::exp(-1.0 / (0.008 * static_cast<double>(bird.timeScale * m_rate)));
        m_heldOec = bird.oecHz;
    }

    void reset() noexcept
    {
        m_oec.fill(static_cast<double>(m_heldOec));
        m_gape.fill(static_cast<double>(m_restingGape));
    }

    /// Returns {OEC center in Hz, gape}.
    [[nodiscard]] std::array<float, 2> step(const std::optional<SourceSample>& tracks) noexcept
    {
        m_heldOec = tracks ? tracks->oecHz : m_heldOec;
        const float gape{tracks ? tracks->gape : m_restingGape};
        return {smooth(m_oec, m_heldOec, m_oecPole), smooth(m_gape, gape, m_gapePole)};
    }

  private:
    /// Double state: with a pole this close to 1 a float state stops short of its target.
    [[nodiscard]] static float smooth(std::array<double, 2>& state, const float target, const double pole) noexcept
    {
        const auto in = static_cast<double>(target);
        state[0] = in + pole * (state[0] - in);
        state[1] = state[0] + pole * (state[1] - state[0]);
        return static_cast<float>(state[1]);
    }

    float m_rate;
    float m_restingGape{0.1f};
    double m_oecPole{0.0};
    double m_gapePole{0.0};
    float m_heldOec{1000.f};
    std::array<double, 2> m_oec{};
    std::array<double, 2> m_gape{};
};
