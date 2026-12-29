#pragma once

#include <gameplay/Export.hpp>

#include <cstdint>
#include <span>

namespace gameplay
{
    /// The near silence a recording holds before its sound can be heard.
    ///
    /// Some of the game's recordings carry a delay of their own: its bullet hits on bodies stay near silence for 114
    /// to 178 ms, where its hits on stone or wood start within a few. Whoever plays such a recording at the time its
    /// sound should be heard plays it that much late.
    struct GAMEPLAY_API LeadIn
    {
        /// The share of a recording's peak its sound is heard from: 20 dB below it.
        static constexpr float AudibleShare = 0.1f;

        /// Measures a recording's lead-in.
        ///
        /// @param samples The recording, one channel of 16-bit PCM.
        /// @param rate Its samples a second.
        /// @return The seconds before its first sample of AudibleShare of its peak, or zero for a recording of no
        ///         samples, of silence, or of no rate.
        static float Measure(std::span<const std::int16_t> samples, std::uint32_t rate) noexcept;
    };
}
