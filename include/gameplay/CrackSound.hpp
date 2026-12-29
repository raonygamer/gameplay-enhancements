#pragma once

#include <gameplay/Export.hpp>

#include <gameplay/NWave.hpp>

#include <cstdint>
#include <span>

namespace gameplay
{
    /// A bullet's direct shock, its ground reflection and a scattered tail.
    ///
    /// An N wave of height P and duration T has exposure P²T/3. The channel gain tracks
    /// that exposure. The renderer varies echo density with pulse duration so a short
    /// shock retains its energy without changing the time between its two edges.
    struct GAMEPLAY_API CrackSound
    {
        /// Time in seconds used to calibrate the playback level of short shocks.
        static constexpr float ReferenceDuration = 0.001f;
        /// The sound exposure, in Pa²·s, played at full gain: a 7.62×39 mm round's about 5 m from its path.
        static constexpr float FullExposure = 10.f;
        /// The share of a shock's pressure the ground gives back.
        static constexpr float GroundReflection = 0.7f;
        /// Scattered level relative to the direct wave, before the attack envelope.
        static constexpr float TailLevel = 0.5f;
        /// The seconds in which the tail falls to 1/e of its height.
        static constexpr float TailDecay = 0.018f;
        /// Echoes per second for a pulse of ReferenceDuration.
        static constexpr float TailDensity = 3000.f;
        /// The seconds over which the tail's end fades to silence.
        static constexpr float TailFade = 0.01f;

        NWave Direct;    ///< The wave straight from the path.
        NWave Reflected; ///< The wave off the ground, before GroundReflection; of zero peak for none.
        float Delay;     ///< Seconds from the direct wave's front shock to the reflected one's.

        /// Maps the crack volume to linear gain before the channel and peak limits.
        ///
        /// @param percent Crack Volume on the Supersonic page, from 0 to 200.
        /// @return Twice unity at 100%, independent of the muzzle report level.
        static constexpr float VolumeGain(float percent) noexcept
        {
            return 2.f * percent / 100.f;
        }

        /// @return Channel gain for the direct wave, capped at unity.
        float GetGain() const noexcept;

        /// Renders the crack at its calculated durations. A soft limiter keeps peaks
        /// within the 16-bit range when the direct wave and echoes overlap.
        ///
        /// @param samples Where to write: the direct wave's front shock lands NWave::Spread samples in, the
        ///        reflection Delay later.
        /// @param rate The samples a second.
        /// @param amplitude Level relative to the reference pulse, including gain above channel unity.
        /// @param seed What the tail's echoes are drawn from: the same seed gives the same tail.
        void Render(std::span<std::int16_t> samples, float rate, float amplitude, std::uint32_t seed) const;
    };
}
