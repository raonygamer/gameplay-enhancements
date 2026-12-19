#pragma once

#include <gameplay/NWave.hpp>

#include <cstdint>
#include <span>

namespace gameplay
{
    /// A crack as it is played: the N wave the listener hears straight from the bullet's path, then the same shock
    /// reflected by the ground, then its tail, the shock scattered back by all that stands around, made as loud for
    /// the ear as the real one is.
    ///
    /// A crack's peak, hundreds of pascals near the path, is far beyond what a mix reproduces, and its N wave lasts a
    /// fraction of a millisecond: scaled to its peak, it plays as a tick under the gunfire. The ear takes so short a
    /// sound by its energy, its sound exposure ∫p² dt, which for an N wave is Peak² × Duration / 3. A wave is played
    /// at least MinDuration long, at the height that keeps its exposure, and a crack at the gain that plays an
    /// exposure of FullExposure in MinDuration at full scale: a crack sounds as much louder than another as the ear
    /// hears it, the loudest ones capped at full scale.
    ///
    /// Capped there, the waves alone stay about 20 dB under a gunshot of the same peak, as they end in a hundredth of
    /// its time. The tail gives the crack a length the ear takes in: echoes of the direct wave at random times and of
    /// random strength and sign, dying away. Its height and decay are tuned by ear and level, not worked out from the
    /// place.
    struct CrackSound
    {
        /// The shortest a wave is played, in seconds: a shorter one is lengthened, its exposure kept.
        static constexpr float MinDuration = 0.001f;
        /// The sound exposure, in Pa²·s, played at full gain: a 7.62×39 mm round's about 5 m from its path.
        static constexpr float FullExposure = 10.f;
        /// The share of a shock's pressure the ground gives back.
        static constexpr float GroundReflection = 0.7f;
        /// The tail's strongest echo at its start, as a fraction of the direct wave.
        static constexpr float TailLevel = 0.5f;
        /// The seconds in which the tail falls to 1/e of its height.
        static constexpr float TailDecay = 0.03f;
        /// The tail's echoes a second: enough to overlap into one sound.
        static constexpr float TailDensity = 3000.f;
        /// The seconds over which the tail's end fades to silence.
        static constexpr float TailFade = 0.01f;

        NWave Direct;    ///< The wave straight from the path.
        NWave Reflected; ///< The wave off the ground, before GroundReflection; of zero peak for none.
        float Delay;     ///< Seconds from the direct wave's front shock to the reflected one's.

        /// @return The gain to play it at, from 0 to 1: its direct wave's played height over the height of
        ///         FullExposure played in MinDuration.
        float GetGain() const noexcept;

        /// Renders it as 16-bit samples, each wave at least MinDuration long, the direct one at its played height
        /// and the reflection at its own, both relative to the direct one's, and the tail from the end of the direct
        /// wave to the last sample.
        ///
        /// @param samples Where to write: the direct wave's front shock lands NWave::Spread samples in, the
        ///        reflection Delay later.
        /// @param rate The samples a second.
        /// @param amplitude The direct wave's front shock's height as a fraction of full scale, from 0 to 1; where
        ///        the waves would pass full scale, as where the reflection overlaps the direct wave, the whole is
        ///        scaled down to fit.
        /// @param seed What the tail's echoes are drawn from: the same seed gives the same tail.
        void Render(std::span<std::int16_t> samples, float rate, float amplitude, std::uint32_t seed) const;
    };
}
