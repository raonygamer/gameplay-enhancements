#pragma once

#include <gameplay/Export.hpp>

#include <array>
#include <cstdint>

/// Enemy decisions made by the simulation authority on INSANE.
namespace gameplay::ai
{
    /// Pattern observed by a single soldier.
    enum class Habit
    {
        None, ///< No current pattern.
        Hold, ///< Stayed within a small firing position.
        Peek, ///< Reappeared twice around the same piece of cover.
        Route ///< Crossed the same ground twice in the same direction.
    };

    /// What the other squads have learned about one player during this mission.
    /// Contains confidence in each pattern, never a position, direction or current target.
    class GAMEPLAY_API HabitRecord
    {
    public:
        /// A report contributes only a quarter of a direct observation to a new observer.
        static constexpr float Share = .25f;

        /// Records one confirmed episode. Overlapping witnesses extend it without raising confidence again.
        ///
        /// @param habit Personally confirmed pattern, never a prediction based on another report.
        /// @param begin First contributing sighting or obstruction, in simulation seconds.
        /// @param end Time of confirmation, in the same unit.
        void Report(Habit habit, float begin, float end) noexcept;

        /// @param habit Pattern to consider against a new personal observation.
        /// @return Confidence passed to another observer, from zero to one.
        float GetConfidence(Habit habit) const noexcept;

        /// Drop time references when the unit clock restarts. Confidence lasts the whole mission.
        void Handover() noexcept;

    private:
        /// Most recent report interval for one kind of behaviour.
        struct Reported
        {
            float Until = -1.f;     ///< Last confirmation, negative before the first in this unit.
            float Confidence = 0.f; ///< Fraction of a personal observation the squad can supply.
        };

        std::array<Reported, 4> reports; ///< One per Habit, including the unused None entry.
    };
}
