#include <gameplay/ThirdSlot.hpp>

#include <gameplay/SlotOrder.hpp>
#include <gameplay/network/CampaignRules.hpp>

#include <foundry/Logger.hpp>
#include <foundry/black/Game.hpp>
#include <foundry/black/Weapon.hpp>
#include <foundry/fixes/WeaponPool.hpp>

#include <bjit/hook/Manager.hpp>

#include <tuple>

namespace gameplay
{
    namespace
    {
        using bjit::guest::Register;

        /// Sites, by what each is.
        enum Site : std::size_t
        {
            Emptied,    ///< The player's respawn past releasing every weapon, ESI the inventory.
            Switched,   ///< The inventory's update past drawing the weapon switched to, EDI the inventory.
            Respawned,  ///< The player's respawn past giving both weapons their rounds, EBX the character.
            Prompt,     ///< The prompt over a weapon past finding it in neither slot, EBX the world, DL its number.
            PromptNone, ///< Where the prompt's update goes on over a weapon the player has.
            Count,
        };

        /// The slots the game gives the player (0x1E67F3).
        constexpr std::int8_t GameSlots = 2;

        /// @param inventory An inventory.
        /// @return Its slots, where it has three, or none.
        std::optional<SlotOrder::Slots> GetThree(const black::Inventory& inventory) noexcept
        {
            const auto slots = inventory.GetSlots();
            if (slots.size() != SlotOrder::Count)
            {
                return std::nullopt;
            }
            return slots.first<SlotOrder::Count>();
        }

        /// @param inventory An inventory.
        /// @param number A weapon's number.
        /// @return Whether the weapon waiting in the third slot is that one.
        bool IsWaiting(const black::Inventory& inventory, std::uint8_t number) noexcept
        {
            const auto slots = GetThree(inventory);
            const black::WeaponInstance* const waiting = slots ? (*slots)[SlotOrder::Waiting].Get() : nullptr;
            return waiting && waiting->ID == number;
        }
    }

    /// @note The game's main thread makes the world, and with it the player's character, once, before its loop
    ///       (0xE1A7B, 0x20C4FE, 0x1E7D2D), so no run is played by then. The inventory's update (0x1F0650, the
    ///       inventory in EDI) draws the other slot's weapon at 0x1F0743, the only way to 0x1F0748. The player's
    ///       respawn (0x1DEC70) releases every slot (0x1DEE07), as many as SlotCount, makes the loadout's two
    ///       weapons, and has set their rounds by 0x1DF0C3, where it reloads EAX and CL. The HUD's update of the
    ///       prompt compares the weapon the player stands over with the first two slots from 0x13289D, leaving for
    ///       0x132ABA where either matches.
    constinit const std::array<foundry::game::CodeSite, 5> ThirdSlot::Sites = { {
        { { 0x001DEE0C }, "F3 0F 10 0D ? ? ? ? 33 C0 8B CE F3 0F 11 4E 2C" },
        { { 0x001F0748 }, "C7 45 00 06 00 00 00 C7 47 38 00 00 00 00 A1" },
        { { 0x001DF0C3 }, "A1 ? ? ? ? 8A 88 EC 5A 00 00 84 C9 75 1C A0" },
        { { 0x001328C0 }, "A1 ? ? ? ? 8B 08 8B 41 04 0F BE D2 C1 E2 05 8B" },
        { { 0x00132ABA }, "8B 15 ? ? ? ? 83 BA 9C 10 02 00 03 75 0F" },
    } };

    static_assert(Site::Count == std::tuple_size_v<decltype(ThirdSlot::Sites)>);

    void ThirdSlot::FillVacancy() const noexcept
    {
        if (!owned || !run.IsActive())
            return;
        const auto* world = black::World::Get();
        if (!world || owned.Get() != &world->Local.Carried || world->LoadState != black::UnitSlot::Ready || world->Transition)
            return;
        const auto& carried = world->Local.Carried;
        if (!carried.Weapon || (carried.Next && carried.Next != carried.Weapon))
            return;
        if (auto slots = GetThree(carried))
            SlotOrder::Fill(*slots, carried.Slot);
    }

    ThirdSlot::ThirdSlot(foundry::HookGroup& hooks, const InsaneRun& insane, const network::CampaignRules& campaign) :
        run(insane)
    {
        hooks.HookFunction(black::Character::SetUpPlayer, [this](auto& original, foundry::GPointer<black::Character> character, std::uint32_t player)
        {
            original(character, player);
            const auto inventory = foundry::GPointer<black::Inventory>::Of(&character->Carried);
            black::Inventory::SetSlots(inventory, static_cast<std::uint32_t>(SlotOrder::Count));
            inventory->SlotCount = GameSlots;
            owned = inventory;
        });
        hooks.HookInstruction(Sites[Emptied].Address, [this](bjit::hook::InstructionContext& cpu)
        {
            const foundry::GPointer<black::Inventory> inventory(cpu.GetRegister(Register::ESI));
            if (!owned || inventory != owned)
            {
                return;
            }
            const std::int8_t count = run.IsActive() ? static_cast<std::int8_t>(SlotOrder::Count) : GameSlots;
            if (inventory->SlotCount != count)
            {
                inventory->SlotCount = count;
                foundry::Logger::Info("insane: weapon slots={}", count);
            }
        });
        hooks.HookInstruction(Sites[Switched].Address, [](bjit::hook::InstructionContext& cpu)
        {
            const foundry::GPointer<const black::Inventory> inventory(cpu.GetRegister(Register::EDI));
            if (const auto slots = GetThree(*inventory))
            {
                SlotOrder::Advance(*slots, inventory->Slot);
            }
        });
        hooks.HookFunction(black::Inventory::Take, [](auto& original, foundry::GPointer<black::Inventory> inventory)
        {
            if (const auto slots = GetThree(*inventory))
            {
                SlotOrder::MakeRoom(*slots, inventory->Slot);
            }
            original(inventory);
        });
        hooks.HookFunction(black::Inventory::CanTake, [](auto& original, foundry::GPointer<black::Inventory> inventory, std::uint32_t number)
        {
            return original(inventory, number) && !IsWaiting(*inventory, static_cast<std::uint8_t>(number));
        });
        hooks.HookInstruction(Sites[Prompt].Address, [](bjit::hook::InstructionContext& cpu)
        {
            const foundry::GPointer<const black::World> world(cpu.GetRegister(Register::EBX));
            if (IsWaiting(world->Local.Carried, static_cast<std::uint8_t>(cpu.GetRegister(Register::EDX))))
            {
                cpu.ContinueAt(Sites[PromptNone].Address);
            }
        });
        hooks.HookFunction(black::Loadout::Save, [this, &campaign](auto& original, foundry::GPointer<black::Loadout> loadout, std::uint32_t checkpoint)
        {
            original(loadout, checkpoint);
            const black::World* const world = black::World::Get();
            if (world && loadout.Get() == &world->Local.Checkpoint)
            {
                if (campaign.IsGuest())
                    kept.reset();
                else
                    Keep(world->Local.Carried);
            }
        });
        hooks.HookFunction(black::Loadout::SetDefault, [this](auto& original, foundry::GPointer<black::Loadout> loadout, foundry::GPointer<const void> start)
        {
            // Scratch issues built for other players do not replace our own checkpoint.
            const auto* world = black::World::Get();
            if (world && loadout.Get() == &world->Local.Checkpoint)
                kept.reset();
            original(loadout, start);
        });
        hooks.HookInstruction(Sites[Respawned].Address, [this, &campaign](bjit::hook::InstructionContext& cpu)
        {
            // A remote campaign restores all slots from one server snapshot.
            if (!campaign.IsGuest())
                Restore(foundry::GPointer<black::Character>(cpu.GetRegister(Register::EBX)));
        });
    }

    void ThirdSlot::Keep(const black::Inventory& inventory)
    {
        kept.reset();
        const auto slots = GetThree(inventory);
        const black::WeaponInstance* const waiting = slots ? (*slots)[SlotOrder::Waiting].Get() : nullptr;
        if (waiting && waiting->Definition && waiting->Primary)
        {
            kept = Kept{ waiting->Definition->Name, waiting->Primary->Rounds, waiting->Suppressed };
        }
    }

    void ThirdSlot::Restore(foundry::GPointer<black::Character> character)
    {
        const auto slots = GetThree(character->Carried);
        if (!kept || !slots || !(*slots)[0] || !(*slots)[1] || (*slots)[SlotOrder::Waiting])
        {
            return;
        }
        const foundry::GPointer<black::WeaponDatabase> database = *black::WeaponDatabase::Current;
        if (!database)
            return;
        const std::int8_t number = black::WeaponDatabase::Find(database, kept->Weapon);
        if (number < 0)
        {
            foundry::Logger::Warn("insane: third weapon unknown name={:016X}", kept->Weapon);
            return;
        }
        if ((*slots)[0]->ID == number || (*slots)[1]->ID == number || !foundry::fixes::WeaponPool::Prepare(*database, static_cast<std::uint32_t>(number)))
            return;
        const foundry::GPointer<black::WeaponInstance> weapon = black::WeaponDatabase::Create(database, character, static_cast<std::uint32_t>(number), 0u);
        if (!weapon)
            return;
        weapon->Suppressed = kept->Suppressed;
        black::WeaponInstance::SetRounds(weapon, kept->Rounds);
        (*slots)[SlotOrder::Waiting] = weapon;
        foundry::Logger::Info("insane: third weapon restored number={} rounds={}", number, kept->Rounds);
    }
}
