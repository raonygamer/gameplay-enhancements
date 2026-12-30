#pragma once

#include <gameplay/Export.hpp>

#include <gameplay/InsaneRun.hpp>

#include <foundry/GPointer.hpp>
#include <foundry/HookGroup.hpp>
#include <foundry/black/Character.hpp>
#include <foundry/game/CodeSite.hpp>

#include <array>
#include <cstdint>
#include <optional>

namespace gameplay::network
{
    class CampaignRules;
}

namespace gameplay
{
    /// A third weapon for the player on INSANE.
    ///
    /// The player's inventory has room for three slots from the game's start, and each respawn during an INSANE run
    /// opens the third; any other leaves the game's two. The game's own code then carries the third weapon: it refuses
    /// one already carried, takes one into an empty slot or in place of the weapon in hand, gives them back when the
    /// player goes, and words the prompt over a weapon by whether a slot is empty. What knows two slots alone is
    /// taught the third: the switch, by SlotOrder; the checks of whether the player has a weapon already; and the
    /// checkpoint, beside whose loadout this keeps the third weapon.
    ///
    /// @note Runs on the title's thread. The game makes the player's character once, as it starts, and empties its
    ///       slots at each respawn, a mission's first included.
    class GAMEPLAY_API ThirdSlot
    {
    public:
        /// The instructions it hooks, and those it goes on at, in the order Sites lists them.
        static const std::array<foundry::game::CodeSite, 5> Sites;

        /// Makes room for the third slot and opens it during runs, through its hooks.
        ///
        /// @param hooks The mod's hooks, which outlive this.
        /// @param insane The runs it opens the slot in, which outlive this.
        /// @param campaign Identifies guests whose entire inventory comes from the server.
        ThirdSlot(foundry::HookGroup& hooks, const InsaneRun& insane, const network::CampaignRules& campaign);

        /// Keeps one owner of the hooks.
        ThirdSlot(const ThirdSlot&) = delete;
        /// Keeps one owner of the hooks.
        ThirdSlot& operator=(const ThirdSlot&) = delete;

        /// Promotes the waiting weapon after any drop once the title finishes its inventory transaction.
        void FillVacancy() const noexcept;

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

        const InsaneRun& run;                      ///< Whether a run is played.
        foundry::GPointer<black::Inventory> owned; ///< The player's inventory, null until it has room for three slots.
        std::optional<Kept> kept;                  ///< The last checkpoint's third weapon, none before the first.
    };
}
