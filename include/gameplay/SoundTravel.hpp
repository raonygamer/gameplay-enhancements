#pragma once

#include <gameplay/Export.hpp>

#include <gameplay/DelayLine.hpp>

#include <foundry/GPointer.hpp>
#include <foundry/HookGroup.hpp>
#include <foundry/black/AI.hpp>
#include <foundry/black/Game.hpp>
#include <foundry/black/Physics.hpp>
#include <foundry/black/Sound.hpp>

#include <atomic>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace gameplay
{
    /// Sounds heard once they have travelled: the AI's gunfire, impacts and explosions where the camera is, and the
    /// shots and impacts each AI character hears where it is.
    ///
    /// The game starts each of these sounds, and lets every AI character hear a noise, the moment it happens. Here
    /// each waits its distance over the speed of sound in the level's time, then reaches the game as it would have:
    /// a shot's signal before its weapon sound's next frame update, an explosion before the explosion player starts
    /// the frame's, a noise before its brain's next thought. An impact waits once the impact player chose it to play
    /// among its frame's, so that the game keeps choosing, among the sounds made together, which play: it is taken
    /// out of the frame it was queued in, and queued again, not contesting, before the impact player finds the
    /// rules of a later frame's. Its recording's LeadIn counts towards its wait, so that what is heard of it, rather
    /// than the silence before, comes when its sound does. The parts of an explosion the game schedules for later
    /// wait as long again. A looping weapon keeps the delay it started firing with. One step of each shot's
    /// travel runs between the weapon update and its channel starting. A remaining wait under half a step
    /// goes straight to the game.
    ///
    /// @note Runs on the title's threads. A shot is replayed only to the weapon sound that fired it, still claimed
    ///       for the same sound, and a noise heard only by the same character's brain. What a level held goes when
    ///       the level changes or its clock goes back.
    class GAMEPLAY_API SoundTravel
    {
    public:
        /// The speed of sound in m/s: dry air at 20 °C.
        static constexpr float SpeedOfSound = 343.f;
        /// How long past its time a held event may wait for its listener, in seconds, before it is dropped as one
        /// whose listener stopped taking them.
        static constexpr float Stale = 1.f;
        /// The most shots held for the weapon sounds at once; more are sounded when fired.
        static constexpr std::size_t ShotCapacity = 256;
        /// The most noises held for the brains at once; more are heard when made.
        static constexpr std::size_t NoiseCapacity = 1024;
        /// The most impacts held at once; more are sounded when they happen. The game plays at most
        /// black::ImpactSound::Capacity a frame.
        static constexpr std::size_t ImpactCapacity = 1024;
        /// The most explosions' announcements, requests and bass sounds held at once; more are sounded at once.
        static constexpr std::size_t BlastCapacity = 64;

        /// Hooks the weapon sounds' signals and frame updates, the impact and explosion players, and the brains'
        /// hearing and thoughts.
        ///
        /// @param hooks The mod's hooks, which outlive this.
        explicit SoundTravel(foundry::HookGroup& hooks);

        /// Keeps one owner of the hooks.
        SoundTravel(const SoundTravel&) = delete;
        /// Keeps one owner of the hooks.
        SoundTravel& operator=(const SoundTravel&) = delete;

        /// @param noise A noise's class, as the brains register it.
        /// @return Whether the noise is a sound from where it was made, which travels: a shot or an impact. The
        ///         others are what the brain sees, feels or has pass close to it.
        static constexpr bool Travels(std::uint32_t noise) noexcept
        {
            return noise == black::Hearing::SuppressedShot || noise == black::Hearing::Shot || noise == black::Hearing::CloseShot || noise == black::Hearing::Impact;
        }

    private:
        /// A shot's signal to the weapon sound that fired it.
        struct Shot
        {
            /// What the sound played when the shot was fired, which it must still play to take the shot.
            foundry::GPointer<const black::WeaponSoundDefinition> Definition;
            black::Vector4 Position; ///< Where it was fired from.
            float Interval;          ///< How long until the next shot keeps the loop going, in seconds.
        };

        /// A noise one brain hears.
        struct Noise
        {
            foundry::GPointer<black::Hearing> Hearing;    ///< The brain's hearing.
            foundry::GPointer<black::Character> Listener; ///< The brain's character when the noise was made.
            foundry::GPointer<black::Character> Maker;    ///< Who made it, or null.
            std::uint32_t Class;                          ///< What it is, which Travels.
            float Loudness;                               ///< How loud the brain hears it, as the game worked it out.
            black::Vector4 Position;                      ///< Where it was made.
        };

        /// An impact's sound the impact player chose to play, as its caller asked for it.
        struct Impact
        {
            black::ImpactRequest Request; ///< The request.
        };

        /// What a blast asks of the explosion player.
        enum class Part : std::uint8_t
        {
            Announced, ///< An explosion about to happen.
            Requested, ///< An explosion to start.
            Bass       ///< An explosion's low bass sound.
        };

        /// A blast's part, held for the explosion player's next start.
        struct Blast
        {
            Part What;                                       ///< Which part.
            std::int32_t Kind;                               ///< The explosion's kind, for Announced and Requested.
            float Level;                                     ///< The bass's level, for Bass.
            black::Vector4 Position;                         ///< Where it happened.
            foundry::GPointer<black::ExplosionSound> Player; ///< The explosion player, for Announced and Requested.
        };

        /// The level's time.
        struct Clock
        {
            float Now;  ///< Seconds since the level started.
            float Step; ///< Seconds a step of it advances by.
        };

        /// Held events of one kind.
        ///
        /// @tparam Event What it holds.
        template <typename Event>
        struct Line
        {
            /// @param name Its name in the log.
            /// @param capacity The most events it holds at once.
            Line(std::string_view name, std::size_t capacity) :
                Name(name),
                Held(capacity)
            {
            }

            std::string_view Name; ///< Its name in the log.
            DelayLine<Event> Held; ///< The events, by the listener they reach.
            std::atomic_flag Full; ///< Set once it is logged full.
        };

        /// Holds a shot for its weapon sound.
        ///
        /// @param sound The weapon sound it signals, with a definition.
        /// @param position Where it was fired from.
        /// @param interval How long until the next shot keeps the loop going, in seconds.
        /// @return Whether it holds the shot; otherwise the caller sounds it now.
        bool Hold(foundry::GPointer<black::WeaponSound> sound, const black::Vector4& position, float interval);
        /// Holds a noise for the brain that hears it.
        ///
        /// @param hearing The brain's hearing.
        /// @param noise What it is, which Travels.
        /// @param position Where it was made.
        /// @param loudness How loud the brain hears it.
        /// @param maker Who made it, or null.
        /// @return Whether it holds the noise; otherwise the caller lets the brain hear it now.
        bool Hold(foundry::GPointer<black::Hearing> hearing, std::uint32_t noise, const black::Vector4& position, float loudness, foundry::GPointer<black::Character> maker);
        /// Holds the sounds the impact player is about to play, and silences them for the frame.
        ///
        /// @param player The impact player, its frame's sounds chosen and their rules found.
        /// @param count How many of its queue's first sounds may be held: those queued in the frame, before the
        ///        held sounds queued again.
        void Hold(foundry::GPointer<black::ImpactSound> player, std::uint32_t count);
        /// Finds the lead-in of the recording an impact plays, measuring it the first time the level plays it.
        ///
        /// @param player The impact player.
        /// @param sound One of its queued sounds, its rule found.
        /// @return The LeadIn of the shortest of the sound's variants, in seconds at the recording's own pitch, or
        ///         zero for an impact that finds no samples.
        /// @note Called with mutex held. The game picks the variant at random once it plays the impact (0xBB22F), so
        ///       a longer one is heard later by the difference.
        float GetLeadIn(const black::ImpactSound& player, const black::ImpactEntry& sound);
        /// Holds a blast's part for the explosion player.
        ///
        /// @param blast The part.
        /// @return Whether it holds the part; otherwise the caller passes it on now.
        bool Hold(const Blast& blast);
        /// Holds an event on its line until its sound has come from where it happened to a listener, unless that
        /// is under half a step.
        ///
        /// @tparam Event What the line holds.
        /// @param line The line.
        /// @param listener Who the event is for.
        /// @param from Where it happened.
        /// @param to Where it is heard.
        /// @param event The event.
        /// @return Whether it holds the event.
        template <typename Event>
        bool Hold(Line<Event>& line, std::uint32_t listener, const black::Vector4& from, const black::Vector4& to, const Event& event);
        /// Holds an event on its line until it is due, and logs the line once when it is full.
        ///
        /// @tparam Event What the line holds.
        /// @param line The line.
        /// @param listener Who the event is for.
        /// @param due When it is due, in the level's time.
        /// @param event The event.
        /// @return Whether it holds the event.
        /// @note Called with mutex held.
        template <typename Event>
        bool Put(Line<Event>& line, std::uint32_t listener, float due, const Event& event);
        /// Moves the events due for a listener off their line.
        ///
        /// @tparam Event What the line holds.
        /// @param line The line.
        /// @param listener Who they are for.
        /// @param due Where to put them.
        template <typename Event>
        void Release(Line<Event>& line, std::uint32_t listener, std::vector<Event>& due);
        /// Signals a weapon sound the shots it held for it that are due.
        ///
        /// @param sound The weapon sound about to run its frame.
        void Deliver(foundry::GPointer<black::WeaponSound> sound);
        /// Lets a brain hear the noises it held for it that are due.
        ///
        /// @param brain The brain about to think.
        void Deliver(foundry::GPointer<black::AIBrain> brain);
        /// Queues the impacts held for the impact player that are due, not contesting.
        ///
        /// @param player The impact player about to find its frame's rules, its frame's sounds chosen.
        /// @return Where the impacts queued start in its queue.
        std::uint32_t Deliver(foundry::GPointer<black::ImpactSound> player);
        /// Passes the blasts' parts that are due on to the explosion player.
        ///
        /// @param player The explosion player about to start the frame's explosion.
        void Deliver(foundry::GPointer<black::ExplosionSound> player);
        /// Reads the level's clock, and drops what it held for another level, from before the clock went back, or
        /// long past its time.
        ///
        /// @return The level's time, or nothing outside a level, when it holds nothing.
        /// @note Called with mutex held.
        std::optional<Clock> Advance();

        std::mutex mutex;                                       ///< Guards the lines, the delays, the player and the clock's last reading.
        Line<Shot> shotLine = { "shot", ShotCapacity };         ///< Shots held for the weapon sounds, by sound.
        Line<Noise> noiseLine = { "noise", NoiseCapacity };     ///< Noises held for the brains, by brain.
        Line<Impact> impactLine = { "impact", ImpactCapacity }; ///< Impacts held for the impact player.
        Line<Blast> blastLine = { "blast", BlastCapacity };     ///< Blasts' parts held for the explosion player.
        std::unordered_map<std::uint32_t, float> burstDelay;    ///< Each weapon sound's delay since it started firing, in seconds.
        std::unordered_map<std::uint64_t, float> leadIn;        ///< The level's impacts' lead-ins measured so far, in seconds, by their cue's key.
        std::atomic_flag queueFull;                             ///< Set once the impact player's queue is logged full.
        /// The explosion player last seen starting a frame's explosion, which the blasts' parts are held for.
        foundry::GPointer<black::ExplosionSound> explosionPlayer;
        const black::World* world = nullptr; ///< The level last read.
        float last = 0.f;                    ///< Its time last read.
    };
}
