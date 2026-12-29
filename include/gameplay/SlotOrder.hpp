#pragma once

#include <gameplay/Export.hpp>

#include <foundry/GPointer.hpp>
#include <foundry/black/Inventory.hpp>

#include <cstddef>
#include <span>

namespace gameplay
{
    /// The order three weapons come to hand in, where the game draws them from the first two slots alone.
    ///
    /// The weapon in hand is in slot 0 or 1 and the next to draw in the other, as the game has it; the third waits in
    /// the last slot. Each switch sends the weapon put away to wait and brings the waiting one to the slot it left, so
    /// the switch goes through the three in turn. The last slot is filled only while the first two are.
    ///
    /// @note The game's switch draws slot 1 − Inventory::Slot (0x1BAB17, 0x1F06C7, 0x1F0817), and its first-person
    ///       animator has room for two slots, as Inventory::Slot tells.
    class GAMEPLAY_API SlotOrder
    {
    public:
        /// The slots the order is of.
        static constexpr std::size_t Count = 3;
        /// The slot of the weapon that waits.
        static constexpr std::size_t Waiting = 2;

        /// Every slot of an inventory that has three.
        using Slots = std::span<foundry::GPointer<black::WeaponInstance>, Count>;

        /// Moves the weapons on after a switch: the one put away waits, and the one that waited is the next to draw.
        ///
        /// @param slots The inventory's slots, the weapon drawn already in hand.
        /// @param hand The slot of the weapon in hand.
        /// @return Whether the weapons moved: false where none waits or the weapon in hand is in neither of the
        ///         first two slots.
        static bool Advance(Slots slots, int hand) noexcept;

        /// @param slots Current weapons.
        /// @param hand Slot of the weapon in hand.
        /// @return Whether a waiting weapon moved into the empty switch slot.
        static bool Fill(Slots slots, int hand) noexcept;

        /// Empties the slot the game would draw next for a weapon being picked up, by having its weapon wait.
        ///
        /// @param slots The inventory's slots.
        /// @param hand The slot of the weapon in hand.
        /// @return Whether a weapon moved: false where the first two slots are not both filled, a weapon already
        ///         waits, or the weapon in hand is in neither of the first two slots.
        static bool MakeRoom(Slots slots, int hand) noexcept;
    };
}
