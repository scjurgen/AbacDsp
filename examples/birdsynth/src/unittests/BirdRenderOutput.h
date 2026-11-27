#pragma once

#include <algorithm>
#include <cmath>
#include <numbers>
#include <span>
#include <vector>

/**
 * The channels a headless render writes: stereo as rendered, or mono as (L + R) / sqrt(2), which equals the bird
 * before a centred constant-power pan. Peak and normalization act on these written channels, so a normalized mono
 * file peaks at the target and not 3 dB above it.
 */
struct RenderOutput
{
    std::vector<std::vector<float>> channels;

    [[nodiscard]] static RenderOutput of(const std::span<const float> left, const std::span<const float> right,
                                         const bool stereo)
    {
        RenderOutput out{};
        if (stereo)
        {
            out.channels = {std::vector<float>(left.begin(), left.end()),
                            std::vector<float>(right.begin(), right.end())};
            return out;
        }
        std::vector<float> mono(std::min(left.size(), right.size()));
        std::ranges::transform(left.first(mono.size()), right.first(mono.size()), mono.begin(),
                               [](const float a, const float b) { return (a + b) / std::numbers::sqrt2_v<float>; });
        out.channels = {std::move(mono)};
        return out;
    }

    [[nodiscard]] float peak() const noexcept
    {
        float result{0.f};
        for (const auto& channel : channels)
        {
            for (const float x : channel)
            {
                result = std::max(result, std::abs(x));
            }
        }
        return result;
    }

    void normalizeTo(const float dbfs) noexcept
    {
        const float current{peak()};
        if (current <= 0.f)
        {
            return;
        }
        const float gain{std::pow(10.f, dbfs / 20.f) / current};
        for (auto& channel : channels)
        {
            std::ranges::transform(channel, channel.begin(), [gain](const float x) { return gain * x; });
        }
    }
};
