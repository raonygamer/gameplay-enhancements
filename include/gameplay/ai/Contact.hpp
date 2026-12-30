#pragma once

#include <gameplay/ai/HabitRecord.hpp>

#include <foundry/black/Physics.hpp>

#include <array>
#include <cstdint>
#include <optional>

namespace gameplay::ai
{
    /// Identity for one occupant of a targeting slot. Keys can be zero for a player.
    struct Actor
    {
        std::int32_t ID = -1;  ///< BLACK's target index, negative when unused.
        std::uint64_t Key = 0; ///< Script spawn identity.

        std::optional<std::uint64_t> Player = {}; ///< Mission player, zero for local, absent for unassigned characters.

        /// @param other Identity to compare.
        /// @return Whether both refer to the same occupant.
        bool operator==(const Actor& other) const noexcept = default;
    };

    /// Visual history for one observer and one target, in simulation seconds and world metres.
    /// A missed update never counts as ducking behind cover.
    class GAMEPLAY_API Contact
    {
    public:
        /// Allow for BLACK's round-robin sight checks, 16 frames apart in Veblensk.
        static constexpr float Sight = 1.1f;

        /// Longest time a fresh observation can justify a move without another visual check.
        static constexpr float Pursuit = 1.8f;

        /// Records an actual sighting. A recycled target index starts a new history.
        ///
        /// @param target Identity at the sight test.
        /// @param point Feet at the sight test.
        /// @param now Simulation time.
        /// @param reports Shared lessons for this player, absent for allied AI and unbound characters.
        /// @param height Height above the feet that BLACK's successful sight ray reached.
        /// @param moving Whether the observer moved or leaned to get this view.
        void See(Actor target, const black::Vector3& point, float now, HabitRecord* reports = nullptr, float height = 1.f, bool moving = false) noexcept;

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

        /// @return Time of the first confirmed obstruction, negative when there was none.
        float GetBlocked() const noexcept
        {
            return blocked;
        }

        /// @return The endpoint of this observer's last successful line of sight.
        black::Vector3 GetAim() const noexcept
        {
            return { last[0], last[1] + heightSeen, last[2] };
        }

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
        /// @param reports Mission lessons for this player, if available.
        void Follow(const black::Vector3& point, float now, HabitRecord* reports) noexcept;

        Actor actor;                     ///< Current occupant.
        black::Vector3 last = {};        ///< Last observation.
        float seen = -1.f;               ///< Time of last observation.
        float heightSeen = 1.f;          ///< Height of the successful ray's endpoint.
        float blocked = -1.f;            ///< First confirmed obstruction since then.
        black::Vector3 post = {};        ///< Centre of the current stationary period.
        float since = -1.f;              ///< Start of that period.
        black::Vector3 corner = {};      ///< Repeated emergence point.
        float emergence = -1.f;          ///< Last return to that corner.
        float peek = -1.f;               ///< Earliest confirmation of the most recent observed return.
        float watch = 3.f;               ///< Required uninterrupted observation of this post.
        bool held = false;               ///< Personally verified a stationary position.
        bool returned = false;           ///< Personally witnessed repeated peeks.
        bool crossed = false;            ///< Personally witnessed a repeated route.
        bool shifted = false;            ///< The last view came from a moving or leaning observer.
        float began = -1.f;              ///< Beginning of the current uninterrupted passage.
        black::Vector3 start = {};       ///< Current uninterrupted passage.
        std::array<Passage, 4> passages; ///< Recent crossings in either direction.
        Passage route;                   ///< Most recent repeated crossing.
    };
}
