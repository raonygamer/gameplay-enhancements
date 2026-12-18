#pragma once

#include <foundry/GFunction.hpp>
#include <foundry/GPointer.hpp>
#include <foundry/Padding.hpp>
#include <foundry/black/AI.hpp>
#include <foundry/black/Black.hpp>
#include <foundry/black/Character.hpp>
#include <foundry/black/Physics.hpp>
#include <foundry/game/CodeSearch.hpp>

#include <cstddef>
#include <cstdint>

/// @file
/// BLACK's gunfire as others hear it: the sounds of the AI's weapons and the AI's hearing of shots (USA
/// default.xbe).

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

    /// An AI brain's hearing, which each shot reaches.
    ///
    /// @note At +0x700 in each of the AI manager's brains: a shot's notice hands every running brain's to the
    ///       hearing (0x1A2318), which reads the brain through it (0x19FEE8, 0x1A0014).
    struct Hearing
    {
        GPointer<AIBrain> Brain; ///< The brain it belongs to.

        /// Lets the brain hear a shot by how far it was: whether it was heard, how loudly and who fired it.
        ///
        /// @note (hearing in EAX, shooter in EDX, where the shot was, distance squared): the shot's notice
        ///       (0x1A231E), for the player's shots from the fire routine (0x1DBE06) and the AI's from its firing
        ///       (0x1A811E), with the squared distance from the brain's character. The shooter's weapon must be in
        ///       hand: whether it is suppressed, which also gives its shots the MZ_TSUP_V01 flash (0x1DB8BF), chooses
        ///       the hearing range (0x19FEAD). Ret 8.
        static GFunction<void(InRegister<bjit::guest::Register::EAX, GPointer<Hearing>>, InRegister<bjit::guest::Register::EDX, GPointer<Character>>, GPointer<const Vector4>, float)>::Resolved Hear;
    };

    static_assert(offsetof(Hearing, Brain) == 0);

    /// Maps this file's symbols to the running release.
    ///
    /// @param code Search over the loaded title image.
    /// @return Whether every symbol resolved.
    bool ResolveGunfire(const foundry::game::CodeSearch& code);
}
