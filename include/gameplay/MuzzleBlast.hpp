#pragma once

#include <gameplay/Export.hpp>

#include <gameplay/ProjectileTable.hpp>

#include <cstddef>
#include <cstdint>
#include <span>

namespace gameplay
{
    /// A dry mono muzzle report. Travel, room reverb and the bullet crack are separate.
    struct GAMEPLAY_API MuzzleBlast
    {
        static constexpr std::size_t Rate = 48000;            ///< Mono samples per second.
        static constexpr std::size_t Samples = Rate * 9 / 10; ///< Full report, 900 ms.
        static constexpr std::size_t Minimum = Rate / 10;     ///< Shortest report, 100 ms.

        static constexpr float Range = 1000.f; ///< Minimum audible range in metres for world gunfire.

        /// The dry voice to use for a selected sound bank.
        struct Report
        {
            const ProjectileTable::Projectile* Profile; ///< Matched weapon or null for a stock sample.
            bool Suppressed;                            ///< Apply the suppressor to this weapon's report.
        };

        /// @param distance Actual distance to the shooter in metres.
        /// @param reference Level's near distance in metres.
        /// @param originalRange Level's cutoff, retained when longer than Range.
        /// @param trim Sample-specific gain BLACK already applied.
        /// @param requested Gain submitted by BLACK, including the recording trim.
        /// @return Replacement gain with compressed distance and priority loss, or zero for a muted shot.
        static float WorldGain(float distance, float reference, float originalRange, float trim, float requested) noexcept;

        /// Resolves a first-person report sample to its weapon, including silver and suppressed variants.
        ///
        /// @param table Weapon and round profiles.
        /// @param sample SoundSample::Key from the player's main report.
        /// @return The matching profile and suppressor state. Unknown names keep their stock sample.
        static Report FindReport(const ProjectileTable& table, std::uint64_t sample) noexcept;

        /// Renders one discharge, including for a round with multiple pellets.
        ///
        /// @param out Destination for 16-bit PCM, Minimum to Samples frames.
        /// @param projectile Weapon and round with its matched audio profile.
        /// @param seed Variation of the gas noise and attack for this discharge.
        /// @param suppressed Whether to attenuate the discharge and expose the action.
        /// @return False with a silent buffer if the length or profile is invalid.
        static bool Render(std::span<std::int16_t> out, const ProjectileTable::Projectile& projectile, std::uint32_t seed, bool suppressed = false) noexcept;
    };
}
