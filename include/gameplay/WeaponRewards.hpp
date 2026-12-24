#pragma once

#include <gameplay/Completion.hpp>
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
    class WeaponMaterials;

    /// Separates BLACK's silver weapon set from its unlimited reserve ammunition.
    class WeaponRewards
    {
    public:
        /// The loader, the four decisions that read its flag and the manual reload check.
        static const std::array<foundry::game::CodeSite, 6> Sites;

        /// @param hooks Title hooks owned by the mod.
        /// @param settings Weapon settings shared with the other options pages.
        /// @param run The custom difficulty, absent if its game code did not match.
        /// @param materials First-person material selection, absent without the recording observer.
        WeaponRewards(foundry::HookGroup& hooks, WeaponSettings& settings, const InsaneRun* run, WeaponMaterials* materials);

        /// @param campaign Selected profile.
        /// @param missions This slot's INSANE results.
        /// @param playingInsane Whether INSANE owns the active Black Ops mission.
        /// @return Whether a selected golden finish applies here. Every mission must count on other difficulties.
        static bool CanUseGold(const black::CampaignProgress& campaign, const InsaneMissions& missions, bool playingInsane) noexcept
        {
            if (playingInsane)
                return true;
            for (std::size_t mission = 0; mission < missions.size(); ++mission)
                if (!CountsInsane(campaign, missions, mission))
                    return false;
            return true;
        }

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

        /// @param progress Active profile, or null before the game resolves it.
        /// @param row Weapon finish or a difficulty's ammunition switch.
        /// @return Whether this profile has earned the corresponding reward.
        /// @note At 0x1EE1B0 BLACK checks the final objective on this difficulty and every higher one.
        ///       At 0x1EE1D3 Black Ops receives the reward on entry. INSANE uses the same mission rules.
        static bool IsUnlocked(const black::CampaignProgress* progress, WeaponSettings::Row row) noexcept
        {
            if (!progress)
                return false;
            if (row == WeaponSettings::Golden)
                return IsUnlocked(progress, WeaponSettings::AmmoInsane);
            if (row == WeaponSettings::AmmoInsane || row == WeaponSettings::AmmoBlackOps)
            {
                const auto& ops = progress->Missions[static_cast<std::size_t>(black::Difficulty::BlackOps)];
                for (std::size_t mission = 0; mission < black::Mission::Count; ++mission)
                {
                    if (row == WeaponSettings::AmmoInsane ? IsInsaneOpen(*progress, mission) : ops[mission].Unlocked != 0)
                        return true;
                }
                return false;
            }
            if (row == WeaponSettings::Silver)
                return IsUnlocked(progress, WeaponSettings::AmmoEasy) || IsUnlocked(progress, WeaponSettings::AmmoBlackOps) || IsUnlocked(progress, WeaponSettings::AmmoInsane);
            if (row < WeaponSettings::AmmoEasy || row > WeaponSettings::AmmoHard)
                return false;
            for (std::size_t difficulty = row - WeaponSettings::AmmoEasy; difficulty < black::DifficultyCount; ++difficulty)
            {
                if (progress->Missions[difficulty].back().Result == black::MissionResult::TargetMet)
                    return true;
            }
            return false;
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

        const WeaponSettings& options;                                                 ///< The live difficulty toggles.
        static constexpr std::size_t Locked = std::numeric_limits<std::size_t>::max(); ///< No reserve reward this mission.
        std::atomic<std::size_t> ammo = Locked;                                        ///< Eligible row for the loaded mission, independent of the user's switch.
        std::atomic<bool> original = false;                                            ///< Original mission rule for other characters.
    };
}
