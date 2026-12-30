#pragma once

#include <gameplay/Export.hpp>

#include <foundry/black/Physics.hpp>

#include <array>
#include <cstdint>

/// Enemy decisions made by the simulation authority on INSANE.
namespace gameplay::ai
{
    /// Identity for one occupant of a targeting slot. Keys can be zero for a player.
    struct Actor
    {
        std::int32_t ID = -1;  ///< BLACK's target index, negative when unused.
        std::uint64_t Key = 0; ///< Script spawn identity.

        /// @param other Identity to compare.
        /// @return Whether both refer to the same occupant.
        bool operator==(const Actor& other) const noexcept = default;
    };

    /// Pattern observed by a single soldier.
    enum class Habit
    {
        None, ///< No current pattern.
        Hold, ///< Stayed within a small firing position.
        Peek, ///< Reappeared twice around the same piece of cover.
        Route ///< Crossed the same ground twice in the same direction.
    };

    /// Visual history for one observer and one target, in simulation seconds and world metres.
    /// A missed update never counts as ducking behind cover.
    class GAMEPLAY_API Contact
    {
    public:
        /// Longest time a fresh observation can justify a move without another visual check.
        static constexpr float Pursuit = 1.8f;

        /// Records an actual sighting. A recycled target index starts a new history.
        ///
        /// @param target Identity at the sight test.
        /// @param point Feet at the sight test.
        /// @param now Simulation time.
        void See(Actor target, const black::Vector3& point, float now) noexcept;

        /// Records a failed line of sight without accepting a hidden position.
        ///
        /// @param now Simulation time.
        void Block(float now) noexcept;

        /// @param now Simulation time.
        /// @return A pattern that still applies near the last observed position.
        Habit GetPattern(float now) const noexcept;

        /// @param now Simulation time.
        /// @return Whether this observer recently saw the target and has no contrary evidence.
        bool IsVisible(float now) const noexcept;

        /// @return Occupant seen by the observer.
        Actor GetTarget() const noexcept
        {
            return actor;
        }

        /// @return When this observer last saw the occupant.
        float GetTime() const noexcept
        {
            return seen;
        }

        /// @return Last confirmed position, never extrapolated.
        const black::Vector3& GetPosition() const noexcept
        {
            return last;
        }

        /// @return Horizontal displacement along the repeated route.
        black::Vector3 GetTravel() const noexcept;

    private:
        /// One uninterrupted, witnessed stretch of travel.
        struct Passage
        {
            black::Vector3 From = {}; ///< First sighting.
            black::Vector3 To = {};   ///< Sighting after crossing at least three metres.
            float Time = -1.f;        ///< When the crossing ended.
        };

        /// Compares a new visible movement with previous passes.
        ///
        /// @param point New sighting.
        /// @param now Simulation time.
        void Follow(const black::Vector3& point, float now) noexcept;

        Actor actor;                     ///< Current occupant.
        black::Vector3 last = {};        ///< Last observation.
        float seen = -1.f;               ///< Time of last observation.
        float blocked = -1.f;            ///< First confirmed obstruction since then.
        black::Vector3 post = {};        ///< Centre of the current stationary period.
        float since = -1.f;              ///< Start of that period.
        black::Vector3 corner = {};      ///< Repeated emergence point.
        float emergence = -1.f;          ///< Last return to that corner.
        bool repeated = false;           ///< At least two confirmed returns in the window.
        black::Vector3 start = {};       ///< Current uninterrupted passage.
        std::array<Passage, 4> passages; ///< Recent crossings in either direction.
        Passage route;                   ///< Most recent repeated crossing.
    };
}
