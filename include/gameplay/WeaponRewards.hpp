#pragma once

#include <gameplay/Export.hpp>

#include <gameplay/Completion.hpp>
#include <gameplay/WeaponSettings.hpp>
#include <gameplay/material/GoldMaterial.hpp>
#include <gameplay/network/Loadout.hpp>

#include <foundry/HookGroup.hpp>
#include <foundry/black/Profile.hpp>
#include <foundry/black/ResourceKey.hpp>
#include <foundry/black/Weapon.hpp>
#include <foundry/game/CodeSite.hpp>

#include <array>
#include <atomic>
#include <cstdint>
#include <limits>
#include <optional>

namespace gameplay
{
    namespace network
    {
        class CampaignRules;
    }

    class InsaneRun;
    class WeaponMaterials;

    /// Controls the mission's starting weapon, finishes and ammunition rewards independently.
    class GAMEPLAY_API WeaponRewards
    {
    public:
        /// The reward decisions and weapon setup.
        static const std::array<foundry::game::CodeSite, 14> Sites;

        /// @param hooks Title hooks owned by the mod.
        /// @param settings Weapon settings shared with the other options pages.
        /// @param run The custom difficulty, absent if its game code did not match.
        /// @param materials First-person material selection, absent without the recording observer.
        /// @param campaign Optional campaign transport for this mod.
        WeaponRewards(foundry::HookGroup& hooks, WeaponSettings& settings, InsaneRun* run, WeaponMaterials* materials, network::CampaignRules& campaign);

        /// The finish switch only affects eligible player models. INSANE upgrades the entire weapon set.
        enum class Gold : std::uint8_t
        {
            Off,      ///< Use the original settings.
            Player,   ///< Only the player, and only weapons with a gold finish.
            Everyone, ///< Every weapon, including those with standard visuals.
        };

        /// @param campaign Selected profile.
        /// @param missions This slot's INSANE results.
        /// @return Whether the player can select Gold outside INSANE.
        static bool ClearedInsane(const black::CampaignProgress& campaign, const InsaneMissions& missions) noexcept
        {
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
        /// @param row Starting weapon, finish or a difficulty's ammunition switch.
        /// @return Whether this profile has earned the corresponding reward.
        /// @note At 0x1EE1B0 BLACK checks the final objective on this difficulty and every higher one.
        ///       At 0x1EE1D3 Black Ops receives the reward on entry. INSANE uses the same mission rules.
        static bool IsUnlocked(const black::CampaignProgress* progress, WeaponSettings::Row row) noexcept
        {
            if (!progress)
                return false;
            if (row == WeaponSettings::M16A2)
            {
                // BLACK awards the rifle on Black Ops itself, then everywhere after its final target.
                const auto& ops = progress->Missions[static_cast<std::size_t>(black::Difficulty::BlackOps)];
                return ops.back().Result == black::MissionResult::TargetMet || IsUnlocked(progress, WeaponSettings::AmmoBlackOps) || IsUnlocked(progress, WeaponSettings::AmmoInsane);
            }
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

        /// @param mode Mission's gold rule.
        /// @param player Whether this instance belongs to the local player.
        /// @param model Weapon definition key.
        /// @return Whether this instance receives the magazine and rate bonuses.
        static constexpr bool HasBonus(Gold mode, bool player, std::uint64_t model) noexcept
        {
            if (mode == Gold::Everyone)
                return true;
            if (mode != Gold::Player || !player)
                return false;
            return material::GoldMaterial::Index(model) < material::GoldMaterial::Weapons.size();
        }

        /// @param rounds Standard full magazine size.
        /// @return Gold capacity. Drop fractional rounds, then round up to five. Launchers stay single-shot.
        static constexpr std::uint32_t GoldCapacity(std::uint32_t rounds) noexcept
        {
            if (rounds <= 1)
                return rounds;
            constexpr std::uint32_t Step = 5;
            const auto whole = rounds * GoldPercent / 100;
            return (whole + Step - 1) / Step * Step;
        }

        /// @param settings Copy of the standard definition shared by upgraded instances only.
        static constexpr void ApplyGold(black::WeaponOptics& settings) noexcept
        {
            settings.MagazineSize = GoldCapacity(settings.MagazineSize);
            settings.Player.ShotInterval /= GoldPercent / 100.f;
            settings.AI.ShotInterval /= GoldPercent / 100.f;
        }

        /// @param weapon Active instance, including its actual settings after pickup or replacement.
        /// @return Playback speed for a shot, without accelerating other actions.
        float FireRate(const black::WeaponInstance& weapon) const noexcept
        {
            if (!upgraded || weapon.ID >= WeaponCount || !weapon.Optics)
                return 1.f;
            return weapon.Optics.Get() == &upgraded->Settings[weapon.ID] ? GoldPercent / 100.f : 1.f;
        }

        /// Reconciles profile changes and host reserve rules after the current frame.
        void Update();

        /// @param carried Inventory that owns the reserve.
        /// @param mode Active weapon settings.
        /// @return Whether a magazine refill would increase a valid pool without truncation.
        static constexpr bool NeedsRefill(const black::Inventory& carried, const black::WeaponOptics& mode) noexcept
        {
            return mode.AmmoKind < carried.Ammo.size() && mode.MagazineSize <= std::numeric_limits<std::uint16_t>::max() &&
                   carried.Ammo[mode.AmmoKind] < mode.MagazineSize;
        }

    private:
        /// @return This profile's reserve rule before session overrides.
        bool HasLocalInfiniteAmmo() const noexcept;

        static constexpr std::uint32_t GoldPercent = 133; ///< Magazine and fire rate relative to the standard definition.

        static constexpr unsigned WeaponCount = 17; ///< Primary definitions in both regional releases.

        /// Copy of the mission's weapon definitions in title memory. The original records stay untouched.
        struct GoldTable
        {
            black::WeaponTable Table;                                                 ///< Published only after every definition points to its final settings.
            alignas(16) std::array<black::WeaponDefinition, WeaponCount> Definitions; ///< Same indices as BLACK's weapon database.
            alignas(16) std::array<black::WeaponOptics, WeaponCount> Settings;        ///< Gold settings for each upgraded definition.
        };

        static_assert(alignof(GoldTable) == 16 && sizeof(black::WeaponOptics) % 16 == 0);

        /// @param mode Rule for the mission being loaded.
        void SelectWeapons(Gold mode);

        foundry::GPointer<const black::WeaponTable> standard;                          ///< Borrowed, restored before selecting a new set.
        foundry::GPointer<GoldTable> upgraded;                                         ///< Allocated once on the title heap and retained with its weapon pool.
        Gold gold = Gold::Off;                                                         ///< Accessed by mission loading and weapon creation on the title thread.
        const WeaponSettings& options;                                                 ///< The live difficulty toggles.
        static constexpr std::size_t Locked = std::numeric_limits<std::size_t>::max(); ///< No reserve reward this mission.
        std::atomic<std::size_t> ammo = Locked;                                        ///< Eligible row for the loaded mission, independent of the user's switch.
        network::CampaignRules& rules;                                                 ///< Non-owning reference to this mod's network state.
        std::optional<network::Loadout> loadout;                                       ///< Active weapon decisions until the next mission.
        std::atomic<bool> silver = false;                                              ///< Resource key bit, independent of reserve ammunition.
        std::atomic<bool> original = false;                                            ///< Original mission rule for other characters.
    };
}
