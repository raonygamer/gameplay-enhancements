#pragma once

#include <foundry/black/Camera.hpp>
#include <foundry/black/Muzzle.hpp>

#include <array>
#include <cstdint>
#include <optional>

namespace gameplay
{
    /// Parameters shared by the flash vertex program and the game's first-person draw.
    struct FlashProjection
    {
        /// Four rows of the title's transposed constants, beginning at c112.
        using Transform = std::array<std::array<float, 4>, 4>;

        std::array<float, 4> Origin; ///< Screen centre in clip coordinates, device depth and stage opacity.
        std::array<float, 4> Shape;  ///< Projected half extents and foreshortened barrel direction in those units.
        std::array<float, 4> Pulse;  ///< Noise offset in three dimensions and the current stage.

        /// Projects the game's already scaled muzzle plane without its per-frame texture spin.
        ///
        /// @param matrix Model through projection, including this stage's size and any suppressor offset.
        /// @param stage The game's flash stage, from zero to two.
        /// @param alpha The stage's native alpha.
        /// @param seed Stable for one accepted shot.
        /// @return Draw parameters, or none when the original draw should run.
        static std::optional<FlashProjection> Project(const Transform& matrix, unsigned stage, unsigned alpha, std::uint32_t seed) noexcept;

        /// Builds the clip transform for an actor's muzzle in the opaque scene camera.
        /// @param camera World to viewport transform before the viewmodel projection.
        /// @param muzzle Final attachment, including the barrel and suppressor.
        /// @param size Stage half extent in weapon units.
        /// @return A camera-facing plane whose third axis follows the bore.
        static Transform World(const black::RenderCamera& camera, const black::MuzzleTransform& muzzle, float size) noexcept;
    };

    /// Magnum cylinder rim and gap in homogeneous clip space.
    struct CylinderProjection
    {
        std::array<float, 4> Origin;   ///< Cylinder axis between the two faces.
        std::array<float, 4> Lateral;  ///< Across the cylinder, including the depth gradient.
        std::array<float, 4> Vertical; ///< Normal to the top strap in the same plane.
        std::array<float, 4> Axial;    ///< Clip-space displacement one millimetre back along the cylinder.
        std::array<float, 4> Pulse;    ///< Seed and strength, independent of the muzzle opacity.

        /// @param matrix Scaled and spun muzzle plane at c112.
        /// @param angle Native texture roll in degrees.
        /// @param size Stage size before the title's 0.2 multiplier.
        /// @param extension Current suppressor translation along the bore.
        /// @param pulse Stable per-shot noise coordinates and envelope.
        /// @return Cylinder in model axes, without the texture roll.
        static CylinderProjection Project(const FlashProjection::Transform& matrix, float angle, float size, float extension, std::array<float, 4> pulse) noexcept;
    };

    static_assert(sizeof(CylinderProjection) == 20 * sizeof(float));
    static_assert(sizeof(FlashProjection) == 12 * sizeof(float));
}
