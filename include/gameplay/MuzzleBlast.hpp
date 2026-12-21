#pragma once

#include <gameplay/ProjectileTable.hpp>

#include <cstddef>
#include <cstdint>
#include <span>

namespace gameplay
{
    /// One muzzle report with a diffuse tail. Travel, room reverb and the bullet crack are separate.
    struct MuzzleBlast
    {
        static constexpr std::size_t Rate = 48000;            ///< Mono samples per second.
        static constexpr std::size_t Samples = Rate * 9 / 10; ///< Full report, 900 ms.
        static constexpr std::size_t Minimum = Rate / 10;     ///< Shortest report, 100 ms.

        static constexpr float Range = 1000.f; ///< Minimum audible range in metres for world gunfire.

        /// @param distance Actual distance to the shooter in metres.
        /// @param reference Level's near distance in metres.
        /// @param originalRange Level's cutoff, retained when longer than Range.
        /// @param trim Sample-specific gain BLACK already applied.
        /// @return Linear pressure falloff, recording trim correction and fade near the range limit.
        static float WorldGain(float distance, float reference, float originalRange, float trim) noexcept;

        /// Resolves a first-person report sample to its weapon, including silver variants.
        ///
        /// @param table Weapon and round profiles.
        /// @param sample SoundSample::Key from the player's main report.
        /// @return The explicitly listed weapon, its regular counterpart for a silver sample,
        ///         or null when neither is available.
        static const ProjectileTable::Projectile* FindReport(const ProjectileTable& table, std::uint64_t sample) noexcept;

        /// Renders one discharge, including for a round with multiple pellets.
        ///
        /// @param out Destination for 16-bit PCM, Minimum to Samples frames.
        /// @param projectile Weapon and round with its matched audio profile.
        /// @param seed Variation of the gas noise and attack for this discharge.
        /// @return False with a silent buffer if the length or profile is invalid.
        static bool Render(std::span<std::int16_t> out, const ProjectileTable::Projectile& projectile, std::uint32_t seed) noexcept;
    };
}
