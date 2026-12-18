#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace khans
{

/// Gain with a linear ramp over each block, from the previous to the current target gain.
class GainClass
{
  public:
    void setGaindB(const double gaindB) noexcept { target_ = std::pow(10.0, gaindB / 20.0); }

    template <typename In, typename Out>
    void process(const In* in, Out* out, const std::size_t count) noexcept
    {
        const double step = count > 1 ? (target_ - previous_) / static_cast<double>(count - 1) : 0.0;
        std::transform(in, in + count, out, [gain = previous_, step](const In x) mutable {
            const double y = gain * static_cast<double>(x);
            gain += step;
            return static_cast<Out>(y);
        });
        previous_ = target_;
    }

  private:
    double target_{0.0};
    double previous_{0.0};
};

} // namespace khans
