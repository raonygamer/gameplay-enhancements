#pragma once

#include <gameplay/Export.hpp>

#include <foundry/black/Muzzle.hpp>

#include <cstdint>

namespace gameplay
{
    /// Aligns a first-person weapon's iron sights and retains its firing animation.
    class GAMEPLAY_API IronSights
    {
    public:
        static constexpr float ShotgunZoom = 1.2f; ///< Full aim travel for both pump actions.

        /// @param model First-person resource key.
        /// @param original Magnification in the title's shared optics.
        /// @param action Current animation request, or zero for the full aiming distance.
        /// @return Target magnification for an unscoped local weapon.
        static float Zoom(std::uint64_t model, float original, std::uint32_t action = 0) noexcept;

        /// @param time Time of an accepted shot in simulation seconds.
        /// @param weapon Instance that fired.
        /// @param seed Per-shot variation shared with the flash.
        /// @param strength Extra motion requested by the player, one at 100%.
        /// @param speed Playback speed of the firing action on this weapon.
        void Fire(float time, std::uint32_t weapon, std::uint32_t seed, float strength, float speed = 1.f) noexcept;

        /// @param time Current simulation time.
        /// @param weapon Equipped instance, zero when unequipped.
        /// @param model Resource key of the equipped weapon.
        /// @param aiming Whether BLACK is still aiming, including the initial zoom.
        /// @param zoom Fraction of the way from hip to full magnification.
        /// @param muzzle Local animated attachment before the player's pose is applied.
        /// @param pose Model transform including hip motion, shared with the flash and mesh.
        /// @param suppressed Whether the current weapon has a suppressor fitted.
        /// @param feet Local character position in metres, independent of the camera and weapon animations.
        /// @param strength Weapon Motion setting, one at 100%.
        /// @param action Weapon animation that owns the current frame.
        /// @note At 0x1E6757 the local muzzle follows the weapon root. Aligning that
        /// frame preserves independent slide, hammer and cylinder animations.
        void Apply(float time, std::uint32_t weapon, std::uint64_t model, bool aiming, float zoom, const black::MuzzleTransform& muzzle, black::MuzzleTransform& pose, bool suppressed = false, const black::Vector4& feet = {}, float strength = 1.f, std::uint32_t action = 0) noexcept;

        /// Places a newly ejected case at the port of the last displayed weapon.
        /// @param time Simulation time of the ejection event.
        /// @param weapon Equipped instance.
        /// @param model First-person resource key.
        /// @param port Copy of the animated ejection attachment in model space.
        /// @return Whether the attachment was transformed into the aligned view.
        bool Eject(float time, std::uint32_t weapon, std::uint64_t model, black::MuzzleTransform& port) const noexcept;

        /// @return Whether a valid sight picture is replacing the HUD dot.
        bool IsAiming() const noexcept
        {
            return owner != 0 && aimed;
        }

        /// Discard the reference pose on unequip or loss of the rig.
        void Reset() noexcept
        {
            owner = 0;
        }

    private:
        /// A critically damped response sampled from the time of the last shot.
        struct Impulse
        {
            float Start = 0.f; ///< Displacement at the shot.
            float Drive = 0.f; ///< Coefficient of normalized time in the response.

            /// @param u Elapsed time in units of the time to peak.
            /// @param decay Exponential decay over that interval.
            /// @return Deflection before applying weapon-specific limits.
            float Sample(float u, float decay) const noexcept
            {
                return (Start + Drive * u) * decay;
            }

            /// @param u Time since the previous kick in units of the time to peak.
            /// @param decay Remaining fraction of the previous drive, zero to restart.
            /// @param force Signed change in drive at the new shot.
            void Add(float u, float decay, float force) noexcept
            {
                Start = Sample(u, decay);
                Drive = Drive * decay + force;
            }
        };

        /// @param feet Current player position.
        /// @param delta Seconds since the previous pose, zero for repeated draws of this tick.
        void Walk(const black::Vector4& feet, float delta) noexcept;

        /// @param target Desired attachment in eye space, including recoil.
        /// @param strength Weapon Motion multiplier.
        void Sway(black::MuzzleTransform& target, float strength) const noexcept;

        float footX = 0.f;                       ///< Last horizontal position, in metres.
        float footZ = 0.f;                       ///< Last forward position, in metres.
        float stride = 0.f;                      ///< Phase of one left-right stride in radians.
        float pace = 0.f;                        ///< Smoothed fraction of a full walking pace.
        bool aimed = false;                      ///< Aim input, independent of the zoom easing back to the hip.
        bool hasSuppressor = false;              ///< Attachment used to calibrate this reference pose.
        std::uint32_t owner = 0;                 ///< Instance that supplied the resting transform.
        std::uint64_t key = 0;                   ///< Also identifies changes that reuse an instance.
        black::MuzzleTransform reference = {};   ///< Attachment at the last aligned frame.
        black::MuzzleTransform alignedPose = {}; ///< Model transform at the last successful alignment.
        bool aligned = false;                    ///< False during the unaligned part of a pump stroke.
        float elevation = 0.f;                   ///< Vertical barrel component before the kick.
        black::Vector4 origin = {};              ///< Resting grip or muzzle before the kick, in metres.
        float bank = 0.f;                        ///< Vertical component of the resting right axis.
        float last = 0.f;                        ///< Last aim sample on the level clock.
        float rate = 1.f;                        ///< Source seconds per simulation second for the last shot.
        float fired = -1.f;                      ///< Time of the latest kick.
        Impulse lateral;                         ///< Signed horizontal impulse.
        Impulse twist;                           ///< Signed twist about the bore.
        Impulse climb;                           ///< Additional vertical response through a burst.
        float motion = 0.f;                      ///< Extra motion requested for this shot.
        float turn = 0.f;                        ///< Left turn while drawing the hammer, in radians.
        float lift = 1.f;                        ///< Scale of the native pitch impulse.
    };
}
