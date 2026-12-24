#include <gameplay/SlotOrder.hpp>

#include <utility>

namespace gameplay
{
    namespace
    {
        /// @param hand The slot of the weapon in hand.
        /// @return Whether the game can have drawn a weapon from it.
        bool IsDrawn(int hand) noexcept
        {
            return hand == 0 || hand == 1;
        }
    }

    bool SlotOrder::Advance(Slots slots, int hand) noexcept
    {
        if (!IsDrawn(hand) || !slots[Waiting])
        {
            return false;
        }
        std::swap(slots[static_cast<std::size_t>(1 - hand)], slots[Waiting]);
        return true;
    }

    bool SlotOrder::Fill(Slots slots, int hand) noexcept
    {
        if (!IsDrawn(hand) || !slots[static_cast<std::size_t>(hand)] || slots[static_cast<std::size_t>(1 - hand)])
            return false;
        return Advance(slots, hand);
    }

    bool SlotOrder::MakeRoom(Slots slots, int hand) noexcept
    {
        if (!IsDrawn(hand) || !slots[0] || !slots[1] || slots[Waiting])
        {
            return false;
        }
        slots[Waiting] = std::exchange(slots[static_cast<std::size_t>(1 - hand)], nullptr);
        return true;
    }
}
