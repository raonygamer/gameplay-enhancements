#pragma once

#include <gameplay/Export.hpp>

#include <gameplay/InsaneRun.hpp>

#include <foundry/HookGroup.hpp>
#include <foundry/game/CodeSite.hpp>

#include <array>
#include <cstdint>

namespace gameplay
{
    namespace network
    {
        class CampaignRules;
    }

    /// How INSANE fights: harder than Black Ops, whose missions it plays.
    ///
    /// While an INSANE run is played, enemies' bullets do half again their damage, and enemies come with two thirds of
    /// their health. The player carries one health pack at most, which heals a quarter of what it would; the small
    /// packs used where they are picked up heal as ever. The player's and the enemies' shots spread half as wide. A
    /// sniper's opening shot strikes the ground in the player's view, clear of the player. A WA2000's bullet from far
    /// and from above (SniperShot) kills the player whatever its damage, even from a blank burst; other hits hurt by
    /// their damage.
    ///
    /// @note Runs on the title's threads.
    class GAMEPLAY_API InsaneCombat
    {
    public:
        /// What enemies' bullets' damage is multiplied by.
        static constexpr float EnemyDamage = 1.5f;
        /// What enemies' health is multiplied by as they enter the level.
        static constexpr float EnemyHealth = 0.67f;
        /// The most health packs the player carries.
        static constexpr std::uint8_t HealthPackLimit = 1;
        /// The share of a carried pack's healing the player gets.
        static constexpr float CarriedPackShare = 0.25f;
        /// What the player's and the enemies' shots' spread is multiplied by.
        static constexpr float SpreadShare = 0.5f;
        /// The instructions it hooks, and those it goes on at, in the order Sites lists them.
        static const std::array<foundry::game::CodeSite, 9> Sites;

        /// Changes the fighting through its hooks while a run is played.
        ///
        /// @param hooks The mod's hooks, which outlive this.
        /// @param insane The runs it changes the fighting of, which outlive this.
        /// @param rules Identifies the authority for squad hits and outlives this.
        InsaneCombat(foundry::HookGroup& hooks, const InsaneRun& insane, const network::CampaignRules& rules);

        /// Keeps one owner of the hooks.
        InsaneCombat(const InsaneCombat&) = delete;
        /// Keeps one owner of the hooks.
        InsaneCombat& operator=(const InsaneCombat&) = delete;

    private:
        const InsaneRun& run; ///< Whether a run is played.
    };
}
