#pragma once

#include <gameplay/Export.hpp>

#include <gameplay/Completion.hpp>

#include <foundry/black/Profile.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

namespace gameplay
{
    /// INSANE missions of each slot of the profile save.
    using InsaneSlots = std::array<InsaneMissions, black::ProfileManager::SlotCount>;

    /// Gameplay+'s file, beside the profile save's own file in the save's folder.
    ///
    /// It holds each slot's INSANE missions, never the game's, and takes the size and signature of the save's own
    /// file, so that the game's routines write, sign, read and check it as they do theirs.
    struct GAMEPLAY_API ProgressFile
    {
        /// File name in the save's folder, a single word like the save's own file.
        static constexpr std::string_view Name = "GameplayEnhancements";
        /// What Tag holds.
        static constexpr std::array<char, 4> Magic = { 'G', 'P', 'L', '+' };
        /// What Format holds for this layout.
        static constexpr std::uint32_t Version = 1;

        std::array<char, 4> Tag; ///< Magic, telling the file from any other.
        std::uint32_t Format;    ///< Version of the layout that follows.
        InsaneSlots Slots;       ///< INSANE missions by the profile save's slot.
        /// Zeros up to the signed bytes' end.
        std::array<std::byte, black::ProfileManager::SignedBytes - 8 - sizeof(InsaneSlots)> Unused;
        /// The console's signature of the bytes before it, which ProfileManager::Sign writes.
        std::array<std::byte, black::ProfileManager::FileBytes - black::ProfileManager::SignedBytes> Signature;

        /// Lays out a file with zeros for its unused bytes and its signature, to be signed.
        ///
        /// @param slots Each slot's INSANE missions.
        /// @return The file.
        static ProgressFile Make(const InsaneSlots& slots) noexcept;

        /// Reads the slots of a file whose signature has been checked.
        ///
        /// @return The slots, or nothing if Tag or Format differ from this layout's.
        std::optional<InsaneSlots> Read() const noexcept;
    };

    static_assert(sizeof(ProgressFile) == black::ProfileManager::FileBytes && offsetof(ProgressFile, Signature) == black::ProfileManager::SignedBytes);

    /// INSANE missions as the live profile's reset leaves a difficulty's: each unplayed and locked.
    ///
    /// @note The reset zeroes each entry and writes Unplayed to its result (0x1F5519 to 0x1F5530).
    /// @return Eight unplayed missions.
    GAMEPLAY_API InsaneMissions UnplayedMissions() noexcept;
}
