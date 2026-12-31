#include <gameplay/ai/Squad.hpp>
#include <runner/tests/Suite.hpp>

#include <cmath>

namespace
{
    using black::Vector3;
    using gameplay::ai::Actor;
    using gameplay::ai::Contact;
    using gameplay::ai::CornerPeek;
    using gameplay::ai::Soldier;
    using gameplay::ai::Squad;
    using runner::tests::Suite;

    /// A wall in front of the observer, with an optional low ledge or side obstruction.
    struct Wall final : gameplay::ai::CoverProbe
    {
        float Depth = 1.f;        ///< Distance ahead, along positive Z.
        float Edge = .32f;        ///< Horizontal reach toward the open side.
        float Side = 1.f;         ///< Open toward the right when positive.
        bool Low = false;         ///< Wall ends below eye level.
        bool Floor = false;       ///< Report a horizontal hit instead of a wall.
        bool Ledge = false;       ///< Extra low obstruction across the weapon's lane.
        bool Lateral = false;     ///< Obstruction near full reach.
        unsigned Tests = 0;       ///< Number of traces requested.
        black::WorldHit Hit = {}; ///< Single result borrowed by the caller.

        /// @param from Segment origin.
        /// @param to Segment endpoint.
        /// @return First obstruction, null when clear.
        const black::WorldHit* Trace(const Vector3& from, const Vector3& to) override
        {
            ++Tests;
            Hit = {};
            if (Lateral && std::abs(to[0] - from[0]) > .48f && to[2] == from[2])
                return &Hit;
            if (from[2] >= Depth || to[2] < Depth)
                return nullptr;
            const float fraction = (Depth - from[2]) / (to[2] - from[2]);
            for (unsigned i = 0; i < 3; ++i)
                Hit.Point[i] = from[i] + fraction * (to[i] - from[i]);
            if (Low && Hit.Point[1] > 1.15f)
                return nullptr;
            if (-Hit.Point[0] * Side > Edge && (!Ledge || Hit.Point[1] > 1.15f))
                return nullptr;
            Hit.Normal = Floor ? black::Vector4{ 0.f, 1.f, 0.f, 0.f } : black::Vector4{ 0.f, 0.f, -1.f, 0.f };
            return &Hit;
        }
    };

    constexpr Actor Player = { 0, 0, 0 };                                         ///< Local opponent.
    constexpr Vector3 Feet = { 0.f, 0.f, 12.f };                                  ///< Last visible position beyond the corner.
    constexpr Vector3 Eye = { 0.f, 1.3f, 0.f };                                   ///< Native gaze before applying lean.
    constexpr CornerPeek::View Rifle = { { 0.f, 1.f, .3f }, { -1.f, 0.f, 0.f } }; ///< Weapon held below the eye.
    constexpr float Delta = 1.f / 30.f;                                           ///< Duration of a test step.

    /// Require confirmed sight, nearby vertical cover, room to move both origins and two open lanes.
    void Clearance()
    {
        for (int test = 0; test < 9; ++test)
        {
            CornerPeek peek;
            Contact contact;
            Wall wall;
            auto view = Rifle;
            if (test != 0)
                contact.See(Player, Feet, 1.f, nullptr, 1.3f);
            if (test != 1)
                contact.Block(1.1f);
            if (test != 2)
                peek.SetEye(Eye, 1.2f);
            if (test == 3)
                wall.Depth = 3.f;
            if (test == 4)
                wall.Floor = true;
            if (test == 5)
                wall.Edge = .5f;
            if (test == 6)
                wall.Ledge = true;
            if (test == 7)
                wall.Lateral = true;
            if (test == 8)
                view.Right[0] = 1.f;
            const auto check = peek.Update(view, contact, wall, 1.25f, Delta, false);
            RUNNER_CHECK(!check.Started && peek.GetAmount() == 0.f);
            if (test < 3 || test == 8)
                RUNNER_CHECK(wall.Tests == 0);
        }
        Wall wall;
        const auto eye = CornerPeek::Shift(wall, Eye, Rifle.Right, 1.f);
        RUNNER_CHECK(eye && (*eye)[0] == -gameplay::LeanPose::Reach && (*eye)[1] < Eye[1]);
        wall.Lateral = true;
        RUNNER_CHECK(!CornerPeek::Shift(wall, Eye, Rifle.Right, 1.f));
    }

    /// Near edges leave the shoulder behind cover even when full extension would hit the side wall.
    void Reach()
    {
        for (float side : { 1.f, -1.f })
            for (float extension : { .5f, .75f, 1.f })
            {
                Wall wall;
                wall.Side = side;
                wall.Edge = extension * .32f;
                wall.Lateral = extension < 1.f;
                CornerPeek peek;
                Contact contact;
                contact.See(Player, Feet, 1.f, nullptr, 1.3f);
                contact.Block(1.1f);
                peek.SetEye(Eye, 1.2f);
                for (int i = 0; i < 9; ++i)
                    peek.Update(Rifle, contact, wall, 1.2f + i * Delta, Delta, false);
                RUNNER_CHECK(peek.GetAmount() == side * extension);
                contact.See(Player, Feet, 1.55f, nullptr, 1.3f);
                RUNNER_CHECK(peek.Update(Rifle, contact, wall, 1.55f, Delta, true).CanFire);
                wall.Edge += .1f;
                RUNNER_CHECK(!peek.Update(Rifle, contact, wall, 1.58f, Delta, true).CanFire);
            }
    }

    /// A faster action gives the soldier fewer seconds to reach cover with the same rounds.
    void ReloadWindow()
    {
        RUNNER_CHECK(Soldier::NeedsCover(16, 80, .075f));
        RUNNER_CHECK(!Soldier::NeedsCover(16, 80, .1f));
        RUNNER_CHECK(!Soldier::NeedsCover(21, 80, .05f));
        RUNNER_CHECK(!Soldier::NeedsCover(1, 1, .5f));
        RUNNER_CHECK(Soldier::NeedsCover(1, 5, .8f));
        RUNNER_CHECK(!Soldier::NeedsCover(0, 80, .075f));

        Squad squad;
        Wall wall;
        wall.Edge = -.4f;
        Soldier soldier = { { 51, 800 }, 2, Player.ID, {}, 0.f, true };
        squad.See(soldier.Self, Player, Feet, 1.f, 1.3f);
        RUNNER_CHECK(!squad.Update(soldier, 1.f, &wall));
        squad.Accepted(soldier.Self, { gameplay::ai::Tactic::Displace, soldier.Position, Feet, {}, {} }, 1.f);
        soldier.LowAmmo = true;
        squad.See(soldier.Self, Player, Feet, 2.6f, 1.3f);
        RUNNER_CHECK(!squad.Update(soldier, 2.6f, &wall) && wall.Tests == 0);
        const auto step = squad.Update(soldier, 2.9f, &wall);
        RUNNER_CHECK(step && step->Reason == gameplay::ai::Tactic::Shelter);
    }

    /// A retreat requires real cover between both waist and shoulders and the threat.
    void Retreat()
    {
        for (int scenario = 0; scenario < 7; ++scenario)
        {
            Squad squad;
            Wall wall;
            wall.Edge = scenario == 5 ? -.85f : -.4f;
            if (scenario == 6)
            {
                wall.Depth = -.5f;
                wall.Edge = -.7f;
            }
            wall.Low = scenario == 1;
            wall.Floor = scenario == 2;
            Soldier soldier = { { 51, 800 }, 2, Player.ID, {}, 0.f, true };
            soldier.LowAmmo = scenario != 3;
            squad.See(soldier.Self, Player, Feet, 1.f, 1.3f);
            if (scenario == 4)
                squad.Block(soldier.Self, Player, 1.1f);
            const auto step = squad.Update(soldier, 1.2f, &wall);
            if (scenario == 6)
            {
                RUNNER_CHECK(step && step->Reason == gameplay::ai::Tactic::Shelter && step->Destination[0] > 1.f && step->Destination[2] < wall.Depth);
            }
            else if (!scenario || scenario == 5)
            {
                const float expected = scenario == 5 ? 1.9f : 1.f;
                RUNNER_CHECK(step && step->Reason == gameplay::ai::Tactic::Shelter && step->Destination[0] == expected);
            }
            else
                RUNNER_CHECK(!step);
        }
    }

    /// A visible player can still be screened from the gun by a low wall. Require a real firing attempt.
    void Muzzle()
    {
        CornerPeek peek;
        Contact contact;
        Wall wall;
        wall.Low = true;
        contact.See(Player, Feet, 1.f, nullptr, 1.3f);
        peek.SetEye(Eye, 1.f);
        RUNNER_CHECK(!peek.Update(Rifle, contact, wall, 1.f, Delta, false).Started && !wall.Tests);
        RUNNER_CHECK(!wall.Trace(Eye, contact.GetAim()));
        RUNNER_CHECK(wall.Trace(Rifle.Muzzle, contact.GetAim()));
        const auto decision = peek.Update(Rifle, contact, wall, 1.1f, Delta, true);
        RUNNER_CHECK(decision.Started == 1.f && !decision.CanFire);
        contact.See({ Player.ID, 71 }, Feet, 1.2f);
        RUNNER_CHECK(!peek.Update(Rifle, contact, wall, 1.2f, Delta, true).CanFire);
        RUNNER_CHECK(!peek.GetAmount());
    }

    /// A peek reacquires through native sight before firing. A new obstruction cuts the shot off.
    void Acquire()
    {
        for (float side : { 1.f, -1.f })
        {
            Squad squad;
            Wall wall;
            wall.Side = side;
            Soldier soldier = { { 51, 800 }, 2, Player.ID, {}, 0.f, true };
            squad.See(soldier.Self, Player, Feet, 1.f, 1.3f);
            squad.Block(soldier.Self, Player, 1.1f);
            soldier.Firing = true;
            float amount = 0.f;
            for (int i = 0; i < 8; ++i)
            {
                const float now = 1.2f + i * Delta;
                RUNNER_CHECK(squad.SetEye(soldier.Self, Eye, now) == amount);
                const auto result = squad.Peek(soldier, Rifle, wall, now, Delta);
                RUNNER_CHECK(!result.CanFire && result.Started == (i ? 0.f : side));
                RUNNER_CHECK(!squad.Update(soldier, now));
                const float next = squad.GetLean(soldier.Self, Player.ID, now);
                RUNNER_CHECK(std::abs(next) >= std::abs(amount) && std::abs(next - amount) < .2f);
                amount = next;
            }
            RUNNER_CHECK(amount == side);
            RUNNER_CHECK(!squad.GetLean({ soldier.Self.ID, 801 }, Player.ID, 1.5f));
            RUNNER_CHECK(!squad.GetLean(soldier.Self, 1, 1.5f));
            RUNNER_CHECK(!squad.GetLean(soldier.Self, Player.ID, 2.f));
            squad.See(soldier.Self, Player, Feet, 1.5f, 1.3f);
            RUNNER_CHECK(squad.Peek(soldier, Rifle, wall, 1.5f, Delta).CanFire);
            RUNNER_CHECK(!squad.Update(soldier, 1.5f));
            wall.Ledge = true;
            RUNNER_CHECK(!squad.Peek(soldier, Rifle, wall, 1.55f, Delta).CanFire);
            RUNNER_CHECK(!squad.Peek(soldier, Rifle, wall, 1.6f, Delta).CanFire);
            RUNNER_CHECK(std::abs(squad.GetLean(soldier.Self, Player.ID, 1.6f)) < 1.f);
            squad.Retire(Player.ID);
            RUNNER_CHECK(!squad.GetLean(soldier.Self, Player.ID, 1.6f));
        }
    }

    /// A nearly spent magazine prevents a new peek without pulling a firing rifle back behind the wall.
    void LastRounds()
    {
        Squad squad;
        Wall wall;
        Soldier soldier = { { 51, 800 }, 2, Player.ID, {}, 0.f, true };
        soldier.Firing = true;
        soldier.LowAmmo = true;
        squad.See(soldier.Self, Player, Feet, 1.f, 1.3f);
        squad.Block(soldier.Self, Player, 1.1f);
        squad.SetEye(soldier.Self, Eye, 1.2f);
        RUNNER_CHECK(!squad.Peek(soldier, Rifle, wall, 1.2f, Delta).Started && !wall.Tests);

        soldier.LowAmmo = false;
        for (int i = 0; i < 8; ++i)
        {
            const float now = 1.3f + i * Delta;
            squad.SetEye(soldier.Self, Eye, now);
            RUNNER_CHECK(!squad.Peek(soldier, Rifle, wall, now, Delta).CanFire);
            RUNNER_CHECK(!squad.Update(soldier, now));
        }
        squad.See(soldier.Self, Player, Feet, 1.6f, 1.3f);
        RUNNER_CHECK(squad.Peek(soldier, Rifle, wall, 1.6f, Delta).CanFire);
        RUNNER_CHECK(!squad.Update(soldier, 1.6f));

        soldier.LowAmmo = true;
        for (int i = 1; i <= 6; ++i)
        {
            const float now = 1.6f + i * Delta;
            const auto result = squad.Peek(soldier, Rifle, wall, now, Delta);
            RUNNER_CHECK(result.CanFire && !result.Started);
            RUNNER_CHECK(!squad.Update(soldier, now));
            RUNNER_CHECK(squad.GetLean(soldier.Self, Player.ID, now) == 1.f);
        }
        soldier.Interrupted = true;
        squad.Peek(soldier, Rifle, wall, 1.85f, Delta);
        RUNNER_CHECK(!squad.GetLean(soldier.Self, Player.ID, 1.85f));
    }

    /// BLACK may test the same observer only once every 16 frames. The initial look must
    /// survive the intervening ticks and still wait for the next successful native check.
    void SightInterval()
    {
        CornerPeek peek;
        Contact contact;
        Wall wall;
        contact.See(Player, Feet, 1.f, nullptr, 1.3f);
        for (int frame = 16; frame <= 32; ++frame)
        {
            const float now = 1.f + frame * Delta;
            if (frame == 16)
            {
                peek.SetEye(Eye, now);
                contact.Block(now);
            }
            if (frame == 32)
            {
                RUNNER_CHECK(peek.GetAmount() == 1.f);
                peek.SetEye(Eye, now);
                contact.See(Player, Feet, now, nullptr, 1.3f);
            }
            const auto result = peek.Update(Rifle, contact, wall, now, Delta, true);
            RUNNER_CHECK(result.Started == (frame == 19 ? 1.f : 0.f));
            if (frame >= 19)
                RUNNER_CHECK(result.CanFire == (frame == 32));
        }
    }

    /// A soldier ducking around a wall can see a stationary player repeatedly without
    /// learning or reporting a habit the player never demonstrated.
    void Observer()
    {
        Contact sight;
        gameplay::ai::HabitRecord reports;
        sight.See(Player, Feet, 0.f, &reports);
        for (int tick = 1; tick <= 6; ++tick)
        {
            const auto now = static_cast<float>(tick);
            sight.Block(now - .5f);
            sight.See(Player, Feet, now, &reports, 1.3f, tick % 2 == 1);
            RUNNER_CHECK(sight.IsVisible(now) && sight.GetPattern(now) == gameplay::ai::Habit::None);
            RUNNER_CHECK(reports.GetConfidence(gameplay::ai::Habit::Peek) == 0.f);
        }
        // Two observed returns from a steady viewpoint can teach the habit.
        sight.Block(6.5f);
        sight.See(Player, Feet, 7.f, &reports);
        sight.Block(7.5f);
        sight.See(Player, Feet, 8.f, &reports);
        RUNNER_CHECK(sight.GetPattern(8.f) == gameplay::ai::Habit::Peek);
        RUNNER_CHECK(reports.GetConfidence(gameplay::ai::Habit::Peek) == .25f);
    }

    /// Retract after a brief unsuccessful look. No continuous probes while the player stays hidden.
    void Disengage()
    {
        CornerPeek peek;
        Contact contact;
        Wall wall;
        contact.See(Player, Feet, 1.f, nullptr, 1.3f);
        contact.Block(1.1f);
        int attempts = 0;
        unsigned probes = 0;
        for (int i = 0; i < 180; ++i)
        {
            const float now = 1.2f + i * Delta;
            peek.SetEye(Eye, now);
            const auto result = peek.Update(Rifle, contact, wall, now, Delta, false);
            if (result.Started)
                ++attempts;
            if (peek.GetAmount())
                RUNNER_CHECK(!result.CanFire);
            if (i == 45)
                probes = wall.Tests;
            if (i > 45)
                RUNNER_CHECK(!peek.GetAmount() && wall.Tests == probes);
        }
        RUNNER_CHECK(attempts == 1);
    }

    const Suite Lean(BRUNNER_TEST_NAME, "peek-reach", Reach);                ///< Minimum necessary exposure.
    const Suite Cadence(BRUNNER_TEST_NAME, "reload-window", ReloadWindow);   ///< Actual time to empty.
    const Suite Fallback(BRUNNER_TEST_NAME, "shelter", Retreat);             ///< Local solid cover on reload.
    const Suite Cover(BRUNNER_TEST_NAME, "wall", Clearance);                 ///< Geometry and evidence requirements.
    const Suite Barrel(BRUNNER_TEST_NAME, "peek-barrel", Muzzle);            ///< Low wall, visible eye and blocked gun.
    const Suite Fire(BRUNNER_TEST_NAME, "peek-fire", Acquire);               ///< Eye, shot, withdrawal and retirement.
    const Suite Magazine(BRUNNER_TEST_NAME, "peek-magazine", LastRounds);    ///< Low ammunition and interruptions.
    const Suite Interval(BRUNNER_TEST_NAME, "peek-interval", SightInterval); ///< Delayed native sight update.
    const Suite Fixed(BRUNNER_TEST_NAME, "peek-observer", Observer);         ///< Changes of viewpoint do not teach a habit.
    const Suite Hidden(BRUNNER_TEST_NAME, "peek-return", Disengage);         ///< Exposure time and probe budget.
}
