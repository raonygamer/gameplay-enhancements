#pragma once

#include <foundry/black/FirstPersonFile.hpp>
#include <foundry/black/Muzzle.hpp>

#include <algorithm>
#include <cstdint>

namespace gameplay
{
    /// Synchronize BLACK's looping first-person clips with the rounds the weapon actually fired.
    class FireCycle
    {
    public:
        /// @param instance Current weapon address.
        /// @param key Name of the equipped weapon.
        /// @param rounds Current primary magazine count.
        /// @param interval Upgraded interval between shots, in seconds.
        /// @param rate Playback speed of an upgraded shot.
        /// @param palette Active firing animation.
        /// @param delta Delta passed to the sampler, independent of the character's simulation step.
        void Advance(std::uint32_t instance, std::uint64_t key, std::uint16_t rounds, float interval, float rate, black::AnimationPalette& palette, float& delta) noexcept
        {
            if (!(delta > 0.f && interval > 0.f))
                return;
            if (!(rate > 1.f))
            {
                *this = {};
                return;
            }

            const auto ticks = black::FirstPersonFile::ShotStride(key);
            const auto stride = static_cast<float>(ticks);
            const bool same = instance == weapon && rounds <= remaining;
            if (ticks && palette.Frames == 20.f * stride + 2.f)
            {
                // GOLD changes the simulation interval. Advance one authored
                // stroke per real round, including when the title rounded the
                // wait up to the next simulation step. Keep the two tail
                // samples outside the sequence on wrap.
                if (!same)
                    stroke = 0;
                else if (rounds < remaining)
                    stroke = (stroke + remaining - rounds) % 20u;
                const auto start = static_cast<float>(stroke) * stride;
                if (!same || rounds < remaining || palette.Cursor < start || palette.Cursor > start + stride)
                    palette.Cursor = start;
                const float phase = palette.Cursor - start;
                // A single low-FPS tick can span the whole kick. Keep its
                // first visible sample at the peak and finish on recovery.
                const float peak = stride - 4.f;
                const float stop = phase == 0.f ? peak : stride;
                delta = std::min(stride * delta / interval, stop - phase) / 60.f;
            }
            else
            {
                // Pistols can keep the previous action alive across two
                // trigger pulls. Restart only when ammunition was consumed.
                const float period = interval * rate * 60.f;
                if (same && rounds < remaining && palette.Frames > 0.f && palette.Frames <= period + 3.f)
                    palette.Cursor = 0.f;
                delta *= rate;
            }
            remaining = rounds;
            weapon = instance;
        }

    private:
        unsigned stroke = 0;         ///< Recoil stroke within an automatic clip.
        std::uint32_t weapon = 0;    ///< Nonzero only while sampling the same fire sequence.
        std::uint16_t remaining = 0; ///< Magazine after the previous animation tick.
    };
}
