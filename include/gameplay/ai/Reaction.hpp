#pragma once

#include <gameplay/Export.hpp>

#include <array>
#include <cstdint>

namespace gameplay::ai
{
    /// Limits a controller's own requests while it turns towards a new threat.
    class GAMEPLAY_API Reaction
    {
    public:
        /// Body, torso and aim yaw followed by pitch, in BLACK's degrees.
        using Angles = std::array<float, 4>;

        /// Restricts the step BLACK already chose. A large turn needs a fresh sighting and
        /// a short interval of steady aim before the soldier can shoot.
        ///
        /// @param before Angles immediately before the native controller update.
        /// @param after Native result. May be shortened along the same arc.
        /// @param desired Requested aim yaw in degrees.
        /// @param target Selected targeting slot, negative when absent.
        /// @param seen Most recent unobstructed sight of that occupant, negative when out of sight.
        /// @param now Current simulation time in seconds.
        /// @param delta Elapsed time for the native step in seconds.
        /// @return Whether to leave BLACK's trigger decision alone.
        bool Turn(const Angles& before, Angles& after, float desired, std::int32_t target, float seen, float now, float delta) noexcept;

    private:
        float updated = -1.f;       ///< Last ordinary infantry turn, excluding scripted moves.
        float started = -1.f;       ///< Start of this turn. Negative when no reacquisition is pending.
        float steady = -1.f;        ///< Start of continuous sight with the muzzle aligned.
        std::int32_t tracking = -1; ///< Target whose movement we are following.
    };
}
