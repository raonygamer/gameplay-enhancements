#pragma once

#include <gameplay/Export.hpp>

#include <foundry/black/Muzzle.hpp>

#include <array>
#include <cstdint>

namespace gameplay
{
    /// Damped kick of the first-person model, independent of the player's aim.
    class GAMEPLAY_API WeaponMotion
    {
    public:
        /// @param time Level time in seconds.
        /// @param weapon Address identifying this weapon for the duration of the kick.
        /// @param seed Independent lateral and torsional impulses for this shot.
        /// @param strength User scale including the reduction when aiming.
        /// @param speed Playback speed of the firing action on this weapon.
        void Fire(float time, std::uint32_t weapon, std::uint32_t seed, float strength, float speed = 1.f) noexcept;

        /// @param time Level time in seconds.
        /// @param weapon Current weapon. Changing it cancels the previous response.
        /// @param pose Model transform shared by the mesh and attachments, rebuilt each frame.
        void Apply(float time, std::uint32_t weapon, black::MuzzleTransform& pose) noexcept;

        /// @return Whether any motion remains to apply.
        bool Active() const noexcept
        {
            return owner != 0;
        }

    private:
        /// The in-phase and quadrature components of a damped sinusoid.
        struct Spring
        {
            float Position = 0; ///< Angular or linear deflection.
            float Impulse = 0;  ///< Velocity component in units of peak deflection.

            /// @param seconds Elapsed simulation time.
            /// @param frequency Damped angular frequency in radians per second.
            /// @param decay Decay rate in inverse seconds.
            void Advance(float seconds, float frequency, float decay) noexcept;
        };

        /// @param time Simulation time at the next shot or draw.
        /// @param weapon Current weapon identity.
        void Update(float time, std::uint32_t weapon) noexcept;

        std::uint32_t owner = 0; ///< Weapon that fired, zero at rest.
        float last = 0;          ///< Time when the state was sampled.
        float rate = 1.f;        ///< Source seconds per simulation second for the last shot.
        float fired = 0;         ///< Most recent shot time.
        Spring yaw;              ///< Sideways movement of the muzzle.
        Spring roll;             ///< Twist about the barrel.
        Spring travel;           ///< Backward movement with a small rise.
        Spring shake;            ///< Short vibration after the initial kick.
    };
}
