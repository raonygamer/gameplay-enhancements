#include <gameplay/WeaponMotion.hpp>
#include <runner/tests/Suite.hpp>

#include <cmath>

namespace
{
    /// @return Identity with distinct fourth words to check their preservation.
    black::MuzzleTransform Identity()
    {
        return { { 1, 0, 0, 1 }, { 0, 1, 0, 2 }, { 0, 0, 1, 3 }, { 0, 0, 0, 4 } };
    }

    /// @param steps Samples taken over the same 33 ms of motion.
    /// @param scale Requested amplitude.
    /// @param rate Playback speed, sampled at equal source time.
    /// @return Final animated transform.
    black::MuzzleTransform Sample(int steps, float scale, float rate = 1.f)
    {
        gameplay::WeaponMotion motion;
        motion.Fire(0.f, 42, 0x876500ff, scale, rate);
        black::MuzzleTransform copy = {};
        for (int i = 1; i <= steps; ++i)
        {
            copy = Identity();
            motion.Apply(.033f * float(i) / (float(steps) * rate), 42, copy);
        }
        return copy;
    }
}

/// @return Zero for rigid, time-based motion cleared on weapon switch, level reset and rest.
static int Run()
{
    const auto slow = Sample(1, 1);
    const auto fast = Sample(8, 1);
    const auto gold = Sample(8, 1, 1.33f);
    for (unsigned i = 0; i < 3; ++i)
        if (std::abs(gold.Forward[i] - fast.Forward[i]) > 1.e-6f || std::abs(gold.Position[i] - fast.Position[i]) > 1.e-6f)
            return 10;
    const auto aimed = Sample(1, .35f);
    const auto off = Sample(1, 0);
    if (off.Position != Identity().Position || off.Forward != Identity().Forward ||
        !(slow.Position[2] < 0 && aimed.Position[2] > slow.Position[2] && aimed.Position[2] < 0))
        return 1;
    if (std::abs(slow.Forward[0]) < .005f || std::abs(slow.Right[1]) < .005f || slow.Forward[1] <= 0)
        return 2;
    for (unsigned i = 0; i < 4; ++i)
        if (std::abs(slow.Forward[i] - fast.Forward[i]) > 1.e-6f || std::abs(slow.Position[i] - fast.Position[i]) > 1.e-6f)
            return 3;
    if (slow.Right[3] != 1 || slow.Up[3] != 2 || slow.Forward[3] != 3 || slow.Position[3] != 4)
        return 4;
    for (const auto& axis : { slow.Right, slow.Up, slow.Forward })
        if (std::abs(std::hypot(axis[0], axis[1], axis[2]) - 1) > 1.e-5f)
            return 5;
    gameplay::WeaponMotion motion;
    for (unsigned i = 0; i < 100; ++i)
        motion.Fire(1.f, 1, i, 1.5f);
    auto pose = Identity();
    motion.Apply(1.03f, 1, pose);
    if (!motion.Active() || std::abs(pose.Position[2]) > .045f)
        return 6;
    motion.Apply(1.04f, 2, pose);
    if (motion.Active())
        return 7;
    motion.Fire(1.f, 1, 1, 1);
    motion.Apply(.01f, 1, pose);
    if (motion.Active())
        return 8;
    motion.Fire(1.f, 1, 1, 1);
    motion.Apply(1.5f, 1, pose);
    return motion.Active() ? 9 : 0;
}

static const runner::tests::Suite Test(BRUNNER_TEST_NAME, Run);
