#pragma once

#include <gameplay/DelayLine.hpp>
#include <gameplay/black/Gunfire.hpp>

#include <foundry/GPointer.hpp>
#include <foundry/HookGroup.hpp>
#include <foundry/black/Game.hpp>
#include <foundry/black/Physics.hpp>

#include <atomic>
#include <cstdint>
#include <mutex>
#include <optional>
#include <unordered_map>

namespace gameplay
{
    /// Gunfire heard once its sound has travelled: the AI's weapons where the camera is, and every shot where
    /// each AI character is.
    ///
    /// The game sounds an AI weapon's shot, and lets every AI character hear any shot, the moment it is fired. Here
    /// each waits its distance over the speed of sound in the level's time, then reaches the game as it would have:
    /// a shot's signal before its weapon sound's next frame update, a heard shot before its brain's next thought.
    /// A weapon keeps the delay it started firing with while it fires, so that its shots keep their spacing and a
    /// looping weapon's loop holds. A delay under half a step of the level's time is not held.
    ///
    /// @note Runs on the title's threads. A shot is replayed only to the weapon sound that fired it, still claimed
    ///       for the same sound, and heard only by the same character's brain, from a shooter still alive with its
    ///       weapon in hand, as the hearing needs. What a level held goes when the level changes or its clock goes
    ///       back.
    class SoundTravel
    {
    public:
        /// The speed of sound in m/s: dry air at 20 °C.
        static constexpr float SpeedOfSound = 343.f;
        /// How long past its time a held event may wait for its listener, in seconds, before it is dropped as one
        /// whose listener stopped taking them.
        static constexpr float Stale = 1.f;
        /// The most shots held for the weapon sounds at once; more are sounded when fired.
        static constexpr std::size_t ShotCapacity = 256;
        /// The most shots held for the brains at once; more are heard when fired.
        static constexpr std::size_t NoiseCapacity = 1024;

        /// Hooks the weapon sounds' signals and frame updates, and the brains' hearing and thoughts.
        ///
        /// @param hooks The mod's hooks, which outlive this.
        explicit SoundTravel(foundry::HookGroup& hooks);

        /// Keeps one owner of the hooks.
        SoundTravel(const SoundTravel&) = delete;
        /// Keeps one owner of the hooks.
        SoundTravel& operator=(const SoundTravel&) = delete;

    private:
        /// A shot's signal to the weapon sound that fired it.
        struct Shot
        {
            /// What the sound played when the shot was fired, which it must still play to take the shot.
            foundry::GPointer<const black::WeaponSoundDefinition> Definition;
            black::Vector4 Position; ///< Where it was fired from.
            float Interval;          ///< How long until the next shot keeps the loop going, in seconds.
        };

        /// A shot one brain hears.
        struct Noise
        {
            foundry::GPointer<black::Hearing> Hearing;    ///< The brain's hearing.
            foundry::GPointer<black::Character> Listener; ///< The brain's character when the shot was fired.
            foundry::GPointer<black::Character> Shooter;  ///< Who fired it.
            std::int32_t ShooterID;                       ///< The shooter's black::Character::TargetID when it fired.
            black::Vector4 Position;                      ///< Where it was fired from.
            float DistanceSquared;                        ///< Its squared distance from the listener, in square metres.
        };

        /// The level's time.
        struct Clock
        {
            float Now;  ///< Seconds since the level started.
            float Step; ///< Seconds a step of it advances by.
        };

        /// Holds a shot for its weapon sound.
        ///
        /// @param sound The weapon sound it signals, with a definition.
        /// @param position Where it was fired from.
        /// @param interval How long until the next shot keeps the loop going, in seconds.
        /// @return Whether it holds the shot; otherwise the caller sounds it now.
        bool Hold(foundry::GPointer<black::WeaponSound> sound, const black::Vector4& position, float interval);
        /// Holds a shot for the brain that hears it.
        ///
        /// @param hearing The brain's hearing.
        /// @param shooter Who fired it.
        /// @param position Where it was fired from.
        /// @param distanceSquared Its squared distance from the brain's character, in square metres.
        /// @return Whether it holds the shot; otherwise the caller lets the brain hear it now.
        bool Hold(foundry::GPointer<black::Hearing> hearing, foundry::GPointer<black::Character> shooter, const black::Vector4& position, float distanceSquared);
        /// Signals a weapon sound the shots it held for it that are due.
        ///
        /// @param sound The weapon sound about to run its frame.
        void Deliver(foundry::GPointer<black::WeaponSound> sound);
        /// Lets a brain hear the shots it held for it that are due.
        ///
        /// @param brain The brain about to think.
        void Deliver(foundry::GPointer<black::AIBrain> brain);
        /// Reads the level's clock, and drops what it held for another level, from before the clock went back, or
        /// long past its time.
        ///
        /// @return The level's time, or nothing outside a level, when it holds nothing.
        /// @note Called with mutex held.
        std::optional<Clock> Advance();

        std::mutex mutex;                                    ///< Guards the lines, the delays and the clock's last reading.
        DelayLine<Shot> shotLine{ ShotCapacity };            ///< Shots held for the weapon sounds, by sound.
        DelayLine<Noise> noiseLine{ NoiseCapacity };         ///< Shots held for the brains, by brain.
        std::unordered_map<std::uint32_t, float> burstDelay; ///< Each weapon sound's delay since it started firing, in seconds.
        const black::World* world = nullptr;                 ///< The level last read.
        float last = 0.f;                                    ///< Its time last read.
        std::atomic_flag shotLineFull;                       ///< Set once the full shot line is logged.
        std::atomic_flag noiseLineFull;                      ///< Set once the full noise line is logged.
    };
}
