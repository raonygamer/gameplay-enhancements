#pragma once

#include <gameplay/Export.hpp>

#include <cstddef>
#include <span>

namespace gameplay
{
    /// The pressure a supersonic bullet's shock wave makes where it passes a listener: an N wave, which jumps to its
    /// peak overpressure, falls straight to as far under the air's pressure, and jumps back.
    ///
    /// Its peak and duration are Whitham's far-field theory of a slender body's shock (G. B. Whitham, 1952), in the
    /// form used to model gunshot recordings (R. C. Maher, 2006). The peak falls as the listener's distance from the
    /// path to the power 3/4 and the duration grows as its fourth root.
    ///
    /// @note A far-field theory: it overstates the peak a few calibres from the path, where the shock has not yet
    ///       formed its N.
    struct GAMEPLAY_API NWave
    {
        float Peak;     ///< The peak overpressure, in pascals.
        float Duration; ///< Seconds from the front shock to the rear one.

        /// The samples a shock's band-limited transition spreads over on either side of it.
        static constexpr std::size_t Spread = 16;

        /// Finds the N wave a listener beside a bullet's path hears.
        ///
        /// @param mach The bullet's speed over the speed of sound.
        /// @param miss The listener's distance from the path, in metres.
        /// @param diameter The bullet's diameter, in metres.
        /// @param length The bullet's length, in metres.
        /// @param pressure The air's pressure, in pascals.
        /// @param soundSpeed The speed of sound, in m/s.
        /// @return The wave, or one of zero peak and duration for a bullet no faster than sound or an argument that
        ///         is not positive.
        static NWave Find(float mach, float miss, float diameter, float length, float pressure, float soundSpeed) noexcept;

        /// Adds the wave to samples, band-limited to under their Nyquist frequency.
        ///
        /// @param samples Where to add it.
        /// @param rate The samples a second.
        /// @param start The sample the front shock falls on, with its fraction: the shocks' transitions reach from
        ///        Spread samples before it to Spread past the rear shock, Duration later.
        /// @param height The front shock's height, in the samples' units.
        /// @note What falls outside the span is left out. A wave of zero peak or duration adds nothing.
        void Add(std::span<float> samples, float rate, double start, float height) const noexcept;
    };
}
