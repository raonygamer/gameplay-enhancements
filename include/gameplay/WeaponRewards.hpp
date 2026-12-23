#pragma once

#include <gameplay/WeaponSettings.hpp>

#include <foundry/HookGroup.hpp>
#include <foundry/black/Profile.hpp>
#include <foundry/black/Weapon.hpp>
#include <foundry/game/CodeSite.hpp>

#include <array>
#include <atomic>
#include <cstdint>
#include <limits>
#include <optional>

namespace gameplay
{
    class InsaneRun;

    /// Separates BLACK's silver weapon set from its unlimited reserve ammunition.
    class WeaponRewards
    {
    public:
        /// The loader, the four decisions that read its flag and the manual reload check.
        static const std::array<foundry::game::CodeSite, 6> Sites;

        /// @param hooks Title hooks owned by the mod.
        /// @param settings Weapon settings shared with the other options pages.
        /// @param run The custom difficulty, absent if its game code did not match.
        WeaponRewards(foundry::HookGroup& hooks, WeaponSettings& settings, const InsaneRun* run);

        /// @param difficulty BLACK's campaign difficulty index.
        /// @param playingInsane Whether the Black Ops slot is serving an INSANE run.
        /// @return Corresponding toggle, or none outside the campaign difficulties.
        static constexpr std::optional<WeaponSettings::Row> AmmoRow(std::uint32_t difficulty, bool playingInsane) noexcept
        {
            if (difficulty >= black::DifficultyCount)
                return std::nullopt;
            if (playingInsane && difficulty == static_cast<std::uint32_t>(black::Difficulty::BlackOps))
                return WeaponSettings::AmmoInsane;
            return static_cast<WeaponSettings::Row>(WeaponSettings::AmmoEasy + difficulty);
        }

        /// @param inventory The player's carried ammunition.
        /// @param settings Magazine and ammo kind for the current fire mode.
        /// @return Whether a refill to one magazine would increase the player's reserve.
        static constexpr bool NeedsRefill(const black::Inventory& inventory, const black::WeaponOptics& settings) noexcept
        {
            return settings.AmmoKind < inventory.Ammo.size() && settings.MagazineSize <= std::numeric_limits<std::uint16_t>::max() &&
                   inventory.Ammo[settings.AmmoKind] < settings.MagazineSize;
        }

    private:
        /// @return Whether BLACK should supply unlimited reserves for this mission's player.
        bool HasInfiniteAmmo() const noexcept;

        const WeaponSettings& options;      ///< The live difficulty toggles.
        const InsaneRun* insane;            ///< Distinguishes INSANE from a regular Black Ops run.
        std::atomic<bool> original = false; ///< Original mission rule for other characters.
    };
}
