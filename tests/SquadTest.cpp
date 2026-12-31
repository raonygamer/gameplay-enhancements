#include <foundry/black/ResourceKey.hpp>
#include <gameplay/ai/Squad.hpp>
#include <runner/tests/Suite.hpp>

#include <cmath>
#include <limits>

namespace
{
    using gameplay::ai::Actor;
    using gameplay::ai::Contact;
    using gameplay::ai::Habit;
    using gameplay::ai::HabitRecord;
    using gameplay::ai::Reaction;
    using gameplay::ai::Soldier;
    using gameplay::ai::Squad;
    using gameplay::ai::Tactic;
    using gameplay::ai::WeaponRole;
    using runner::tests::Suite;

    /// Player with no script key.
    constexpr Actor Player = { 0, 0 };
    /// Another member of the player's team.
    constexpr Actor Partner = { 101, 400 };
    /// Common sighting in front of the soldiers.
    constexpr black::Vector3 Corner = { 0.f, 0.f, 16.f };

    /// @param id Target index, independent of the size of the brain pool.
    /// @param x Horizontal placement.
    /// @param z Forward placement.
    /// @return An infantryman available for movement.
    Soldier Rifleman(std::int32_t id, float x, float z)
    {
        return { { id, 1000u + static_cast<unsigned>(id) }, 1, Player.ID, { x, 0.f, z }, 0.f, true };
    }

    /// A continuous gaze is not a series of peeks. Neither are missed scans or duplicate blocks.
    void Evidence()
    {
        Contact watch;
        RUNNER_CHECK(!watch.IsVisible(0.f));
        for (int i = 0; i <= 120; ++i)
            watch.See(Player, Corner, i / 30.f);
        RUNNER_CHECK(watch.GetPattern(4.f) == Habit::Hold);
        RUNNER_CHECK(!watch.IsVisible(5.5f));
        RUNNER_CHECK(watch.GetPattern(5.5f) == Habit::None);
        watch.See(Player, Corner, 6.f);
        watch.See(Player, Corner, 8.f);
        RUNNER_CHECK(watch.GetPattern(8.f) == Habit::None);
        watch.Block(8.2f);
        watch.Block(8.4f);
        RUNNER_CHECK(!watch.IsVisible(8.4f));
        RUNNER_CHECK(watch.GetPosition() == Corner);
        watch.See(Player, Corner, 8.7f);
        RUNNER_CHECK(watch.GetPattern(8.7f) == Habit::None);
        watch.Block(9.f);
        watch.See(Player, Corner, 9.5f);
        RUNNER_CHECK(watch.GetPattern(9.5f) == Habit::Peek);
        watch.Block(9.7f);
        RUNNER_CHECK(watch.GetPattern(10.f) == Habit::Peek && !watch.IsVisible(10.f));
        RUNNER_CHECK(watch.GetPattern(12.f) == Habit::None);
        watch.See(Player, Corner, 22.f);
        RUNNER_CHECK(watch.GetPattern(22.f) == Habit::None);
        watch.See(Player, Corner, 1.f);
        RUNNER_CHECK(watch.GetPattern(1.f) == Habit::None);
    }

    /// A new position or new occupant cannot complete another one's peek.
    void Corners()
    {
        Contact watch;
        watch.See(Partner, Corner, 1.f);
        watch.Block(1.2f);
        watch.See(Partner, Corner, 1.6f);
        watch.Block(2.f);
        watch.See(Partner, { 0.f, 3.f, 16.f }, 2.5f);
        RUNNER_CHECK(watch.GetPattern(2.5f) == Habit::None);
        watch.See(Partner, Corner, 3.f);
        watch.Block(3.2f);
        const Actor recycled = { Partner.ID, 555 };
        watch.See(recycled, Corner, 3.7f);
        RUNNER_CHECK(watch.GetTarget() == recycled);
        RUNNER_CHECK(watch.GetPattern(3.7f) == Habit::None);
        watch.Block(4.f);
        watch.See(recycled, Corner, 4.04f);
        RUNNER_CHECK(watch.GetPattern(4.04f) == Habit::None);
        watch.See(recycled, { std::numeric_limits<float>::quiet_NaN(), 0.f, 2.f }, 4.1f);
        RUNNER_CHECK(watch.GetTime() == 4.04f && watch.GetPosition() == Corner);
    }

    /// Direction and continuous sight matter. A teleport or unseen leg supplies no crossing.
    void Routes()
    {
        constexpr black::Vector3 End = { 3.5f, 0.f, 16.f };
        Contact watch;
        watch.See(Player, Corner, 0.f);
        watch.See(Player, End, .5f);
        watch.See(Player, Corner, 1.f);
        RUNNER_CHECK(watch.GetPattern(1.f) == Habit::None);
        watch.See(Player, End, 1.5f);
        RUNNER_CHECK(watch.GetPattern(1.5f) == Habit::Route);
        RUNNER_CHECK(watch.GetTravel()[0] > 3.f);
        watch.Block(1.7f);
        RUNNER_CHECK(watch.GetPattern(1.7f) == Habit::None);
        watch.See(Player, Corner, 15.f);
        RUNNER_CHECK(watch.GetPattern(15.f) == Habit::None);

        Contact hidden;
        hidden.See(Player, Corner, 0.f);
        hidden.Block(.2f);
        hidden.See(Player, End, .5f);
        hidden.See(Player, Corner, 1.f);
        hidden.See(Player, End, 1.5f);
        RUNNER_CHECK(hidden.GetPattern(1.5f) == Habit::None);
        Contact jump;
        jump.See(Player, Corner, 0.f);
        jump.See(Player, End, .02f);
        jump.See(Player, Corner, 1.f);
        jump.See(Player, End, 1.5f);
        RUNNER_CHECK(jump.GetPattern(1.5f) == Habit::None);
    }

    /// Overlapping observations count once. Only a fresh, personal cue can use the report.
    void Reports()
    {
        HabitRecord history;
        history.Report(Habit::None, 0.f, 1.f);
        history.Report(Habit::Route, 2.f, 1.f);
        RUNNER_CHECK(history.GetConfidence(Habit::None) == 0.f);
        RUNNER_CHECK(history.GetConfidence(Habit::Route) == 0.f);
        for (int i = 0; i < 32; ++i)
            history.Report(Habit::Route, i * .05f, 1.f + i * .05f);
        RUNNER_CHECK(history.GetConfidence(Habit::Route) == .25f);
        RUNNER_CHECK(history.GetConfidence(Habit::Peek) == 0.f);

        Contact crossing;
        crossing.See(Player, Corner, 90.f, &history);
        crossing.Block(90.5f);
        crossing.See(Player, { 4.f, 0.f, 16.f }, 91.f, &history);
        RUNNER_CHECK(crossing.GetPattern(91.f) == Habit::None);
        crossing.See(Player, { 4.f, 0.f, 18.f }, 91.6f, &history);
        crossing.See(Player, { 4.f, 0.f, 20.f }, 92.2f, &history);
        RUNNER_CHECK(crossing.GetPattern(92.2f) == Habit::Route);
        RUNNER_CHECK(crossing.GetTravel()[0] == 0.f && crossing.GetTravel()[2] == 4.f);
        RUNNER_CHECK(history.GetConfidence(Habit::Route) == .25f);
        history.Handover();
        history.Report(Habit::Route, 0.f, 1.f);
        RUNNER_CHECK(history.GetConfidence(Habit::Route) == .5f);
        for (int i = 2; i <= 20; i += 2)
            history.Report(Habit::Route, i, i + 1.f);
        RUNNER_CHECK(history.GetConfidence(Habit::Route) == 1.f);

        history.Report(Habit::Peek, .5f, 1.f);
        Contact corner;
        corner.See(Player, Corner, 100.f, &history);
        corner.Block(100.3f);
        corner.See(Player, Corner, 101.f, &history);
        RUNNER_CHECK(corner.GetPattern(101.f) == Habit::None);
        corner.See(Player, Corner, 101.8f, &history);
        RUNNER_CHECK(corner.GetPattern(101.8f) == Habit::Peek);
        RUNNER_CHECK(history.GetConfidence(Habit::Peek) == .25f);
        corner.Block(102.f);
        RUNNER_CHECK(corner.GetPattern(102.f) == Habit::None);
        corner.See(Player, Corner, 102.8f, &history);
        RUNNER_CHECK(corner.GetPattern(102.8f) == Habit::Peek);
        RUNNER_CHECK(history.GetConfidence(Habit::Peek) == .5f);
    }

    /// Different bodies, crews and unit clocks can share only the same human's habits.
    void Mission()
    {
        for (const auto player : { 0u, 731u })
        {
            Squad squad;
            const Actor first = { 101, 999, player };
            for (int i = 0; i <= 4; ++i)
                for (int soldier = 1; soldier <= 30; ++soldier)
                    squad.See(Rifleman(soldier, 0.f, 0.f).Self, first, Corner, 90.f + i);
            squad.Retire(first.ID);
            squad.Handover();
            auto fresh = Rifleman(2095, 0.f, 0.f);
            fresh.Selected = 201;
            const Actor next = { fresh.Selected, 777, player };
            RUNNER_CHECK(!squad.Update(fresh, .1f));
            const black::Vector3 different = { 16.f, 0.f, 0.f };
            for (float stamp : { 1.f, 2.f, 3.f, 3.5f })
                squad.See(fresh.Self, next, different, stamp);
            // Thirty witnesses still contribute just one quarter of a lesson.
            RUNNER_CHECK(!squad.Update(fresh, 3.5f));
            squad.See(fresh.Self, next, different, 3.8f);
            const auto step = squad.Update(fresh, 3.8f);
            RUNNER_CHECK(step && step->Reason == Tactic::Hold && step->LastSeen == different);
            squad.Block(fresh.Self, next, 3.85f);
            RUNNER_CHECK(!squad.Update(fresh, 4.75f));

            // A new player in the identical body, then an unbound body, then a new mission.
            for (const auto& stranger : { Actor{ next.ID, next.Key, 12345u }, Actor{ next.ID, next.Key }, next })
            {
                if (stranger == next)
                    squad.Reset();
                else
                    squad.Handover();
                for (float stamp : { 1.f, 2.f, 3.f, 3.8f })
                    squad.See(fresh.Self, stranger, different, stamp);
                RUNNER_CHECK(!squad.Update(fresh, 3.8f));
            }
        }
    }

    /// A supported angle change needs independent evidence of the same target.
    void Support()
    {
        Squad squad;
        auto anchor = Rifleman(45, -3.f, 1.f);
        auto mover = Rifleman(600, 0.f, 0.f);
        anchor.Firing = true;
        squad.See(anchor.Self, Player, Corner, 1.f);
        RUNNER_CHECK(!squad.Update(anchor, 1.f));
        RUNNER_CHECK(!squad.Update(mover, 1.f));
        squad.See(mover.Self, Partner, Corner, 1.f);
        RUNNER_CHECK(!squad.Update(mover, 1.f));
        squad.See(mover.Self, Player, Corner, 1.f);
        mover.Selected = Partner.ID;
        RUNNER_CHECK(!squad.Update(mover, 1.f));
        mover.Selected = Player.ID;
        RUNNER_CHECK(!squad.Update(anchor, 1.3f));
        const auto step = squad.Update(mover, 1.3f);
        RUNNER_CHECK(step && step->Reason == Tactic::Flank && step->Partner == anchor.Self);
        RUNNER_CHECK(step->Destination[0] > 2.f && step->Destination[2] > 0.f);
        RUNNER_CHECK(step->Alternate && (*step->Alternate)[0] > 0.f);
        RUNNER_CHECK(!squad.Update(mover, 1.5f));

        // A failed path test releases the chance to somebody else.
        RUNNER_CHECK(!squad.Update(anchor, 1.5f));
        auto third = Rifleman(800, -6.f, 0.f);
        squad.See(third.Self, Player, Corner, 1.5f);
        const auto other = squad.Update(third, 1.5f);
        RUNNER_CHECK(other && other->Destination[0] < third.Position[0]);
        squad.Accepted(third.Self, *other, 1.5f);
        const black::Vector4 end = { other->Destination[0], other->Destination[1], other->Destination[2], 0.f };
        RUNNER_CHECK(squad.IsAdvancing(third.Self, Player.ID, end, 1.6f));
        RUNNER_CHECK(!squad.IsAdvancing(third.Self, Partner.ID, end, 1.6f));
        RUNNER_CHECK(!squad.IsAdvancing({ third.Self.ID, 777 }, Player.ID, end, 1.6f));
        RUNNER_CHECK(!squad.IsAdvancing(third.Self, Player.ID, {}, 1.6f));
        RUNNER_CHECK(!squad.IsAdvancing(third.Self, Player.ID, end, 5.f));
        RUNNER_CHECK(!squad.Update(anchor, 2.f));
        RUNNER_CHECK(!squad.Update(third, 2.f));
        RUNNER_CHECK(!squad.Update(mover, 2.f));
        squad.Retire(third.Self.ID);
        RUNNER_CHECK(!squad.IsAdvancing(third.Self, Player.ID, end, 2.f));
        squad.See(anchor.Self, Player, Corner, 2.5f);
        squad.See(mover.Self, Player, Corner, 2.5f);
        RUNNER_CHECK(!squad.Update(anchor, 2.5f));
        RUNNER_CHECK(squad.Update(mover, 2.5f));
        squad.Block(anchor.Self, Player, 2.51f);
        squad.See(third.Self, Player, Corner, 2.52f);
        RUNNER_CHECK(!squad.Update(third, 2.52f));
    }

    /// Moving fire supports a flank but neither a moving ally nor a spent gun offers cover.
    void MovingFire()
    {
        Squad squad;
        auto gun = Rifleman(94, -2.f, 1.f);
        auto other = Rifleman(95, 0.f, 0.f);
        gun.Moving = gun.Firing = true;
        squad.See(gun.Self, Player, Corner, 1.f);
        squad.See(other.Self, Player, Corner, 1.f);
        RUNNER_CHECK(!squad.Update(gun, 1.f));
        other.Interrupted = true;
        RUNNER_CHECK(!squad.Update(other, 1.f));
        other.Interrupted = false;
        gun.Firing = false;
        RUNNER_CHECK(!squad.Update(gun, 1.3f));
        RUNNER_CHECK(!squad.Update(other, 1.3f));
        gun.Firing = gun.LowAmmo = true;
        RUNNER_CHECK(!squad.Update(gun, 1.6f));
        RUNNER_CHECK(!squad.Update(other, 1.6f));
        gun.LowAmmo = false;
        RUNNER_CHECK(!squad.Update(gun, 1.9f));
        const auto move = squad.Update(other, 1.9f);
        RUNNER_CHECK(move && move->Reason == Tactic::Flank && move->Partner == gun.Self);
    }

    /// Real-time turn and reacquisition limits are independent of update rate and direction.
    void Reactions()
    {
        for (const auto rate : { 30, 60, 120 })
            for (const auto direction : { 1.f, -1.f })
            {
                Reaction control;
                Reaction::Angles angles = {};
                const float step = 1.f / rate;
                const float desired = 179.f * direction;
                float ready = -1.f;
                for (int tick = 0; tick < rate; ++tick)
                {
                    const auto previous = angles;
                    angles = { desired, desired, desired, 0.f };
                    const auto now = tick * step;
                    const bool allow = control.Turn(previous, angles, desired, 12, now, now, step);
                    RUNNER_CHECK(std::abs(angles[2] - previous[2]) <= 300.f * step + .001f);
                    RUNNER_CHECK(std::abs(angles[1] - previous[1]) <= 245.f * step + .001f);
                    RUNNER_CHECK(std::abs(angles[0] - previous[0]) <= 205.f * step + .001f);
                    if (!tick)
                        RUNNER_CHECK(std::abs(angles[2]) < 1.1f);
                    if (allow && ready < 0.f)
                        ready = now;
                }
                RUNNER_CHECK(ready > .73f && ready < .9f);
                RUNNER_CHECK(angles[0] == desired && angles[2] == desired);
            }

        // A small tracking adjustment across north keeps the game's trigger.
        Reaction tracking;
        Reaction::Angles earlier = { 179.f, 179.f, 179.f, 0.f };
        Reaction::Angles next = { -179.f, -179.f, -179.f, 0.f };
        RUNNER_CHECK(tracking.Turn(earlier, next, -178.f, 10, 1.f, 1.f, 1.f / 60.f));
        RUNNER_CHECK(next[2] == -179.f);

        // Hearing alone can turn a gun. Even if aligned it cannot authorize a shot.
        Squad squad;
        auto watcher = Rifleman(80, 0.f, 0.f);
        squad.See(watcher.Self, Player, Corner, .9f);
        Reaction::Angles before = {};
        for (int i = 0; i < 35; ++i)
        {
            next = { 175.f, 175.f, 175.f, 0.f };
            const auto now = 1.f + i / 30.f;
            RUNNER_CHECK(!squad.Turn(watcher, before, next, 175.f, now, 1.f / 30.f));
            before = next;
        }
        squad.See(watcher.Self, Player, Corner, 2.2f);
        RUNNER_CHECK(!squad.Turn(watcher, before, next, 175.f, 2.2f, .03f));
        watcher.Selected = Partner.ID;
        squad.See(watcher.Self, Partner, Corner, 2.3f);
        RUNNER_CHECK(!squad.Turn(watcher, before, next, 175.f, 2.3f, .03f));
        squad.Block(watcher.Self, Partner, 2.31f);
        RUNNER_CHECK(!squad.Turn(watcher, before, next, 175.f, 2.4f, .03f));
        squad.See(watcher.Self, Partner, Corner, 2.5f);
        RUNNER_CHECK(!squad.Turn(watcher, before, next, 175.f, 2.5f, .03f));
        RUNNER_CHECK(squad.Turn(watcher, before, next, 175.f, 2.6f, .03f));
    }

    /// A rifle can cover a short advance or make room for the close weapon in front.
    void Spacing()
    {
        using gameplay::ai::GetRole;
        RUNNER_CHECK(GetRole(*black::ResourceKey::Encode("BG1_SHG")) == WeaponRole::Close);
        RUNNER_CHECK(GetRole(*black::ResourceKey::Encode("BG1_SMG")) == WeaponRole::Close);
        RUNNER_CHECK(GetRole(*black::ResourceKey::Encode("BG1_M16")) == WeaponRole::Rifle);
        RUNNER_CHECK(GetRole(*black::ResourceKey::Encode("BG1_AK1")) == WeaponRole::Rifle);
        RUNNER_CHECK(GetRole(0) == WeaponRole::General);
        auto rifle = Rifleman(60, -3.f, 0.f);
        rifle.Role = WeaponRole::Rifle;
        auto close = Rifleman(61, 0.f, 0.f);
        close.Role = WeaponRole::Close;

        Squad squad;
        squad.See(rifle.Self, Player, Corner, 1.f);
        squad.See(close.Self, Player, Corner, 1.f);
        RUNNER_CHECK(!squad.Update(rifle, 1.f));
        RUNNER_CHECK(!squad.Update(close, 1.f));
        rifle.Firing = true;
        RUNNER_CHECK(!squad.Update(rifle, 1.3f));
        const auto advance = squad.Update(close, 1.3f);
        RUNNER_CHECK(advance && advance->Reason == Tactic::Advance && advance->Partner == rifle.Self);
        RUNNER_CHECK(advance->Destination[2] > 2.f && advance->Destination[0] > 1.f);
        squad.Accepted(close.Self, *advance, 1.3f);
        close.Firing = true;
        RUNNER_CHECK(!squad.Update(close, 1.6f));
        RUNNER_CHECK(!squad.Update(rifle, 1.6f));

        squad.Reset();
        rifle.Firing = false;
        squad.See(rifle.Self, Player, Corner, 2.f);
        squad.See(close.Self, Player, Corner, 2.f);
        RUNNER_CHECK(!squad.Update(close, 2.f));
        const auto support = squad.Update(rifle, 2.f);
        RUNNER_CHECK(support && support->Reason == Tactic::Support && support->Partner == close.Self);
        RUNNER_CHECK(support->Destination[2] < -1.f && support->Destination[0] < rifle.Position[0]);
        close.Position[2] = 5.f;
        RUNNER_CHECK(!squad.Update(close, 2.8f));
        RUNNER_CHECK(!squad.Update(rifle, 2.8f));
    }

    /// Prefer an intact shield over a closer ordinary shooter and step back out when ready.
    void Shields()
    {
        Squad squad;
        auto mover = Rifleman(50, 0.f, 0.f);
        auto ordinary = Rifleman(52, -1.f, 1.6f);
        auto riot = Rifleman(54, 2.f, 1.8f);
        mover.Interrupted = true;
        ordinary.Firing = true;
        riot.Shield = true;
        for (const auto& member : { mover, ordinary, riot })
            squad.See(member.Self, Player, Corner, 1.f);
        RUNNER_CHECK(!squad.Update(riot, 1.f));
        RUNNER_CHECK(!squad.Update(ordinary, 1.f));
        const auto cover = squad.Update(mover, 1.f);
        RUNNER_CHECK(cover && cover->Reason == Tactic::Shield && cover->Partner == riot.Self);
        RUNNER_CHECK(cover->Destination[2] < riot.Position[2] - 1.f);
        RUNNER_CHECK(cover->Destination[0] > riot.Position[0]);
        squad.Accepted(mover.Self, *cover, 1.f);
        mover.Position = cover->Destination;
        mover.Interrupted = false;
        RUNNER_CHECK(!squad.Update(mover, 1.5f));
        // The firing state requests the original post every frame. Get out before that request resumes.
        const black::Vector4 nest = { mover.Position[0], mover.Position[1], mover.Position[2], 0.f };
        squad.See(riot.Self, Player, Corner, 2.8f);
        squad.See(mover.Self, Player, Corner, 2.8f);
        RUNNER_CHECK(!squad.Update(riot, 2.8f));
        RUNNER_CHECK(squad.IsAdvancing(mover.Self, Player.ID, nest, 2.8f));
        const auto leave = squad.Update(mover, 2.8f);
        RUNNER_CHECK(leave && leave->Reason == Tactic::Clear);
        RUNNER_CHECK(std::abs(leave->Destination[0] - mover.Position[0]) > 1.f);

        squad.Reset();
        mover.Position = {};
        mover.Interrupted = true;
        riot.Yaw = 180.f;
        for (const auto& member : { mover, ordinary, riot })
            squad.See(member.Self, Player, Corner, 5.f);
        RUNNER_CHECK(!squad.Update(riot, 5.f));
        RUNNER_CHECK(!squad.Update(ordinary, 5.f));
        const auto screen = squad.Update(mover, 5.f);
        RUNNER_CHECK(screen && screen->Reason == Tactic::Screen && screen->Partner == ordinary.Self);
        RUNNER_CHECK(screen->Destination[2] < ordinary.Position[2]);
    }

    /// Keep a gun on the target when the other shooter steps behind a shield during a burst.
    void ShieldFire()
    {
        Squad squad;
        auto shooter = Rifleman(50, 0.f, 0.f);
        auto riot = Rifleman(54, 1.5f, 1.2f);
        shooter.Firing = true;
        riot.Shield = true;
        squad.See(shooter.Self, Player, Corner, 1.f);
        squad.See(riot.Self, Player, Corner, 1.f);
        RUNNER_CHECK(!squad.Update(riot, 1.f));
        RUNNER_CHECK(!squad.Update(shooter, 1.f));
        riot.Firing = true;
        RUNNER_CHECK(!squad.Update(riot, 1.3f));
        const auto move = squad.Update(shooter, 1.3f);
        RUNNER_CHECK(move && move->Reason == Tactic::Shield && move->Partner == riot.Self);
        RUNNER_CHECK(move->Destination[2] < riot.Position[2] - 1.f);
    }

    /// No marching through a friend, borrowing another team's shield or peeling a scripted arrival away.
    void Restrictions()
    {
        Squad squad;
        auto mover = Rifleman(2, 0.f, 0.f);
        auto riot = Rifleman(3, 0.f, -1.f);
        riot.Shield = true;
        mover.Interrupted = true;
        squad.See(mover.Self, Player, Corner, 1.f);
        squad.See(riot.Self, Player, Corner, 1.f);
        RUNNER_CHECK(!squad.Update(riot, 1.f));
        RUNNER_CHECK(!squad.Update(mover, 1.f));
        riot.Position = { 2.f, 0.f, 1.8f };
        riot.Group = 2;
        RUNNER_CHECK(!squad.Update(riot, 1.3f));
        RUNNER_CHECK(!squad.Update(mover, 1.3f));
        riot.Group = 1;
        riot.Moving = true;
        RUNNER_CHECK(!squad.Update(riot, 1.6f));
        RUNNER_CHECK(!squad.Update(mover, 1.6f));
        riot.Moving = false;
        RUNNER_CHECK(!squad.Update(riot, 1.9f));
        mover.Mobile = false;
        RUNNER_CHECK(!squad.Update(mover, 1.9f));
        mover.Mobile = true;
        mover.Moving = true;
        RUNNER_CHECK(!squad.Update(mover, 1.9f));
        mover.Moving = false;
        squad.Block(mover.Self, Player, 1.9f);
        RUNNER_CHECK(!squad.Update(mover, 1.9f));
    }

    /// A learned route determines the direction of a solo response. Different observers keep different memories.
    void Adapt()
    {
        Squad squad;
        const auto first = Rifleman(64, 0.f, 0.f);
        const auto second = Rifleman(65, 4.f, 0.f);
        for (int i = 0; i < 4; ++i)
            squad.See(first.Self, Player, { (i % 2) * 3.5f, 0.f, 16.f }, i * .5f);
        squad.See(second.Self, Player, Corner, 1.5f);
        RUNNER_CHECK(!squad.Update(second, 1.5f));
        const auto step = squad.Update(first, 1.5f);
        RUNNER_CHECK(step && step->Reason == Tactic::Route && step->Destination[0] > 2.f);
        squad.Accepted(first.Self, *step, 1.5f);
        squad.Reset();
        RUNNER_CHECK(!squad.Update(first, 1.5f));

        squad.See(first.Self, Player, Corner, 2.f);
        for (int i = 0; i < 2; ++i)
        {
            squad.Block(first.Self, Player, 2.5f + i);
            squad.See(first.Self, Player, Corner, 3.f + i);
        }
        squad.Block(first.Self, Player, 4.25f);
        const auto peek = squad.Update(first, 4.5f);
        RUNNER_CHECK(peek && peek->Reason == Tactic::Peek && peek->LastSeen == Corner);
        RUNNER_CHECK(!squad.Update(first, 7.f));
    }

    /// Reused slots, even a respawn with exactly the same key, start from no evidence.
    void Lifetime()
    {
        for (unsigned scenario = 0; scenario < 5; ++scenario)
        {
            Squad squad;
            auto watcher = Rifleman(4096, 0.f, 0.f);
            watcher.Selected = Partner.ID;
            for (int i = 0; i <= 4; ++i)
                squad.See(watcher.Self, Partner, Corner, static_cast<float>(i));
            if (scenario == 0)
            {
                const auto step = squad.Update(watcher, 4.f);
                RUNNER_CHECK(step && step->Reason == Tactic::Hold);
                continue;
            }
            if (scenario == 1)
                ++watcher.Self.Key;
            if (scenario == 2)
                squad.Retire(watcher.Self.ID);
            if (scenario == 3)
                squad.Retire(Partner.ID);
            const Actor next = { Partner.ID, scenario == 4 ? Partner.Key + 1 : Partner.Key };
            squad.See(watcher.Self, next, Corner, 4.5f);
            RUNNER_CHECK(!squad.Update(watcher, 4.5f));
        }
        // The next occupant might first be seen by somebody else, or only behind a wall.
        Squad squad;
        auto stale = Rifleman(128, 0.f, 0.f);
        stale.Selected = Partner.ID;
        auto witness = Rifleman(6000, 2.f, 1.f);
        for (int i = 0; i <= 4; ++i)
        {
            squad.See(stale.Self, Partner, Corner, static_cast<float>(i));
            squad.See(witness.Self, Partner, Corner, static_cast<float>(i));
        }
        const auto active = squad.Update(stale, 4.f);
        RUNNER_CHECK(active);
        squad.Accepted(stale.Self, *active, 4.f);
        const black::Vector4 end = { active->Destination[0], active->Destination[1], active->Destination[2], 0.f };
        RUNNER_CHECK(squad.IsAdvancing(stale.Self, Partner.ID, end, 4.25f));
        squad.Block(witness.Self, { Partner.ID, 777 }, 4.3f);
        RUNNER_CHECK(!squad.IsAdvancing(stale.Self, Partner.ID, end, 4.35f));
        squad.Accepted(stale.Self, *active, 4.4f);
        squad.See(stale.Self, Partner, Corner, 4.5f);
        squad.See(Rifleman(6001, 0.f, 0.f).Self, { Partner.ID, 779 }, Corner, 4.6f);
        RUNNER_CHECK(!squad.IsAdvancing(stale.Self, Partner.ID, end, 4.7f));
    }

    /// Idle controllers and simultaneous sightings cannot starve an active fight.
    void Capacity()
    {
        Squad squad;
        auto stale = Rifleman(128, 0.f, 0.f);
        for (int i = 0; i <= 4; ++i)
            squad.See(stale.Self, Player, Corner, static_cast<float>(i));
        for (int i = 1000; i < 1200; ++i)
            RUNNER_CHECK(!squad.Update(Rifleman(i, 40.f, 0.f), 4.1f));
        RUNNER_CHECK(squad.Update(stale, 4.25f));
        for (int i = 1000; i < 1200; ++i)
            squad.See(Rifleman(i, 1.f, 0.f).Self, Player, Corner, 4.3f);
        squad.See(stale.Self, Player, Corner, 5.f);
        RUNNER_CHECK(squad.Update(stale, 5.f));

        // A single selected target remains learnable among more than four visible opponents.
        squad.Reset();
        for (int i = 0; i <= 3; ++i)
        {
            const float now = static_cast<float>(i);
            squad.See(stale.Self, Player, Corner, now);
            const auto step = squad.Update(stale, now);
            if (i < 3)
                RUNNER_CHECK(!step);
            else
                RUNNER_CHECK(step && step->Reason == Tactic::Hold);
            for (int n = 1; n <= 12; ++n)
                squad.See(stale.Self, { n, 0 }, Corner, now + n * .02f);
        }

        // Fresh sightings elsewhere must not evict a committed approach to cover in mid-step.
        squad.Reset();
        auto shield = Rifleman(54, 1.5f, 1.2f);
        shield.Shield = true;
        squad.See(stale.Self, Player, Corner, 0.f);
        squad.See(shield.Self, Player, Corner, 0.f);
        RUNNER_CHECK(!squad.Update(shield, 0.f));
        const auto cover = squad.Update(stale, 0.f);
        RUNNER_CHECK(cover && cover->Reason == Tactic::Shield);
        squad.Accepted(stale.Self, *cover, 0.f);
        const black::Vector4 end = { cover->Destination[0], cover->Destination[1], cover->Destination[2], 0.f };
        for (int i = 1000; i < 1200; ++i)
            squad.See(Rifleman(i, 40.f, 0.f).Self, Player, Corner, 1.f);
        RUNNER_CHECK(squad.IsAdvancing(stale.Self, Player.ID, end, 1.1f));
        RUNNER_CHECK(!squad.IsAdvancing(stale.Self, Player.ID, end, 3.f));
    }

    /// A large firefight retains every live observation. The same pages can serve another area.
    void Crowd()
    {
        Squad squad;
        for (int area = 0; area < 2; ++area)
        {
            squad.Handover();
            for (int tick = 0; tick <= 3; ++tick)
                for (int index = 0; index < 145; ++index)
                {
                    const float now = static_cast<float>(tick);
                    const float x = index * 20.f;
                    auto soldier = Rifleman(5000 + index, x, 0.f);
                    soldier.Selected = index;
                    const Actor opponent = { index, 7000u + static_cast<unsigned>(index) };
                    squad.See(soldier.Self, opponent, { x, 0.f, 14.f }, now);
                    const auto result = squad.Update(soldier, now);
                    if (tick < 3)
                        RUNNER_CHECK(!result);
                    else
                        RUNNER_CHECK(result && result->Reason == Tactic::Hold);
                }
            // Reuse a slot beyond the first two pages, with a new spawn and no history.
            auto replacement = Rifleman(5140, 2800.f, 0.f);
            replacement.Selected = 140;
            ++replacement.Self.Key;
            squad.See(replacement.Self, { 140, 7140 }, { 2800.f, 0.f, 14.f }, 3.7f);
            RUNNER_CHECK(!squad.Update(replacement, 3.7f));
        }
    }

    /// Two independent bounds can run in parallel, but each needs its own covering gun.
    void Pairs()
    {
        Squad squad;
        auto first = Rifleman(10, -3.f, 0.f);
        auto second = Rifleman(11, 3.f, 0.f);
        first.Firing = second.Firing = true;
        const auto left = Rifleman(12, -6.f, 0.f);
        const auto right = Rifleman(13, 6.f, 0.f);
        for (auto& soldier : { first, second, left, right })
            squad.See(soldier.Self, Player, Corner, 1.f);
        RUNNER_CHECK(!squad.Update(first, 1.f));
        auto bound = squad.Update(left, 1.f);
        RUNNER_CHECK(bound && bound->Partner == first.Self);
        squad.Accepted(left.Self, *bound, 1.f);
        RUNNER_CHECK(!squad.Update(second, 1.f));
        bound = squad.Update(right, 1.f);
        RUNNER_CHECK(bound && bound->Partner == second.Self);
        squad.Accepted(right.Self, *bound, 1.f);
        RUNNER_CHECK(!squad.Update(first, 1.3f));
        RUNNER_CHECK(!squad.Update(second, 1.3f));
    }

    /// Don't cross a reserved path even if both endpoints lie outside the other lane.
    void Crossing()
    {
        Squad squad;
        auto anchor = Rifleman(10, -3.f, 0.f);
        anchor.Firing = true;
        const auto mover = Rifleman(11, 0.f, 0.f);
        const auto across = Rifleman(12, 1.1f, -1.5f);
        for (const auto& soldier : { anchor, mover, across })
            squad.See(soldier.Self, Player, Corner, 1.f);
        RUNNER_CHECK(!squad.Update(across, 1.f));
        squad.Accepted(across.Self, { Tactic::Displace, { 1.1f, 0.f, 1.5f }, Corner, {}, {} }, 1.f);
        RUNNER_CHECK(!squad.Update(anchor, 1.f));
        RUNNER_CHECK(!squad.Update(mover, 1.f));
        squad.Retire(across.Self.ID);
        RUNNER_CHECK(!squad.Update(anchor, 1.3f));
        RUNNER_CHECK(squad.Update(mover, 1.3f));
    }

    /// Break a sustained solo exchange. After being recalled, try a different firing position.
    void Reposition()
    {
        Squad squad;
        auto gun = Rifleman(5, 0.f, 0.f);
        gun.Firing = true;
        for (int i = 0; i < 3; ++i)
        {
            const float now = 1.f + .5f * i;
            squad.See(gun.Self, Player, Corner, now);
            RUNNER_CHECK(!squad.Update(gun, now));
        }
        squad.See(gun.Self, Player, Corner, 2.5f);
        const auto step = squad.Update(gun, 2.5f);
        RUNNER_CHECK(step && step->Reason == Tactic::Displace);
        squad.Accepted(gun.Self, *step, 2.5f);
        for (int i = 0; i < 6; ++i)
        {
            const float now = 3.f + .5f * i;
            squad.See(gun.Self, Player, Corner, now);
            RUNNER_CHECK(!squad.Update(gun, now));
        }
        squad.See(gun.Self, Player, Corner, 6.f);
        const auto next = squad.Update(gun, 6.f);
        RUNNER_CHECK(next && next->Destination[0] * step->Destination[0] < 0.f);
        squad.Block(gun.Self, Player, 6.1f);
        RUNNER_CHECK(!squad.Update(gun, 7.f));
    }

    const Suite Sized(BRUNNER_TEST_NAME, "crowd", Crowd);            ///< Simultaneous observers over several reusable pages.
    const Suite Sight(BRUNNER_TEST_NAME, "sight", Evidence);         ///< Confirmed visual evidence only.
    const Suite Repeat(BRUNNER_TEST_NAME, "corner", Corners);        ///< Position and identity at a peek.
    const Suite Lane(BRUNNER_TEST_NAME, "crossing", Crossing);       ///< Active and retired reservations.
    const Suite Independent(BRUNNER_TEST_NAME, "bounds", Pairs);     ///< Simultaneous independent pairs.
    const Suite Solo(BRUNNER_TEST_NAME, "exchange", Reposition);     ///< Solo pressure and return to post.
    const Suite Direction(BRUNNER_TEST_NAME, "route", Routes);       ///< Directed crossings.
    const Suite Lessons(BRUNNER_TEST_NAME, "reports", Reports);      ///< Deduplicated share of a pattern.
    const Suite History(BRUNNER_TEST_NAME, "mission", Mission);      ///< Per-player lessons across unit changes.
    const Suite Flank(BRUNNER_TEST_NAME, "support", Support);        ///< Cooperative firing and movement.
    const Suite Strafe(BRUNNER_TEST_NAME, "moving", MovingFire);     ///< Active fire during movement.
    const Suite Facing(BRUNNER_TEST_NAME, "reaction", Reactions);    ///< Smooth turning and visual confirmation.
    const Suite Ranges(BRUNNER_TEST_NAME, "spacing", Spacing);       ///< Weapon roles and supporting fire.
    const Suite Cover(BRUNNER_TEST_NAME, "cover", Shields);          ///< Prefer a facing shield and resume combat.
    const Suite Fire(BRUNNER_TEST_NAME, "shield", ShieldFire);       ///< Shield bearer covers a firing soldier.
    const Suite Geometry(BRUNNER_TEST_NAME, "limits", Restrictions); ///< Safety constraints.
    const Suite Habits(BRUNNER_TEST_NAME, "responses", Adapt);       ///< Learned patterns influence real decisions.
    const Suite Identity(BRUNNER_TEST_NAME, "lifetime", Lifetime);   ///< Pool pressure, deaths and reused slots.
    const Suite Priority(BRUNNER_TEST_NAME, "capacity", Capacity);   ///< Retain active observations and reservations.
}
