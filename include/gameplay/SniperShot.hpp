#pragma once

#include <gameplay/Export.hpp>

#include <foundry/black/Physics.hpp>

#include <numbers>

namespace gameplay
{
    /// Flight time of an AI sniper's round on every difficulty. INSANE also changes the opening shot and damage.
    ///
    /// A hit kills from far enough and from a little above: the sniper's feet at least LethalDistance from the
    /// player's and at least LethalElevation above them, the angle measured on the line between them.
    ///
    /// The opening shot is aimed at a mark on the ground the player stands on, ahead of the player's view, so the
    /// player sees it strike. The marks lie at a few distances and bearings around the view's horizontal forward. A
    /// mark serves where the view takes it in and the shot's path, from the muzzle through the mark and on past it,
    /// keeps clear of the player by the body, a margin and as far as the shot may stray on its way.
    struct GAMEPLAY_API SniperShot
    {
        /// How far above a sniper's feet its shot leaves the rifle, in metres.
        static constexpr float MuzzleHeight = 1.5f;

        /// @param shooter Character position at the sniper's feet.
        /// @param aim World-space point the behaviour aims at.
        /// @param speed Configured projectile speed in metres per second.
        /// @param delta Game seconds in this simulation step.
        /// @return Advance of the title's half-second flight timer for this step.
        static float FlightStep(const black::Vector4& shooter, const black::Vector4& aim, float speed, float delta) noexcept;

        /// The least distance between the sniper's feet and the player's at which a hit kills, in metres.
        static constexpr float LethalDistance = 50.f;
        /// The least angle the line from the player's feet to the sniper's rises at for a hit to kill: 1°.
        static constexpr float LethalElevation = std::numbers::pi_v<float> / 180.f;
        /// The player's body's radius, as an upright capsule from the feet, in metres.
        static constexpr float BodyRadius = 0.5f;
        /// The player's body's height, as an upright capsule from the feet, in metres.
        static constexpr float BodyHeight = 1.9f;
        /// How far the opening shot's path keeps from the body beyond its stray, in metres.
        static constexpr float Margin = 0.5f;
        /// How far past its mark the opening shot's path is followed, for ground that does not stop it there.
        static constexpr float Overshoot = 40.f;
        /// How far below the ground at the player's feet the path past a mark is followed, in metres.
        static constexpr float Sink = 0.1f;
        /// The share of the view's half angle a mark lies within, which keeps it off the view's edges.
        static constexpr float ViewShare = 0.8f;

        /// Where the player looks from.
        struct View
        {
            black::Vector3 Eye;     ///< The camera's position.
            black::Vector3 Forward; ///< Its forward axis, of unit length.
            float HalfAngle;        ///< Half its vertical field of view, in radians; π takes in every way.
        };

        /// @param shooter The sniper's feet.
        /// @param target The player's feet.
        /// @return Whether a hit kills: from at least LethalDistance away and at least LethalElevation above.
        static bool IsLethal(const black::Vector3& shooter, const black::Vector3& target) noexcept;

        /// Finds the mark the opening shot is aimed at.
        ///
        /// @param muzzle Where the shot leaves the rifle.
        /// @param feet The player's feet, on the ground the marks lie on.
        /// @param view Where the player looks from. A view looking straight up or down takes its bearings from
        ///        the player towards the muzzle.
        /// @param stray The tangent of the widest angle the shot may stray from where it is aimed.
        /// @return The mark the view takes in, whose path keeps clear, nearest the view's centre; failing that, the
        ///         mark whose path keeps clear nearest the view's centre; failing that, the mark whose path keeps
        ///         farthest from the body.
        static black::Vector3 FindMiss(const black::Vector3& muzzle, const black::Vector3& feet, const View& view, float stray) noexcept;
    };
}
