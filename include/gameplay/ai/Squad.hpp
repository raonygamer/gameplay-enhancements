#pragma once

#include <gameplay/ai/CornerPeek.hpp>
#include <gameplay/ai/Reaction.hpp>

#include <memory>
#include <optional>
#include <vector>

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
        bool Interrupted = false;              ///< Hit, reloading or out of rounds.
        bool LowAmmo = false;                  ///< Near the end of a magazine.
        WeaponRole Role = WeaponRole::General; ///< Working range of the current weapon.

        /// @param rounds Shots remaining before a reload.
        /// @param capacity Current magazine capacity, including difficulty modifiers.
        /// @param interval Current seconds per shot for this fire mode.
        /// @return Whether the last quarter of a magazine is within one short move of running dry.
        static constexpr bool NeedsCover(std::uint32_t rounds, std::uint32_t capacity, float interval) noexcept
        {
            if (!rounds || rounds > capacity / 4u)
                return false;
            return interval > 0.f ? static_cast<float>(rounds) * interval <= 1.35f : rounds <= 6u;
        }

        /// @return Whether to seek cover instead of offering sustained fire to a teammate.
        bool IsExposed() const noexcept
        {
            return Interrupted || LowAmmo;
        }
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
        Support, ///< Make space for a nearby assaulter.
        Shelter, ///< Break a firing lane behind solid scenery.
        Displace ///< Leave a position after engaging there for too long.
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
        /// Starts with local storage. Active firefights can acquire more stable pages.
        Squad() = default;

        /// A simulation owns one roster.
        Squad(const Squad&) = delete;
        /// A simulation owns one roster.
        Squad& operator=(const Squad&) = delete;

        /// @param observer Soldier whose sight was tested.
        /// @param target Character seen.
        /// @param point Position at that instant.
        /// @param now Simulation seconds.
        /// @param height Vertical offset of the successful ray's endpoint from the feet.
        void See(Actor observer, Actor target, const black::Vector3& point, float now, float height = 1.f) noexcept;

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

        /// Retains a controller's own unshifted gaze origin for the next decision.
        ///
        /// @param soldier Observer at the start of a sight test.
        /// @param eye Native gaze origin before applying the current lean.
        /// @param now Simulation time.
        /// @return Signed fraction of full reach to apply to this gaze.
        float SetEye(Actor soldier, const black::Vector3& eye, float now) noexcept;

        /// @param soldier Current infantry controller, before requesting a move.
        /// @param view Weapon origin and direction of a right lean, absent without a valid pose.
        /// @param world Collision probes for the active area.
        /// @param now Simulation time.
        /// @param delta Elapsed simulation seconds.
        /// @return Whether a peek started and whether it is safe to allow the native trigger.
        CornerPeek::Decision Peek(const Soldier& soldier, const std::optional<CornerPeek::View>& view, CoverProbe& world, float now, float delta);

        /// Records the controller's status and considers a coordinated step.
        ///
        /// @param soldier State after BLACK's own firing decision.
        /// @param now Simulation seconds.
        /// @param world Collision queries for nearby cover, when available.
        /// @return A request, or none to leave all navigation alone.
        std::optional<Step> Update(const Soldier& soldier, float now, CoverProbe* world = nullptr);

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
        /// @param target Currently selected target index.
        /// @param now Simulation seconds.
        /// @return Signed lean fraction for this occupant and target, or zero when stale.
        float GetLean(Actor soldier, std::int32_t target, float now) const noexcept;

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
            Actor Assisting;                 ///< Soldier moving under this gun's cover.
            float Until = 0.f;               ///< Expiration of the covering assignment.
            float Engaged = -1.f;            ///< First shot from this position at the same opponent.
            Actor Cover;                     ///< Soldier last used as cover.
            Reaction Facing;                 ///< Turn onset and sight reacquisition.
            float Updated = -1.f;            ///< Last controller update.
            float Retain = -1.f;             ///< Eviction priority. Current sightings and moves outlast idle updates.
            float Fired = -1.f;              ///< Most recent native fire with direct sight.
            float Consider = 0.f;            ///< Earliest time to request another probe.
            float Reserved = 0.f;            ///< Until when nearby teammates should cover this move.
            float Exit = 0.f;                ///< Latest time to step back out from cover.
            CornerPeek Posture;              ///< Brief peek from a newly obstructed firing position.

            /// @param id Target index selected by the game.
            /// @return Borrowed history, or null for an unobserved target.
            Contact* Find(std::int32_t id) noexcept;
        };

        /// @return Mutable slots from the pages in use this scene.
        auto Members() noexcept;

        /// @return Read-only slots from the pages in use this scene.
        auto Members() const noexcept;

        /// Release live slots, retaining allocated pages for subsequent use.
        void ClearObservers() noexcept;

        /// @param soldier Identity to look up or add.
        /// @param now Simulation seconds.
        /// @return Local history, or null if growth failed while all slots were in use.
        Member* Get(Actor soldier, float now) noexcept;

        /// Checks teammates along the entire step, including its endpoint.
        ///
        /// @param self Soldier requesting the move.
        /// @param end Requested point.
        /// @return Whether there is room to pass.
        bool IsClear(const Member& self, const black::Vector3& end) const noexcept;

        /// @param self Exposed soldier seeking hard cover.
        /// @param sight Last confirmed position of the threat.
        /// @param world Collision queries on the authority.
        /// @return Short move behind nearby solid cover, if one is available.
        std::optional<Step> Shelter(const Member& self, const Contact& sight, CoverProbe& world) const;

        /// @param self Soldier requesting the move.
        /// @param sight History of the selected opponent.
        /// @param habit Current pattern, if any.
        /// @return A position behind a teammate or a different firing angle.
        std::optional<Step> Plan(const Member& self, const Contact& sight, Habit habit) const noexcept;

        /// Stable storage sized independently of the game's native targeting indices.
        using Page = std::array<Member, 64>;
        Page first;                               ///< No allocation during ordinary encounters.
        std::vector<std::unique_ptr<Page>> pages; ///< Additional slots at the simultaneous observer high-water mark.
        std::size_t used = 0;                     ///< Number of additional pages used this scene.
        float retry = 0.f;                        ///< Earliest new growth attempt after allocation failure.
        std::array<Knowledge, 128> players;       ///< Bounded separately from the number of current observers.
        std::uint64_t observations = 0;           ///< Access order for the current mission.
    };
}
