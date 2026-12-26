#pragma once

#include <gameplay/Export.hpp>

#include <gameplay/Air.hpp>

#include <foundry/HookGroup.hpp>
#include <foundry/game/CodeSite.hpp>

#include <foundry/host/apu/Mixer.hpp>

#include <array>
#include <cstdint>

namespace gameplay
{
    /// The air's absorption of the high frequencies of every sound the game places in the world, by its distance.
    ///
    /// The console's library makes a far sound quieter, but no duller: its direct path loses no high frequencies
    /// but those the title asks it to, which BLACK never does. Air absorbs a sound's high frequencies far more than
    /// its low ones, about as the square of the frequency. Each time the game moves a voice, here it loses at the
    /// path loss's HF reference what the air takes over its distance from the listener, through the mixer's path
    /// loss, whose one-pole filter falls as the square of the frequency while its loss is small, as the air's does.
    /// The low frequencies lose nothing: the game's own rolloff is the loss of the sound's spreading.
    ///
    /// @note Runs on the title's thread that moves the voices, under the mixer's lock. Every voice the game moves
    ///       is one it placed in the world, whether the library places it or the game pans it; a voice the game
    ///       does not move loses nothing. Its buffer, and the loss with it, lasts as long as its sound.
    class GAMEPLAY_API AirAbsorption
    {
    public:
        /// The instruction it hooks: where the voices' frame update, its voice's Flags in EBP and its
        /// placement changed, chooses how to place it (0x8F69C).
        static const std::array<foundry::game::CodeSite, 1> Sites;
        /// The most a voice loses at the HF reference, in hundredths of a decibel: DSOUND's quietest level.
        static constexpr std::int32_t MostLoss = -10000;

        /// Hooks the voices' frame update.
        ///
        /// @param hooks The mod's hooks, which outlive this.
        /// @param audio The mixer the game's voices play in, which outlives this.
        /// @param air The air the sounds travel through.
        AirAbsorption(foundry::HookGroup& hooks, foundry::host::apu::Mixer& audio, const Air& air);

        /// Keeps one owner of the hook.
        AirAbsorption(const AirAbsorption&) = delete;
        /// Keeps one owner of the hook.
        AirAbsorption& operator=(const AirAbsorption&) = delete;

        /// @param metres How far a sound travelled.
        /// @return What the air took from it at the HF reference, in hundredths of a decibel, no less than
        ///         MostLoss; zero for no distance or one that is not a number.
        std::int32_t GetLoss(float metres) const noexcept;

    private:
        foundry::host::apu::Mixer& mixer; ///< Where the voices play.
        float reference;                  ///< The path loss's HF reference in hertz.
        float lossPerMetre;               ///< What the air takes at the reference, in hundredths of a decibel a metre.
    };
}
