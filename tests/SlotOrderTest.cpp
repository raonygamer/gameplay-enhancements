#include <gameplay/SlotOrder.hpp>
#include <runner/tests/Suite.hpp>

#include <array>
#include <cstdio>

namespace
{
    using gameplay::SlotOrder;
    using Weapon = foundry::GPointer<black::WeaponInstance>;

    int failures = 0;

    /// @param passed Whether the check held.
    /// @param what What was checked.
    void Check(bool passed, const char* what)
    {
        if (!passed)
        {
            std::fprintf(stderr, "FAIL: %s\n", what);
            ++failures;
        }
    }

    /// Stand for weapons; nothing reads what is at them.
    constexpr Weapon Rifle(0x1000);
    constexpr Weapon Pistol(0x2000);
    constexpr Weapon Shotgun(0x3000);
    constexpr Weapon Sniper(0x4000);

    /// An inventory as the game's code leaves it: the slots and the one in hand.
    struct Hand
    {
        std::array<Weapon, SlotOrder::Count> Slots; ///< The weapons carried.
        int Slot = 0;                               ///< The slot of the weapon in hand.

        /// @return The weapon in hand.
        Weapon Get() const
        {
            return Slots[static_cast<std::size_t>(Slot)];
        }

        /// Switches as the game does: draws the other of the first two slots, if it has a weapon.
        ///
        /// @return The weapon in hand.
        Weapon Switch()
        {
            if (Slots[static_cast<std::size_t>(1 - Slot)])
            {
                Slot = 1 - Slot;
                SlotOrder::Advance(Slots, Slot);
            }
            return Get();
        }

        /// Takes a weapon as the game does: into the first empty slot, or in place of the one in hand.
        ///
        /// @param weapon The weapon picked up.
        void Take(Weapon weapon)
        {
            SlotOrder::MakeRoom(Slots, Slot);
            int into = Slot;
            for (int slot = 0; slot < static_cast<int>(Slots.size()); ++slot)
            {
                if (!Slots[static_cast<std::size_t>(slot)])
                {
                    into = slot;
                    break;
                }
            }
            Slots[static_cast<std::size_t>(into)] = weapon;
            Slot = into;
        }
    };
}

static int Run()
{
    Hand hand{ { Rifle, nullptr, nullptr } };
    Check(hand.Switch() == Rifle, "one weapon stays in hand");

    hand.Take(Pistol);
    Check(hand.Get() == Pistol && hand.Slot == 1 && !hand.Slots[SlotOrder::Waiting], "a second weapon takes the second slot");
    Check(hand.Switch() == Rifle && hand.Switch() == Pistol, "two weapons alternate");

    for (const int slot : { 0, 1 })
    {
        Hand full{ { Rifle, Pistol, nullptr }, slot };
        const Weapon held = full.Get();
        const Weapon other = full.Slots[static_cast<std::size_t>(1 - slot)];
        full.Take(Shotgun);
        Check(full.Get() == Shotgun && full.Slot != SlotOrder::Waiting, "a third weapon is drawn from the first two slots");
        Check(full.Slots[SlotOrder::Waiting] == other, "the weapon not in hand waits");
        Check(full.Switch() == held && full.Switch() == other && full.Switch() == Shotgun, "the switch goes through the three");
        Check(full.Switch() == held && full.Switch() == other && full.Switch() == Shotgun, "and again in the same order");

        full.Switch();
        full.Take(Sniper);
        Check(full.Get() == Sniper && full.Slot != SlotOrder::Waiting, "a fourth weapon is taken in place of the one in hand");
        Check(full.Switch() == other && full.Switch() == Shotgun && full.Switch() == Sniper, "and takes its turn");
    }

    for (int drawn : { 0, 1 })
    {
        Hand dropped{ { Rifle, Pistol, Shotgun }, drawn };
        const Weapon held = dropped.Get();
        dropped.Slots[static_cast<std::size_t>(1 - drawn)] = {};
        Check(SlotOrder::Fill(dropped.Slots, drawn), "a vacated switch slot receives the waiting weapon");
        Check(!SlotOrder::Fill(dropped.Slots, drawn), "never promote the same weapon twice");
        Check(dropped.Get() == held && dropped.Switch() == Shotgun && dropped.Switch() == held, "cycle through the two remaining weapons");
        dropped.Take(Sniper);
        Check(dropped.Get() == Sniper && dropped.Switch() == held && dropped.Switch() == Shotgun && dropped.Switch() == Sniper, "restore the rotation after picking up a replacement");
    }

    Hand unset{ { Rifle, Pistol, Shotgun }, -1 };
    Check(!SlotOrder::Advance(unset.Slots, unset.Slot) && !SlotOrder::MakeRoom(unset.Slots, unset.Slot) && unset.Slots[SlotOrder::Waiting] == Shotgun, "nothing moves before a weapon is drawn");

    if (failures == 0)
    {
        std::puts("slot order: all checks passed");
    }
    return failures;
}

static const runner::tests::Suite Test(BRUNNER_TEST_NAME, Run);
