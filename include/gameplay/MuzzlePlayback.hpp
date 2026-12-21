#pragma once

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
    /// the travel delay and every spatial and mixer setting.
    class MuzzlePlayback
    {
    public:
        /// The main report, its bass layer, AI playback and the AI burst decision.
        static const std::array<foundry::game::CodeSite, 4> Sites;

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
        /// Maximum number of simultaneous world reports.
        static constexpr std::size_t WorldCount = 8;

        /// One playback buffer. The title keeps the channel and sample until it reuses the channel.
        struct Slot
        {
            foundry::GPointer<black::SoundChannel> Channel; ///< Channel assigned in this level.
            black::Wave Wave;                               ///< Driver's wave in caller-owned storage.
            black::SoundSample Sample;                      ///< The request's replacement.
        };

        /// @param stack Guest stack at a call to SoundChannel::Play.
        /// @param positional Whether the request comes from a world weapon.
        /// @return Whether a generated report or intentional silence replaces the request.
        /// @note Both the player (0x1416D0) and AI (0x14E2A8) reclaim their chosen channel before
        ///       the call. Refill only its dedicated wave, never another channel's active PCM.
        bool Replace(bjit::guest::Address stack, bool positional);

        const ProjectileTable& projectiles;                    ///< Immutable for the mod's lifetime.
        const foundry::ui::options::ModSettingsPage& settings; ///< Controls shared with the bullet crack page.
        std::size_t enabled;                                   ///< Index of the enable switch.
        std::mutex mutex;                                      ///< Protects the bank during level transitions.
        foundry::GPointer<Slot> bank;                          ///< Guest descriptors, retained for the title.
        std::size_t frames = 0;                                ///< Samples per wave in this mission.
        std::size_t made = 0;                                  ///< Live waves at the start of the bank.
        std::uint32_t seed = 0;                                ///< Sequence of report variations.
    };
}
