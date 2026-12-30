#include <gameplay/Sprint.hpp>

#include <runner/tests/Suite.hpp>

#include <cmath>
#include <limits>

namespace
{
    /// @param a First homogeneous vector.
    /// @param b Second homogeneous vector.
    /// @return Inner product of the three spatial components.
    float Dot(const black::Vector4& a, const black::Vector4& b)
    {
        return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
    }

    /// @param rate Simulation steps per second.
    /// @return Running gait after three quarters of a second.
    gameplay::Sprint RunAt(int rate)
    {
        gameplay::Sprint gait;
        for (int i = 0; i <= 3 * rate / 4; ++i)
        {
            const auto t = float(i) / float(rate);
            gait.Advance(10.f + t, { 0.f, 3.f, 6.f * t, 1.f }, true, false);
        }
        return gait;
    }

    /// @return A new weapon frame with distinct fourth words.
    black::MuzzleTransform Frame()
    {
        return { { 1.f, 0.f, 0.f, 2.f }, { 0.f, 1.f, 0.f, 3.f }, { 0.f, 0.f, 1.f, 4.f }, { .1f, -.12f, .55f, 1.f } };
    }

    /// @return First violated rule, or zero on success.
    int Run()
    {
        using gameplay::Stride;
        constexpr float Invalid = std::numeric_limits<float>::quiet_NaN();
        for (const auto& input : {
                 Stride{ 0.f, 1.f, false, false, false },
                 Stride{ -.8f, 0.f, false, false, false },
                 Stride{ .5f, 0.f, false, false, false },
                 Stride{ .7f, -.8f, false, false, false },
                 Stride{ 1.f, 0.f, true, false, false },
                 Stride{ 1.f, 0.f, false, true, false },
                 Stride{ 1.f, 0.f, false, false, true },
                 Stride{ 1.1f, 0.f, false, false, false },
                 Stride{ 1.f, Invalid, false, false, false },
                 Stride{ Invalid, 0.f, false, false, false },
             })
        {
            if (input.CanSprint() || input.RunningLimit(4.5f) != 4.5f)
                return 1;
        }
        const Stride forward{ 1.f, 0.f, false, false, false };
        if (forward.RunningLimit(4.5f) != 6.f || forward.RunningLimit(3.25f) != 3.25f || forward.RunningLimit(2.f) != 2.f ||
            !Stride{ .7f, -.7f, false, false, false }.CanSprint())
            return 2;

        auto reference = Frame();
        RunAt(60).Carry(reference, 1.f);
        auto launcher = Frame();
        RunAt(60).Carry(launcher, 1.f, true);
        if (reference.Position == Frame().Position || !(launcher.Forward[0] < reference.Forward[0] && launcher.Position[1] < reference.Position[1]))
            return 3;
        for (const int rate : { 12, 24, 60, 120, 240 })
        {
            auto gait = RunAt(rate);
            if (gait.Amount() != 1.f)
                return 4;
            black::CameraMatrix eye = { { { 1.f, 0.f, 0.f }, 9 }, { { 0.f, 1.f, 0.f }, 8 }, { { 0.f, 0.f, 1.f }, 7 }, { { 1.f, 2.f, 3.f }, 6 } };
            const auto initial = eye;
            gait.Camera(eye, 0.f);
            if (eye.Position.Direction != initial.Position.Direction || eye.Right.Direction != initial.Right.Direction)
                return 5;
            gait.Camera(eye, 1.f);
            if (eye.Position.Direction == initial.Position.Direction || eye.Forward.Direction != initial.Forward.Direction ||
                eye.Right.Flags != 9 || eye.Up.Flags != 8 || eye.Forward.Flags != 7 || eye.Position.Flags != 6)
                return 6;
            auto frame = Frame();
            gait.Carry(frame, 1.f);
            if (frame.Position[3] != 1.f || frame.Right[3] != 2.f || frame.Up[3] != 3.f || frame.Forward[3] != 4.f ||
                std::abs(Dot(frame.Right, frame.Up)) > .00001f || std::abs(Dot(frame.Up, frame.Forward)) > .00001f ||
                std::abs(Dot(frame.Right, frame.Forward)) > .00001f || std::abs(Dot(frame.Forward, frame.Forward) - 1.f) > .00001f)
                return 7;
            for (int axis = 0; axis < 3; ++axis)
            {
                if (std::abs(frame.Position[axis] - reference.Position[axis]) > .0001f)
                    return 8;
            }
            gait.Advance(10.80f, { 0.f, 3.f, 4.8f, 1.f }, true, true);
            if (!(gait.Amount() > 0.f && gait.Amount() < 1.f))
                return 9;
            gait.Advance(10.84f, { 0.f, 3.f, 5.04f, 1.f }, true, true);
            if (gait.Amount() != 0.f)
                return 10;
        }
        auto blocked = RunAt(60);
        for (int i = 1; i <= 10; ++i)
            blocked.Advance(10.75f + .02f * float(i), { 0.f, 3.f, 4.5f, 1.f }, true, false);
        if (blocked.Amount() != 0.f)
            return 11;
        for (const float time : { 0.f, 10.8f, 12.f, Invalid })
        {
            auto gait = RunAt(60);
            gait.Advance(time, { 17.f, 3.f, 17.f, 1.f }, true, false);
            if (gait.Amount() != 0.f)
                return 12;
        }
        return 0;
    }
}

static const runner::tests::Suite Test(BRUNNER_TEST_NAME, Run);
