#include <gameplay/InsaneProgress.hpp>

#include <foundry/GAllocator.hpp>
#include <foundry/Logger.hpp>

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
            LiveReset,      ///< The live profile's reset, EAX the profile.
            SlotLoad,       ///< A slot's load into the live profile, after its second copy.
            AutosaveCopy,   ///< The autosave's copy into CurrentSlot, EBP the manager.
            NewProfileCopy, ///< A new profile's copy into SelectedSlot, EBP the manager.
            Count,
        };

        /// @param slot A slot index from the profile manager.
        /// @return Whether it names one of the save's slots.
        bool IsSlot(std::int32_t slot) noexcept
        {
            return slot >= 0 && static_cast<std::size_t>(slot) < black::ProfileManager::SlotCount;
        }
    }

    /// @note The reset takes the profile in EAX (0x1F5503). The apply's second copy of the record into the live
    ///       profile returns at 0x1FB3C8. The autosave copies the image into CurrentSlot and the new profile into
    ///       SelectedSlot, EBP holding the manager, before both start the save's work.
    constinit const std::array<foundry::game::CodeSite, 4> InsaneProgress::Sites = { {
        { { 0x001F5500 }, "53 56 57 8D 48 04 BE 04 00 00 00 EB" },
        { { 0x001FB3C8 }, "8B 85 E0 00 00 00 8B 4D 10 8A 95 85" },
        { { 0x001FE6BE }, "BB 0E 00 00 00 8B FD E8 ? ? ? ? 5F 5B 5E" },
        { { 0x00204674 }, "BB 0E 00 00 00 8B FD E8 ? ? ? ? 5E 5B 5F" },
    } };

    static_assert(Site::Count == std::tuple_size_v<decltype(InsaneProgress::Sites)>);

    InsaneProgress::InsaneProgress(foundry::HookGroup& hooks)
    {
        slots.fill(UnplayedMissions());
        hooks.HookInstruction(Sites[Site::LiveReset].Address, [this](bjit::hook::InstructionContext& cpu)
        {
            if (cpu.GetRegister(Register::EAX) == black::CampaignProgress::Live.GetAddress())
            {
                Reset();
            }
        });
        hooks.HookInstruction(Sites[Site::SlotLoad].Address, [this](bjit::hook::InstructionContext&)
        {
            if (const black::ProfileManager* manager = black::ProfileManager::Get())
            {
                Apply(manager->SelectedSlot);
            }
        });
        hooks.HookInstruction(Sites[Site::AutosaveCopy].Address, [this](bjit::hook::InstructionContext& cpu)
        {
            Keep(foundry::GPointer<const black::ProfileManager>(cpu.GetRegister(Register::EBP))->CurrentSlot);
        });
        hooks.HookInstruction(Sites[Site::NewProfileCopy].Address, [this](bjit::hook::InstructionContext& cpu)
        {
            Keep(foundry::GPointer<const black::ProfileManager>(cpu.GetRegister(Register::EBP))->SelectedSlot);
        });
    }

    foundry::GPointer<InsaneMissions> InsaneProgress::GetLive()
    {
        if (!live)
        {
            live = foundry::GAllocator::Allocate<InsaneMissions>();
            if (!live)
            {
                foundry::Logger::Warn("insane: live allocation failed");
                return nullptr;
            }
            *live = UnplayedMissions();
        }
        return live;
    }

    InsaneMissions InsaneProgress::ReadLive()
    {
        const auto missions = GetLive();
        return missions ? *missions : UnplayedMissions();
    }

    void InsaneProgress::Reset()
    {
        if (const auto missions = GetLive())
        {
            *missions = UnplayedMissions();
        }
    }

    void InsaneProgress::Apply(std::int32_t slot)
    {
        if (const auto missions = GetLive())
        {
            *missions = IsSlot(slot) ? slots[static_cast<std::size_t>(slot)] : UnplayedMissions();
        }
    }

    void InsaneProgress::Keep(std::int32_t slot)
    {
        if (!IsSlot(slot))
        {
            foundry::Logger::Warn("insane: save slot={} out of range", slot);
            return;
        }
        slots[static_cast<std::size_t>(slot)] = ReadLive();
    }
}
