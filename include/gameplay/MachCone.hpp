#pragma once

#include <gameplay/Export.hpp>

#include <foundry/black/Physics.hpp>

#include <optional>

namespace gameplay
{
    /// Where and when a supersonic bullet's shock wave, its crack, reaches a listener beside its path.
    ///
    /// A bullet faster than sound drags a cone of shock behind it, whose half angle μ has sin μ = c / v. The cone's
    /// surface sweeps past a listener once the bullet is r / tan μ beyond the point of the path nearest the
    /// listener, r away from it. The listener hears the crack along the cone's normal: from the point of the path
    /// r tan μ short of the nearest one, where the bullet was when it sent it, at the speed of sound. A listener
    /// whose point lies before the muzzle or past where the bullet stopped hears no crack.
    struct GAMEPLAY_API MachCone
    {
        float Arrival;         ///< Seconds from the shot until the crack reaches the listener.
        black::Vector3 Source; ///< The point of the bullet's path the crack comes from.
        float Miss;            ///< The listener's distance from the bullet's path, in metres.
        float Mach;            ///< The bullet's speed over the speed of sound.

        /// Finds the crack a listener hears from a bullet's straight path.
        ///
        /// @param origin Where the bullet left the muzzle, in metres in the world's axes, as the other points.
        /// @param direction Which way it flew, of unit length.
        /// @param length How far it flew before it stopped, in metres.
        /// @param speed Its speed in m/s, held along the path.
        /// @param listener Where the listener is.
        /// @param soundSpeed The speed of sound in m/s.
        /// @return The crack, or nothing for a bullet no faster than sound, a listener on its path, or one whose
        ///         crack would come from a point the bullet never flew past.
        static std::optional<MachCone> Find(const black::Vector3& origin, const black::Vector3& direction, float length, float speed, const black::Vector3& listener, float soundSpeed) noexcept;
    };
}
