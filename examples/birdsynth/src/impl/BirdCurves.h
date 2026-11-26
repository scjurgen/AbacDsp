#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <optional>
#include <span>

enum class CurveShape
{
    Linear,
    Exp,
    Smooth,
    Step
};

struct CurvePoint
{
    float t{0.f};
    float value{0.f};
};

/**
 * Breakpoint curve over the normalized element time t in [0, 1], as in the birdsynth score: values before the first
 * and after the last point are held. Linear interpolates the values, Exp their logarithms (values > 0), Smooth with a
 * raised cosine per segment, Step holds each value up to the next point. Fixed capacity, no allocation; create()
 * rejects what the Python reference rejects (no points, decreasing times, Exp with values <= 0).
 */
class BirdCurve
{
  public:
    static constexpr size_t kMaxPoints{16};

    BirdCurve() noexcept
        : BirdCurve(0.f)
    {
    }

    explicit BirdCurve(const float constant) noexcept
    {
        m_points[0] = {0.f, constant};
        m_points[1] = {1.f, constant};
        m_count = 2;
    }

    [[nodiscard]] static std::optional<BirdCurve> create(const std::span<const CurvePoint> points,
                                                         const CurveShape shape = CurveShape::Linear) noexcept
    {
        if (points.empty() || points.size() > kMaxPoints)
        {
            return std::nullopt;
        }
        for (size_t i = 1; i < points.size(); ++i)
        {
            if (points[i].t < points[i - 1].t)
            {
                return std::nullopt;
            }
        }
        if (shape == CurveShape::Exp &&
            std::ranges::any_of(points, [](const CurvePoint& p) { return !(p.value > 0.f); }))
        {
            return std::nullopt;
        }
        BirdCurve curve{points.front().value};
        curve.m_shape = shape;
        if (points.size() > 1)
        {
            std::ranges::copy(points, curve.m_points.begin());
            curve.m_count = points.size();
        }
        return curve;
    }

    [[nodiscard]] float at(const float t) const noexcept
    {
        const auto points = this->points();
        if (t <= points.front().t)
        {
            return points.front().value;
        }
        if (t >= points.back().t)
        {
            return points.back().value;
        }
        const auto next = std::ranges::upper_bound(points, t, {}, &CurvePoint::t);
        const CurvePoint& b{*next};
        const CurvePoint& a{*(next - 1)};
        if (m_shape == CurveShape::Step)
        {
            return a.value;
        }
        const float u{b.t > a.t ? (t - a.t) / (b.t - a.t) : 1.f};
        switch (m_shape)
        {
            case CurveShape::Exp:
                return std::exp(std::log(a.value) + (std::log(b.value) - std::log(a.value)) * u);
            case CurveShape::Smooth:
                return a.value + (b.value - a.value) * (0.5f - 0.5f * std::cos(std::numbers::pi_v<float> * u));
            case CurveShape::Linear:
            case CurveShape::Step:
                return a.value + (b.value - a.value) * u;
        }
        return a.value;
    }

    [[nodiscard]] float maxValue() const noexcept
    {
        return std::ranges::max(points(), {}, &CurvePoint::value).value;
    }

    [[nodiscard]] std::span<const CurvePoint> points() const noexcept
    {
        return {m_points.data(), m_count};
    }

    [[nodiscard]] CurveShape shape() const noexcept
    {
        return m_shape;
    }

  private:
    std::array<CurvePoint, kMaxPoints> m_points{};
    size_t m_count{0};
    CurveShape m_shape{CurveShape::Linear};
};

enum class ModShape
{
    Sine,
    Triangle,
    Saw,
    SawDown,
    Square
};

/// Unit-amplitude periodic wave for a phase in cycles.
[[nodiscard]] inline float periodic(const ModShape shape, const double phaseCycles) noexcept
{
    const auto frac = static_cast<float>(phaseCycles - std::floor(phaseCycles));
    switch (shape)
    {
        case ModShape::Triangle:
            return 1.f - 4.f * std::abs(frac - 0.5f);
        case ModShape::Saw:
            return 2.f * frac - 1.f;
        case ModShape::SawDown:
            return 1.f - 2.f * frac;
        case ModShape::Square:
            return frac < 0.5f ? 1.f : -1.f;
        case ModShape::Sine:
            return static_cast<float>(std::sin(2.0 * std::numbers::pi * phaseCycles));
    }
    return 0.f;
}
