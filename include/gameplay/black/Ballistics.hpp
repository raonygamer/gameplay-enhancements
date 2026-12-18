#pragma once

#include <foundry/Padding.hpp>
#include <foundry/black/Weapon.hpp>

#include <cstddef>

/// @file
/// BLACK's shots, as its weapons hand them to their bullets and their hits (USA default.xbe).

namespace black
{
    /// A weapon's discharge. The fire routine (0x1DBD50) hands it to the bullets it launches (0x1DB7B0) and the
    /// impacts it delays (0x1BAA40); a bullet keeps it until it lands, and the hit (0x1DB910) receives it again.
    struct Shot
    {
        foundry::Padding<4> Unknown0; ///< Unmapped bytes before Weapon; the fire routine compares them with 4 (0x1DBDAB).
        /// The weapon that fired: the fire routine reads its number, optics and owner (0x1DBD61), and the hit its
        /// definition (0x1DB9A5).
        foundry::GPointer<const WeaponInstance> Weapon;
    };

    static_assert(offsetof(Shot, Weapon) == 4);
}
