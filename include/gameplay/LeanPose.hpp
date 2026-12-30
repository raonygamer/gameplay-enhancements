#pragma once

#include <gameplay/Export.hpp>

#include <foundry/black/Camera.hpp>
#include <foundry/black/Collision.hpp>

namespace gameplay
{
    /// Lateral travel of the first-person eye, positive to screen right.
    struct GAMEPLAY_API LeanPose
    {
        static constexpr float Reach = .42f;  ///< Maximum sideways travel in metres.
        static constexpr float Drop = .14f;   ///< Vertical drop per metre of lateral travel.
        static constexpr float Margin = .10f; ///< Clearance between the eye and the first obstruction.
        float Amount = 0.f;                   ///< Signed fraction of full travel.

        /// Moves toward the held side or back to centre.
        ///
        /// @param direction Signed input, zero for neither or both.
        /// @param delta Simulation seconds.
        void Step(float direction, float delta) noexcept;

        /// Detects turns past the plane of cover, where left and right would invert.
        ///
        /// @param view Unmodified eye transform.
        /// @return Whether the anchored side still agrees with the current heading.
        bool IsFacingCover(const black::CameraMatrix& view) const noexcept;

        /// Checks whether to look for cover at the current stance.
        ///
        /// @param view Unmodified eye transform.
        /// @return True on starting a lean or moving away from the last probe.
        bool NeedsWall(const black::CameraMatrix& view) const noexcept;

        /// Locks sideways travel to a nearby wall while the player pans across its edge.
        ///
        /// @param view Unmodified eye transform.
        /// @param normal First surface normal or zero in open space.
        void Align(const black::CameraMatrix& view, const black::Vector3& normal) noexcept;

        /// Computes a lateral sweep including room for the near plane.
        ///
        /// @param view Unmodified eye transform.
        /// @return Signed displacement to probe, including clearance.
        black::Vector3 Sweep(const black::CameraMatrix& view) const noexcept;

        /// Shortens the pose against cover and rolls around the optical axis.
        ///
        /// @param view Current eye and weapon basis, updated in place.
        /// @param sweep Vector returned by Sweep.
        /// @param fraction First contact fraction along the probe, one if clear.
        void Apply(black::CameraMatrix& view, const black::Vector3& sweep, float fraction) noexcept;

    private:
        black::Vector3 anchor = {};  ///< Unleaned position at the last cover query.
        black::Vector3 tangent = {}; ///< Horizontal wall direction toward screen right.
        bool probed = false;         ///< The current stance has been checked for cover.
        bool aligned = false;        ///< Use the wall instead of following the player's heading.
    };
}
