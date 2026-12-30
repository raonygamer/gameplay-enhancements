#include <gameplay/LeanPose.hpp>
#include <runner/tests/Suite.hpp>

#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace
{
    /// Reports a broken cover or alignment rule in release builds.
    ///
    /// @param condition Expected result.
    /// @param message Description of the rule.
    void Check(bool condition, const char* message)
    {
        if (!condition)
        {
            std::fprintf(stderr, "lean: %s\n", message);
            throw runner::tests::Failure{};
        }
    }

    /// @param heading Horizontal angle from positive Z.
    /// @return Fresh view like the one BLACK computes before the weapon update.
    black::CameraMatrix View(float heading)
    {
        const float x = std::sin(heading);
        const float z = std::cos(heading);
        return { { { z, 0.f, -x }, 1 }, { { 0.f, 1.f, 0.f }, 2 }, { { x, 0.f, z }, 3 }, { { 0.f, 1.45f, 0.f }, 4 } };
    }
}

/// Tests frame-rate independence, wall alignment, roll, obstruction and return to centre.
///
/// @return Success after every pose passes.
static int Run()
{
    using gameplay::LeanPose;
    for (const float side : { -1.f, 1.f })
    {
        for (const int rate : { 10, 30, 60, 144, 240 })
        {
            LeanPose pose;
            for (int step = 0; step < rate; ++step)
                pose.Step(side, 1.f / float(rate));
            Check(pose.Amount == side, "full travel");
            Check(pose.NeedsWall(View(.3f)), "probe on entry");
            pose.Align(View(.3f), { 0.f, 0.f, -1.f });
            for (const float angle : { -.75f, 0.f, .75f })
            {
                auto view = View(angle);
                const auto forward = view.Forward.Direction;
                Check(pose.IsFacingCover(view) && !pose.NeedsWall(view), "yaw keeps the pivot");
                pose.Apply(view, pose.Sweep(view), 1.f);
                Check(std::abs(view.Position.Direction[0] + side * LeanPose::Reach) < .00001f && view.Position.Direction[2] == 0.f, "travels along the wall");
                Check(view.Forward.Direction == forward && view.Position.Flags == 4 && view.Up.Flags == 2 && view.Right.Flags == 1, "keeps optical axis and matrix flags");
                Check(view.Right.Direction[1] * side > .14f && view.Position.Direction[1] < 1.45f, "roll and slight dip");
                Check(pose.NeedsWall(view), "movement rechecks the surface");
            }
            Check(!pose.IsFacingCover(View(3.f)), "a turn past the wall releases the old side");
            auto view = View(0.f);
            pose.Apply(view, pose.Sweep(view), .5f);
            Check(std::abs(view.Position.Direction[0] + side * .16f) < .00001f, "leave clearance at a wall");
            pose.Step(side, .01f);
            Check(std::abs(pose.Amount) < .5f, "no jump when obstruction ends");
            for (int step = 0; step < rate; ++step)
                pose.Step(0.f, 1.f / float(rate));
            Check(pose.Amount == 0.f && pose.NeedsWall(View(0.f)), "release recentres and clears anchor");
            pose.Step(side, .25f);
            pose.Align(View(0.f), { 0.f, 1.f, 0.f });
            view = View(1.57f);
            const auto sweep = pose.Sweep(view);
            Check(sweep[2] * side > .51f, "floor cannot bind the pivot");
            pose.Apply(view, sweep, 0.f);
            Check(pose.Amount == 0.f && view.Right.Direction[1] == 0.f && view.Position.Direction[1] == 1.45f, "no roll or dip in solid cover");
        }
    }
    return EXIT_SUCCESS;
}

static const runner::tests::Suite Test(BRUNNER_TEST_NAME, Run);
