#pragma once

#include <gameplay/ProjectileTable.hpp>

#include <cstddef>
#include <cstdint>
#include <span>

namespace gameplay
{
    /// A single dry muzzle report. Travel, reflections and the bullet's crack are separate.
    struct MuzzleBlast
    {
        static constexpr std::size_t Rate = 48000;        ///< Mono samples per second.
        static constexpr std::size_t Samples = Rate / 10; ///< Samples in the 100 ms source.

        /// Renders one discharge, including for a round with multiple pellets.
        ///
        /// @param out Destination for 16-bit PCM.
        /// @param projectile Weapon and round with its matched audio profile.
        /// @param seed Variation of the gas noise and attack for this discharge.
        /// @return False with a silent buffer if no usable profile is available.
        static bool Render(std::span<std::int16_t, Samples> out, const ProjectileTable::Projectile& projectile, std::uint32_t seed) noexcept;
    };
}
