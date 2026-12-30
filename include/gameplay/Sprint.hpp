#pragma once

#include <gameplay/Export.hpp>

#include <foundry/black/Camera.hpp>
#include <foundry/black/Muzzle.hpp>

namespace gameplay
{
    /// Eligibility shared by the local controller and the authoritative remote simulation.
    struct GAMEPLAY_API Stride
    {
        float Forward; ///< Forward stick travel.
        float Strafe;  ///< Lateral stick travel.
        bool Crouched; ///< Lowered stance.
        bool Aiming;   ///< Sight or scope requested.
        bool Busy;     ///< Hands busy with equipment or combat.

        /// @return True for deliberate forward travel with free hands.
        bool CanSprint() const noexcept;

        /// @param limit Prior horizontal speed ceiling in metres per second.
        /// @return Raised ceiling for an eligible full stride. A slower gait stays constrained.
        float RunningLimit(float limit) const noexcept;
    };

    /// Local first-person animation driven by actual travel after world collision.
    class GAMEPLAY_API Sprint
    {
    public:
        /// @param time Current mission clock in seconds.
        /// @param position Player's world position after movement.
        /// @param held Sprint requested and permitted by the stance.
        /// @param interrupt An aiming or combat action is taking over the hands.
        void Advance(float time, const black::Vector4& position, bool held, bool interrupt) noexcept;

        /// @param view Current world-space eye. The straight-ahead firing direction stays intact.
        /// @param strength User motion scale.
        void Camera(black::CameraMatrix& view, float strength) const noexcept;

        /// @param pose Root shared by the hands, gun and attached geometry.
        /// @param strength User motion scale.
        /// @param shouldered The rear of the weapon extends behind the shoulder.
        void Carry(black::MuzzleTransform& pose, float strength, bool shouldered = false) const noexcept;

        /// @return Blend weight from rest to full stride.
        float Amount() const noexcept;

    private:
        float last = -1.f; ///< Last sampled mission time.
        float x = 0.f;     ///< Previous lateral position in metres.
        float z = 0.f;     ///< Previous longitudinal position in metres.
        float phase = 0.f; ///< Angle of a full left-right stride.
        float blend = 0.f; ///< Transition progress, before easing.
    };
}
