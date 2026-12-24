#pragma once

#include <foundry/black/Muzzle.hpp>

#include <cstdint>

namespace gameplay
{
    /// Synchronize BLACK's looping first-person clips with the rounds the weapon actually fired.
    class FireCycle
    {
    public:
        /// @param instance Current weapon address.
        /// @param rounds Current primary magazine count.
        /// @param interval Upgraded interval between shots, in seconds.
        /// @param rate Playback speed of an upgraded shot.
        /// @param palette Active firing animation.
        /// @param delta Delta passed to the sampler, independent of the character's simulation step.
        void Advance(std::uint32_t instance, std::uint16_t rounds, float interval, float rate, black::AnimationPalette& palette, float& delta) noexcept
        {
            if (!(delta > 0.f && rate > 1.f && interval > 0.f))
                return;
            // A single Glock shot spans 18 source samples plus two end
            // samples. A continuous burst can keep this clip alive across
            // several shots. Start the next stroke on discharge, even if
            // the last tick crossed the end of the previous one.
            const float period = interval * rate * 60.f;
            if (instance == weapon && rounds < remaining && palette.Frames > 0.f && palette.Frames <= period + 3.f)
                palette.Cursor = 0.f;
            // Automatic weapons have long clips with multiple authored
            // impulses. Advance those continuously to preserve the pattern.
            delta *= rate;
            remaining = rounds;
            weapon = instance;
        }

    private:
        std::uint32_t weapon = 0;    ///< Nonzero only while sampling the same fire sequence.
        std::uint16_t remaining = 0; ///< Magazine after the previous animation tick.
    };
}
