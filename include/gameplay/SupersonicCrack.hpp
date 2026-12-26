#pragma once

#include <gameplay/Export.hpp>

#include <gameplay/Air.hpp>
#include <gameplay/CrackSound.hpp>
#include <gameplay/MuzzlePlayback.hpp>
#include <gameplay/ProjectileTable.hpp>
#include <gameplay/WeaponSettings.hpp>

#include <foundry/GPointer.hpp>
#include <foundry/Mod.hpp>
#include <foundry/black/Game.hpp>
#include <foundry/black/Physics.hpp>
#include <foundry/black/Sound.hpp>
#include <foundry/game/CodeSite.hpp>
#include <foundry/ui/options/ModSettingsPage.hpp>

#include <bjit/guest/Memory.hpp>

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string_view>
#include <vector>

namespace gameplay
{
    /// The crack of a supersonic bullet: the shock wave its Mach cone drags, heard where and when the cone sweeps
    /// past the camera, in place of the game's bullet-by for the weapons that fire faster than sound.
    ///
    /// The game plays a bullet-by, a whiz, at once on most of the AI's shots that miss or hit near the camera, and of
    /// the player's bullets' hits. Here the shots of a weapon a ProjectileTable lists faster than sound and with a
    /// calibre play none. Each straight piece of such a shot's path the game traces, from the muzzle and from each
    /// ricochet, gives the crack the camera hears from it, if any, and the loudest of the shot's waits until the
    /// level's time reaches its arrival. It then plays through the pass-by player as a bullet-by plays: from where on
    /// the path the crack came, with the bullet-by's speaker gains and the default send to the level's reverb.
    /// CrackSound renders the N wave, its ground reflection and its short tail into one of the few waves
    /// the mod keeps in the level's sound memory. The player's own bullets make no crack where the
    /// camera is, behind them.
    ///
    /// Its settings are on AUDIO's SUPERSONIC page: the crack itself, its volume, and whether the player's own
    /// bullets keep the game's bullet-by. MuzzlePlayback shares the page and level setup. Its
    /// weapon reports work independently of the crack switch and the speed of the round.
    ///
    /// @note Runs on the title's threads. Without the waves, outside a mission or with the level's sound memory
    ///       full, every bullet-by plays as the game plays it. Held cracks go when the level changes, when its
    ///       clock goes back, and when the sound memory is set up again. Its settings are the mod's settings file.
    class GAMEPLAY_API SupersonicCrack
    {
    public:
        /// The instructions it hooks, in the order its sites list them.
        static const std::array<foundry::game::CodeSite, 5> Sites;
        /// The waves' samples a second: the sound processor's own rate.
        static constexpr std::uint32_t Rate = 48000;
        /// Samples a wave holds: 100 ms, in which a crack's tail falls by about 28 dB. Its ground reflection reaches
        /// a camera 1.8 m over the ground at most 10.5 ms after it.
        static constexpr std::uint32_t WaveSamples = 4800;
        /// Waves kept, one a crack playing at once; a crack due while every wave plays is dropped.
        static constexpr std::size_t WaveCount = 8;
        /// Reference playback level before duration compensation and peak limiting.
        static constexpr float Amplitude = 0.9f;
        /// The most cracks held at once; more are dropped.
        static constexpr std::size_t Capacity = 64;
        /// How long past its time a held crack may wait for the pass-by player, in seconds, before it is dropped.
        static constexpr float Stale = 1.f;
        /// The SUPERSONIC page's title.
        static constexpr std::string_view PageKey = "gameplay-enhancements/supersonic";

        /// Adds its settings to the AUDIO page, and hooks the shots, their tracing, the bullet-bys, the sound
        /// memory's setup and the sound system's frame.
        ///
        /// @param context The mod's context: its hooks and settings, which outlive this.
        /// @param projectiles The weapons' speeds and calibres, which outlive this.
        /// @param air The air the cracks travel through.
        /// @param reports Whether the muzzle playback sites matched.
        /// @param controls Shared file for the audio and weapon motion rows.
        SupersonicCrack(foundry::ModContext& context, const ProjectileTable& projectiles, const Air& air, bool reports, WeaponSettings& controls);

        /// Keeps one owner of the hooks.
        SupersonicCrack(const SupersonicCrack&) = delete;
        /// Keeps one owner of the hooks.
        SupersonicCrack& operator=(const SupersonicCrack&) = delete;

    private:
        /// A crack on its way to the camera.
        struct Crack
        {
            float Due;             ///< When it arrives, in the level's time.
            black::Vector4 Source; ///< Where on the bullet's path it came from.
            float Distance;        ///< How far that is from where the camera was, in metres.
            CrackSound Sound;      ///< What the camera hears of it.
        };

        /// A wave the cracks play, in the level's sound memory, and the sample that plays it.
        struct Slot
        {
            foundry::GPointer<black::Wave> Wave;          ///< The wave, in storage of the mod's.
            foundry::GPointer<black::SoundSample> Sample; ///< Its sample, in storage of the mod's.
            foundry::GPointer<std::int16_t> Samples;      ///< Its samples, in the level's sound memory.
        };

        /// The level's time.
        struct Clock
        {
            float Now;  ///< Seconds since the level started.
            float Step; ///< Seconds a step of it advances by.
        };

        /// @param mode A black::FireMode in title memory, or zero.
        /// @return The projectiles of the weapon it fires, if they crack: with the crack on and its waves made,
        ///         faster than sound and of a known calibre; otherwise null.
        const ProjectileTable::Projectile* FindCracking(bjit::guest::Address mode) const noexcept;
        /// Holds a shot's loudest crack until it arrives.
        ///
        /// @param arrival Seconds from the shot until it arrives.
        /// @param crack The crack, without its Due.
        void Hold(float arrival, const Crack& crack);
        /// Gives up the waves after the level's sound memory was set up again, and makes them again for a
        /// mission's sounds.
        ///
        /// @param mission Whether a mission's sounds were set up, which leave room for the waves.
        void Prepare(bool mission);
        /// Plays the cracks that are due.
        ///
        /// @param pool The pass-by player's channels, whose gains the frame has yet to hand to their voices.
        void Deliver(foundry::GPointer<black::SoundChannelPool> pool);
        /// @param pool The pass-by player's channels.
        /// @return A wave that no channel of the pool plays, or null.
        /// @note Called with soundMutex held.
        const Slot* FindIdle(const black::SoundChannelPool& pool);
        /// Reads the level's clock, and drops the cracks held for another level or from before the clock went back.
        ///
        /// @return The level's time, or nothing outside a level, when it holds nothing.
        /// @note Called with mutex held.
        std::optional<Clock> Advance();

        const ProjectileTable& projectiles;              ///< The weapons' speeds and calibres.
        float pressure;                                  ///< The air's pressure, in pascals.
        foundry::ui::options::ModSettingsPage& settings; ///< The SUPERSONIC page's settings.
        std::optional<MuzzlePlayback> muzzle;            ///< Generated gun reports where the native calls match.

        std::mutex mutex;                     ///< Guards the held cracks and the clock's last reading.
        std::vector<Crack> held;              ///< Cracks on their way.
        std::atomic_flag full;                ///< Set once the held cracks are logged full.
        std::atomic<std::uint32_t> shots = 0; ///< Shots of weapons that crack since the last crack held, for its log.
        const black::World* world = nullptr;  ///< The level last read.
        float last = 0.f;                     ///< Its time last read.

        std::mutex soundMutex;                         ///< Guards the waves and their storage.
        std::array<Slot, WaveCount> slots = {};        ///< The waves, once made.
        std::size_t next = 0;                          ///< The wave tried first for the next crack.
        std::uint32_t rendered = 0;                    ///< Cracks rendered, which seeds each one's tail.
        bool made = false;                             ///< Whether the waves are made in the level's sound memory.
        std::atomic<bool> ready = false;               ///< made, for the threads that fire.
        foundry::GPointer<black::WaveFormat> format;   ///< The waves' format, in storage of the mod's.
        foundry::GPointer<black::PlayRequest> request; ///< The request a crack plays with, in storage of the mod's.
    };
}
