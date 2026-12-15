#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace AbacDsp
{

/**
 * @ingroup delays
 * @brief Keeps the 2x2 feedback matrix of a stereo delay from growing without bound.
 *
 * The matrix is stored as {L2L, R2R, L2R, R2L}. Its spectral radius (the largest eigenvalue magnitude) is the loop gain
 * of the feedback: above 1 the echoes grow. Below 1 the matrix is left alone. From 1 up to kDangerZone it is divided by
 * its radius (radius 1: endless echoes). From kDangerZone up it is divided by radius^kDangerRoot, which leaves a radius
 * slightly above 1 on purpose, so a user can push the feedback into build-up that a saturation then bounds.
 * The eigenvalues are those of a 2x2 matrix in closed form; no allocation.
 *
 * @see https://en.wikipedia.org/wiki/Spectral_radius
 * @see https://en.wikipedia.org/wiki/Eigenvalue_algorithm
 */
class SpectralRadiusStabiliser
{
  public:
    static constexpr size_t kL2L{0};
    static constexpr size_t kR2R{1};
    static constexpr size_t kL2R{2};
    static constexpr size_t kR2L{3};
    static constexpr float kDangerZone{1.8f};
    static constexpr float kDangerRoot{0.85f};

    [[nodiscard]] static float spectralRadius(const std::array<float, 4>& matrix) noexcept
    {
        const float trace = matrix[kL2L] + matrix[kR2R];
        const float determinant = matrix[kL2L] * matrix[kR2R] - matrix[kL2R] * matrix[kR2L];
        const float discriminant = trace * trace - 4.0f * determinant;
        if (discriminant < 0.0f)
        {
            return std::sqrt(std::max(determinant, 0.0f));
        }
        const float root = std::sqrt(discriminant);
        return std::max(std::abs(trace + root), std::abs(trace - root)) * 0.5f;
    }

    [[nodiscard]] static std::array<float, 4> stabilise(const std::array<float, 4>& matrix,
                                                        const float dangerZone = kDangerZone,
                                                        const float dangerRoot = kDangerRoot) noexcept
    {
        const float radius = spectralRadius(matrix);
        if (radius < 1.0f)
        {
            return matrix;
        }
        const float divisor = radius >= dangerZone ? std::pow(radius, dangerRoot) : radius;
        std::array<float, 4> applied{};
        std::ranges::transform(matrix, applied.begin(), [divisor](const float entry) { return entry / divisor; });
        return applied;
    }
};

} // namespace AbacDsp
