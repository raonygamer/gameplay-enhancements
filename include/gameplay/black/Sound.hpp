#pragma once

#include <foundry/GFunction.hpp>
#include <foundry/GPointer.hpp>
#include <foundry/Padding.hpp>
#include <foundry/black/AI.hpp>
#include <foundry/black/Black.hpp>
#include <foundry/black/Character.hpp>
#include <foundry/black/Physics.hpp>
#include <foundry/game/CodeSearch.hpp>

#include <runner/dsound/DSoundLayout.hpp>

#include <cstddef>
#include <cstdint>

/// @file
/// BLACK's sounds where they start in the world, and the AI's hearing of them (USA default.xbe): the AI's weapons,
/// impacts, explosions, and the noises the AI characters hear.

namespace black
{
    using foundry::GFunction;
    using foundry::GPointer;
    using foundry::InRegister;
    using foundry::Padding;

    /// What an AI weapon's sound plays, which the sound system finds by the weapon's definition (0x13FD40).
    struct WeaponSoundDefinition
    {
        Padding<0xAC> Unknown0; ///< Unmapped bytes before Looping.
        /// Whether its shots start and keep a loop, which a pause in the firing ends, rather than each sounding once.
        ///
        /// @note Read by a shot's signal (0x13FC3A): with it set, the shot starts the loop and marks the weapon
        ///       firing; without it, the shot asks for one sound.
        std::uint8_t Looping;
    };

    /// The sound of one AI character's weapon, from the AI weapons' pool, which each firing of it signals.
    ///
    /// @note The pool holds these in 0x80-byte steps (0x14570A). A firing setup claims one for an AI owner
    ///       (0x1C280C), sets it up for the weapon (0x1C2839), and keeps it, which the fire routine's signal
    ///       (0x1DB881) and the weapon's frame update (0x1F029B) read.
    struct WeaponSound
    {
        /// Phase that a shot of a looping weapon moves a ready sound to (0x13FC52).
        static constexpr std::uint32_t Started = 3;
        /// Phase the frame update holds the loop through, as it does Started (0x13FC9F).
        static constexpr std::uint32_t Looping = 4;

        Padding<0x10> Unknown0; ///< Unmapped bytes before Position.
        /// Where it sounds, which each shot's signal copies from the shooter (0x13FC30).
        Vector4 Position;
        Padding<0x58 - 0x20> Unknown20; ///< Unmapped voices, which the setup fills (0x14582D).
        /// What it plays; null until its setup, and a shot's signal does nothing without it (0x13FC23).
        GPointer<const WeaponSoundDefinition> Definition;
        /// Its phase: Started and Looping while its loop sounds, 7 once released (0x13FB62).
        std::uint32_t State;
        Padding<0x78 - 0x60> Unknown60; ///< Unmapped timers, which shots and the frame update count down.
        /// Set while a weapon owns it: the pool claims the first one clear (0x13FB83).
        std::uint8_t Claimed;
        Padding<0x80 - 0x79> Unknown79; ///< Unmapped flags to the end of WeaponSound.

        /// Signals one shot of its weapon: where it was fired from, and how long until the next shot keeps the
        /// loop going.
        ///
        /// @note (sound in EAX, position, interval): the fire routine's signal (0x1DB89C), with the interval from
        ///       the firing's settings; the AI's sniping (0x1AC139) and a further firing (0x1E881B) pass zero. Ret 8.
        static GFunction<void(InRegister<bjit::guest::Register::EAX, GPointer<WeaponSound>>, GPointer<const Vector4>, float)>::Resolved Fire;
        /// Runs its phases for the frame: ends a loop that no shot renewed, and counts a tail down.
        ///
        /// @note (sound in EAX, seconds): from the weapon's frame update, once for each firing that has a sound
        ///       (0x1F02A8, 0x1F02BF). Ret 4.
        static GFunction<void(InRegister<bjit::guest::Register::EAX, GPointer<WeaponSound>>, float)>::Resolved Update;

        /// @return Whether a shot's signal has its loop sounding.
        bool IsLooping() const noexcept
        {
            return State == Started || State == Looping;
        }
    };

    static_assert(offsetof(WeaponSound, Position) == 0x10 && offsetof(WeaponSound, Definition) == 0x58 && offsetof(WeaponSound, State) == 0x5C);
    static_assert(offsetof(WeaponSound, Claimed) == 0x78 && sizeof(WeaponSound) == 0x80);
    static_assert(offsetof(WeaponSoundDefinition, Looping) == 0xAC);

    /// One sound asked of the impact player: what struck what, how hard, and where.
    ///
    /// @note Built on the stack by each of the impact player's callers, such as a bullet's hit (0x146AD0), and
    ///       copied into the player's queue whole (0x13FF95 to 0x13FFDA).
    struct ImpactRequest
    {
        /// Unmapped: the sound table (+0x0, 0x146B47), the surface's material (+0x4) and levels (+0x8 to +0x10).
        Padding<0x20> Unknown0;
        /// Where it sounds, which the queue copies with movaps (0x13FFC3).
        Vector4 Position;
        /// Unmapped kind and category (+0x30, +0x34, 0x146BC8) to the end of the part the queue copies.
        Padding<0x40 - 0x30> Unknown30;
    };

    static_assert(offsetof(ImpactRequest, Position) == 0x20 && sizeof(ImpactRequest) == 0x40);

    /// The player of impact and collision sounds: bullet hits, bodies, debris and objects striking the world.
    ///
    /// @note The sound output's player at +0x10 (0x146B30). Its callers queue requests, at most 0x40 a frame
    ///       (0x13FF8F), which it plays and clears in its frame update.
    struct ImpactSound
    {
        /// Queues one sound for the frame, with a flag the queue keeps beside it.
        ///
        /// @note (request in ECX, player in EDX, flag): from each impact's caller, 18 of them, such as a bullet's
        ///       hit (0x146BDC), which passes 1. Only the flag's low byte is kept (0x13FFFA). A full queue drops the
        ///       request. Ret 4.
        static GFunction<void(InRegister<bjit::guest::Register::ECX, GPointer<const ImpactRequest>>, InRegister<bjit::guest::Register::EDX, GPointer<ImpactSound>>, std::uint32_t)>::Resolved Queue;
        /// Plays the frame's queued sounds and clears the queue.
        ///
        /// @note (player in ESI): from each of the sound output's frame updates (0x1516A5, 0x15535F, 0x155A57),
        ///       after their other players. Clears the count at its end (0x14E931). Ret.
        static GFunction<void(InRegister<bjit::guest::Register::ESI, GPointer<ImpactSound>>)>::Resolved Play;
    };

    /// The player of explosions' sounds, which plays the highest ranked explosion asked for each frame.
    ///
    /// @note The sound output's player at +0x24 (0x1768DA). Its frame update (0x152D00) starts the scheduled parts
    ///       whose time has come (0x152F4C), then the explosion asked for, unless one announced in the same frame
    ///       outranks it, which plays the low quality explosion (EXPLOWQ0, 0x14A3B0) instead.
    struct ExplosionSound
    {
        /// The kind of explosion that has no sound: Request and Announce ignore it (0x142839).
        static constexpr std::int32_t Silent = 6;

        /// Announces an explosion of a kind about to happen at a position, so that a lesser explosion asked for in
        /// the same frame gives way to it.
        ///
        /// @note (kind in ECX, player in EDX, position): when a vehicle or building is about to explode (0x14A084),
        ///       with its EXP_CAR, EXP_TRUCK or EXP_BUILD kind (0x13C690). Ranks the kind by its distance from the
        ///       listener (0x1427EE) and keeps the highest for the frame. Ret 4.
        static GFunction<void(InRegister<bjit::guest::Register::ECX, std::int32_t>, InRegister<bjit::guest::Register::EDX, GPointer<ExplosionSound>>, GPointer<const Vector4>)>::Resolved Announce;
        /// Asks for an explosion of a kind at a position, which the player starts in its frame update if it ranks
        /// highest of those asked for in the frame.
        ///
        /// @note (kind in ECX, position in ESI, player in EDX): from the explosion manager, for each explosion it
        ///       sets off (0x1768E3, 0x162B48), with the kind from the explosion's definition (+0x270). Ranks the
        ///       kind by its distance from the listener, near or past DistantThreshold (0x14289B). Ret.
        static GFunction<void(InRegister<bjit::guest::Register::ECX, std::int32_t>, InRegister<bjit::guest::Register::ESI, GPointer<const Vector4>>, InRegister<bjit::guest::Register::EDX, GPointer<ExplosionSound>>)>::Resolved Request;
        /// Starts the explosion asked for in the frame, then clears what the frame asked for and announced.
        ///
        /// @note (player): at the end of the player's frame update (0x153083), its only caller. Ret 4.
        static GFunction<void(GPointer<ExplosionSound>)>::Resolved Start;
        /// Schedules a further part of an explosion's sound at a position: after a delay, for a duration.
        ///
        /// @note (player in EDX, position, delay, duration, two words the part keeps): from the explosion manager
        ///       with the delay and duration in the explosion's definition (+0x274, +0x278, 0x176910). Starts at the
        ///       level's time plus the delay (0x13E9AE); at most 16 wait at once. Ret 0x14.
        static GFunction<void(InRegister<bjit::guest::Register::EDX, GPointer<ExplosionSound>>, GPointer<const Vector4>, float, float, std::uint32_t, std::uint32_t)>::Resolved Schedule;
        /// Plays an explosion's low bass sound (EXPBASS) at a position, at a level.
        ///
        /// @note (position, level): from the routine that also sets off the EX_G_WIN effect (0x169566, 0x16952A),
        ///       with the explosion player's bass level (+0x1E4C). Plays through the sound system's one-shot player
        ///       (0x14DF9F), keeping nothing. Ret 8.
        static GFunction<void(GPointer<const Vector4>, float)>::Resolved Bass;
    };

    /// An AI brain's hearing, which the noises it hears reach.
    ///
    /// @note At +0x700 in each of the AI manager's brains: a shot's notice hands every running brain's to the
    ///       shot's hearing (0x1A2318), which reads the brain through it (0x19FEE8, 0x1A0014).
    struct Hearing
    {
        /// The noise of a suppressed shot. The shot's hearing chooses it for a shooter whose weapon in hand is
        /// suppressed (0x19FEAD), whose shots also have the MZ_TSUP_V01 flash (0x1DB8BF).
        static constexpr std::uint32_t SuppressedShot = 1;
        /// The noise of a shot.
        static constexpr std::uint32_t Shot = 2;
        /// The noise of a loud shot close to the brain's character.
        static constexpr std::uint32_t CloseShot = 3;
        /// The noise of a surface struck at a point, louder the nearer it is: the AI manager's notice (0x197F70),
        /// sent beside a struck surface's impact sounds (0x1681E9 to 0x168210), and from 0x165BE4.
        static constexpr std::uint32_t Impact = 6;

        GPointer<AIBrain> Brain; ///< The brain it belongs to.

        /// Registers a noise the brain hears: its class, where it was, how loud and who made it.
        ///
        /// @note (position in EBX, hearing in ESI, class in EDI, loudness, maker): from the shot's hearing
        ///       (0x1A0042) for the shot classes, and from the brain's noise method (0x1CC91B, the brain vtable's
        ///       +0x10) for the others: the player's presence (4 and 5, 0x19FD80), Impact, a shot's path passing
        ///       close (7 and 11, 0x195120), being hit (9, 0x1DFA34). Does nothing for a loudness of zero or less
        ///       (0x195454). The maker may be null: the brain reads only its group (+0x39C, 0x186E30) and compares
        ///       it with the makers of the noises it remembers. Ret 8.
        static GFunction<void(InRegister<bjit::guest::Register::EBX, GPointer<const Vector4>>, InRegister<bjit::guest::Register::ESI, GPointer<Hearing>>, InRegister<bjit::guest::Register::EDI, std::uint32_t>, float, GPointer<Character>)>::Resolved Register;
    };

    static_assert(offsetof(Hearing, Brain) == 0);

    /// One of the sound system's voices: a sound playing through a DirectSound buffer of its own, placed in the world
    /// by the library or panned by the game.
    ///
    /// @note Its setup (0x8EC60) creates Buffer for the sound it starts (0x8F16D) and fills Placement whole: Size
    ///       0x4C, which covers the Xbox's factors, all 1 (0x8EEAF to 0x8EF0D), and a Mode of HeadRelative for
    ///       Flags' 0x8 and Normal otherwise (0x8EE5E). Its frame update (0x8F290) releases Buffer once the sound
    ///       has ended (0x8F4D7). For a voice that follows something in the world, the update sets Placement's
    ///       position and velocity each frame, x negated as DirectSound's frame has it (0x8DDA0, 0x8DE00), marks
    ///       Flags' 0x10, and on seeing it either pans the voice itself from them, for Flags' 0x1000000 (0x8F6A7),
    ///       or hands Placement to Buffer (0x8F7D4).
    struct SoundVoice
    {
        Padding<0x28> Unknown0;                     ///< Unmapped bytes before Flags.
        std::uint32_t Flags;                        ///< How it plays: placed, panned by the game, changed this frame.
        Padding<0xBC - 0x2C> Unknown2C;             ///< Unmapped bytes before Buffer.
        GPointer<void> Buffer;                      ///< The IDirectSoundBuffer it plays through; null once released.
        runner::dsound::layout::Buffer3D Placement; ///< Its DS3DBUFFER, where its sound comes from.

        /// @param flags Where a voice's Flags are, as the frame update keeps them in EBP (0x8F29F).
        /// @return The voice.
        static GPointer<SoundVoice> FromFlags(bjit::guest::Address flags) noexcept
        {
            return GPointer<SoundVoice>(flags - static_cast<bjit::guest::Address>(offsetof(SoundVoice, Flags)));
        }
    };

    static_assert(offsetof(SoundVoice, Flags) == 0x28 && offsetof(SoundVoice, Buffer) == 0xBC && offsetof(SoundVoice, Placement) == 0xC0);

    /// Maps this file's symbols to the running release.
    ///
    /// @param code Search over the loaded title image.
    /// @return Whether every symbol resolved.
    bool ResolveSound(const foundry::game::CodeSearch& code);
}
