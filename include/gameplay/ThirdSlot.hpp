#pragma once

#include <gameplay/InsaneRun.hpp>

#include <foundry/GPointer.hpp>
#include <foundry/HookGroup.hpp>
#include <foundry/black/Character.hpp>
#include <foundry/game/CodeSite.hpp>

#include <array>
#include <cstdint>
#include <optional>

namespace gameplay
{
    /// A third weapon for the player on INSANE.
    ///
    /// A level loaded for an INSANE run gives the player's inventory three slots instead of two. The game's own code
    /// then carries the third weapon: it refuses one already carried, takes one into an empty slot or in place of the
    /// weapon in hand, gives them back when the player goes, and words the prompt over a weapon by whether a slot is
    /// empty. What knows two slots alone is taught the third: the switch, by SlotOrder; the checks of whether the
    /// player has a weapon already; and the checkpoint, beside whose loadout this keeps the third weapon.
    ///
    /// @note Runs on the title's thread. An inventory keeps its slots until its level is released, so a level loaded
    ///       for another difficulty has two and nothing here changes it.
    class ThirdSlot
    {
    public:
        /// The instructions it hooks, and those it goes on at, in the order Sites lists them.
        static const std::array<foundry::game::CodeSite, 4> Sites;

        /// Gives the player three slots through its hooks as a run's level loads.
        ///
        /// @param hooks The mod's hooks, which outlive this.
        /// @param insane The runs it gives the slots in, which outlive this.
        ThirdSlot(foundry::HookGroup& hooks, const InsaneRun& insane);

        /// Keeps one owner of the hooks.
        ThirdSlot(const ThirdSlot&) = delete;
        /// Keeps one owner of the hooks.
        ThirdSlot& operator=(const ThirdSlot&) = delete;

    private:
        /// The third weapon as a checkpoint keeps it, as black::Loadout keeps the other two.
        struct Kept
        {
            std::uint64_t Weapon;    ///< Its name, as WeaponDefinition::Name.
            std::uint16_t Rounds;    ///< Rounds in it.
            std::uint8_t Suppressed; ///< Whether its suppressor is fitted.
        };

        /// Keeps the third weapon at a checkpoint, or that there is none.
        ///
        /// @param inventory The player's inventory.
        void Keep(const black::Inventory& inventory);

        /// Gives the player back the third weapon the last checkpoint kept, once the game gave the other two.
        ///
        /// @param character The player's character.
        void Restore(foundry::GPointer<black::Character> character);

        const InsaneRun& run;     ///< Whether a run is played.
        std::optional<Kept> kept; ///< The last checkpoint's third weapon, none before the mission's first.
    };
}
