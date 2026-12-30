#pragma once

#include <gameplay/ai/Contact.hpp>
#include <gameplay/ai/Reaction.hpp>

#include <optional>

namespace gameplay::ai
{
    /// Combat spacing appropriate to the soldier's current weapon.
    enum class WeaponRole
    {
        General, ///< No preference for the unknown weapon or specialist attack.
        Close,   ///< Shotgun or compact submachine gun.
        Rifle    ///< Rifle or machine gun suitable for support from further back.
    };

    /// @param name Resource key of BLACK's current weapon definition.
    /// @return Spacing preference, with no change to weapon stats.
    GAMEPLAY_API WeaponRole GetRole(std::uint64_t name) noexcept;

    /// One controller's own state after BLACK has decided how to fight this frame.
    struct Soldier
    {
        Actor Self;                            ///< Soldier and spawn being updated.
        std::uint32_t Group = 0;               ///< Team of this soldier.
        std::int32_t Selected = -1;            ///< Target chosen by BLACK.
        black::Vector3 Position = {};          ///< Feet.
        float Yaw = 0.f;                       ///< Facing angle in degrees.
        bool Mobile = false;                   ///< Ordinary infantry in combat, free to request a step.
        bool Moving = false;                   ///< Already following a movement request.
        bool Shield = false;                   ///< Has an intact riot shield.
        bool Firing = false;                   ///< Native trigger held.
        bool Exposed = false;                  ///< Hit, reloading or almost out of rounds.
        WeaponRole Role = WeaponRole::General; ///< Working range of the current weapon.
    };

    /// Why a soldier wants a short move.
    enum class Tactic
    {
        Shield,  ///< Get behind a shield facing the threat.
        Screen,  ///< Use another shooter as cover while vulnerable.
        Clear,   ///< Step out from behind a teammate to resume fire.
        Flank,   ///< Widen the angle while another soldier fires.
        Hold,    ///< Challenge a stationary firing position.
        Peek,    ///< Open a different line on a familiar corner.
        Route,   ///< Cut across a repeated passage.
        Advance, ///< Close the distance under rifle fire.
        Support  ///< Make space for a nearby assaulter.
    };

    /// Proposed move. The caller checks the world and submits it to BLACK's navigation.
    struct Step
    {
        Tactic Reason;                           ///< Role or observation that led to this step.
        black::Vector3 Destination;              ///< Unverified point on this soldier's floor.
        black::Vector3 LastSeen;                 ///< Reference point for checking the new firing lane.
        Actor Partner = {};                      ///< Soldier providing cover, if any.
        std::optional<black::Vector3> Alternate; ///< Other side if scenery blocks the first.
    };

    /// Short visual histories and movement reservations, with mission lessons for human opponents.
    /// All methods run sequentially on the simulation thread.
    class GAMEPLAY_API Squad
    {
    public:
        /// @param observer Soldier whose sight was tested.
        /// @param target Character seen.
        /// @param point Position at that instant.
        /// @param now Simulation seconds.
        void See(Actor observer, Actor target, const black::Vector3& point, float now) noexcept;

        /// @param observer Soldier whose sight was tested.
        /// @param target Character obscured by scenery.
        /// @param now Simulation seconds.
        void Block(Actor observer, Actor target, float now) noexcept;

        /// Discards a dead or released occupant's observations, reservations and appearances.
        /// @param id Former target ID.
        void Retire(std::int32_t id) noexcept;

        /// Resets observations, movement and local clocks without losing mission lessons.
        void Handover() noexcept;

        /// Forgets the previous mission or campaign session.
        void Reset() noexcept;

        /// Limits a sudden turn and tests the trigger against this observer's own sightings.
        ///
        /// @param soldier Controller after native aim adjustment.
        /// @param before Angles before the adjustment.
        /// @param after Native result, shortened in place.
        /// @param desired Requested aim yaw in degrees.
        /// @param now Simulation time.
        /// @param delta Elapsed simulation seconds.
        /// @return Whether to leave BLACK's trigger decision alone.
        bool Turn(const Soldier& soldier, const Reaction::Angles& before, Reaction::Angles& after, float desired, float now, float delta) noexcept;

        /// Records the controller's status and considers a coordinated step.
        ///
        /// @param soldier State after BLACK's own firing decision.
        /// @param now Simulation seconds.
        /// @return A request, or none to leave all navigation alone.
        std::optional<Step> Update(const Soldier& soldier, float now) noexcept;

        /// Reserves one turn to move only when BLACK accepted the request.
        ///
        /// @param soldier Soldier who moved.
        /// @param step Accepted request.
        /// @param now Simulation seconds.
        void Accepted(Actor soldier, const Step& step, float now) noexcept;

        /// Checks whether a firing state's periodic return-to-post request should keep this step instead.
        ///
        /// @param soldier Current controller identity.
        /// @param target Currently selected target index.
        /// @param destination Active navigation point.
        /// @param now Simulation seconds.
        /// @return True only for the same unexpired request and occupant.
        bool IsAdvancing(Actor soldier, std::int32_t target, const black::Vector4& destination, float now) const noexcept;

        /// @param soldier Controller and spawn being animated.
        /// @return Signed lean fraction for the current occupant, or zero when absent.
        float GetLean(Actor soldier) const noexcept;

    private:
        /// Location-free history for a human admission, independent of their current character.
        struct Knowledge
        {
            std::uint64_t Player = 0; ///< Zero identifies the local player.
            std::uint64_t Seen = 0;   ///< Access order independent of unit time. Zero means unused.
            HabitRecord Reports;      ///< Personal patterns shared between squads.
        };

        /// @param player Stable player within this campaign, zero for local.
        /// @return The player's accumulated lessons, without any sight or position information.
        HabitRecord& Learn(std::uint64_t player) noexcept;

        /// Local knowledge for one controller. Losing a sighting slot loses its pattern too.
        struct Member
        {
            Soldier State;                   ///< Latest observed status.
            std::array<Contact, 4> Contacts; ///< Most recent opponents, indexed by identity through lookup.
            Actor Target;                    ///< Occupant of the selected slot at last update.
            std::int32_t Opponent = -1;      ///< Target of the accepted movement.
            black::Vector3 Destination = {}; ///< Point BLACK accepted for this move.
            Actor Cover;                     ///< Soldier last used as cover.
            Reaction Facing;                 ///< Turn onset and sight reacquisition.
            float Updated = -1.f;            ///< Last controller update.
            float Retain = -1.f;             ///< Eviction priority. Current sightings and moves outlast idle updates.
            float Fired = -1.f;              ///< Most recent native fire with direct sight.
            float Consider = 0.f;            ///< Earliest time to request another probe.
            float Reserved = 0.f;            ///< Until when nearby teammates should cover this move.
            float Exit = 0.f;                ///< Latest time to step back out from cover.
            float Lean = 0.f;                ///< Signed lateral reach at the current simulation step.

            /// @param id Target index selected by the game.
            /// @return Borrowed history, or null for an unobserved target.
            Contact* Find(std::int32_t id) noexcept;
        };

        /// @param soldier Identity to look up or add.
        /// @param now Simulation seconds.
        /// @return Local history for that soldier.
        Member& Get(Actor soldier, float now) noexcept;

        /// Checks teammates along the entire step, including its endpoint.
        ///
        /// @param self Soldier requesting the move.
        /// @param end Requested point.
        /// @return Whether there is room to pass.
        bool IsClear(const Member& self, const black::Vector3& end) const noexcept;

        /// @param self Soldier requesting the move.
        /// @param sight History of the selected opponent.
        /// @param habit Current pattern, if any.
        /// @return A position behind a teammate or a different firing angle.
        std::optional<Step> Plan(const Member& self, const Contact& sight, Habit habit) const noexcept;

        /// Local memory budget, independent of the game's pool size and the range of targeting indices.
        std::array<Member, 64> members;
        std::array<Knowledge, 128> players; ///< Bounded separately from the number of current observers.
        std::uint64_t observations = 0;     ///< Access order for the current mission.
    };
}
