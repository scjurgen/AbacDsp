#pragma once

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <span>

#include "Filters/Biquad.h"
#include "Filters/OnePoleFilter.h"
#include "Generators/SyrinxCalibration_generated.h"
#include "Generators/SyrinxNormalForm.h"
#include "Numbers/Random.h"

namespace AbacDsp
{

/**
 * @ingroup generators
 * @brief Lookups into SyrinxCalibrationData, bilinear over the uniform tonality x effort grid, clamped at its edges.
 */
class SyrinxCalibration
{
  public:
    [[nodiscard]] static double alphaOn(const double tonality) noexcept
    {
        const auto [i, w] = cell(SyrinxCalibrationData::kTonality, tonality);
        return lerp(SyrinxCalibrationData::kAlphaOn[i], SyrinxCalibrationData::kAlphaOn[i + 1], w);
    }

    [[nodiscard]] static double freq(const double tonality, const double effort) noexcept
    {
        return bilinear(SyrinxCalibrationData::kFreq, tonality, effort);
    }

    [[nodiscard]] static double mean(const double tonality, const double effort) noexcept
    {
        return bilinear(SyrinxCalibrationData::kMean, tonality, effort);
    }

    [[nodiscard]] static double fullFreq(const double tonality) noexcept
    {
        return atFullEffort(SyrinxCalibrationData::kFreq, tonality);
    }

    [[nodiscard]] static double fullAmp(const double tonality) noexcept
    {
        return atFullEffort(SyrinxCalibrationData::kAmp, tonality);
    }

    [[nodiscard]] static double fullVamp(const double tonality) noexcept
    {
        return atFullEffort(SyrinxCalibrationData::kVamp, tonality);
    }

  private:
    using Table = decltype(SyrinxCalibrationData::kFreq);

    struct Cell
    {
        size_t index{0};
        double weight{0.0};
    };

    template <size_t N>
    [[nodiscard]] static Cell cell(const std::array<double, N>& grid, const double value) noexcept
    {
        static_assert(N >= 2);
        const double step{(grid.back() - grid.front()) / static_cast<double>(N - 1)};
        const double position{(std::clamp(value, grid.front(), grid.back()) - grid.front()) / step};
        const size_t index{std::min(static_cast<size_t>(position), N - 2)};
        return {index, position - static_cast<double>(index)};
    }

    [[nodiscard]] static constexpr double lerp(const double a, const double b, const double w) noexcept
    {
        return a + (b - a) * w;
    }

    [[nodiscard]] static double bilinear(const Table& table, const double tonality, const double effort) noexcept
    {
        const auto [ti, tw] = cell(SyrinxCalibrationData::kTonality, tonality);
        const auto [ei, ew] = cell(SyrinxCalibrationData::kEffort, effort);
        return lerp(lerp(table[ti][ei], table[ti][ei + 1], ew), lerp(table[ti + 1][ei], table[ti + 1][ei + 1], ew), tw);
    }

    [[nodiscard]] static double atFullEffort(const Table& table, const double tonality) noexcept
    {
        constexpr auto& effort = SyrinxCalibrationData::kEffort;
        constexpr auto fullIndex = static_cast<size_t>(
            (1.0 - effort.front()) / (effort.back() - effort.front()) * static_cast<double>(effort.size() - 1) + 0.5);
        const auto [i, w] = cell(SyrinxCalibrationData::kTonality, tonality);
        return lerp(table[i][fullIndex], table[i + 1][fullIndex], w);
    }
};

/**
 * @ingroup generators
 * @brief Low-passed Gaussian noise at unit RMS: Butterworth second order, scaled by the analytic output variance.
 *
 * The variance of a biquad driven by unit white noise follows from the Yule-Walker equations of its AR part, so the
 * scale is exact for any cutoff and needs no measurement.
 * @see https://en.wikipedia.org/wiki/Autoregressive_model#Yule%E2%80%93Walker_equations
 */
class UnitLowPassNoise : private Biquad<BiquadFilterType::LowPass>
{
  public:
    void setCutoff(const float sampleRate, const float cutoffHz) noexcept
    {
        computeCoefficients(sampleRate, std::clamp(cutoffHz, 1.f, 0.45f * sampleRate),
                            1.f / std::numbers::sqrt2_v<float>, 0.f);
        m_scale = static_cast<float>(1.0 / std::sqrt(powerGain()));
    }

    [[nodiscard]] float step(Random& random) noexcept
    {
        return m_scale * singleStepLowPass(random.gaussian());
    }

    using Biquad::reset;

  private:
    [[nodiscard]] double powerGain() const noexcept
    {
        const double c1{static_cast<double>(a1)};
        const double c2{static_cast<double>(a2)};
        const double r0{(1.0 + c2) / ((1.0 - c2) * ((1.0 + c2) * (1.0 + c2) - c1 * c1))};
        const double r1{-c1 * r0 / (1.0 + c2)};
        const double r2{-c1 * r1 - c2 * r0};
        const double d0{static_cast<double>(b0)};
        const double d1{static_cast<double>(b1)};
        const double d2{static_cast<double>(b2)};
        return (d0 * d0 + d1 * d1 + d2 * d2) * r0 + 2.0 * (d0 * d1 + d1 * d2) * r1 + 2.0 * d0 * d2 * r2;
    }

    float m_scale{1.f};
};

/// @ingroup generators
/// @brief What the syrinx radiates: the labial position x (smooth) or the labial velocity dx/dtau (6 dB per
/// octave brighter, sharp pulses on the saddle-node side).
enum class SyrinxSource
{
    Position,
    Velocity
};

/// @ingroup generators
/// @brief Control of one syrinx half; held until the next setControl().
struct SyrinxVoiceControl
{
    float f0Hz{1000.f};
    float effort{0.f};
    float tonality{0.5f};
};

/**
 * @ingroup generators
 * @brief Bird syrinx with one or two halves (labia): SyrinxNormalForm with the pitch imposed by warping time.
 *
 * The time scale gamma = f0 / f_cal(tonality, effort) makes the limit cycle run at f0, f_cal comes from the
 * calibration table and is clamped to 0.35 of its full-effort value near the saddle-node. Effort below the onset
 * is silent; onset, growth and timbre come from the dynamics. Roughness adds low-passed noise to alpha (pitch
 * wander, rasp). Two halves can be coupled diffusively on their oscillating parts only, so the coupling does not
 * shift their operating points. The output is (x - mean) / amplitude or v / velocity amplitude per half, a first
 * order DC block, times the effort level and the half's gain, roughly within +-0.5 at effort 1 and gain 1.
 * State and integration are double (RK4, substeps of at most 0.04 in tau). No allocation. @see SyrinxNormalForm
 * @see R. A. Suthers, "Contributions to birdsong from the left and right sides of the intact syrinx", Nature 347,
 * 473-477 (1990)
 */
class SyrinxOscillator
{
  public:
    static constexpr size_t kMaxVoices{2};
    static constexpr double kMinFreqFraction{0.35};
    static constexpr double kRoughnessScale{0.06};
    static constexpr double kTauStepMax{0.04};

    explicit SyrinxOscillator(const float sampleRate, const uint64_t seed = Random::kDefaultSeed) noexcept
        : m_sampleRate{sampleRate}
        , m_dt{1.0 / static_cast<double>(sampleRate)}
        , m_random{seed}
        , m_voices{Voice{sampleRate}, Voice{sampleRate}}
    {
        for (size_t k = 0; k < kMaxVoices; ++k)
        {
            setControl(k, {});
        }
        start();
    }

    void seed(const uint64_t value) noexcept
    {
        m_random.seed(value);
    }

    void setSource(const SyrinxSource source) noexcept
    {
        m_source = source;
        for (size_t k = 0; k < kMaxVoices; ++k)
        {
            setControl(k, m_voices[k].control);
        }
    }

    void setVoiceCount(const size_t count) noexcept
    {
        assert(count >= 1 && count <= kMaxVoices);
        m_voiceCount = std::clamp<size_t>(count, 1, kMaxVoices);
    }

    void setCoupling(const float coupling) noexcept
    {
        m_coupling = static_cast<double>(coupling);
    }

    void setVoiceGain(const size_t voice, const float gain) noexcept
    {
        m_voices[voice].gain = gain;
    }

    /// amount scales the alpha noise (0.06 standard deviation at 1); cutoffHz is its bandwidth.
    void setRoughness(const size_t voice, const float amount, const float cutoffHz) noexcept
    {
        m_voices[voice].roughness = static_cast<double>(amount) * kRoughnessScale;
        m_voices[voice].noise.setCutoff(m_sampleRate, cutoffHz);
    }

    void setDcBlockCutoff(const size_t voice, const float cutoffHz) noexcept
    {
        m_voices[voice].dcBlock.setCutoff(std::clamp(cutoffHz, 1.f, 0.45f * m_sampleRate));
    }

    void setControl(const size_t voice, const SyrinxVoiceControl& control) noexcept
    {
        Voice& v{m_voices[voice]};
        v.control = control;
        const double t{std::clamp(static_cast<double>(control.tonality), 0.0, 1.0)};
        const double e{std::clamp(static_cast<double>(control.effort), 0.0, SyrinxNormalForm::kEffortMax)};
        const double f0{std::clamp(static_cast<double>(control.f0Hz), 10.0, 0.45 * static_cast<double>(m_sampleRate))};
        v.alpha = SyrinxNormalForm::alphaOf(e, SyrinxCalibration::alphaOn(t));
        v.beta = SyrinxNormalForm::betaOf(t);
        v.gamma = f0 / std::max(SyrinxCalibration::freq(t, e), kMinFreqFraction * SyrinxCalibration::fullFreq(t));
        v.mean = SyrinxCalibration::mean(t, e);
        v.outputScale =
            1.0 / (m_source == SyrinxSource::Position ? SyrinxCalibration::fullAmp(t) : SyrinxCalibration::fullVamp(t));
        v.level = SyrinxNormalForm::effortLevel(e);
    }

    /// Starts a new sound: every half at the mean of its current control, at rest, filters cleared, DC block at a
    /// quarter of its f0 (override with setDcBlockCutoff() for a pitch glide).
    void start() noexcept
    {
        for (auto& v : m_voices)
        {
            v.state = {v.mean, 0.0};
            v.restX = v.mean;
            v.noise.reset();
            v.dcBlock.reset();
            v.dcBlock.setCutoff(std::clamp(0.25f * v.control.f0Hz, 1.f, 0.45f * m_sampleRate));
        }
    }

    [[nodiscard]] float step() noexcept
    {
        if (m_voiceCount == 1)
        {
            integrateSingle(m_voices[0], alphaWithRoughness(m_voices[0]));
        }
        else
        {
            integrateCoupled(alphaWithRoughness(m_voices[0]), alphaWithRoughness(m_voices[1]));
        }
        float out{0.f};
        for (size_t k = 0; k < m_voiceCount; ++k)
        {
            out += output(m_voices[k]);
        }
        return out;
    }

    void processBlock(const std::span<float> out) noexcept
    {
        std::ranges::generate(out, [this]() noexcept { return step(); });
    }

  private:
    using State = SyrinxNormalForm::State;

    struct Voice
    {
        explicit Voice(const float sampleRate)
            : dcBlock{sampleRate, 20.f}
        {
        }

        SyrinxVoiceControl control{};
        double alpha{0.0};
        double beta{0.0};
        double gamma{0.0};
        double mean{0.0};
        double outputScale{1.0};
        double level{0.0};
        double roughness{0.0};
        double restX{0.0};
        State state{};
        float gain{1.f};
        UnitLowPassNoise noise{};
        OnePoleFilter<OnePoleFilterCharacteristic::HighPass> dcBlock;
    };

    struct Derivative
    {
        double x{0.0};
        double v{0.0};
    };

    [[nodiscard]] double alphaWithRoughness(Voice& v) noexcept
    {
        if (v.roughness <= 0.0)
        {
            return v.alpha;
        }
        return v.alpha + v.roughness * static_cast<double>(v.noise.step(m_random));
    }

    [[nodiscard]] size_t substeps(const double gamma) const noexcept
    {
        return static_cast<size_t>(gamma * m_dt / kTauStepMax) + 1;
    }

    static void guard(Voice& v) noexcept
    {
        if (!(std::abs(v.state.x) < 50.0 && std::abs(v.state.v) < 500.0))
        {
            v.state = {v.restX, 0.0};
        }
    }

    void integrateSingle(Voice& v, const double alpha) noexcept
    {
        const size_t n{substeps(v.gamma)};
        const double hTau{v.gamma * m_dt / static_cast<double>(n)};
        for (size_t i = 0; i < n; ++i)
        {
            SyrinxNormalForm::rk4Step(v.state, alpha, v.beta, hTau);
        }
        guard(v);
    }

    /// RK4 in real time for both halves together; each half runs on its own warped time scale.
    void integrateCoupled(const double alpha0, const double alpha1) noexcept
    {
        Voice& v0{m_voices[0]};
        Voice& v1{m_voices[1]};
        const size_t n{substeps(std::max(v0.gamma, v1.gamma))};
        const double h{m_dt / static_cast<double>(n)};
        const double meanDiff{v1.mean - v0.mean};
        const double c{m_coupling};
        const auto deriv = [&](const State& s0, const State& s1) noexcept
        {
            const double k{c * (s1.x - s0.x - meanDiff)};
            return std::array<Derivative, 2>{
                Derivative{v0.gamma * s0.v, v0.gamma * (SyrinxNormalForm::force(s0.x, s0.v, alpha0, v0.beta) + k)},
                Derivative{v1.gamma * s1.v, v1.gamma * (SyrinxNormalForm::force(s1.x, s1.v, alpha1, v1.beta) - k)}};
        };
        const auto advance = [](const State& s, const Derivative& d, const double dt) noexcept
        { return State{s.x + dt * d.x, s.v + dt * d.v}; };
        for (size_t i = 0; i < n; ++i)
        {
            const State s0{v0.state};
            const State s1{v1.state};
            const auto k1 = deriv(s0, s1);
            const auto k2 = deriv(advance(s0, k1[0], 0.5 * h), advance(s1, k1[1], 0.5 * h));
            const auto k3 = deriv(advance(s0, k2[0], 0.5 * h), advance(s1, k2[1], 0.5 * h));
            const auto k4 = deriv(advance(s0, k3[0], h), advance(s1, k3[1], h));
            for (size_t k = 0; k < 2; ++k)
            {
                State& s{m_voices[k].state};
                s.x += h / 6.0 * (k1[k].x + 2.0 * k2[k].x + 2.0 * k3[k].x + k4[k].x);
                s.v += h / 6.0 * (k1[k].v + 2.0 * k2[k].v + 2.0 * k3[k].v + k4[k].v);
            }
        }
        guard(v0);
        guard(v1);
    }

    [[nodiscard]] float output(Voice& v) noexcept
    {
        const double raw{m_source == SyrinxSource::Position ? v.state.x - v.mean : v.state.v};
        const float blocked{v.dcBlock.step(static_cast<float>(raw * v.outputScale))};
        return static_cast<float>(v.level) * v.gain * blocked;
    }

    float m_sampleRate;
    double m_dt;
    Random m_random;
    std::array<Voice, kMaxVoices> m_voices;
    SyrinxSource m_source{SyrinxSource::Position};
    size_t m_voiceCount{1};
    double m_coupling{0.0};
};

}
