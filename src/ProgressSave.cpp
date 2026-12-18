#include <gameplay/ProgressSave.hpp>

#include <foundry/GAllocator.hpp>
#include <foundry/Logger.hpp>

#include <bjit/guest/Memory.hpp>
#include <bjit/hook/Manager.hpp>

#include <algorithm>

namespace gameplay
{
    namespace
    {
        using bjit::guest::Register;
        using black::ProfileManager;
        using Work = ProfileManager::Work; ///< The dispatcher's stages, which the hooks read and steer.

        /// Sites, by what each is.
        enum Site : std::size_t
        {
            StartWork,   ///< Any work's start, EDI the manager.
            WriteEnd,    ///< The write loop's end, once FileCount reaches zero, ESI the manager.
            NextFile,    ///< Where the write loop goes on to its next file: FindToWrite, then return.
            ReadEnd,     ///< Done stored by ReadClosed and others, ESI the manager.
            Return,      ///< The dispatcher's return with EDI still pushed.
            CardName,    ///< The memory card's open adding the file's name, EDI, to the save's folder.
            ReadCall,    ///< The read's call, its buffer and size on the stack.
            OpenResult,  ///< OpenToRead storing ReadOpened or Failed from EAX.
            ReadResult,  ///< The read storing its next stage or Failed from EAX, the file open.
            CloseResult, ///< CloseRead storing ReadClosed or Failed from EAX.
            PollFailure, ///< Failed stored when a poll reports an error.
            ReadFailure, ///< Failed stored after a failed read's close.
            Count,
        };

        /// @param manager A manager in title memory.
        /// @return The manager.
        ProfileManager& ManagerAt(bjit::guest::Address manager) noexcept
        {
            return *bjit::guest::ToPointer<ProfileManager>(manager);
        }
    }

    /// @note The profile manager's dispatcher (0x1F6F60) pushes EDI before jumping to each stage, which leaves through
    ///       0x1F73E1 or pops it itself. Its write loop's end is at 0x1F72D3, past FileCount's decrement; its next
    ///       file is the stores at 0x1F714A. The memory card's open (0xC4F30) copies the name after the save's folder
    ///       at 0xC503E. The read calls 0xC4C20 at 0x1F7354 with the buffer and FileSize on the stack.
    constinit const std::array<foundry::game::CodeSite, 12> ProgressSave::Sites = { {
        { { 0x001FB560 }, "56 8D B7 88 05 00 00 6A 00 33 C0 8B" },
        { { 0x001F72D3 }, "A1 ? ? ? ? E8 ? ? ? ? 5F C7 46 34 1F 00 00 00" },
        { { 0x001F714A }, "5F C7 46 34 0F 00 00 00 5E 59 C3" },
        { { 0x001F73DA }, "C7 46 34 1F 00 00 00 5F 5E 59 C3" },
        { { 0x001F73E1 }, "5F 5E 59 C3" },
        { { 0x000C503E }, "8B CF 2B D7 8A 01 88 04 0A 41 84 C0 75 F6" },
        { { 0x001F7354 }, "E8 ? ? ? ? F7 D8 1B C0 83 E0 FB 83 C0 20" },
        { { 0x001F7313 }, "89 46 34 5E 59 C3 8D 4C 24 08" },
        { { 0x001F7364 }, "89 46 34 5E 59 C3 8D 4C 24 08" },
        { { 0x001F73BA }, "89 46 34 5E 59 C3 8D 54 24 08" },
        { { 0x001F7112 }, "C7 46 34 20 00 00 00 5E 59 C3" },
        { { 0x001F738F }, "C7 46 34 20 00 00 00 5E 59 C3 5F C7 46 34 1C" },
    } };

    static_assert(Site::Count == std::tuple_size_v<decltype(ProgressSave::Sites)>);

    ProgressSave::ProgressSave(foundry::HookGroup& hooks, InsaneProgress& insane) :
        progress(insane)
    {
        hooks.HookInstruction(Sites[StartWork].Address, [this](bjit::hook::InstructionContext& cpu)
        {
            const auto manager = cpu.GetRegister(Register::EDI);
            if (IsRunning(manager, Pass::Write))
            {
                foundry::Logger::Warn("insane: write pass cut short");
                Restore();
            }
            else if (IsRunning(manager, Pass::Read))
            {
                foundry::Logger::Warn("insane: read pass cut short");
                pass->Failed = true;
                EndRead();
            }
        });
        hooks.HookInstruction(Sites[WriteEnd].Address, [this](bjit::hook::InstructionContext& cpu)
        {
            const auto manager = cpu.GetRegister(Register::ESI);
            if (IsRunning(manager, Pass::Write))
            {
                // Written: the game finalizes its save and reports it done.
                Restore();
            }
            else if (!pass && BeginWrite(ManagerAt(manager)))
            {
                cpu.ContinueAt(Sites[NextFile].Address);
            }
        });
        hooks.HookInstruction(Sites[ReadEnd].Address, [this](bjit::hook::InstructionContext& cpu)
        {
            const auto manager = cpu.GetRegister(Register::ESI);
            if (ManagerAt(manager).State != Work::ReadClosed)
            {
                return;
            }
            if (IsRunning(manager, Pass::Read))
            {
                EndRead();
            }
            else if (!pass && BeginRead(ManagerAt(manager)))
            {
                cpu.ContinueAt(Sites[Return].Address);
            }
        });
        hooks.HookInstruction(Sites[CardName].Address, [this](bjit::hook::InstructionContext& cpu)
        {
            // The memory card the manager's file goes through is its own.
            const auto card = cpu.GetRegister(Register::ESI);
            if (pass && block && card == pass->Manager + offsetof(ProfileManager, Card))
            {
                cpu.GetRegister(Register::EDI) = bjit::guest::ToAddress(block->Name.data());
            }
        });
        hooks.HookInstruction(Sites[ReadCall].Address, [this](bjit::hook::InstructionContext& cpu)
        {
            if (IsRunning(cpu.GetRegister(Register::ESI), Pass::Read))
            {
                const auto stack = cpu.GetRegister(Register::ESP);
                bjit::guest::Store<std::uint32_t>(stack, bjit::guest::ToAddress(&block->File));
                bjit::guest::Store<std::uint32_t>(stack + 4, block->Length);
            }
        });
        hooks.HookInstruction(Sites[OpenResult].Address, [this](bjit::hook::InstructionContext& cpu)
        {
            auto& result = cpu.GetRegister(Register::EAX);
            if (IsRunning(cpu.GetRegister(Register::ESI), Pass::Read) && result == static_cast<std::uint32_t>(Work::Failed))
            {
                // Not opened, as for a save written before Gameplay+: the game's load stands.
                pass->Failed = true;
                EndRead();
                result = static_cast<std::uint32_t>(Work::Done);
            }
        });
        hooks.HookInstruction(Sites[ReadResult].Address, [this](bjit::hook::InstructionContext& cpu)
        {
            auto& result = cpu.GetRegister(Register::EAX);
            if (IsRunning(cpu.GetRegister(Register::ESI), Pass::Read) && result == static_cast<std::uint32_t>(Work::Failed))
            {
                pass->Failed = true;
                result = static_cast<std::uint32_t>(Work::CloseRead);
            }
        });
        hooks.HookInstruction(Sites[CloseResult].Address, [this](bjit::hook::InstructionContext& cpu)
        {
            auto& result = cpu.GetRegister(Register::EAX);
            if (IsRunning(cpu.GetRegister(Register::ESI), Pass::Read) && result == static_cast<std::uint32_t>(Work::Failed))
            {
                pass->Failed = true;
                EndRead();
                result = static_cast<std::uint32_t>(Work::Done);
            }
        });
        hooks.HookInstruction(Sites[PollFailure].Address, [this](bjit::hook::InstructionContext& cpu)
        {
            const auto manager = cpu.GetRegister(Register::ESI);
            if (!IsRunning(manager, Pass::Read))
            {
                return;
            }
            pass->Failed = true;
            auto& state = ManagerAt(manager).State;
            if (state == Work::ReadOpened)
            {
                // Opened, so closed before the load ends.
                state = Work::CloseRead;
            }
            else
            {
                EndRead();
                state = Work::Done;
            }
            cpu.Skip();
        });
        hooks.HookInstruction(Sites[ReadFailure].Address, [this](bjit::hook::InstructionContext& cpu)
        {
            const auto manager = cpu.GetRegister(Register::ESI);
            if (IsRunning(manager, Pass::Read))
            {
                pass->Failed = true;
                EndRead();
                ManagerAt(manager).State = Work::Done;
                cpu.Skip();
            }
        });
    }

    foundry::GPointer<ProgressSave::Block> ProgressSave::GetBlock()
    {
        if (!block)
        {
            block = foundry::GAllocator::Allocate<Block>();
            if (!block)
            {
                foundry::Logger::Warn("insane: file allocation failed");
                return nullptr;
            }
            block->Length = static_cast<std::uint32_t>(sizeof(ProgressFile));
            block->Name = {};
            std::ranges::copy(ProgressFile::Name, block->Name.begin());
        }
        return block;
    }

    bool ProgressSave::BeginWrite(ProfileManager& manager)
    {
        const auto file = GetBlock();
        if (!file)
        {
            return false;
        }
        file->File = ProgressFile::Make(progress.GetSlots());
        ProfileManager::Sign(foundry::GPointer<std::byte>(bjit::guest::ToAddress(&file->File)));
        pass = Running{ Pass::Write, bjit::guest::ToAddress(&manager), manager.FileLength, manager.FileData };
        manager.FileLength = foundry::GPointer<const std::uint32_t>(bjit::guest::ToAddress(&file->Length));
        manager.FileData = foundry::GPointer<const std::byte>(bjit::guest::ToAddress(&file->File));
        manager.FileCount = 1;
        return true;
    }

    bool ProgressSave::BeginRead(ProfileManager& manager)
    {
        if (!GetBlock())
        {
            return false;
        }
        pass = Running{ Pass::Read, bjit::guest::ToAddress(&manager), manager.FileLength, manager.FileData };
        manager.State = Work::OpenToRead;
        return true;
    }

    void ProgressSave::EndRead()
    {
        const bool read = !pass->Failed;
        pass.reset();
        if (read && ProfileManager::Verify(foundry::GPointer<const std::byte>(bjit::guest::ToAddress(&block->File))))
        {
            if (const auto slots = block->File.Read())
            {
                progress.SetSlots(*slots);
                foundry::Logger::Info("insane: progress loaded");
                return;
            }
            foundry::Logger::Warn("insane: progress file format unknown");
        }
        else if (read)
        {
            foundry::Logger::Warn("insane: progress file signature mismatch");
        }
        else
        {
            foundry::Logger::Info("insane: no progress file read");
        }
        InsaneSlots unplayed;
        unplayed.fill(UnplayedMissions());
        progress.SetSlots(unplayed);
    }

    void ProgressSave::Restore()
    {
        auto& manager = ManagerAt(pass->Manager);
        manager.FileLength = pass->FileLength;
        manager.FileData = pass->FileData;
        pass.reset();
    }

    bool ProgressSave::IsRunning(bjit::guest::Address manager, Pass kind) const noexcept
    {
        return pass && pass->Manager == manager && pass->Kind == kind;
    }
}
