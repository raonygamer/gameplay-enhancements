#pragma once

#include <gameplay/Export.hpp>

namespace gameplay
{
    /// The air a sound travels through, by what sets how much of each frequency it absorbs.
    ///
    /// The defaults are the air SoundTravel's speed of sound assumes, at 20 °C, with a moderate humidity and the
    /// standard atmosphere's pressure.
    struct GAMEPLAY_API Air
    {
        float Temperature = 20.f;      ///< In degrees Celsius.
        float RelativeHumidity = 50.f; ///< In percent.
        float Pressure = 101.325f;     ///< In kilopascals.

        /// How much the air absorbs of a pure tone over each metre it travels, as ISO 9613-1 works it out from the
        /// relaxation of the air's oxygen and nitrogen and its classical absorption.
        ///
        /// The absorption grows about as the square of the frequency: at 20 °C and 50 % humidity, 4.7 dB a
        /// kilometre at 1 kHz, 44 dB at 5 kHz and 105 dB at 8 kHz.
        ///
        /// @param frequency The tone's frequency in hertz.
        /// @return The absorption in decibels a metre.
        double GetAbsorption(double frequency) const noexcept;
    };
}
