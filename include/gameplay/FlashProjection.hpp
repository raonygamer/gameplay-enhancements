#pragma once

#include <gameplay/Export.hpp>

#include <foundry/black/Camera.hpp>
#include <foundry/black/Muzzle.hpp>

#include <array>
#include <cstdint>
#include <optional>

namespace gameplay
{
    /// Parameters shared by the flash vertex program and the game's first-person draw.
    struct GAMEPLAY_API FlashProjection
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

    /// A light source inside the first-person weapon, projected against its depth.
    struct GAMEPLAY_API VentProjection
    {
        /// Opening measured relative to the unsuppressed muzzle in millimetres.
        struct Opening
        {
            float Right;      ///< Local offset across the receiver.
            float Up;         ///< Local offset above the bore.
            float Back;       ///< Distance behind the muzzle.
            float HalfWidth;  ///< Along the receiver for a port, across it for a cylinder.
            float HalfHeight; ///< Distance above and below the anchor.
            bool Cylinder;    ///< Add the two strips that wrap the Magnum's front bevel.
        };

        std::array<float, 4> Origin;   ///< Centre of the opening.
        std::array<float, 4> Lateral;  ///< Horizontal half extent including depth gradient.
        std::array<float, 4> Vertical; ///< Vertical half extent in the same plane.
        std::array<float, 4> Axial;    ///< One millimetre back along the bore.
        std::array<float, 4> Pulse;    ///< Seed and strength independent of the muzzle opacity.
        std::uint32_t Segments;        ///< Quads around the rim, zero for a flat port.

        /// @param weapon Definition name of the first-person weapon.
        /// @return Opening with a measured attachment, or none for a closed or unseen action.
        static const Opening* Find(std::uint64_t weapon) noexcept;

        /// @param opening Location and dimensions in weapon space.
        /// @param matrix Scaled and spun muzzle plane at c112.
        /// @param angle Native texture roll in degrees.
        /// @param size Stage size before the title's 0.2 multiplier.
        /// @param extension Current suppressor translation along the bore.
        /// @param pulse Stable per-shot noise coordinates and envelope.
        /// @return Opening in model axes, without the texture roll.
        static VentProjection Project(const Opening& opening, const FlashProjection::Transform& matrix, float angle, float size, float extension, std::array<float, 4> pulse) noexcept;
    };

    static_assert(sizeof(VentProjection) == 20 * sizeof(float) + sizeof(std::uint32_t));
    static_assert(sizeof(FlashProjection) == 12 * sizeof(float));
}
