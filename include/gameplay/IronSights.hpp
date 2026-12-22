#pragma once

#include <foundry/black/Muzzle.hpp>

#include <cstdint>

namespace gameplay
{
    /// Aligns a first-person weapon's iron sights and retains its firing animation.
    class IronSights
    {
    public:
        /// @param time Time of an accepted shot in simulation seconds.
        /// @param weapon Instance that fired.
        /// @param seed Per-shot variation shared with the flash.
        /// @param strength Extra motion requested by the player, one at 100%.
        void Fire(float time, std::uint32_t weapon, std::uint32_t seed, float strength) noexcept;

        /// @param time Current simulation time.
        /// @param weapon Equipped instance, zero when unequipped.
        /// @param model Resource key of the equipped weapon.
        /// @param aiming Whether BLACK is still aiming, including the initial zoom.
        /// @param zoom Fraction of the way from hip to full magnification.
        /// @param muzzle Local animated attachment before the player's pose is applied.
        /// @param pose Model transform including hip motion, shared with the flash and mesh.
        /// @note At 0x1E6757 the local muzzle follows the weapon root. Aligning that
        /// frame preserves independent slide, hammer and cylinder animations.
        void Apply(float time, std::uint32_t weapon, std::uint64_t model, bool aiming, float zoom, const black::MuzzleTransform& muzzle, black::MuzzleTransform& pose) noexcept;

        /// Discard the reference pose on unequip, loss of the rig or return to the hip.
        void Reset() noexcept
        {
            owner = 0;
        }

    private:
        std::uint32_t owner = 0;               ///< Instance that supplied the resting transform.
        std::uint64_t key = 0;                 ///< Also identifies changes that reuse an instance.
        black::MuzzleTransform reference = {}; ///< Attachment at the last aligned frame.
        float elevation = 0.f;                 ///< Vertical barrel component before the kick.
        black::Vector4 origin = {};            ///< Resting grip or muzzle before the kick, in metres.
        float bank = 0.f;                      ///< Vertical component of the resting right axis.
        float last = 0.f;                      ///< Last aim sample on the level clock.
        float fired = -1.f;                    ///< Time of the latest kick.
        float lateral = 0.f;                   ///< Signed horizontal impulse.
        float twist = 0.f;                     ///< Signed twist about the bore.
        float motion = 0.f;                    ///< Extra motion requested for this shot.
        float turn = 0.f;                      ///< Left turn while drawing the hammer, in radians.
        float lift = 1.f;                      ///< Scale of the native pitch impulse.
    };
}
