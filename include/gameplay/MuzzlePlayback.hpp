#pragma once

#include <gameplay/Export.hpp>

#include <gameplay/ProjectileTable.hpp>

#include <foundry/GPointer.hpp>
#include <foundry/HookGroup.hpp>
#include <foundry/black/Sound.hpp>
#include <foundry/game/CodeSite.hpp>
#include <foundry/ui/options/ModSettingsPage.hpp>

#include <array>
#include <mutex>

/// Gameplay changes for BLACK.
namespace gameplay
{
    /// Replaces only the samples in BLACK's outgoing weapon requests. The game owns the channels,
    /// the travel delay, spatial routing and mixer groups.
    class GAMEPLAY_API MuzzlePlayback
    {
    public:
        /// The report, bass layer, AI playback, burst selection and both AI range gates.
        static const std::array<foundry::game::CodeSite, 6> Sites;

        /// Installs the weapon sound hooks for the lifetime of the mod.
        ///
        /// @param hooks The mod's hooks.
        /// @param table Weapon and round profiles.
        /// @param options Audio settings containing the enable switch followed by its volume.
        /// @param first Index of that switch.
        MuzzlePlayback(foundry::HookGroup& hooks, const ProjectileTable& table, const foundry::ui::options::ModSettingsPage& options, std::size_t first);

        /// Retires the previous level's channels and prepares a fixed bank of PCM buffers.
        ///
        /// @param mission Whether the new sound setup belongs to a mission.
        void Prepare(bool mission);

    private:
        /// First-person channels observed cycling at the player report call (0x14CCDD).
        static constexpr std::size_t PlayerCount = 4;
        /// One wave per AI weapon channel, including channels used only in heavy fire.
        /// @note The mission passes its pointers at +0x08 to the weapon pool (0x156494,
        ///       0x14552E). The next pool starts at +0x4C (0x1564BA), leaving 17 pointers.
        static constexpr std::size_t WorldCount = 17;

        /// One playback buffer. The title keeps the channel and sample until it reuses the channel.
        struct Slot
        {
            foundry::GPointer<black::SoundChannel> Channel; ///< Channel assigned in this level.
            black::Wave Wave;                               ///< Driver's wave in caller-owned storage.
            black::SoundSample Sample;                      ///< The request's replacement.
        };

        /// @param cpu Registers at the call to SoundChannel::Play.
        /// @param positional Whether the request comes from a world weapon.
        /// @return Whether a generated report or intentional silence replaces the request.
        /// @note Both the player (0x1416D0) and AI (0x14E2A8) reclaim their chosen channel before
        ///       the call. Refill only its dedicated wave, never another channel's active PCM.
        bool Replace(bjit::hook::InstructionContext& cpu, bool positional);

        const ProjectileTable& projectiles;                    ///< Immutable for the mod's lifetime.
        const foundry::ui::options::ModSettingsPage& settings; ///< Controls shared with the bullet crack page.
        std::size_t enabled;                                   ///< Index of the enable switch.
        std::mutex mutex;                                      ///< Protects the bank during level transitions.
        foundry::GPointer<Slot> bank;                          ///< Guest descriptors, retained for the title.
        foundry::GPointer<std::int16_t> memory;                ///< PCM bank owned by DirectSound across missions.
        std::size_t made = 0;                                  ///< Live waves at the start of the bank.
        std::uint32_t seed = 0;                                ///< Sequence of report variations.
    };
}
