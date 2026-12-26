#pragma once

#include <gameplay/Export.hpp>

#include <gameplay/InsaneProgress.hpp>

#include <foundry/GPointer.hpp>
#include <foundry/HookGroup.hpp>
#include <foundry/game/CodeSite.hpp>

#include <array>
#include <cstdint>
#include <optional>

namespace gameplay
{
    /// Writes and reads the ProgressFile beside the profile save's own file, through the profile manager's own work.
    ///
    /// Once the game's save has written its file, the manager writes one more, as its write loop does for each of
    /// FileCount: it finds the save, opens the file, writes, closes. Once the game's load has read its file, the
    /// manager opens, reads and closes this one in the save's folder, through the same stages. The memory card's
    /// open takes ProgressFile::Name in place of the save's name where it adds the file to the save's folder.
    ///
    /// @note A write of this file that fails is the save's failure, which the game reports. A read that fails
    ///       leaves the game's load as it was and INSANE unplayed, logged.
    class GAMEPLAY_API ProgressSave
    {
    public:
        /// The instructions it hooks, and those it goes on at, in the order Sites lists them.
        static const std::array<foundry::game::CodeSite, 12> Sites;

        /// Runs the manager's extra stages through its hooks.
        ///
        /// @param hooks The mod's hooks, which outlive this.
        /// @param progress The INSANE progress the file saves and loads, which outlives this.
        ProgressSave(foundry::HookGroup& hooks, InsaneProgress& progress);

        /// Keeps the title-heap block for the title's lifetime, as the mod is not reloadable.
        ProgressSave(const ProgressSave&) = delete;
        /// Keeps one owner of the pass.
        ProgressSave& operator=(const ProgressSave&) = delete;

    private:
        /// What the manager does with the file this pass.
        enum class Pass
        {
            Write, ///< Writes it after the save's own file.
            Read,  ///< Reads it after the save's own file.
        };

        /// The file, its length and its name, in title memory where the manager and the memory card reach them.
        struct Block
        {
            ProgressFile File;         ///< What the write writes and the read reads.
            std::uint32_t Length;      ///< FileLength's target: FileBytes.
            std::array<char, 24> Name; ///< ProgressFile::Name, terminated.
        };

        /// A pass under way, and the manager's fields it changed.
        struct Running
        {
            Pass Kind;                                         ///< Write or read.
            bjit::guest::Address Manager;                      ///< Manager running it.
            foundry::GPointer<const std::uint32_t> FileLength; ///< The manager's own, restored at the end.
            foundry::GPointer<const std::byte> FileData;       ///< The manager's own, restored at the end.
            bool Failed = false;                               ///< A stage of the read failed.
        };

        /// @return The block on the title's heap, made on first use, or null where the heap has no room.
        foundry::GPointer<Block> GetBlock();

        /// Starts writing the file once the save's own file is written.
        ///
        /// @param manager The manager whose write loop ended.
        /// @return Whether the write was started.
        bool BeginWrite(black::ProfileManager& manager);

        /// Starts reading the file once the save's own file is read.
        ///
        /// @param manager The manager whose read ended.
        /// @return Whether the read was started.
        bool BeginRead(black::ProfileManager& manager);

        /// Ends the read, keeping the file's slots if every stage passed and the file checks, or unplayed ones.
        void EndRead();

        /// Gives the manager back its own file and ends the pass.
        void Restore();

        /// @param manager A manager's address.
        /// @param kind A pass.
        /// @return Whether that pass runs on that manager.
        bool IsRunning(bjit::guest::Address manager, Pass kind) const noexcept;

        InsaneProgress& progress;       ///< Slots the file holds.
        foundry::GPointer<Block> block; ///< Title-heap block, null until first use.
        std::optional<Running> pass;    ///< The pass under way, if any.
    };
}
