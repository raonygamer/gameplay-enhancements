#pragma once

#include <gameplay/Export.hpp>

#include <gameplay/ProgressFile.hpp>

#include <foundry/GPointer.hpp>
#include <foundry/HookGroup.hpp>
#include <foundry/game/CodeSite.hpp>

#include <array>
#include <cstdint>

namespace gameplay
{
    /// INSANE progress: the live profile's, in title memory where the mission's record writes it, and each slot's
    /// of the profile save, which follow the game's own slots through its resets, loads and saves.
    ///
    /// @note Runs on the title's thread, which updates the profile manager and the front end.
    class GAMEPLAY_API InsaneProgress
    {
    public:
        /// The instructions it hooks, in the order Sites lists them: the live profile's reset, the image's apply
        /// and the image's two copies into a slot before a save.
        static const std::array<foundry::game::CodeSite, 4> Sites;

        /// Follows the game's slots through its hooks.
        ///
        /// @param hooks The mod's hooks, which outlive this.
        explicit InsaneProgress(foundry::HookGroup& hooks);

        /// Keeps the live missions for the title's lifetime, as the mod is not reloadable.
        InsaneProgress(const InsaneProgress&) = delete;
        /// Keeps one owner of the live missions.
        InsaneProgress& operator=(const InsaneProgress&) = delete;

        /// The live profile's INSANE missions in title memory, made unplayed on the title's heap on first use.
        ///
        /// @return The missions, or null where the title's heap has no room.
        foundry::GPointer<InsaneMissions> GetLive();

        /// Copies the live missions.
        ///
        /// @return The live missions, or unplayed ones where there are none.
        InsaneMissions ReadLive();

        /// @return Each slot's missions, as the progress file saves them.
        const InsaneSlots& GetSlots() const noexcept
        {
            return slots;
        }

        /// Replaces each slot's missions with a loaded file's.
        ///
        /// @param loaded The missions the file holds.
        void SetSlots(const InsaneSlots& loaded) noexcept
        {
            slots = loaded;
        }

    private:
        /// Makes the live missions unplayed, as the game resets the live profile.
        void Reset();

        /// Makes the live missions a slot's, as the game applies the slot's image.
        ///
        /// @param slot The slot applied.
        void Apply(std::int32_t slot);

        /// Copies the live missions into a slot, as the game copies the image before saving it.
        ///
        /// @param slot The slot saved.
        void Keep(std::int32_t slot);

        foundry::GPointer<InsaneMissions> live; ///< Live missions on the title's heap, null until first use.
        InsaneSlots slots;                      ///< Each slot's missions.
    };
}
