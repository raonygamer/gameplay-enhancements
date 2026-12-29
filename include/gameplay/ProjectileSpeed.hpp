#pragma once

#include <gameplay/Export.hpp>

#include <gameplay/ProjectileTable.hpp>

#include <foundry/HookGroup.hpp>
#include <foundry/game/CodeSite.hpp>

#include <bjit/guest/Memory.hpp>

#include <array>

namespace gameplay
{
    /// Shots at their weapons' projectile speeds, for the weapons a ProjectileTable lists.
    ///
    /// The game launches the player's bullets at its own speed and delays the other shots' distant impacts as if
    /// every weapon fired at 144 m/s. Here a listed weapon's bullets travel at its speed, and its delayed impacts
    /// wait their distance over it; an unlisted weapon's keep the game's.
    ///
    /// @note Runs on the title's threads; the table does not change after construction.
    class GAMEPLAY_API ProjectileSpeed
    {
    public:
        /// The instructions it hooks, in the order its sites list them.
        static const std::array<foundry::game::CodeSite, 2> Sites;

        /// AI sniper clock, independent of the ordinary impact queue.
        static const foundry::game::CodeSite SniperClock;

        /// Hooks the bullets' launch and the impacts' delay.
        ///
        /// @param hooks The mod's hooks, which outlive this.
        /// @param projectiles The speeds to give, which outlive this.
        /// @param sniperClock Whether BLACK's separate sniper clock matched.
        ProjectileSpeed(foundry::HookGroup& hooks, const ProjectileTable& projectiles, bool sniperClock);

        /// Keeps one owner of the hooks.
        ProjectileSpeed(const ProjectileSpeed&) = delete;
        /// Keeps one owner of the hooks.
        ProjectileSpeed& operator=(const ProjectileSpeed&) = delete;

    private:
        /// @param mode A black::FireMode in title memory, or zero.
        /// @return The projectiles of the weapon that fired it, or null for none or a weapon the table leaves out.
        /// @note Logs each listed weapon's speed on its first shot.
        const ProjectileTable::Projectile* Find(bjit::guest::Address mode) const noexcept;

        const ProjectileTable& table; ///< The speeds, by weapon.
    };
}
